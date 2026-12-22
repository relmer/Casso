<#
.SYNOPSIS
    Runs scenario tests in parallel, one vstest.console process each, each
    under a wall-clock limit.

.DESCRIPTION
    vstest runs one DLL's test methods one at a time, and RunTestShards.ps1
    splits by class, so the scenarios of one class run end to end. Each
    scenario builds a separate emulated machine and fake files, so they can run
    side by side in separate processes. The run takes as long as the longest
    scenario.

    Each test runs through RunTests.ps1 -Scenario with an exact name filter.
    A test running at -TimeoutMinutes has its vstest.console stopped,
    found by the filter on its command line, so only this run's processes are
    stopped. The log of each test is in -LogFolder.

    Each scenario uses a whole core for its run. A test that times itself by
    the wall clock, as BlockStrideTuner does, is slower under that load, so a
    run for a speed figure runs alone.

.PARAMETER Tests
    The full name of each test method.

.PARAMETER TimeoutMinutes
    The limit for each test. Default: 12.

.PARAMETER Build
    Build once before the runs.

.PARAMETER LogFolder
    Where each test's log goes. Default: a folder under %TEMP%.

.EXAMPLE
    ./scripts/RunScenariosParallel.ps1 -Build -Tests OnDemand_AFullSend_Sends35InchDisks_OnAnApple2cPlus, OnDemand_AFullSend_SendsBothDrives_OnAnApple2c
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string[]]$Tests,

    [int]$TimeoutMinutes = 12,

    [switch]$Build,

    [string]$LogFolder = (Join-Path ([System.IO.Path]::GetTempPath()) "CassoScenarios-$PID")
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$runTests = Join-Path $PSScriptRoot 'RunTests.ps1'

New-Item -ItemType Directory -Force -Path $LogFolder | Out-Null

if ($Build) {
    & (Join-Path $PSScriptRoot 'Build.ps1')

    if ($LASTEXITCODE -ne 0) {
        throw "The build failed."
    }
}

$started = Get-Date
$runs    = @()

foreach ($test in $Tests) {
    $log  = Join-Path $LogFolder "$test.txt"
    $job  = Start-Job -ArgumentList $repoRoot, $runTests, $test, $log -ScriptBlock {
        param($repoRoot, $runTests, $test, $log)

        Set-Location $repoRoot
        & $runTests -Scenario -Filter "Name=$test" *> $log
    }

    $runs += [pscustomobject] @{ Test = $test; Job = $job; Log = $log }
}

$deadline = $started.AddMinutes($TimeoutMinutes)

foreach ($run in $runs) {
    $left = [Math]::Max(0, [int] ($deadline - (Get-Date)).TotalSeconds)

    if (-not (Wait-Job $run.Job -Timeout $left)) {
        #  Stop this test's vstest.console, by the filter on its command line.
        Get-CimInstance Win32_Process -Filter "Name = 'vstest.console.exe'" |
            Where-Object { $_.CommandLine -match [regex]::Escape("Name=$($run.Test)") } |
            ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }

        Stop-Job $run.Job
    }
}

$failed = 0

foreach ($run in $runs) {
    $text   = (Test-Path $run.Log) ? (Get-Content $run.Log -Raw) : ''
    $result = 'TIMED OUT'

    if ($run.Job.State -eq 'Completed') {
        $result = ($text -match '(?m)^\s+Passed\s|^Total: (\d+) of \1 tests run, \1 passed') ? 'Passed' : ($text -match 'STALE') ? 'STALE' : 'Failed'
    }

    if ($result -ne 'Passed') {
        $failed++
    }

    $time = ([regex]::Match($text, '(?m)^\s+(?:Passed|Failed)\s+\S+\s+\[([^\]]+)\]')).Groups[1].Value
    Write-Host ("{0,-10} {1,-12} {2}" -f $result, $time, $run.Test) -ForegroundColor (($result -eq 'Passed') ? 'Green' : 'Red')

    Remove-Job $run.Job -Force
}

Write-Host ""
Write-Host ("{0} of {1} passed in {2:mm\:ss}. Logs: {3}" -f ($runs.Count - $failed), $runs.Count, ((Get-Date) - $started), $LogFolder)

exit (($failed -eq 0) ? 0 : 1)
