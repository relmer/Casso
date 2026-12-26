<#
.SYNOPSIS
    The build machine's side of RunRemote.ps1. Not meant to be run directly.

.DESCRIPTION
    RunRemote.ps1 starts this over SSH from the snapshot it pushed. It waits
    for earlier jobs from the same worktree, checks the snapshot out into the
    work folder for that worktree, runs the job's steps there, and writes
    result.json and job.log to the job's folder.

    Layout under -Root:

      repo.git    the snapshots, one ref per job
      repo.cleaned
                  its write time is the last cleanup of repo.git
      work\<name> one checkout per client worktree. Build output and
                  downloaded fixtures stay between jobs. The least recently
                  used ones are deleted when the drive is short of space
      work\<name>.temp
                  the temp folder for jobs from that worktree
      queue       one folder per lane or slot, see JobLane.ps1
      files       test files copied from the developer's machine, in folders
                  that never change after the copy
      jobs\<id>   one folder per job: logs, test results, result.json

.PARAMETER Request
    The job as base64-encoded JSON, from RunRemote.ps1.

.PARAMETER Run
    Used by this script to start the job in a second process, whose output
    goes to the log.

.PARAMETER Root
    The folder all of the above is in.
#>
param(
    [string]$Request = '',

    [string]$Run = '',

    [string]$Root = 'D:\casso'
)

$ErrorActionPreference = 'Stop'

$kNoResult = 125
$kKeepDays = 14

#  RunRemote.ps1 sends a heartbeat every 10 seconds.
$kMaxSilentSeconds = 60

#  A merge gate writes about 60 GB, so a job starts with more than that free.
$kMinFreeBytes = 100GB

$repo  = Join-Path $Root 'repo.git'
$works = Join-Path $Root 'work'
$queue = Join-Path $Root 'queue'
$files = Join-Path $Root 'files'





. (Join-Path $PSScriptRoot 'JobLane.ps1')





#
#  Makes this folder the temp folder for everything the job starts. Many tests
#  write to fixed paths there, so two jobs at once would change each other's
#  files. Only the test times from earlier runs stay, and a new folder starts
#  with a copy of the signed-in user's.
#
function Set-JobTemp {
    param([string]$Path)

    $times     = Join-Path $Path 'CassoTestTimes'
    $userTimes = Join-Path ([System.IO.Path]::GetTempPath()) 'CassoTestTimes'

    New-Item -ItemType Directory -Force $Path | Out-Null
    Get-ChildItem -LiteralPath $Path -Force | Where-Object FullName -ne $times |
        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue

    if (-not (Test-Path -LiteralPath $times) -and (Test-Path -LiteralPath $userTimes)) {
        Copy-Item -LiteralPath $userTimes $times -Recurse
    }

    $env:TEMP = $Path
    $env:TMP  = $Path
}





