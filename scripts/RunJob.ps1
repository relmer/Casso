<#
.SYNOPSIS
    Runs a build or test job on this machine or on the build machine,
    whichever suits it, and returns the job's exit code.

.DESCRIPTION
    Large jobs go to the build machine. Small ones, a debug build or a
    filtered test run, stay here unless this machine is busy or short of
    memory. A job that fails here because the compiler, the linker, or a test
    ran out of memory runs again on the build machine. Any other failure is the
    result.

    A job that is in line on the build machine for a minute moves here as soon
    as this machine is idle, one job at a time. It runs on the snapshot that was
    sent, in a separate folder, so later edits don't affect it. The merge gate
    and the full scenario suite never move, because they use this machine for
    too long.

    When no build machine is set, or it is unavailable, the job runs here.

    A program built on the build machine is not copied back. Use Build.ps1
    for a build to run on this machine.

    Exit codes are those of RunRemote.ps1, with 125 for no result.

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

.PARAMETER Where
    Auto, Here or Remote. Default: Auto, the rules above. Here and Remote
    always use that machine. Here runs the job in this worktree.

.EXAMPLE
    .\scripts\RunJob.ps1 unit

.EXAMPLE
    .\scripts\RunJob.ps1 unit -Filter Dos32
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('debug', 'release', 'analysis', 'unit', 'asan', 'scenario', 'gate')]
    [string]$Job,

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [string]$Filter = '',

    [ValidateSet('Auto', 'Here', 'Remote')]
    [string]$Where = 'Auto'
)

$ErrorActionPreference = 'Stop'


#  For a small job, which seldom compiles everything.
$kMinCommitGB  = 40
$kMinMemoryGB  = 12
$kMaxCpuLoad   = 75

#  A job moves here from the build machine's queue after this long, when this
#  machine has this much to spare. One full build can commit almost 60 GB.
$kMoveAfterSeconds = 60
$kMoveCheckSeconds = 20
$kIdleCommitGB     = 75
$kIdleMemoryGB     = 24
$kIdleCpuLoad      = 50
$kJobsAllowedHere  = @('debug', 'release', 'analysis', 'unit', 'asan')
$kNoResult = 125

#  The compiler's and linker's out-of-memory errors, and the tests'.
$kMemoryErrors = 'fatal error C1002|fatal error C1060|error C1076|error C3859|fatal error LNK1102|LINK : .*out of memory|compiler is out of heap|paging file is too small|^OUT OF MEMORY:'

$repoRoot  = Split-Path $PSScriptRoot -Parent
$buildHost = $env:CASSO_BUILD_HOST ? $env:CASSO_BUILD_HOST : (& git -C $repoRoot config --get casso.buildHost)

#  Every worktree of a clone shares the folder for jobs that move here.
$clone     = Split-Path (& git -C $repoRoot rev-parse --path-format=absolute --git-common-dir) -Parent
$jobFolder = "$clone-worktrees\run-job"
$jobMarker = "$jobFolder.unfinished"

. (Join-Path $PSScriptRoot 'JobCommand.ps1')
. (Join-Path $PSScriptRoot 'JobSnapshot.ps1')





#
#  Returns why this machine should not take another job, or an empty string.
#
function Get-BusyReason {
    param([int]$MinCommitGB = $kMinCommitGB, [int]$MinMemoryGB = $kMinMemoryGB, [int]$MaxCpuLoad = $kMaxCpuLoad)

    $memory = Get-CimInstance Win32_PerfFormattedData_PerfOS_Memory
    $commit = [Math]::Floor(($memory.CommitLimit - $memory.CommittedBytes) / 1GB)
    $free   = [Math]::Floor($memory.AvailableBytes / 1GB)

    if ($commit -lt $MinCommitGB) {
        return "only $commit GB of commit memory is left here"
    }

    if ($free -lt $MinMemoryGB) {
        return "only $free GB of memory is free here"
    }

    $samples = (Get-Counter '\Processor(_Total)\% Processor Time' -SampleInterval 1 -MaxSamples 3).CounterSamples.CookedValue
    $load    = [Math]::Round(($samples | Measure-Object -Average).Average)

    if ($load -gt $MaxCpuLoad) {
        return "the CPU here is at $load%"
    }

    return ''
}





