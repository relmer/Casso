<#
.SYNOPSIS
    Runs the pre-merge gate: the style sweep, all four configurations rebuilt
    (the ARM64 ones without the test projects) and x64 Debug analyzed, the Debug and Release unit suites, the scenario suite
    and the unit suite under Debug AddressSanitizer. It also checks the Release
    build for copies that stall the processor, and its event log speed tests.

.DESCRIPTION
    By default the independent steps overlap. Each step starts when the steps
    it needs have passed: a test run needs its build, and the ARM64 builds
    need the x64 builds. Every test step needs fetch-fixtures, which
    downloads the ROMs and disks this checkout lacks. The style sweep needs nothing. At most -MaxBuilds
    builds run at once, because concurrent builds have run out of commit
    memory (C3859, C1060, or a linker that runs out of heap). The unit
    suites are sharded across processes by RunTests.ps1.

    -Serial runs every step in one process after another, and the unit suites
    in one vstest process each. Use it when a parallel run runs out of
    commit memory (C3859, C1060, or a linker that runs out of heap), or to
    rule out two steps interfering.

    Each step writes a log to the output directory. The gate stops when a
    step fails and prints which.

.PARAMETER Serial
    One step at a time, unit suites unsharded.

.PARAMETER MaxBuilds
    How many builds may run at once. Default: 2. Raise it only on a machine
    that has the commit memory; a lower value is safe.

.PARAMETER OutputDirectory
    Where the step logs go. Default: %TEMP%\CassoMergeGate\<time>.

.EXAMPLE
    .\RunMergeGate.ps1
