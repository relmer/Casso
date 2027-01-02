<#
.SYNOPSIS
    Runs one or more test DLLs as several vstest.console processes at once,
    one per shard of their test classes, and fails if any shard fails.

.DESCRIPTION
    vstest.console runs the tests in one DLL on one thread; /Parallel only
    runs separate DLLs side by side. CI's 4-core runners spent most of the
    test step with three cores idle. This lists the tests, splits the test
    classes into -Shards groups, and runs one vstest.console per group with
    a filter that lists the full name of every test in those classes. Classes
    from several DLLs are dealt out together, and a shard runs only the DLLs
    its classes are in.

    Classes are dealt out longest first to the shard with the least predicted
    time so far. A test's predicted time is its seconds in the last passing run
    of the same DLLs and configuration, which that run saved to
    %TEMP%\CassoTestTimes\<Dll>-<Config>.csv, where <Dll> is the first DLL. A
    test with no record costs the median time. With no record at all, as on CI,
    the times are those in TestTimes.csv beside this script, which
    has the seconds of each class that takes a quarter of a second or more in
    Debug. UpdateTestTimes.ps1 writes it. Any other class costs a hundredth of
    a second per test. A class always runs whole in one process, so its
    CLASS_INITIALIZE and any state its methods share are not split.
    Predicted and actual seconds per shard are printed after the run.

    The total of the shards' test counts must equal the count from the
    listing. A shard whose filter matched nothing, or a test left out of
    every filter, fails the run.

.PARAMETER TestDll
    The test DLLs to run, separated by commas. The totals and the CSV are
    for all of them together.

.PARAMETER Shards
    How many vstest.console processes. Default: the logical core count.

.PARAMETER Parts
    How many machines the tests are split across. Each one runs this script
    with the same DLLs, -Shards, -Filter and -Parts, and a different -Part.
    The classes are dealt by the times in TestTimes.csv, since the saved
    times differ between machines, and each class must be in only one part.
    Default: 1.

.PARAMETER Part
    Which part to run, from 1 to -Parts. Default: 1.

.PARAMETER VSTestPath
    vstest.console.exe. Default: vstest.console.exe on PATH, as CI sets it up.

.PARAMETER Filter
    A /TestCaseFilter expression. Only the tests it matches are listed,
    counted and run. OnDemand_ tests run when the expression matches them, so
    the caller adds their exclusion. Without a filter, OnDemand_ tests are left out.

.PARAMETER StallSeconds
    A shard whose output has not grown for this long is stopped and run once
    more. A second stall fails the shard. The slowest single test takes about
    a minute and a half, so the default leaves a wide margin.

.PARAMETER TimeoutMinutes
    vstest stops a shard that runs longer than this, even one that keeps
    writing output or using CPU, which the stall guard lets run.

.PARAMETER ResultsDirectory
    Where each shard's TRX file and the merged CSV go. Default:
    CASSO_TEST_RESULTS_DIR, which RunMergeGate.ps1 sets to its log directory,
    else %TEMP%\CassoTestResults.

.PARAMETER RunName
    The TRX folder and the merged CSV in -ResultsDirectory get this name.
    Default: <Dll>-<Config>-<time>.

.EXAMPLE
    .\RunTestShards.ps1 -TestDll x64\Debug\UnitTest.dll, x64\Debug\DebuggerUnitTest.dll, x64\Debug\MachineTests.dll
#>
param(
    [Parameter(Mandatory = $true)]
    [string[]]$TestDll,

    [int]$Shards = [Environment]::ProcessorCount,

    [ValidateRange(1, 64)]
    [int]$Parts = 1,

    [ValidateRange(1, 64)]
    [int]$Part = 1,

    [string]$VSTestPath = 'vstest.console.exe',

    [string]$Filter = '',

    [string]$ResultsDirectory = '',

    [string]$RunName = '',

    [int]$StallSeconds = 300,

    [int]$TimeoutMinutes = 60
)

$ErrorActionPreference = 'Stop'

if ($Part -gt $Parts) {
    throw "-Part $Part is more than -Parts $Parts."
}

