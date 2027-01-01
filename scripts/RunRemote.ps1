<#
.SYNOPSIS
    Runs a build or test job for this checkout on a separate Windows build
    machine, and returns the job's exit code.

.DESCRIPTION
    Takes a snapshot of the working tree, uncommitted and new files included,
    pushes it to the build machine over SSH, runs the job there and copies the
    logs back. The snapshot is made in a temporary index, so the branch, the
    index, the working tree and the stash are not touched.

    Of the files git ignores, only the test fixtures and disks are sent. For a
    test job, test disks and tools from outside the checkout are copied too,
    when they have changed. A test that needs a file missing on this machine
    is skipped there as it is here.

    The build machine runs one build and one test run at a time, each in the
    order they arrive, so two jobs can overlap. Each worktree has a work folder
    there, so its next build is incremental, and runs one job at a time.
    Ctrl+C, or a lost connection, cancels the job.

    Exit codes:
      0      the job ran on this exact snapshot and passed
      125    no result: the SSH connection failed, the job was canceled, or
             its result did not match what was sent
      other  the job ran and failed

.PARAMETER Job
    debug      Build x64 Debug
    release    Build x64 Release
    analysis   Rebuild x64 Debug with code analysis
    unit       Build, then run the unit suite
    asan       Build and run the unit suite with AddressSanitizer
    scenario   Build, then run the scenario suite
    gate       Run the merge gate, RunMergeGate.ps1

.PARAMETER Configuration
    Debug or Release, for the unit, asan and scenario jobs. Default: Debug

.PARAMETER Filter
    A RunTests.ps1 -Filter value, for the unit, asan and scenario jobs.

.PARAMETER BuildHost
    The SSH host of the build machine. Default: the CASSO_BUILD_HOST
    environment variable, then the casso.buildHost git setting, which every
    worktree of a clone shares:

        git config casso.buildHost <host>

.PARAMETER OutputDirectory
    Where the logs go. Default: %TEMP%\CassoRemote\<job id>

.PARAMETER Snapshot
    A commit to run the job on. Default: a new snapshot of the working tree.

.EXAMPLE
    .\scripts\RunRemote.ps1 unit

.EXAMPLE
    .\scripts\RunRemote.ps1 scenario -Configuration Release -Filter Dos32
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('debug', 'release', 'analysis', 'unit', 'asan', 'scenario', 'gate')]
    [string]$Job,

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [string]$Filter = '',

    [string]$BuildHost = '',

    [string]$OutputDirectory = '',

    [string]$Snapshot = ''
)

$ErrorActionPreference = 'Stop'

$kNoResult    = 125
$kRemoteRoot  = 'D:/casso'
$kSshOptions  = @('-o', 'BatchMode=yes', '-o', 'ConnectTimeout=15', '-o', 'ServerAliveInterval=15', '-o', 'ServerAliveCountMax=4')
$kDownloads   = Join-Path $env:USERPROFILE 'Downloads'

$kMaxPushWaitSeconds = 300

#  Windows' tar, because Git Bash has another one first in the path, which
#  doesn't accept a drive letter.
$kTar = Join-Path $env:SystemRoot 'System32\tar.exe'

$repoRoot = Split-Path $PSScriptRoot -Parent

. (Join-Path $PSScriptRoot 'JobCommand.ps1')
. (Join-Path $PSScriptRoot 'JobSnapshot.ps1')





function Exit-NoResult {
    param([string]$Reason)

    Write-Host ''
    Write-Host "NO RESULT: the $Job job did not complete." -ForegroundColor Red
    Write-Host "  $Reason" -ForegroundColor Red
    exit $kNoResult
}





