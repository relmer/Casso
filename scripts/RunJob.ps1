<#
.SYNOPSIS
    Runs a build or test job on this machine or on the build machine,
    whichever suits it, and returns the job's exit code.

.DESCRIPTION
    Large jobs go to the build machine. Small ones, a debug build or a
    filtered test run, stay here unless this machine is busy or short of
    memory. A job that fails here because the compiler or linker ran out of
    memory runs again on the build machine. Any other failure is the result.

    When the wait on the build machine is long and this machine is idle, a
    large job runs here instead, one at a time. The merge gate and the
    scenario suite never do, because they use this machine for too long.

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
    always use that machine.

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

. (Join-Path $PSScriptRoot 'JobCommand.ps1')

#  One full build commits up to about 20 GB, so this leaves room for another
#  session's build to start at the same time.
$kMinCommitGB  = 40
$kMinMemoryGB  = 12
$kMaxCpuLoad   = 75

#  A large job runs here only when the wait on the build machine is at least
#  this long and this machine has this much to spare.
$kLongWaitMinutes = 10
$kIdleCommitGB    = 60
$kIdleMemoryGB    = 24
$kIdleCpuLoad     = 50
$kJobsAllowedHere = @('release', 'analysis', 'unit', 'asan')

#  Typical minutes for a job with no other job running beside it.
$kJobMinutes = @{
    debug    = 3
    release  = 5
    analysis = 6
    unit     = 6
    asan     = 7
    scenario = 13
    gate     = 24
}

#  The compiler's and linker's out-of-memory errors.
$kMemoryErrors = 'fatal error C1002|fatal error C1060|error C1076|error C3859|fatal error LNK1102|LINK : .*out of memory|compiler is out of heap|paging file is too small'

$repoRoot  = Split-Path $PSScriptRoot -Parent
$buildHost = $env:CASSO_BUILD_HOST ? $env:CASSO_BUILD_HOST : (& git -C $repoRoot config --get casso.buildHost)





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
#  Returns about how many minutes a new job would wait for a slot on the build
#  machine. One job that is running counts for half of its usual time, and two
#  that run at once each take twice as long.
#
function Get-WaitMinutes {
    param([object[]]$Active)

    $slots   = [Math]::Max(1, [int]($Active | Select-Object -First 1).Slots)
    $running = [System.Collections.Generic.List[double]]::new()
    $line    = [System.Collections.Generic.Queue[double]]::new()
    $wait    = 0.0

    foreach ($other in $Active) {
        $usual = $kJobMinutes[[string]$other.Job]

        if (-not $usual) {
            continue
        }

        if ($other.State -match '\bbuilding|\btesting') {
            $running.Add($usual / 2)
        }
        else {
            $line.Enqueue($usual)
        }
    }

    while ($true) {
        while ($running.Count -lt $slots -and $line.Count -gt 0) {
            $running.Add($line.Dequeue())
        }

        if ($running.Count -lt $slots) {
            return $wait
        }

        #  Until the shortest one ends.
        $running.Sort()
        $least = $running[0]
        $wait += $least * $running.Count

        $rest    = @($running | Select-Object -Skip 1 | ForEach-Object { $_ - $least })
        $running = [System.Collections.Generic.List[double]]::new([double[]]$rest)
    }
}





#
#  Takes the one place for a large job here. Returns the open file, or null when
#  another large job has it. Windows closes the file when this process ends.
#
function Enter-LocalPlace {
    $path = Join-Path ([System.IO.Path]::GetTempPath()) 'CassoJob-large.lock'

    try {
        return [System.IO.FileStream]::new($path, 'OpenOrCreate', 'ReadWrite', 'None', 1, [System.IO.FileOptions]::DeleteOnClose)
    }
    catch [System.IO.IOException], [System.UnauthorizedAccessException] {
        return $null
    }
}