$TestDll  = @($TestDll | ForEach-Object { (Resolve-Path -LiteralPath $_).Path })
$dllNames = ($TestDll | ForEach-Object { Split-Path $_ -Leaf }) -join ' and '
$workDir  = Join-Path ([System.IO.Path]::GetTempPath()) "CassoTestShards-$PID"

New-Item -ItemType Directory -Force $workDir | Out-Null

if (-not $ResultsDirectory) {
    $ResultsDirectory = $env:CASSO_TEST_RESULTS_DIR ? $env:CASSO_TEST_RESULTS_DIR : (Join-Path ([System.IO.Path]::GetTempPath()) 'CassoTestResults')
}

New-Item -ItemType Directory -Force $ResultsDirectory | Out-Null

#  Where the last passing run's per-test times are kept.
$timesDir  = Join-Path ([System.IO.Path]::GetTempPath()) 'CassoTestTimes'
$baseName  = '{0}-{1}' -f [System.IO.Path]::GetFileNameWithoutExtension($TestDll[0]), (Split-Path (Split-Path $TestDll[0] -Parent) -Leaf)
$timesPath = Join-Path $timesDir "$baseName.csv"

if (-not $RunName) {
    $RunName = '{0}-{1}' -f $baseName, (Get-Date -Format 'HHmmss')
}

$trxDir = Join-Path $ResultsDirectory $RunName

#  The listing applies a filter the same way a run does, so the shards' totals
#  can be checked against it. Each DLL is listed separately, so the DLLs each
#  class is in are known.
$allTests  = @()
$dllsOf    = @{}
$emptyDlls = @()

foreach ($dll in $TestDll) {
    $listPath = Join-Path $workDir ([System.IO.Path]::GetFileNameWithoutExtension($dll) + '-tests.txt')
    $listArgs = @($dll, '/ListFullyQualifiedTests', "/ListTestsTargetPath:$listPath")

    if ($Filter) {
        $listArgs += "/TestCaseFilter:$Filter"
    }

    & $VSTestPath @listArgs | Out-Null

    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $listPath)) {
        throw "Listing the tests in $dll failed."
    }

    #  Tests with the OnDemand_ prefix run only from a filter, so they
    #  are left out of the shards and out of the count. With a filter, they are
    #  listed when it matches them.
    $dllTests = @(Get-Content $listPath | Where-Object { $_ -match '::' -and ($Filter -or $_ -notmatch '::OnDemand_') })

    if ($dllTests.Count -eq 0) {
        $emptyDlls += $dll
    }

    foreach ($className in ($dllTests | ForEach-Object { $_.Substring(0, $_.LastIndexOf('::')) } | Sort-Object -Unique)) {
        $dllsOf[$className] = @($dllsOf[$className] | Where-Object { $_ }) + $dll
    }

    $allTests += $dllTests
}

if ($allTests.Count -eq 0) {
    Write-Host ($Filter ? "No tests in $dllNames match $Filter." : "No tests found in $dllNames.") -ForegroundColor Red
    exit 1
}

#  A filter often matches tests in one DLL only. Without a filter, a DLL with
#  no tests is a broken build.
if (-not $Filter -and $emptyDlls.Count -gt 0) {
    Write-Host "No tests found in $($emptyDlls -join ', ')." -ForegroundColor Red
    exit 1
}

#  Wrapped in @() so one class is still an array: a lone group's Count is its
#  test count.
$byClass = @($allTests | Group-Object { $_.Substring(0, $_.LastIndexOf('::')) })

#  Recorded seconds per test. A test with no record costs the median, and a
#  floor keeps a run of zero-second tests ordered by count.
$recorded = @{}

if ($Parts -eq 1 -and (Test-Path $timesPath)) {
    foreach ($row in (Import-Csv $timesPath)) {
        $recorded[$row.Test] = [double] $row.Seconds
    }
}

#  Seconds per class, the same on every machine.
$classTimes     = @{}
$classTimesPath = Join-Path $PSScriptRoot 'TestTimes.csv'

if ($recorded.Count -eq 0 -and (Test-Path $classTimesPath)) {
    foreach ($row in (Import-Csv $classTimesPath)) {
        $classTimes[$row.Class] = [double] $row.Seconds
    }
}

$costFloor = 0.01
$median    = $costFloor