#
#  Takes the one place for a job that moves here, if this machine is idle.
#  Returns the open file, or null. Windows closes it when this process ends.
#
function Enter-LocalPlace {
    try {
        $place = [System.IO.FileStream]::new((Join-Path ([System.IO.Path]::GetTempPath()) 'CassoJob-large.lock'), 'OpenOrCreate', 'ReadWrite', 'None', 1, [System.IO.FileOptions]::DeleteOnClose)
    }
    catch [System.IO.IOException], [System.UnauthorizedAccessException] {
        return $null
    }

    #  The load is measured after the place is taken, so that two jobs can't both
    #  find an idle machine.
    if ((Test-StepRunning) -or (Get-BusyReason $kIdleCommitGB $kIdleMemoryGB $kIdleCpuLoad)) {
        $place.Dispose()
        return $null
    }

    return $place
}





#
#  Returns whether a step from an earlier job is running in the job folder. One
#  can outlast its job when only the job's process is stopped.
#
function Test-StepRunning {
    $step = Get-Content -LiteralPath $jobMarker -Raw -ErrorAction Ignore

    if (-not $step) {
        return $false
    }

    $id, $started = $step.Trim() -split ' '
    $process      = Get-Process -Id $id -ErrorAction Ignore

    return $process -and $process.StartTime.Ticks -eq $started
}




function Test-BuildHost {
    if (-not $buildHost) {
        return $false
    }

    & ssh -n -o BatchMode=yes -o ConnectTimeout=10 $buildHost 'exit 0' 2>$null | Out-Null
    return $LASTEXITCODE -eq 0
}





#
#  Runs the job on the build machine. Returns its exit code, or null after the
#  job was taken out of line there to run here. $script:localPlace is set then.
#
function Invoke-Remote {
    param([string]$Snapshot = '', [switch]$MayMove)

    $start = [System.Diagnostics.ProcessStartInfo]::new('pwsh')
    $start.RedirectStandardOutput = $true
    $start.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $start.UseShellExecute        = $false

    $script    = Join-Path $PSScriptRoot 'RunRemote.ps1'
    $utf8      = '[Console]::OutputEncoding = [System.Text.Encoding]::UTF8'
    $arguments = @($script, $Job, $Configuration, $Filter, $Snapshot) | ForEach-Object { "'" + $_.Replace("'", "''") + "'" }
    $command   = "$utf8; & {0} {1} -Configuration {2} -Filter {3} -Snapshot {4}; exit `$LASTEXITCODE" -f $arguments

    foreach ($argument in '-NoProfile', '-Command', $command) {
        $start.ArgumentList.Add($argument)
    }

    $remote  = [System.Diagnostics.Process]::Start($start)
    $waiting = [System.Diagnostics.Stopwatch]::new()
    $checkAt = $kMoveAfterSeconds

    try {
        while ($true) {
            $read = $remote.StandardOutput.ReadLineAsync()

            while (-not $read.Wait(500)) {
                if (-not $MayMove -or -not $waiting.IsRunning -or $waiting.Elapsed.TotalSeconds -lt $checkAt) {
                    continue
                }

                $checkAt = $waiting.Elapsed.TotalSeconds + $kMoveCheckSeconds
                $place   = Enter-LocalPlace

                if (-not $place) {
                    continue
                }

                #  The job can have started during the check.
                if ($read.IsCompleted) {
                    $place.Dispose()
                    continue
                }

                $script:localPlace = $place
                return $null
            }

            $line = $read.Result

            if ($null -eq $line) {
                break
            }

            Write-Host $line

            #  Any other line means that the job has started, or hasn't been sent.
            if ($line -like 'Waiting for *') {
                $waiting.Start()
            }
            else {
                $waiting.Reset()
                $checkAt = $kMoveAfterSeconds
            }
        }

        $remote.WaitForExit()
        return $remote.ExitCode
    }
    finally {
        #  The build machine cancels the job when its connection closes.
        if (-not $remote.HasExited) {
            $remote.Kill($true)
        }
    }
}