#
#  The files in Downloads that the scenario tests read, relative to that folder:
#  the ones in the boot inventory, and those with a path in a test's source.
#
function Get-DownloadFile {
    $path      = Join-Path $repoRoot 'ScenarioTests\BootInventory.tsv'
    $inventory = @()

    #  Older branches don't have the inventory.
    if (Test-Path -LiteralPath $path) {
        $inventory = Get-Content -LiteralPath $path -Encoding utf8 |
                     ForEach-Object { , ($_ -split "`t") } |
                     Where-Object { $_[0] -eq 'downloads' } |
                     ForEach-Object { $_[1] }
    }

    $others = @(
        'Casso Full Send/Data disk (CP-AM).dsk'                                             # RealPascalCpmDiskTests
        'Casso Full Send/0006 APPLE0.dsk'
        'Casso Full Send/CP-AM 5.1 System Master release 1.0.dsk'
        'Casso Full Send/CP-AM 4.0B 44K System.dsk'                                         # RamWorksDiskTests
        'Casso Full Send/DOS 3.2.1 Master (13-sector).reads'                                # CassoLinkCaptureTests
        'Apple II Disks/References/Prince of Persia/Prince of Persia side A.woz'            # Rw18RealDiskTests
        'Apple II Disks/References/Prince of Persia/Prince of Persia side B.woz'
    )

    return @(@($inventory) + $others | Sort-Object -Unique | Where-Object { Test-Path -LiteralPath (Join-Path $kDownloads $_) -PathType Leaf })
}





#
#  Some tests are skipped, and pass, when these folders are missing. Copies the
#  ones on this machine and returns the folder to use for each.
#
#  Each folder there ends with a hash of its contents and never changes, so
#  worktrees with different files, or jobs sent at the same time, can't affect
#  each other.
#
function Sync-TestFile {
    param([string]$Id)

    $testDisks = $env:CASSO_TEST_DISKS ? $env:CASSO_TEST_DISKS : (Join-Path $env:USERPROFILE 'Downloads\Casso\TestDisks')
    $sent      = [ordered]@{}

    $folders = [ordered]@{
        TestDisks   = $testDisks
        CassoDisks  = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Casso Disks'
        CiderPress2 = Join-Path $env:LOCALAPPDATA 'Programs\CiderPress2'
        MAME        = Join-Path $env:LOCALAPPDATA 'Programs\MAME'
        Downloads   = $kDownloads
    }

    foreach ($name in $folders.Keys) {
        if (-not (Test-Path -LiteralPath $folders[$name])) {
            Write-Host "Not on this machine, so not copied: $($folders[$name])" -ForegroundColor Yellow
            continue
        }

        $root  = (Resolve-Path -LiteralPath $folders[$name]).Path
        $files = $name -eq 'Downloads' ? (Get-DownloadFile | ForEach-Object { Get-Item -LiteralPath (Join-Path $root $_) }) :
                                         (Get-ChildItem -LiteralPath $root -Recurse -File)

        if (-not $files) {
            continue
        }

        $lines = $files |
                 ForEach-Object { '{0}|{1}|{2}' -f $_.FullName.Substring($root.Length + 1), $_.Length, $_.LastWriteTimeUtc.ToString('yyyyMMddHHmmss') } |
                 Sort-Object -CaseSensitive

        $bytes  = [System.Text.Encoding]::UTF8.GetBytes(($lines -join "`n"))
        $digest = [Convert]::ToHexString([System.Security.Cryptography.SHA256]::HashData($bytes)).Substring(0, 16)
        $folder = "$name-$digest"
        $target = "$kRemoteRoot/files/$folder"

        #  The write time indicates the last use, for the cleanup there.
        $there = & ssh @kSshOptions $BuildHost "New-Item -ItemType Directory -Force '$kRemoteRoot/files' | Out-Null; if (Test-Path '$target') { (Get-Item '$target').LastWriteTime = Get-Date; 'present' }"

        if ($LASTEXITCODE -ne 0) {
            throw "Could not read $target on the build machine."
        }

        if ($there -ne 'present') {
            Write-Host "Copying $name to the build machine."

            #  One archive, because scp takes far longer with thousands of small files.
            $archive = Join-Path ([System.IO.Path]::GetTempPath()) "CassoRemote-$name-$Id.tar"
            $staging = "$archive.files"

            try {
                #  A copy, because a file list for tar has to be ASCII.
                if ($name -eq 'Downloads') {
                    foreach ($file in Get-DownloadFile) {
                        New-Item -ItemType Directory -Force (Split-Path (Join-Path $staging $file) -Parent) | Out-Null
                        Copy-Item -LiteralPath (Join-Path $root $file) -Destination (Join-Path $staging $file)
                    }
                }

                & $kTar -cf $archive -C ($name -eq 'Downloads' ? $staging : $root) .

                if ($LASTEXITCODE -eq 0) {
                    & scp @kSshOptions -q $archive "${BuildHost}:$target.$Id.tar"
                }

                #  Another job can have copied the same folder in the meantime.
                if ($LASTEXITCODE -eq 0) {
                    & ssh @kSshOptions $BuildHost ("New-Item -ItemType Directory '$target.$Id' | Out-Null; tar.exe -xf '$target.$Id.tar' -C '$target.$Id'; `$code = `$LASTEXITCODE; " +
                        "if (`$code -eq 0) { (Get-Item '$target.$Id').LastWriteTime = Get-Date; Rename-Item '$target.$Id' '$folder' -ErrorAction Ignore }; " +
                        "Remove-Item -Recurse -Force '$target.$Id', '$target.$Id.tar' -ErrorAction Ignore; exit ((`$code -eq 0 -and (Test-Path '$target')) ? 0 : 1)")
                }

                if ($LASTEXITCODE -ne 0) {
                    throw "Could not copy $root to the build machine."
                }
            }
            finally {
                Remove-Item -LiteralPath $archive, $staging -Recurse -Force -ErrorAction SilentlyContinue
            }
        }

        $sent[$name] = $folder
    }

    return $sent
}