if ($recorded.Count -gt 0) {
    $sorted = @($recorded.Values | Sort-Object)
    $median = [Math]::Max($costFloor, $sorted[[int] ($sorted.Count / 2)])
}

$costOf = @{}

foreach ($t in $allTests) {
    $costOf[$t] = $recorded.ContainsKey($t) ? [Math]::Max($costFloor, $recorded[$t]) : $median
}

#  Deal the classes out longest first, each to the shard with the least
#  predicted time so far.
$classes = @($byClass |
    ForEach-Object {
        [pscustomobject]@{
            Name  = $_.Name
            Count = $_.Count
            Cost  = $classTimes.ContainsKey($_.Name) ? $classTimes[$_.Name] : ($_.Group | ForEach-Object { $costOf[$_] } | Measure-Object -Sum).Sum
        }
    } |
    Sort-Object @{ Expression = 'Cost'; Descending = $true }, Name)

$shardCount = [Math]::Max(1, [Math]::Min($Shards * $Parts, $classes.Count))
$shardTests = New-Object int[] $shardCount
$shardCost  = New-Object double[] $shardCount
$shardNames = [System.Collections.Generic.List[object]]::new()

for ($i = 0; $i -lt $shardCount; $i++) {
    $shardNames.Add([System.Collections.Generic.List[string]]::new())
}

foreach ($class in $classes) {
    $target = [Array]::IndexOf($shardCost, [double] ($shardCost | Measure-Object -Minimum).Minimum)
    $shardNames[$target].Add($class.Name)
    $shardTests[$target] += $class.Count
    $shardCost[$target]  += $class.Cost
}

#  The classes are dealt to the shards of every part, and only this part's
#  shards run. The totals below are for this part.
if ($Parts -gt 1) {
    $listedCount = $allTests.Count
    $mine        = @(0..($shardCount - 1) | Where-Object { $_ % $Parts -eq $Part - 1 })

    if ($mine.Count -eq 0) {
        throw "Part $Part of $Parts has no tests. $dllNames has too few test classes for that many parts."
    }

    $shardNames = @($mine | ForEach-Object { , $shardNames[$_] })
    $shardTests = @($mine | ForEach-Object { $shardTests[$_] })
    $shardCost  = @($mine | ForEach-Object { $shardCost[$_] })
    $shardCount = $mine.Count
    $myClasses  = @($shardNames | ForEach-Object { $_ })
    $byClass    = @($byClass | Where-Object { $_.Name -cin $myClasses })
    $allTests   = @($byClass | ForEach-Object { $_.Group })

    Write-Host "Part $Part of ${Parts}: $($allTests.Count) of $listedCount tests"
}

$balancedBy = $recorded.Count -gt 0   ? "balanced by times in $timesPath" :
              $classTimes.Count -gt 0 ? "balanced by times in $classTimesPath" :
                                        'no recorded times, balanced by count'

Write-Host ("{0} tests in {1} classes in {2}, {3} shards ({4})" -f $allTests.Count, $byClass.Count, $dllNames, $shardCount, $balancedBy)

#
#  One vstest.console per shard. The filter is the full name of each test,
#  joined with "|". vstest looks those up in a hash table. It compares any
#  other kind of filter with one test at a time, which took minutes with
#  hundreds of class names. The list is too long for a command line, so it is
#  in a settings file.
#
$testsOf = @{}

foreach ($c in $byClass) {
    $testsOf[$c.Name] = $c.Group
}

$processes = @()