#
#  The second process: run the job's steps in one slot, and exit with the first
#  exit code that isn't zero.
#
if ($Run) {
    $job   = Get-Content -LiteralPath (Join-Path $Run 'request.json') -Raw | ConvertFrom-Json
    $work  = Join-Path $works $job.WorkName
    $dirty = "$work.unfinished"
    $times = [ordered]@{ WaitSeconds = 0 }

    $env:CASSO_TEST_RESULTS_DIR = $Run

    #  A folder that was not sent does not exist on the client. This path
    #  doesn't either, so the same tests are skipped.
    $env:CASSO_TEST_DISKS = Join-Path $files ($job.Files.TestDisks ?? 'none')

    #  The tests look for the rest in the signed-in user's folders.
    $links = [ordered]@{
        (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Casso Disks') = $job.Files.CassoDisks  ? (Join-Path $files $job.Files.CassoDisks)  : ''
        (Join-Path $env:LOCALAPPDATA 'Programs\CiderPress2')                    = $job.Files.CiderPress2 ? (Join-Path $files $job.Files.CiderPress2) : ''
        (Join-Path $env:LOCALAPPDATA 'Programs\MAME')                           = $job.Files.MAME        ? (Join-Path $files $job.Files.MAME)        : ''
    }

    #  Links inside Downloads, because Windows creates that folder itself.
    foreach ($name in 'Casso', 'Casso Full Send', 'Apple II Disks') {
        $target = Join-Path $files ($job.Files.Downloads ?? 'none') $name
        $links[(Join-Path $env:USERPROFILE "Downloads\$name")] = (Test-Path -LiteralPath $target) ? $target : ''
    }

    $env:CASSO_JOB_FILES = $links | ConvertTo-Json -Compress

    Set-JobTemp "$work.temp"
    Set-Location $work

    $timer     = [System.Diagnostics.Stopwatch]::StartNew()
    $slot      = $null
    $testLinks = $null

    if ($job.Phases | Where-Object Kind -ne 'build') {
        $testLinks = Wait-TestLink
    }

    if ($job.Phases[0].Kind) {
        $slot = Wait-JobSlot $job.Phases[0].Kind
    }

    $times.WaitSeconds = $timer.Elapsed.TotalSeconds

    #  ShowJobQueue.ps1 gets the start of the work from this file's time.
    New-Item -ItemType File (Join-Path $Run 'started') | Out-Null

    foreach ($phase in $job.Phases) {
        if ($slot) {
            Set-SlotStep $slot $phase.Kind
        }

        #  Objects can be half-written if the job is stopped from here on.
        if ($phase.Kind -ne 'test') {
            Set-Content $dirty $job.Id
        }

        $arguments = @($phase.Arguments) -replace '\{output\}', $Run
        & pwsh -NoProfile -File (Join-Path $work "scripts\$($phase.Script)") @arguments
        $exitCode = $LASTEXITCODE

        Remove-Item $dirty -Force -ErrorAction Ignore

        if ($exitCode -ne 0) {
            break
        }
    }

    if ($slot) {
        Exit-JobSlot $slot
    }

    if ($testLinks) {
        $testLinks.Dispose()
    }

    $times | ConvertTo-Json | Set-Content (Join-Path $Run 'times.json')
    exit $exitCode
}

$job    = [System.Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Request)) | ConvertFrom-Json
$jobDir = Join-Path $Root "jobs\$($job.Id)"
$work   = Join-Path $works $job.WorkName
$dirty  = "$work.unfinished"
$used   = "$work.used"
$ticket = $null

$env:CASSO_JOB_LANES = $queue
$env:CASSO_JOB_ID    = $job.Id

$result = [ordered]@{
    Id          = $job.Id
    Job         = $job.Job
    Commit      = $job.Commit
    Completed   = $false
    Reason      = 'The job did not start.'
    ExitCode    = $kNoResult
    Seconds     = 0
    WaitSeconds = 0
    Tests       = [ordered]@{ Total = 0; Passed = 0; Failed = 0; Ignored = 0; Skipped = 0 }
    FailedTests = @()
}





#
#  Stops this process and everything it started when standard input closes,
#  which happens when RunRemote.ps1 exits, or when no heartbeat arrives for a
#  minute, which happens when the network drops. The SSH server's keep-alive
#  does not end a session that is producing output.
#
#  It reads only bytes that PeekNamedPipe has found. While a read is pending on
#  the pipe, every child process that inherits it stops responding at startup.
#
function Start-CancelWatch {
    Add-Type -Namespace Casso -Name StandardInput -MemberDefinition @'
        [DllImport ("kernel32.dll")]
        public static extern IntPtr GetStdHandle (int id);

        [DllImport ("kernel32.dll", SetLastError = true)]
        public static extern bool PeekNamedPipe (IntPtr pipe, IntPtr buffer, uint size, IntPtr read, out uint available, IntPtr left);

        [DllImport ("kernel32.dll", SetLastError = true)]
        public static extern bool ReadFile (IntPtr pipe, byte[] buffer, uint size, out uint read, IntPtr overlapped);
'@

    $watch = [PowerShell]::Create()

    $watch.AddScript({
        param($ProcessId, $MaxSilentSeconds)

        $stdInputHandle = -10
        $pipe           = [Casso.StandardInput]::GetStdHandle($stdInputHandle)
        $buffer         = [byte[]]::new(256)
        $available      = [uint32]0
        $read           = [uint32]0
        $silence        = [System.Diagnostics.Stopwatch]::StartNew()

        while ($silence.Elapsed.TotalSeconds -lt $MaxSilentSeconds -and
               [Casso.StandardInput]::PeekNamedPipe($pipe, [IntPtr]::Zero, 0, [IntPtr]::Zero, [ref]$available, [IntPtr]::Zero)) {
            if ($available -gt 0) {
                [Casso.StandardInput]::ReadFile($pipe, $buffer, [Math]::Min($available, $buffer.Length), [ref]$read, [IntPtr]::Zero) | Out-Null
                $silence.Restart()
            }

            Start-Sleep -Milliseconds 500
        }

        & taskkill.exe /T /F /PID $ProcessId | Out-Null
    }).AddArgument($PID).AddArgument($kMaxSilentSeconds) | Out-Null

    $watch.BeginInvoke() | Out-Null
}