#
#  The title of the Claude session this runs in, for ShowJobQueue.ps1. Empty
#  outside the desktop app, or if the app's session file can't be read.
#
function Get-SessionTitle {
    if (-not $env:CLAUDE_CODE_HOST_SESSION_ID) {
        return ''
    }

    try {
        $file = Get-Item (Join-Path $env:APPDATA "Claude\claude-code-sessions\*\*\$($env:CLAUDE_CODE_HOST_SESSION_ID).json") | Select-Object -First 1
        return [string](Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json).title
    }
    catch {
        return ''
    }
}





#
#  Pushes the snapshot and checks that it is there. Throws after three tries.
#
#  One push at a time, because one of two simultaneous pushes with the same new
#  objects can fail. The lock is released when this process ends for any reason.
#
#  While a ref's commit is missing, every push from any worktree fails, so
#  those refs are deleted before another try.
#
function Send-Snapshot {
    param(
        [string]$Commit,
        [string]$Ref
    )

    $path  = Join-Path ([System.IO.Path]::GetTempPath()) 'CassoRemote-push.lock'
    $lock  = $null
    $timer = [System.Diagnostics.Stopwatch]::StartNew()

    while (-not $lock -and $timer.Elapsed.TotalSeconds -lt $kMaxPushWaitSeconds) {
        try {
            $lock = [System.IO.File]::Open($path, 'OpenOrCreate', 'ReadWrite', 'None')
        }
        catch [System.IO.IOException] {
            Start-Sleep -Milliseconds 200
        }
    }

    $check = "Set-Location '$kRemoteRoot/repo.git'; git cat-file -e '$Commit^{tree}' 2>`$null; if (`$LASTEXITCODE -eq 0) { exit 0 }; " +
             "`$refs = @(git for-each-ref --format='%(objectname) %(refname)' refs/jobs); " +
             "`$lost = @(`$refs -replace ' .*' | git cat-file --batch-check | Where-Object { `$_ -match ' missing`$' }) -replace ' .*'; " +
             "foreach (`$line in `$refs) { `$object, `$ref = `$line -split ' '; if (`$object -in `$lost) { git update-ref -d `$ref `$object } }; exit 1"

    try {
        foreach ($try in 1..3) {
            #  --no-verify: the pre-push hook checks style for pushes to a shared
            #  remote, and this snapshot is never merged.
            $output = & git -C $repoRoot push --quiet --no-verify --receive-pack='git receive-pack' "${BuildHost}:$kRemoteRoot/repo.git" "${Commit}:$Ref" 2>&1
            $pushed = $LASTEXITCODE

            & ssh @kSshOptions $BuildHost $check
            $found = $LASTEXITCODE

            if ($pushed -eq 0 -and $found -eq 0) {
                return
            }

            #  The check exits with 0 or 1, so this is a failed connection.
            if ($found -notin 0, 1) {
                break
            }
        }
    }
    finally {
        if ($lock) {
            $lock.Dispose()
        }
    }

    $reason = $pushed -ne 0 ? "exit code $pushed" : 'the commit is not there after the push'
    throw (@("Could not push the snapshot to '$BuildHost' ($reason).") + $output -join "`n  ")
}