function Start-Shard ($shardIndex, $settingsPath, $shardDlls)
{
    $logPath    = Join-Path $workDir "shard$shardIndex.log"
    $vstestArgs = @($shardDlls | ForEach-Object { "`"$_`"" }) + @("`"/Settings:$settingsPath`"", "`"/ResultsDirectory:$trxDir`"", "/Logger:trx;LogFileName=shard$shardIndex.trx", '--', "RunConfiguration.TestSessionTimeout=$($TimeoutMinutes * 60000)")

    #  cmd redirects the output. -RedirectStandardOutput opens the file in
    #  write-through mode, so each write waits for the disk. vstest writes a
    #  line per test, and on CI that took longer than most of the tests.
    $command = "`"$VSTestPath`" $($vstestArgs -join ' ') > `"$logPath`" 2> `"$logPath.err`""

    return Start-Process -FilePath $env:ComSpec -ArgumentList "/d /s /c `"$command`"" -NoNewWindow -PassThru
}

for ($i = 0; $i -lt $shardCount; $i++) {
    $testFilter = @($shardNames[$i] | ForEach-Object { $testsOf[$_] } | ForEach-Object { "FullyQualifiedName=$_" }) -join '|'
    $settings   = Join-Path $workDir "shard$i.runsettings"

    "<RunSettings><RunConfiguration><TestCaseFilter>$([Security.SecurityElement]::Escape($testFilter))</TestCaseFilter></RunConfiguration></RunSettings>" | Set-Content $settings

    $dlls = @($shardNames[$i] | ForEach-Object { $dllsOf[$_] } | Sort-Object -Unique)

    $processes += [pscustomobject]@{
        Index      = $i
        Dlls       = $dlls
        Expected   = $shardTests[$i]
        Log        = Join-Path $workDir "shard$i.log"
        Settings   = $settings
        Process    = Start-Shard $i $settings $dlls
        Attempts   = 1
        Stalled    = $false
        LastLength = -1
        LastCpu    = 0.0
        LastChange = Get-Date
    }
}

#
#  When a test host dies or hangs, its vstest.console never exits. A shard
#  with no new output whose test process uses no CPU is stopped and run once
#  more. A long test with no output uses the CPU, so it is not stopped. A
#  stall is reported, so a flaky host does not pass unnoticed.
#
function Get-ShardCpuSeconds ($process)
{
    #  cmd starts vstest.console. Native tests run inside vstest.console
    #  itself; a managed run adds a test host under it.
    $process.Refresh()
    $seconds = $process.TotalProcessorTime.TotalSeconds
    $parents = @($process.Id)

    while ($parents.Count -gt 0) {
        $condition = ($parents | ForEach-Object { "ParentProcessId = $_" }) -join ' OR '
        $parents   = @(Get-CimInstance Win32_Process -Filter $condition -ErrorAction SilentlyContinue | ForEach-Object { $_.ProcessId })

        foreach ($childId in $parents) {
            $child = Get-Process -Id $childId -ErrorAction SilentlyContinue

            if ($child) {
                $seconds += $child.TotalProcessorTime.TotalSeconds
            }
        }
    }

    return $seconds
}

while (@($processes | Where-Object { -not $_.Process.HasExited }).Count -gt 0) {
    Start-Sleep -Seconds 5

    foreach ($p in $processes) {
        if ($p.Process.HasExited) {
            continue
        }

        $length = (Get-Item $p.Log -ErrorAction SilentlyContinue).Length
        $cpu    = Get-ShardCpuSeconds $p.Process
        $isBusy = ($cpu - $p.LastCpu) -ge 0.5

        $p.LastCpu = $cpu

        if ($length -ne $p.LastLength -or $isBusy) {
            $p.LastLength = $length
            $p.LastChange = Get-Date
            continue
        }

        if (((Get-Date) - $p.LastChange).TotalSeconds -lt $StallSeconds) {
            continue
        }

        $lastLine = @(Get-Content $p.Log -Tail 1)
        Write-Host ("Shard {0} wrote nothing and used no CPU for {1} s (attempt {2}). Last output: {3}" -f $p.Index, $StallSeconds, $p.Attempts, ($lastLine -join '')) -ForegroundColor Yellow
        $p.Process.Kill($true)
        $p.Process.WaitForExit()

        if ($p.Attempts -ge 2) {
            $p.Stalled = $true
            continue
        }

        $p.Attempts++
        $p.Process    = Start-Shard $p.Index $p.Settings $p.Dlls
        $p.LastLength = -1
        $p.LastCpu    = 0.0
        $p.LastChange = Get-Date
    }
}

$failed      = $false
$totalRun    = 0
$totalPass   = 0
$totalSkip   = 0
$failedNames = @()

foreach ($p in $processes) {
    $p.Process.WaitForExit()

    $log    = @(Get-Content $p.Log) + @(Get-Content "$($p.Log).err" -ErrorAction SilentlyContinue)
    #  A shard whose test host crashed has no counts, and is counted as 0 run.
    $totalHit  = $log | Select-String '^\s*Total tests:\s*(\d+)' | Select-Object -Last 1
    $passedHit = $log | Select-String '^\s*Passed:\s*(\d+)' | Select-Object -Last 1
    $total     = $totalHit  ? [int] $totalHit.Matches[0].Groups[1].Value  : 0
    $passed    = $passedHit ? [int] $passedHit.Matches[0].Groups[1].Value : 0

    #  A test marked TEST_IGNORE is reported as skipped, not failed, as the
    #  serial run treats it.
    $skipLine = $log | Select-String '^\s*Skipped:\s*(\d+)' | Select-Object -Last 1
    $skipped  = ($null -ne $skipLine) ? [int]$skipLine.Matches.Groups[1].Value : 0

    $totalRun  += $total
    $totalPass += $passed
    $totalSkip += $skipped

    #  Failed tests are listed again after the totals.
    $failedNames += $log | Select-String '^\s*Failed\s+(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }

    $status  = 'OK'
    $asanHit = $log | Select-String -SimpleMatch 'ERROR: AddressSanitizer' -Quiet

    if ($asanHit) {
        #  An AddressSanitizer report fails the shard even when vstest exits 0.
        #  The whole log is printed so the report is in the caller's output.
        $log | ForEach-Object { Write-Host $_ }
    }

    if ($p.Process.ExitCode -ne 0 -or $total -ne $p.Expected -or $passed + $skipped -ne $total -or $asanHit -or $p.Stalled) {
        $status = 'FAILED'
        $failed = $true
    }

    $retried = $p.Attempts -gt 1 ? "  (run $($p.Attempts) times after a stall)" : ''

    Write-Host ("Shard {0}: {1} of {2} listed tests run, {3} passed, {4} skipped, exit {5}  {6}{7}" -f $p.Index, $total, $p.Expected, $passed, $skipped, $p.Process.ExitCode, $status, $retried)

    if ($status -ne 'OK' -and -not $asanHit) {
        $log | Select-String -Pattern '^\s*Failed |Error Message' -Context 0, 2 | ForEach-Object { Write-Host $_ }
    }
}

Write-Host ("Total: {0} of {1} tests run, {2} passed, {3} skipped" -f $totalRun, $allTests.Count, $totalPass, $totalSkip)

#  The shards' TRX files hold every test's outcome and duration. A shard
#  whose test host crashed wrote none, and that fails the run.
$trxPaths = @(0..($shardCount - 1) | ForEach-Object { Join-Path $trxDir "shard$_.trx" })

$csvPath = Join-Path $ResultsDirectory "$RunName.csv"

& (Join-Path $PSScriptRoot 'SummarizeTestResults.ps1') -TrxPath $trxPaths -OutputCsv $csvPath

if ($LASTEXITCODE -ne 0) {
    $failed = $true
}

#  Predicted against actual seconds per shard, from the merged CSV.
if (Test-Path $csvPath) {
    $actual = @{}

    foreach ($row in (Import-Csv $csvPath)) {
        $actual[[int] $row.Shard] += [double] $row.Seconds
    }

    for ($i = 0; $i -lt $shardCount; $i++) {
        Write-Host ("Shard {0}: predicted {1,7:N1} s, actual {2,7:N1} s" -f $i, $shardCost[$i], $actual[$i])
    }
}

if ($totalRun -ne $allTests.Count) {
    Write-Host 'The shards did not run every listed test.' -ForegroundColor Red
    $failed = $true
}

if ($failedNames.Count -gt 0) {
    Write-Host ''
    Write-Host 'Failed tests:' -ForegroundColor Red
    $failedNames | Sort-Object -Unique | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
}

Remove-Item -Recurse -Force $workDir -ErrorAction SilentlyContinue

#  A passing run's times become the next run's prediction. A filtered run or
#  one part has only some of the tests, so it does not replace the record.
if (-not $failed -and -not $Filter -and $Parts -eq 1 -and (Test-Path $csvPath)) {
    New-Item -ItemType Directory -Force $timesDir | Out-Null
    Copy-Item $csvPath $timesPath -Force
}

if ($failed) {
    exit 1
}

exit 0