#
#  Deletes the least recently used work folders until the drive has room.
#  A folder is deleted only while this job has its lane, so not one in use.
#
function Clear-OldWork {
    New-Item -ItemType Directory -Force $works | Out-Null

    $drive  = [System.IO.DriveInfo]::new([System.IO.Path]::GetPathRoot($works))
    $oldest = @(Get-ChildItem $works -Filter '*.used' | Where-Object FullName -ne $used | Sort-Object LastWriteTime)

    foreach ($stamp in $oldest) {
        if ($drive.AvailableFreeSpace -ge $kMinFreeBytes) {
            return
        }

        $folder = $stamp.FullName -replace '\.used$', ''

        $lane   = New-LaneTicket "tree-$(Split-Path $folder -Leaf)"

        if (Enter-JobLane $lane) {
            Write-Host "Short of disk space: deleting the work folder $(Split-Path $folder -Leaf)."
            Remove-Item -LiteralPath $folder, "$folder.temp", "$folder.unfinished" -Recurse -Force -ErrorAction SilentlyContinue

            if (-not (Test-Path -LiteralPath $folder)) {
                Remove-Item -LiteralPath $stamp.FullName -Force
            }
        }

        Exit-JobLane $lane
    }

    if ($drive.AvailableFreeSpace -lt $kMinFreeBytes) {
        throw "The build machine has only $([int]($drive.AvailableFreeSpace / 1GB)) GB free."
    }
}





#
#  Copies the downloaded ROMs and disks from the last used work folder, so a
#  new one doesn't download them again. The fetch scripts check every file.
#
function Copy-Fixture {
    $source = Get-ChildItem $works -Filter '*.used' | Where-Object FullName -ne $used |
              Sort-Object LastWriteTime -Descending | Select-Object -First 1

    if (-not $source) {
        return
    }

    foreach ($folder in 'UnitTest\Fixtures', 'ScenarioTests\Fixtures', 'Disks') {
        $from = Join-Path ($source.FullName -replace '\.used$', '') $folder

        if (Test-Path -LiteralPath $from) {
            #  /XC /XN /XO: copy only the files that are missing.
            & robocopy.exe $from (Join-Path $work $folder) /E /XC /XN /XO /NFL /NDL /NJH /NJS /NP | Out-Null
        }
    }
}





#
#  Checks the snapshot out into the work folder. Files that differ get a new
#  write time, so the next build compiles them.
#
function Set-WorkTree {
    $isNew = -not (Test-Path (Join-Path $work '.git'))

    if ($isNew) {
        & git -C $repo worktree prune
        & git -C $repo worktree add --quiet --force --detach $work $job.Commit
    }
    else {
        & git -C $work checkout --quiet --force --detach $job.Commit
    }

    if ($LASTEXITCODE -ne 0) {
        throw "Could not check out $($job.Commit)."
    }

    if ($isNew) {
        Copy-Fixture
    }

    #  Without -x, so build output and downloaded fixtures stay.
    & git -C $work clean --quiet -fd

    $head    = & git -C $work rev-parse HEAD
    $changes = & git -C $work status --porcelain

    if ($head -ne $job.Commit -or $changes) {
        throw "The work folder does not match $($job.Commit)."
    }

    #  Some objects can be half-written after a job is stopped.
    if ((Test-Path $dirty) -and (Test-Path (Join-Path $work 'x64'))) {
        Write-Host 'The last job in this work folder was stopped, so this one builds from scratch.'
        Remove-Item -Recurse -Force (Join-Path $work 'x64')
    }
}