if ($Filter -and $Job -notin @('unit', 'asan', 'scenario')) {
    Exit-NoResult "-Filter applies to the unit, asan and scenario jobs only."
}

if (-not $BuildHost) {
    $BuildHost = $env:CASSO_BUILD_HOST ? $env:CASSO_BUILD_HOST : (& git -C $repoRoot config --get casso.buildHost)
}

if (-not $BuildHost) {
    Exit-NoResult 'No build machine is set. Pass -BuildHost, set CASSO_BUILD_HOST, or run: git config casso.buildHost <host>'
}

$id = '{0}-{1}' -f (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss'), [Guid]::NewGuid().ToString('N').Substring(0, 8)

if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path ([System.IO.Path]::GetTempPath()) "CassoRemote\$id"
}

#
#  Connect before making a snapshot, so a machine that is off fails right away.
#  Git's cleanup after a push is off there. RemoteJob.ps1 runs it once a day.
#
& ssh @kSshOptions $BuildHost ("`$repo = '$kRemoteRoot/repo.git'; if (-not (Test-Path `$repo)) { git init --quiet --bare `$repo; if (`$LASTEXITCODE -ne 0) { exit 1 } }; " +
    "if ((git -C `$repo config receive.autoGc) -ne 'false') { git -C `$repo config receive.autoGc false }; exit 0")

if ($LASTEXITCODE -ne 0) {
    Exit-NoResult "The SSH connection to the build machine '$BuildHost' failed (exit code $LASTEXITCODE)."
}

try {
    $commit = $Snapshot ? $Snapshot : (New-Snapshot)

    $sent   = [ordered]@{}

    if ($Job -in @('unit', 'asan', 'scenario', 'gate')) {
        $sent = Sync-TestFile $id
    }
}
catch {
    Exit-NoResult $_.Exception.Message
}

try {
    Send-Snapshot $commit "refs/jobs/$id"
}
catch {
    Exit-NoResult $_.Exception.Message
}

#  One work folder per worktree: its folder name, plus a hash of the machine
#  and full path, since two clones can use the same folder name.
$place    = "$env:COMPUTERNAME $repoRoot"
$hash     = [Convert]::ToHexString([System.Security.Cryptography.SHA256]::HashData([System.Text.Encoding]::UTF8.GetBytes($place.ToLowerInvariant())))
$workName = '{0}-{1}' -f ((Split-Path $repoRoot -Leaf) -replace '[^A-Za-z0-9._-]', '_'), $hash.Substring(0, 8)

$request = [ordered]@{
    Id            = $id
    Job           = $Job
    Phases        = @(Get-JobPhase $Job $Configuration $Filter)
    Commit        = $commit
    WorkName      = $workName
    From          = $place
    Session       = Get-SessionTitle
    Files         = $sent
}

$encoded = [Convert]::ToBase64String([System.Text.Encoding]::UTF8.GetBytes(($request | ConvertTo-Json -Compress -Depth 5)))
$jobDir  = "$kRemoteRoot/jobs/$id"
$command = "New-Item -ItemType Directory -Force '$jobDir' | Out-Null; " +
           "foreach (`$name in 'RemoteJob.ps1', 'JobLane.ps1') { git -C '$kRemoteRoot/repo.git' show `"${commit}:scripts/`$name`" > `"$jobDir/`$name`"; if (`$LASTEXITCODE -ne 0) { exit $kNoResult } }; " +
           "pwsh -NoProfile -ExecutionPolicy Bypass -File '$jobDir/RemoteJob.ps1' -Request $encoded; exit `$LASTEXITCODE"