#>
param(
    [switch]$Serial,

    [ValidateRange(1, 8)]
    [int]$MaxBuilds = 2,

    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path $PSScriptRoot -Parent

if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $env:TEMP ("CassoMergeGate\" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
}

New-Item -ItemType Directory -Force $OutputDirectory | Out-Null

#  Every test run in the gate writes its TRX files and results CSV here, next
#  to the step logs.
$env:CASSO_TEST_RESULTS_DIR = $OutputDirectory

$shardArg = $Serial ? @('-Serial') : @()

#
#  A step is a script and its arguments. Each runs in its own pwsh, so steps
#  can run as background jobs in parallel mode and in sequence in serial mode.
#
function New-Step {
    param([string]$Name, [string]$Script, [string[]]$Arguments, [string[]]$Needs = @(), [switch]$IsBuild)

    [pscustomobject]@{ Name = $Name; Script = (Join-Path $PSScriptRoot $Script); Arguments = $Arguments; Needs = $Needs; IsBuild = [bool] $IsBuild }
}

#  Listed so each step follows the steps it needs: that is the order serial
#  mode runs them in, and the order parallel mode starts builds in when the
#  -MaxBuilds cap leaves a choice. The x64 builds go first: the scenario suite
#  waits for x64 Debug, and the ASan unit run would slow them.
$steps = @(
    (New-Step 'style-tree'          'CheckStyle.ps1' @('-Mode', 'Tree'))
    (New-Step 'fetch-fixtures'      'EnsureTestFixtures.ps1' @('-Scenario'))
    (New-Step 'build-x64-debug'     'Build.ps1'      @('-Configuration', 'Debug',   '-Platform', 'x64',   '-Target', 'Rebuild', '-RunCodeAnalysis') -IsBuild)
    (New-Step 'build-x64-release'   'Build.ps1'      @('-Configuration', 'Release', '-Platform', 'x64',   '-Target', 'Rebuild') -IsBuild)
    (New-Step 'build-asan'          'Build.ps1'      @('-Configuration', 'Debug', '-Platform', 'x64', '-Sanitize') -IsBuild)
    (New-Step 'tests-debug'         'RunTests.ps1'   (@('-Configuration', 'Debug') + $shardArg) -Needs 'build-x64-debug', 'fetch-fixtures')
    (New-Step 'scenario-debug'      'RunTests.ps1'   (@('-Configuration', 'Debug', '-Scenario') + $shardArg) -Needs 'build-x64-debug', 'fetch-fixtures')
    (New-Step 'tests-asan'          'RunTests.ps1'   (@('-Configuration', 'Debug', '-Sanitize') + $shardArg) -Needs 'build-asan', 'fetch-fixtures')
    (New-Step 'tests-release'       'RunTests.ps1'   (@('-Configuration', 'Release') + $shardArg) -Needs 'build-x64-release', 'fetch-fixtures')
    (New-Step 'store-stalls'        'CheckStoreStalls.ps1' @() -Needs 'build-x64-release')
    (New-Step 'build-arm64-debug'   'Build.ps1'      @('-Configuration', 'Debug',   '-Platform', 'ARM64', '-Target', 'Rebuild', '-ProgramsOnly') -Needs 'build-x64-debug', 'build-x64-release' -IsBuild)
    (New-Step 'build-arm64-release' 'Build.ps1'      @('-Configuration', 'Release', '-Platform', 'ARM64', '-Target', 'Rebuild', '-ProgramsOnly') -Needs 'build-x64-debug', 'build-x64-release' -IsBuild)

    #  Only a Release build is checked against the speed limits. It waits for
    #  every other step, since a build running beside it would skew the times.
    (New-Step 'speed-release'       'RunTests.ps1'   @('-Configuration', 'Release', '-Scenario', '-Serial', '-Filter', 'FullyQualifiedName~IoLogCostTests') -Needs 'style-tree', 'scenario-debug', 'tests-debug', 'tests-asan', 'tests-release', 'store-stalls', 'build-arm64-debug', 'build-arm64-release')
)

$gateTimer = [System.Diagnostics.Stopwatch]::StartNew()
$failed    = $null

function Start-GateStep {
    param($Step)

    $log = Join-Path $OutputDirectory "$($Step.Name).log"

    [pscustomobject]@{
        Step    = $Step
        Log     = $log
        Timer   = [System.Diagnostics.Stopwatch]::StartNew()
        Process = Start-Process -FilePath 'pwsh' -WorkingDirectory $repoRoot -NoNewWindow -PassThru `
                                -ArgumentList (@('-NoProfile', '-File', "`"$($Step.Script)`"") + $Step.Arguments) `
                                -RedirectStandardOutput $log -RedirectStandardError "$log.err"
    }
}

#
#  On the build machine, each build and test run needs a slot, see JobLane.ps1.
#  The gate gets in line for one build and one test run at a time, so a job from
#  another worktree can run between two of its steps.
#
$useSlots = [bool]$env:CASSO_JOB_LANES
$tickets  = @{}

if ($useSlots) {
    . (Join-Path $PSScriptRoot 'JobLane.ps1')
}

function Get-StepKind {
    param($Step)

    if (-not $useSlots) {
        return ''
    }

    return $Step.IsBuild ? 'build' : (Split-Path $Step.Script -Leaf) -eq 'RunTests.ps1' ? 'test' : ''
}

#
#  Start every step whose needs have passed, as long as the build cap allows,
#  then wait for a step to end and look again. Once a step fails, nothing new
#  starts; the steps already running finish.
#
$pending = [System.Collections.Generic.List[object]]::new($steps)
$running = [System.Collections.Generic.List[object]]::new()
$passed  = @{}

while ($pending.Count -gt 0 -or $running.Count -gt 0) {
    if (-not $failed) {
        foreach ($step in @($pending)) {
            if ($Serial -and $running.Count -gt 0) {
                break
            }

            $ready = @($step.Needs | Where-Object { -not $passed.ContainsKey($_) }).Count -eq 0
            $room  = -not $step.IsBuild -or @($running | Where-Object { $_.Step.IsBuild }).Count -lt $MaxBuilds

            $kind  = Get-StepKind $step

            if ($ready -and $room -and $kind) {
                if ($running | Where-Object { (Get-StepKind $_.Step) -eq $kind }) {
                    continue
                }

                $tickets[$kind] ??= New-SlotTicket
                $room = Enter-JobSlot $tickets[$kind] $kind
            }

            if ($ready -and $room) {
                $pending.Remove($step) | Out-Null
                $running.Add((Start-GateStep $step))
            }
        }
    }

    #  With nothing running, the only thing left to wait for is a slot.
    if ($running.Count -eq 0 -and $tickets.Count -eq 0) {
        break
    }

    Start-Sleep -Milliseconds 500

    foreach ($r in @($running)) {
        if (-not $r.Process.HasExited) {
            continue
        }

        $r.Timer.Stop()
        $running.Remove($r) | Out-Null

        $kind = Get-StepKind $r.Step

        if ($kind) {
            Exit-JobSlot $tickets[$kind]
            $tickets.Remove($kind)
        }

        $code   = $r.Process.ExitCode
        $status = ($code -eq 0) ? 'ok' : 'FAILED'

        Write-Host ("{0,-20} {1,-6} {2,5:N1} min  (at {3,5:N1} min)" -f $r.Step.Name, $status, $r.Timer.Elapsed.TotalMinutes, $gateTimer.Elapsed.TotalMinutes)

        if ($code -eq 0) {
            $passed[$r.Step.Name] = $true
        } elseif (-not $failed) {
            $failed = $r

            #  Nothing new starts, so remove this gate's tickets.
            foreach ($name in @($tickets.Keys | Where-Object { -not $tickets[$_].HasSlot })) {
                Exit-JobSlot $tickets[$name]
                $tickets.Remove($name)
            }
        }
    }
}

$gateTimer.Stop()

if (-not $failed -and $passed.Count -ne $steps.Count) {
    Write-Host ''
    Write-Host "GATE FAILED: only $($passed.Count) of $($steps.Count) steps ran." -ForegroundColor Red
    exit 1
}

if ($failed) {
    Write-Host ''
    Write-Host ("GATE FAILED at {0}. Log: {1}" -f $failed.Step.Name, $failed.Log) -ForegroundColor Red
    Get-Content $failed.Log, "$($failed.Log).err" -ErrorAction SilentlyContinue | Select-Object -Last 30 | ForEach-Object { Write-Host $_ }
    exit 1
}

Write-Host ''
Write-Host ("GATE PASSED in {0:N1} min. Logs: {1}" -f $gateTimer.Elapsed.TotalMinutes, $OutputDirectory) -ForegroundColor Green
exit 0