#
#  Test totals, failed tests and skipped tests from the job's results. A
#  skipped test here is one that passed and whose output starts with SKIPPED.
#  An ignored test has TEST_IGNORE, and its outcome is NotExecuted.
#
function Read-TestResult {
    $rows = @(Get-ChildItem $jobDir -Recurse -Filter '*.csv' | ForEach-Object { Import-Csv $_.FullName } | Where-Object { $_.Outcome })

    $ignored = @($rows | Where-Object Outcome -eq 'NotExecuted')
    $failed  = @($rows | Where-Object Outcome -notin 'Passed', 'NotExecuted')

    $result.Tests.Total   = $rows.Count
    $result.Tests.Passed  = @($rows | Where-Object Outcome -eq 'Passed').Count
    $result.Tests.Failed  = $failed.Count
    $result.Tests.Ignored = $ignored.Count
    $result.FailedTests   = @($failed | ForEach-Object { "$($_.Test) ($($_.Outcome))" })

    $skipped = @(foreach ($file in Get-ChildItem $jobDir -Recurse -Filter '*.trx') {
        $trx = [System.Xml.XmlDocument]::new()
        $trx.Load($file.FullName)

        foreach ($node in $trx.SelectNodes("//*[local-name()='UnitTestResult'][.//*[local-name()='StdOut']]")) {
            $output = $node.SelectSingleNode(".//*[local-name()='StdOut']").InnerText

            if ($output -match '(?m)^\s*SKIPPED\b') {
                "$($node.GetAttribute('testName')): $(($output -replace '\s+', ' ').Trim())"
            }
        }
    })

    $result.Tests.Skipped = $skipped.Count
    @($skipped) + @($ignored | ForEach-Object { "$($_.Test): ignored" }) | Sort-Object | Set-Content (Join-Path $jobDir 'skipped.txt')
}





New-Item -ItemType Directory -Force $jobDir | Out-Null
$job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $jobDir 'request.json')

try {
    if ($job.WorkName -notmatch '^[A-Za-z0-9._-]+$') {
        throw "Invalid work folder name '$($job.WorkName)'."
    }

    Start-CancelWatch
    $timer  = [System.Diagnostics.Stopwatch]::StartNew()
    $ticket = Wait-JobLane "tree-$($job.WorkName)" 'an earlier job from this worktree'
    $inLane = $timer.Elapsed.TotalSeconds

    $result.Reason = 'The job was stopped before it finished.'
    Clear-OldWork
    Set-Content $used $job.From
    Set-WorkTree
    $log   = Join-Path $jobDir 'job.log'
    $timer = [System.Diagnostics.Stopwatch]::StartNew()

    #  cmd merges the two output streams, and the job's standard input is
    #  empty. The paths have no spaces, and the filter is read from request.json.
    & cmd.exe /d /c "pwsh -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -Run $jobDir -Root $Root 2>&1 < nul" | Tee-Object -FilePath $log
    $exitCode = $LASTEXITCODE

    $timer.Stop()
    Read-TestResult

    $result.Completed = $true
    $result.Reason    = ''
    $result.ExitCode  = $exitCode
    $times = Get-Content (Join-Path $jobDir 'times.json') -Raw -ErrorAction Ignore | ConvertFrom-Json

    $result.WaitSeconds = [Math]::Round($inLane + $times.WaitSeconds, 1)
    $result.Seconds     = [Math]::Round($timer.Elapsed.TotalSeconds - $times.WaitSeconds, 1)

    #  A test job with no passed tests, or with a lost failure, is not a pass.
    if ($exitCode -eq 0 -and $job.Job -in @('unit', 'asan', 'scenario', 'gate') -and ($result.Tests.Passed -eq 0 -or $result.Tests.Failed -gt 0)) {
        $result.ExitCode = 1
        Write-Host "The job exited with 0, but its results have $($result.Tests.Passed) passed tests and $($result.Tests.Failed) failures." -ForegroundColor Red
    }

}
catch {
    $result.Reason = "$($result.Reason) $($_.Exception.Message)"
    Write-Host $result.Reason -ForegroundColor Red
}
finally {
    $result | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $jobDir 'result.json')
}

#  Old test files, jobs' folders and refs. Git deletes the objects in the daily
#  cleanup below.
$oldest = (Get-Date).AddDays(-$kKeepDays)

Get-ChildItem $files -Directory -ErrorAction SilentlyContinue | Where-Object LastWriteTime -lt $oldest |
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue

Get-ChildItem (Join-Path $Root 'jobs') -Directory | Where-Object LastWriteTime -lt $oldest | ForEach-Object {
    & git -C $repo update-ref -d "refs/jobs/$($_.Name)"
    Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue
}

if ($ticket) {
    Exit-JobLane $ticket
}

#
#  Packs the repository once a day. RunRemote.ps1 turns off the cleanup that git
#  starts after a push. Git skips this if another job is doing it.
#
$cleaned = Join-Path $Root 'repo.cleaned'

if (-not (Test-Path -LiteralPath $cleaned) -or (Get-Item -LiteralPath $cleaned).LastWriteTime -lt (Get-Date).AddDays(-1)) {
    Set-Content $cleaned $job.Id
    & git -C $repo gc --quiet
}

exit ($result.Completed ? $result.ExitCode : $kNoResult)