Write-Host "Job $id ($Job) on $BuildHost, commit $($commit.Substring(0, 9))" -ForegroundColor Cyan

#
#  The job is canceled when its standard input closes, or has no heartbeat for
#  a minute. The pipe made here closes when this process ends for any reason.
#
$start = [System.Diagnostics.ProcessStartInfo]::new('ssh')
$start.RedirectStandardInput  = $true
$start.RedirectStandardOutput = $true
$start.StandardOutputEncoding = [System.Text.Encoding]::UTF8
$start.UseShellExecute        = $false

foreach ($argument in ($kSshOptions + @($BuildHost, $command))) {
    $start.ArgumentList.Add($argument)
}

$ssh       = [System.Diagnostics.Process]::Start($start)
$heartbeat = [PowerShell]::Create()

$heartbeat.AddScript({
    param($Writer)

    while ($true) {
        $Writer.Write('.')
        $Writer.Flush()
        Start-Sleep -Seconds 10
    }
}).AddArgument($ssh.StandardInput) | Out-Null

$heartbeat.BeginInvoke() | Out-Null

try {
    while ($null -ne ($line = $ssh.StandardOutput.ReadLine())) {
        Write-Host $line
    }

    $ssh.WaitForExit()
    $sshExit = $ssh.ExitCode
}
finally {
    $heartbeat.Stop()

    if (-not $ssh.HasExited) {
        $ssh.Kill()
    }
}

New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
& scp @kSshOptions -q -r "${BuildHost}:$jobDir/." $OutputDirectory
$copyExit = $LASTEXITCODE

#
#  A pass needs all of these: the job's result file, for this job, for this
#  snapshot, with a zero exit code, from a session that ended cleanly.
#
$resultPath = Join-Path $OutputDirectory 'result.json'

if ($copyExit -ne 0 -or -not (Test-Path -LiteralPath $resultPath)) {
    Exit-NoResult "There is no result file from the build machine (ssh exit code $sshExit). Logs so far: $OutputDirectory"
}

$result = Get-Content -LiteralPath $resultPath -Raw | ConvertFrom-Json

if ($result.Id -ne $id -or $result.Job -ne $Job -or $result.Commit -ne $commit) {
    Exit-NoResult "The result is for job $($result.Id), commit $($result.Commit), which is not what was sent."
}

if (-not $result.Completed) {
    Exit-NoResult "$($result.Reason) Logs: $OutputDirectory"
}

Write-Host ''

if ($result.Tests.Total -gt 0) {
    Write-Host ("Tests: {0} total, {1} passed, {2} failed, {3} ignored, {4} logged SKIPPED" -f $result.Tests.Total, $result.Tests.Passed, $result.Tests.Failed, $result.Tests.Ignored, $result.Tests.Skipped)
}

foreach ($test in $result.FailedTests) {
    Write-Host "  FAILED  $test" -ForegroundColor Red
}

$minutes = [Math]::Round($result.Seconds / 60, 1)
$waited  = $result.WaitSeconds -ge 30 ? ", after waiting $([Math]::Round($result.WaitSeconds / 60, 1)) min" : ''

if ($result.ExitCode -ne 0) {
    Write-Host "FAILED on $BuildHost in $minutes min$waited (exit code $($result.ExitCode)). Logs: $OutputDirectory" -ForegroundColor Red
    exit $result.ExitCode
}

if ($sshExit -ne 0) {
    Exit-NoResult "The job reported a pass, but its SSH session ended with exit code $sshExit. Logs: $OutputDirectory"
}

Write-Host "PASSED on $BuildHost in $minutes min$waited. Logs: $OutputDirectory" -ForegroundColor Green
exit 0