#
#  Checks the snapshot out into the job folder. Files that differ get a new write
#  time, so the next build compiles them. Build output stays between jobs.
#
function Set-JobFolder {
    param([string]$Snapshot)

    if (Test-Path -LiteralPath (Join-Path $jobFolder '.git')) {
        & git -C $jobFolder checkout --quiet --force --detach $Snapshot
    }
    else {
        & git -C $repoRoot worktree add --quiet --force --detach $jobFolder $Snapshot
    }

    if ($LASTEXITCODE -ne 0) {
        throw "Could not check out $Snapshot in $jobFolder."
    }

    & git -C $jobFolder clean --quiet -fd

    $head    = & git -C $jobFolder rev-parse HEAD
    $changes = & git -C $jobFolder -c core.fsmonitor=false status --porcelain

    if ($head -ne $Snapshot -or $changes) {
        throw "$jobFolder does not match $Snapshot."
    }

    #  Some objects can be half-written after a job is stopped.
    if ((Test-Path -LiteralPath $jobMarker) -and (Test-Path -LiteralPath (Join-Path $jobFolder 'x64'))) {
        Write-Host 'The last job in this folder was stopped, so this one builds from scratch.'
        Remove-Item -Recurse -Force -LiteralPath (Join-Path $jobFolder 'x64')
    }

    Remove-Item -LiteralPath $jobMarker -Force -ErrorAction Ignore
}