#
#  Returns why a large job should run here instead of waiting for the build
#  machine, or an empty string. Sets $script:localPlace when it should.
#
function Get-HereReason {
    if ($Job -notin $kJobsAllowedHere) {
        return ''
    }

    try {
        $active = @(& (Join-Path $PSScriptRoot 'ShowJobQueue.ps1') -BuildHost $buildHost -Recent 0 -PassThru)
    }
    catch {
        Write-Warning "Could not check how long the build machine's queue is, so the job goes there. $($_.Exception.Message)"
        return ''
    }

    $wait = Get-WaitMinutes $active

    if ($wait -lt $kLongWaitMinutes) {
        return ''
    }

    $long = "The wait on the build machine is about $([Math]::Round($wait)) minutes"

    #  A program that runs from this worktree locks its file, and a build here
    #  would fail.
    $inUse = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith("$repoRoot\", 'OrdinalIgnoreCase') } | Select-Object -First 1

    if ($inUse) {
        Write-Host "$long, but $($inUse.Name) is running from this worktree." -ForegroundColor Cyan
        return ''
    }

    #  Before the load is measured, so that two jobs can't both see an idle machine.
    $script:localPlace = Enter-LocalPlace

    if (-not $script:localPlace) {
        Write-Host "$long, but another large job is running here." -ForegroundColor Cyan
        return ''
    }

    $busy = Get-BusyReason $kIdleCommitGB $kIdleMemoryGB $kIdleCpuLoad

    if ($busy) {
        $script:localPlace.Dispose()
        $script:localPlace = $null
        Write-Host "$long, but $busy." -ForegroundColor Cyan
        return ''
    }

    return "$long, and this machine is idle"
}





function Test-BuildHost {
    if (-not $buildHost) {
        return $false
    }

    & ssh -n -o BatchMode=yes -o ConnectTimeout=10 $buildHost 'exit 0' 2>$null | Out-Null
    return $LASTEXITCODE -eq 0
}





function Invoke-Remote {
    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'RunRemote.ps1') $Job -Configuration $Configuration -Filter $Filter | ForEach-Object { Write-Host $_ }
    return $LASTEXITCODE
}





#
#  Runs the job here. Returns its exit code, and whether it ran out of memory.
#
function Invoke-Here {
    $output = Join-Path ([System.IO.Path]::GetTempPath()) ('CassoJob\{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $PID)
    New-Item -ItemType Directory -Force $output | Out-Null

    $command = @(Get-JobCommand $Job $Configuration $Filter) -replace '\{output\}', $output
    $script  = Join-Path $PSScriptRoot $command[0]
    $rest    = @($command | Select-Object -Skip 1)

    & pwsh -NoProfile -File $script @rest 2>&1 | Tee-Object -FilePath (Join-Path $output 'job.log') | ForEach-Object { Write-Host $_ }
    $exitCode = $LASTEXITCODE

    $noMemory = $exitCode -ne 0 -and
                [bool](Get-ChildItem $output -Recurse -Filter '*.log' | Select-String -Pattern $kMemoryErrors -List)

    return [pscustomobject]@{ ExitCode = $exitCode; NoMemory = $noMemory }
}





if ($Filter -and $Job -notin @('unit', 'asan', 'scenario')) {
    throw '-Filter applies to the unit, asan and scenario jobs only.'
}

if ($Where -eq 'Remote') {
    exit (Invoke-Remote)
}

if ($Where -eq 'Auto') {
    $isSmall = $Job -eq 'debug' -or $Filter
    $reason  = $isSmall ? (Get-BusyReason) : 'it is a large job'

    if ($reason) {
        if (-not (Test-BuildHost)) {
            Write-Host "The build machine is unavailable, so the job runs here, although $reason." -ForegroundColor Yellow
        }
        else {
            $here = $isSmall ? '' : (Get-HereReason)

            if (-not $here) {
                Write-Host "Running on the build machine: $reason." -ForegroundColor Cyan
                exit (Invoke-Remote)
            }

            Write-Host "Running here. $here." -ForegroundColor Cyan
        }
    }
}

$run = Invoke-Here

if ($run.NoMemory -and $Where -eq 'Auto' -and (Test-BuildHost)) {
    Write-Host ''
    Write-Host 'The job ran out of memory here. Running it again on the build machine.' -ForegroundColor Yellow
    exit (Invoke-Remote)
}

exit $run.ExitCode
