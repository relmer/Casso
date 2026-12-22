<#
.SYNOPSIS
    Runs a build or test job on this machine or on the build machine,
    whichever suits it, and returns the job's exit code.

.DESCRIPTION
    Large jobs go to the build machine. Small ones, a debug build or a
    filtered test run, stay here unless this machine is busy or short of
    memory. A job that fails here because the compiler or linker ran out of
    memory runs again on the build machine. Any other failure is the result.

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

#  The compiler's and linker's out-of-memory errors.
$kMemoryErrors = 'fatal error C1002|fatal error C1060|error C1076|error C3859|fatal error LNK1102|LINK : .*out of memory|compiler is out of heap|paging file is too small'

$repoRoot  = Split-Path $PSScriptRoot -Parent
$buildHost = $env:CASSO_BUILD_HOST ? $env:CASSO_BUILD_HOST : (& git -C $repoRoot config --get casso.buildHost)





#
#  Returns why this machine should not take another job, or an empty string.
#
function Get-BusyReason {
    $memory = Get-CimInstance Win32_PerfFormattedData_PerfOS_Memory
    $commit = [Math]::Floor(($memory.CommitLimit - $memory.CommittedBytes) / 1GB)
    $free   = [Math]::Floor($memory.AvailableBytes / 1GB)

    if ($commit -lt $kMinCommitGB) {
        return "only $commit GB of commit memory is left here"
    }

    if ($free -lt $kMinMemoryGB) {
        return "only $free GB of memory is free here"
    }

    $samples = (Get-Counter '\Processor(_Total)\% Processor Time' -SampleInterval 1 -MaxSamples 3).CounterSamples.CookedValue
    $load    = [Math]::Round(($samples | Measure-Object -Average).Average)

    if ($load -gt $kMaxCpuLoad) {
        return "the CPU here is at $load%"
    }

    return ''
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
        if (Test-BuildHost) {
            Write-Host "Running on the build machine: $reason." -ForegroundColor Cyan
            exit (Invoke-Remote)
        }

        Write-Host "The build machine is unavailable, so the job runs here, although $reason." -ForegroundColor Yellow
    }
}

$run = Invoke-Here

if ($run.NoMemory -and $Where -eq 'Auto' -and (Test-BuildHost)) {
    Write-Host ''
    Write-Host 'The job ran out of memory here. Running it again on the build machine.' -ForegroundColor Yellow
    exit (Invoke-Remote)
}

exit $run.ExitCode