#
#  Runs the job here, in the job folder. Many tests write to fixed paths in the
#  temp folder, so the job has a separate one, where only the test times from
#  earlier runs stay.
#
function Invoke-Moved {
    $output = New-OutputFolder
    $temp   = "$jobFolder.temp"
    $was    = @{ TEMP = $env:TEMP; TMP = $env:TMP; CASSO_TEST_RESULTS_DIR = $env:CASSO_TEST_RESULTS_DIR }

    New-Item -ItemType Directory -Force $temp | Out-Null
    Get-ChildItem -LiteralPath $temp -Force | Where-Object Name -ne 'CassoTestTimes' | Remove-Item -Recurse -Force -ErrorAction SilentlyContinue

    try {
        $env:TEMP                   = $temp
        $env:TMP                    = $temp
        $env:CASSO_TEST_RESULTS_DIR = $output

        foreach ($phase in Get-JobPhase $Job $Configuration $Filter) {
            $step = [System.Diagnostics.ProcessStartInfo]::new('cmd.exe')
            $step.WorkingDirectory       = $jobFolder
            $step.RedirectStandardOutput = $true
            $step.UseShellExecute        = $false

            #  cmd merges the two output streams.
            $script         = Join-Path $jobFolder "scripts\$($phase.Script)"
            $rest           = (@($phase.Arguments) -replace '\{output\}', $output | ForEach-Object { "`"$_`"" }) -join ' '
            $step.Arguments = "/d /s /c `"pwsh -NoProfile -File `"$script`" $rest 2>&1 < nul`""

            $process = [System.Diagnostics.Process]::Start($step)
            Set-Content -LiteralPath $jobMarker "$($process.Id) $($process.StartTime.Ticks)"

            while ($null -ne ($line = $process.StandardOutput.ReadLine())) {
                Write-Host $line
                Add-Content -LiteralPath (Join-Path $output 'job.log') $line
            }

            $process.WaitForExit()
            Remove-Item -LiteralPath $jobMarker -Force
            $exitCode = $process.ExitCode

            if ($exitCode -ne 0) {
                break
            }
        }
    }
    finally {
        foreach ($name in $was.Keys) {
            [Environment]::SetEnvironmentVariable($name, $was[$name])
        }

        $script:localPlace.Dispose()
    }

    $verdict = $exitCode -eq 0 ? 'PASSED' : 'FAILED'
    Write-Host "$verdict on this machine (exit code $exitCode). Logs: $output" -ForegroundColor ($exitCode -eq 0 ? 'Green' : 'Red')

    return Get-LocalResult $exitCode $output
}





function New-OutputFolder {
    $output = Join-Path ([System.IO.Path]::GetTempPath()) ('CassoJob\{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $PID)
    New-Item -ItemType Directory -Force $output | Out-Null

    return $output
}





#
#  Returns a job's exit code, and whether it ran out of memory.
#
function Get-LocalResult {
    param([int]$ExitCode, [string]$Output)

    $noMemory = $ExitCode -ne 0 -and
                [bool](Get-ChildItem $Output -Recurse -Filter '*.log' | Select-String -Pattern $kMemoryErrors -List)

    return [pscustomobject]@{ ExitCode = $ExitCode; NoMemory = $noMemory }
}




#
#  Runs the job here, in this worktree.
#
function Invoke-Here {
    $output  = New-OutputFolder
    $command = @(Get-JobCommand $Job $Configuration $Filter) -replace '\{output\}', $output
    $script  = Join-Path $PSScriptRoot $command[0]
    $rest    = @($command | Select-Object -Skip 1)

    & pwsh -NoProfile -File $script @rest 2>&1 | Tee-Object -FilePath (Join-Path $output 'job.log') | ForEach-Object { Write-Host $_ }

    return Get-LocalResult $LASTEXITCODE $output
}





if ($Filter -and $Job -notin @('unit', 'asan', 'scenario')) {
    throw '-Filter applies to the unit, asan and scenario jobs only.'
}

if ($Where -eq 'Remote') {
    exit (Invoke-Remote)
}

$snapshot = ''
$run      = $null

if ($Where -eq 'Auto') {
    $isSmall = $Job -eq 'debug' -or $Filter
    $reason  = $isSmall ? (Get-BusyReason) : 'it is a large job'

    if ($reason -and -not (Test-BuildHost)) {
        Write-Host "The build machine is unavailable, so the job runs here, although $reason." -ForegroundColor Yellow
    }
    elseif ($reason) {
        Write-Host "Running on the build machine: $reason." -ForegroundColor Cyan

        #  Made here, so that a job that moves runs on exactly what was sent.
        try {
            $snapshot = New-Snapshot
        }
        catch {
            Write-Host "NO RESULT: the $Job job did not start. $($_.Exception.Message)" -ForegroundColor Red
            exit $kNoResult
        }

        $exitCode = Invoke-Remote $snapshot -MayMove:($isSmall -or $Job -in $kJobsAllowedHere)

        if ($null -ne $exitCode) {
            exit $exitCode
        }

        Write-Host "This machine is idle, so the job moves here from the build machine's queue. Running in $jobFolder." -ForegroundColor Cyan

        try {
            Set-JobFolder $snapshot | ForEach-Object { Write-Host $_ }
        }
        catch {
            Write-Warning "The job can't run here, so it goes back to the build machine. $($_.Exception.Message)"
            $script:localPlace.Dispose()
            exit (Invoke-Remote $snapshot)
        }

        $run = Invoke-Moved
    }
}

$run ??= Invoke-Here

if ($run.NoMemory -and $Where -eq 'Auto' -and (Test-BuildHost)) {
    Write-Host ''
    Write-Host 'The job ran out of memory here. Running it again on the build machine.' -ForegroundColor Yellow
    exit (Invoke-Remote $snapshot)
}

exit $run.ExitCode
