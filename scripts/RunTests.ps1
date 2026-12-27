<#
.SYNOPSIS
    Runs the Casso unit tests using vstest.console.

.DESCRIPTION
    This script does NOT build by default -- every VS Code task that invokes it
    is labeled "(no build)" and the composite "Build + Test" tasks chain a
    build task in front of it. That contract lives in the task label, though,
    so a bare call from a terminal used to run happily against whatever
    test DLLs happened to be lying around and report a confident green.

    Two guards close that hole: -Build runs the build first, and a staleness
    check stops the run with an error when a test assembly is older than the newest
    source file that compiles into it.

    A run without -Scenario is three DLLs: UnitTest.dll and DebuggerUnitTest.dll,
    which are the unit suite, and MachineTests.dll, whose tests run an emulated
    machine. A filter applies to all of them, and the totals and the results CSV
    are for all of them together.

.PARAMETER Configuration
    The build configuration whose test DLL to run.
    Default: Debug

.PARAMETER Platform
    The target platform. Valid values are 'x64' or 'Auto'.
    'Auto' defaults to x64.
    Default: Auto

.PARAMETER Build
    Build before running, so the test assembly cannot be stale. An up-to-date
    incremental build costs about a second, so this is cheap to pass always.

.PARAMETER AllowStale
    Run even when the test assembly is older than the newest source file.
    For deliberately re-running a previous build's results.

.PARAMETER Filter
    Run only matching tests. A bare word is treated as a substring of the fully
    qualified name, so -Filter Merlin does what you expect; anything containing
    a filter operator is passed to vstest verbatim, so the full
    /TestCaseFilter: grammar remains available.

    The Debug suite takes roughly 15 minutes, which is long enough that people
    route around it. This exists so the edit-test loop does not have to.

.PARAMETER Scenario
    Run ScenarioTests.dll instead of the unit test DLLs. This is the ONE
    deliberate way to run the scenario suite: those cases need external inputs (the stock
    DOS 3.3 System Master, fetched rather than committed) and boot real guests,
    so they live in a separate binary that CI never names and this script never
    runs by default. A scenario run is not the unit-test suite, and the banner
    says so.

.EXAMPLE
    ./scripts/RunTests.ps1 -Build
    Builds, then runs the full suite.

.EXAMPLE
    ./scripts/RunTests.ps1 -Build -Filter CommandLine
    Builds, then runs only tests whose qualified name contains "CommandLine".

.EXAMPLE
    ./scripts/RunTests.ps1 -Filter "FullyQualifiedName~Merlin&Name!~Slow"
    Passes a full vstest filter expression through unchanged.

.PARAMETER Sanitize
    Run the AddressSanitizer flavor (x64\DebugAsan\ or x64\ReleaseAsan\), built
    with Build.ps1 -Sanitize, or here with -Build -Sanitize. x64 only. The run
    fails when the output holds an AddressSanitizer report, even if vstest
    itself exits 0. See docs/testing.md.

.PARAMETER Serial
    Run the tests in one vstest.console process. By default a run is split
    across several processes by RunTestShards.ps1, one shard of test classes
    each, because vstest runs one DLL's tests on one thread. A filtered run is
    split the same way, over the classes the filter matches, so a filter that
    matches one class runs in one process. Use this to see each test's output
    as it runs, when a parallel run runs out of memory, or to rule out two
    tests interfering.

.PARAMETER Shards
    How many processes a run uses at most. Default: the logical core count,
    up to 12.

.PARAMETER MaxTestSeconds
    The time limit on one unit test, in seconds, measured without load. In a
    Debug run of the unit suite, the tests that take longer in the shards are
    run again alone, in one process. The run fails when a test is over the limit
    there too, and both times are printed. A -Serial run has no second
    measurement. If the list is longer than 100, the run fails without one.
    A test listed in scripts/SlowUnitTests.txt is exempt and is counted in a
    one-line total.
    A filtered run checks only the tests it ran. Release, -Sanitize and
    -Scenario runs have no limit. Default: 1.

.PARAMETER MaxMachineTestSeconds
    The same limit for a test in MachineTests.dll. Default: 10.

.PARAMETER NoTimeLimit
    Turn off both time limits for this run.

.EXAMPLE
    ./scripts/RunTests.ps1 -Build -Scenario
    Builds, then runs the scenario suite -- the system tests that need the
    DOS 3.3 System Master and a booted guest.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [ValidateSet('x64', 'ARM64', 'Auto')]
    [string]$Platform = 'Auto',

    [switch]$Build,

    [switch]$AllowStale,

    [string]$Filter = '',

    [switch]$Scenario,

    [switch]$Sanitize,

    [switch]$Serial,

    [int]$Shards = [Math]::Min([Environment]::ProcessorCount, 12),

    [switch]$NormalPriority,

    [switch]$LowPriority,

    [int]$TimeoutMinutes = 60,

    [ValidateRange(0.001, 3600)]
    [double]$MaxTestSeconds = 1.0,

    [double]$MaxMachineTestSeconds = 10.0,

    [switch]$NoTimeLimit
)

#
#  OFF THE FOREGROUND'S BACK. This saturates every core and the disk with
#  it, and nothing about it is latency-sensitive -- nobody watches a build.
#  Lowered here rather than around the tool because Windows hands a child
#  its parent's priority class, so this reaches MSBuild, every cl.exe it
#  fans out, and vstest and its hosts. See scripts/HostLoad.ps1.
#
. (Join-Path $PSScriptRoot 'HostLoad.ps1')

$priorityWas = $null

if (-not $NormalPriority) {
    $priorityWas = Set-CassoHostLoad -Priority ($LowPriority ? 'Idle' : 'BelowNormal')
}

#  Put it back on the way out however this ends -- these are run from an
#  interactive shell as often as from a fresh one, and a session left at
#  BelowNormal for the rest of the day is a slow shell nobody can explain.
trap { Restore-CassoHostLoad -Priority $priorityWas; break }

if ($Platform -eq 'Auto') {
    if ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq [System.Runtime.InteropServices.Architecture]::Arm64) {
        $Platform = 'ARM64'
    } else {
        $Platform = 'x64'
    }
}

$ErrorActionPreference = 'Stop'

if ($Sanitize -and $Platform -ne 'x64') {
    throw '-Sanitize runs the x64 AddressSanitizer build only.'
}

#  The AddressSanitizer flavor builds into a folder of its own, x64\DebugAsan\
#  or x64\ReleaseAsan\.
$flavor = $Sanitize ? 'Asan' : ''

$repoRoot = Split-Path $PSScriptRoot -Parent

#
#  The newest write time among tracked sources that compile into the selected
#  test DLL.
#
#  Enumerated via `git ls-files` rather than the filesystem so build output can
#  never be mistaken for a source, and narrowed to the projects the test DLL
#  actually links -- CassoCli builds a separate executable, so editing it does
#  not make the test assembly stale and must not trip the guard. The scenario
#  DLL compiles UnitTest's shared guest helpers, so UnitTest/ stays on its
#  list; it never links Dxui or the Casso exe's objects, so those stay off.
#
#  Returns $null when the answer cannot be determined (no git, no matches), and
#  the caller treats that as "cannot judge" rather than as "stale".
#
function Get-NewestSourceTimestamp {
    param([string]$RepoRoot, [string[]]$Projects = @(), [string[]]$Files = @(), [string[]]$HeaderOnly = @(), [string[]]$Exclude = @())

    $projects   = $Projects
    $extensions = @('.cpp', '.c', '.h', '.hpp', '.inl', '.vcxproj')

    Push-Location $RepoRoot
    try {
        $tracked = & git ls-files 2>$null
        if ($LASTEXITCODE -ne 0 -or -not $tracked) { return $null }
    } catch {
        return $null
    } finally {
        Pop-Location
    }

    #  A folder in HeaderOnly counts for its headers alone, plus the files
    #  listed in Files: the scenario tests include UnitTest's headers and
    #  compile a few of its .cpp files, not the rest of the unit tests.
    $relevant = $tracked | Where-Object {
        $path = $_
        $isListed = $Files -contains $path
        $isHeader = ($HeaderOnly | Where-Object { $path.StartsWith($_, 'OrdinalIgnoreCase') }) -and
                    ($path.EndsWith('.h', 'OrdinalIgnoreCase') -or $path.EndsWith('.hpp', 'OrdinalIgnoreCase') -or $path.EndsWith('.inl', 'OrdinalIgnoreCase'))
        $isInProject = ($projects   | Where-Object { $path.StartsWith($_, 'OrdinalIgnoreCase') }) -and
                       ($extensions | Where-Object { $path.EndsWith($_,   'OrdinalIgnoreCase') })
        $isExcluded = $Exclude | Where-Object { $path -like $_ }
        $isListed -or $isHeader -or ($isInProject -and -not $isExcluded)
    }

    if (-not $relevant) { return $null }

    $full = $relevant | ForEach-Object { Join-Path $RepoRoot $_ }
    $stat = Get-Item -LiteralPath $full -ErrorAction SilentlyContinue |
            Measure-Object -Property LastWriteTime -Maximum

    return $stat.Maximum
}

if ($Build) {
    $buildScript = Join-Path $PSScriptRoot 'Build.ps1'
    if (-not (Test-Path $buildScript)) {
        throw "Build script not found: $buildScript"
    }

    & $buildScript -Configuration $Configuration -Platform $Platform -Sanitize:$Sanitize
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

#  The ROMs, disks and test files are not in the repository. Fetch what this
#  checkout lacks before anything runs, so a missing file fails here with the
#  script that could not fetch it, not as a run of unrelated test failures.
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'EnsureTestFixtures.ps1') @($Scenario ? @('-Scenario', '-Filter', $Filter) : @())
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

$toolsScript = Join-Path $PSScriptRoot 'VSTools.ps1'
if (-not (Test-Path $toolsScript)) {
    throw "Tool helper script not found: $toolsScript"
}

. $toolsScript
. (Join-Path $PSScriptRoot 'TestTimeLimit.ps1')
. (Join-Path $PSScriptRoot 'TestMemoryFailures.ps1')

$vstestPath = Get-VS2026VSTestPath
if (-not $vstestPath) {
    $vstestPath = Get-VS2026VSTestPath -IncludePrerelease
}

if (-not $vstestPath) {
    throw 'vstest.console.exe not found in VS 2026 (v18.x). Install VS 2026 with Test workload.'
}

#  The files a project lists from UnitTest/, as repository paths.
function Get-UnitTestFilesIn {
    param([string]$Project, [string]$Elements = 'ClCompile|ResourceCompile|ClInclude')

    [regex]::Matches((Get-Content -LiteralPath (Join-Path $repoRoot $Project) -Raw), "<(?:$Elements) Include=`"\.\.\\(UnitTest\\[^`"]+)`"") |
        ForEach-Object { $_.Groups[1].Value -replace '\\', '/' }
}

#  The sources that only MachineTests.vcxproj compiles. Helper sources are in
#  more than one project.
$unitProject  = Get-Content -LiteralPath (Join-Path $repoRoot 'UnitTest/UnitTest.vcxproj') -Raw
$machineFiles = @(Get-UnitTestFilesIn 'MachineTests/MachineTests.vcxproj' 'ClCompile|ResourceCompile')
$machineOnly  = @($machineFiles | Where-Object { -not $unitProject.Contains('Include="' + ($_ -replace '^UnitTest/', '' -replace '/', '\') + '"') })

#  Each test DLL and the sources that compile into it. The unit suite is two
#  DLLs, because a DLL has at most 65,535 exports and each test takes two.
#  UnitTest's headers are left out here and checked separately below: an edit
#  to a header that only one of the DLLs includes rebuilds only that DLL.
$assemblies = @(
    @{
        Name    = 'UnitTest.dll'
        Sources = @{
            Projects = @('CassoCore/', 'CassoEmuCore/', 'Dxui/', 'Casso/', 'UnitTest/')
            Exclude  = @('UnitTest/DebuggerTests/*', 'UnitTest/*.h') + $machineOnly
        }
    }
    @{
        Name    = 'DebuggerUnitTest.dll'
        Sources = @{
            Projects = @('CassoCore/', 'CassoEmuCore/', 'Dxui/', 'Casso/', 'DebuggerUnitTest/')
            Files    = @(Get-UnitTestFilesIn 'DebuggerUnitTest/DebuggerUnitTest.vcxproj' 'ClCompile|ResourceCompile')
        }
    }
    @{
        Name    = 'MachineTests.dll'
        Sources = @{
            Projects = @('CassoCore/', 'CassoEmuCore/', 'Dxui/', 'Casso/', 'MachineTests/')
            Files    = $machineFiles
        }
    }
)
$sharedHeaders = @('UnitTest/')

if ($Scenario) {
    $assemblies = @(
        @{
            Name    = 'ScenarioTests.dll'
            Sources = @{
                Projects   = @('CassoCore/', 'CassoEmuCore/', 'ScenarioTests/')
                Files      = @(Get-UnitTestFilesIn 'ScenarioTests/ScenarioTests.vcxproj')
                HeaderOnly = @('UnitTest/')
            }
        }
    )
    $sharedHeaders = @()
}

foreach ($assembly in $assemblies) {
    $assembly.Path = Join-Path -Path $repoRoot -ChildPath "$Platform\$Configuration$flavor\$($assembly.Name)"

    if (-not (Test-Path -Path $assembly.Path)) {
        throw "Test assembly not found at $($assembly.Path). Build the tests before running them, or pass -Build."
    }
}

$testAssemblies = @($assemblies | ForEach-Object { $_.Path })

#  An instrumented DLL loads the sanitizer runtime from its own folder; MSBuild
#  copies it there. Without it the test host cannot load the assembly at all.
$asanRuntime = Join-Path (Split-Path $testAssemblies[0] -Parent) 'clang_rt.asan_dynamic-x86_64.dll'
if ($Sanitize -and -not (Test-Path -LiteralPath $asanRuntime)) {
    throw "AddressSanitizer runtime not found beside the test assembly: $asanRuntime. Rebuild with -Build -Sanitize."
}

# A stale assembly reports a full, confident pass against code that is not the
# code on disk -- and a brand-new test file that never compiled in simply is
# not in the count, with nothing to say so. Refuse rather than mislead.
if (-not $AllowStale) {
    $checks = @()

    foreach ($assembly in $assemblies) {
        $sources = $assembly.Sources
        $checks += [pscustomobject]@{
            Path   = $assembly.Path
            Built  = (Get-Item -LiteralPath $assembly.Path).LastWriteTime
            Source = Get-NewestSourceTimestamp -RepoRoot $repoRoot @sources
        }
    }

    if ($sharedHeaders.Count -gt 0) {
        $newest  = $checks | Sort-Object Built | Select-Object -Last 1
        $checks += [pscustomobject]@{
            Path   = $newest.Path
            Built  = $newest.Built
            Source = Get-NewestSourceTimestamp -RepoRoot $repoRoot -HeaderOnly $sharedHeaders
        }
    }

    foreach ($check in $checks) {
        if ($null -ne $check.Source -and $check.Source -gt $check.Built) {
            Write-Host ''
            Write-Host 'Test assembly is STALE.' -ForegroundColor Red
            Write-Host "  $($check.Path)" -ForegroundColor DarkGray
            Write-Host "  built  $($check.Built)" -ForegroundColor DarkGray
            Write-Host "  source $($check.Source)" -ForegroundColor DarkGray
            Write-Host ''
            throw "Source has changed since the test assembly was built. Re-run with -Build (or -AllowStale to run the previous build anyway)."
        }
    }
}

$testAssemblies | ForEach-Object { Write-Host "Running tests from $_" -ForegroundColor Cyan }
Write-Host "vstest.console path: $vstestPath" -ForegroundColor DarkGray

if ($Sanitize) {
    Write-Host ''
    Write-Host "SANITIZER BUILD -- AddressSanitizer (x64\$Configuration$flavor), slower than the plain build." -ForegroundColor Yellow
    Write-Host '  Catches use-after-free and buffer overflows; it does not detect data races.' -ForegroundColor DarkGray
    Write-Host ''
}

if ($Scenario) {
    # A scenario run is not the unit-test suite, and a green one says nothing
    # about it: these cases need the DOS 3.3 System Master on this machine and
    # boot real guests, which is exactly why they live in their own DLL.
    Write-Host ''
    Write-Host 'SCENARIO SUITE -- system tests, NOT the unit-test suite.' -ForegroundColor Yellow
    Write-Host '  Needs external inputs (the stock DOS 3.3 System Master and ProDOS Users Disk)' -ForegroundColor DarkGray
    Write-Host '  and boots real guests.' -ForegroundColor DarkGray
    Write-Host ''
}

$vstestArgs = @($testAssemblies)

#  Each test's outcome and duration go to a TRX file, summarized after the run.
$resultsDir = $env:CASSO_TEST_RESULTS_DIR ? $env:CASSO_TEST_RESULTS_DIR : (Join-Path ([System.IO.Path]::GetTempPath()) 'CassoTestResults')
$serialTrx  = Join-Path $resultsDir ("{0}-serial-{1}" -f [System.IO.Path]::GetFileNameWithoutExtension($testAssemblies[0]), (Get-Date -Format 'HHmmss'))
$vstestArgs += "/ResultsDirectory:$serialTrx"
$vstestArgs += '/Logger:trx;LogFileName=serial.trx'

# A test whose name starts with OnDemand_ runs only from a filter that
# contains OnDemand. Every other run excludes it.
$onDemandOff = 'FullyQualifiedName!~OnDemand_'

if ($Filter) {
    # A bare word is the common case and the awkward one to type, so promote it
    # to a name-substring match; anything already containing filter grammar is
    # the caller's own expression and passes through untouched.
    $expression = $Filter
    if ($Filter -notmatch '[~=!&|()]') {
        $expression = "FullyQualifiedName~$Filter"
    }

    if ($expression -notmatch 'OnDemand') {
        $expression = "($expression)&$onDemandOff"
    }

    $vstestArgs += "/TestCaseFilter:$expression"

    # A filtered run is not a suite run. Say so, loudly and every time -- the
    # failure mode this guards against is reading a green partial result as
    # though the suite had passed.
    Write-Host ''
    Write-Host "FILTERED RUN -- this is NOT the full suite." -ForegroundColor Yellow
    Write-Host "  filter: $expression" -ForegroundColor DarkGray
    Write-Host ''
}
else {
    $vstestArgs += "/TestCaseFilter:$onDemandOff"
}

#  A HUNG TEST MUST NOT RUN FOREVER. The stall guard only stops a run that is
#  quiet and idle, so a test caught in a loop used CPU for an hour unseen.
$vstestArgs += '--'
$vstestArgs += "RunConfiguration.TestSessionTimeout=$($TimeoutMinutes * 60000)"

# A TEST RUN MUST LEAVE THE WORKING TREE EXACTLY AS IT FOUND IT.
#
# Measured before and after, because one test did not. BootDiskTests wrote the
# image it had just built over Apple2/Demos/casso-rocks.dsk on every run,
# called out in the code as a deliberate side effect. It normally wrote
# byte-identical content -- until the day it wrote a different image, with a
# whole track zeroed, and a corrupted binary asset landed in the tree from a
# test run.
#
# MTIMES, NOT `git status`. Measured: rewriting a tracked file with its own
# bytes moves the mtime and `git status --porcelain` still reports nothing,
# because git re-hashes and finds the content identical. That is exactly the
# case that hid this write for as long as it hid: a test that scribbles the
# same bytes every run looks clean right up until the run where it does not.
# The rule is that a unit test never touches system state, so what is compared
# is whether any tracked file was TOUCHED.
$stateBefore = $null
$insideGit   = $false

function Get-TrackedFileState {
    $state = @{}

    foreach ($relative in (& git ls-files)) {
        if (-not $relative) { continue }

        $item = Get-Item -LiteralPath $relative -ErrorAction SilentlyContinue

        if ($item -and -not $item.PSIsContainer) {
            $state[$relative] = "$($item.LastWriteTimeUtc.Ticks):$($item.Length)"
        }
    }

    return $state
}

try {
    $null      = & git rev-parse --is-inside-work-tree 2>$null
    $insideGit = ($LASTEXITCODE -eq 0)
} catch {
    $insideGit = $false
}

if ($insideGit) {
    $stateBefore = Get-TrackedFileState
}

#  Sharded unless -Serial is set. A filtered run is sharded too. Run serially,
#  a filter that excludes one class runs the rest of the suite on one thread,
#  which took the Debug scenario suite past 30 minutes.
#  An OnDemand_ test drives a real Apple over a serial port, which writes no
#  output and uses no CPU for minutes at a time, so the shards' stall guard
#  would stop it. Those run serially, where no guard runs.
$runSerial   = $Serial -or ($Filter -match 'OnDemand')
$shardFilter = $Filter ? $expression : ''

#  Where the merged results go, for the time limit check after the run.
$shardRun   = '{0}-{1}-{2}' -f [System.IO.Path]::GetFileNameWithoutExtension($testAssemblies[0]), "$Configuration$flavor", (Get-Date -Format 'HHmmss')
$resultsCsv = $runSerial ? "$serialTrx.csv" : (Join-Path $resultsDir "$shardRun.csv")

if (-not $runSerial) {
    Write-Host "Sharded run: up to $Shards vstest.console processes (-Serial for one)." -ForegroundColor DarkGray
}

if ($Sanitize) {
    #  CONTINUE-ON-ERROR HIDES A REPORT. With ASAN_OPTIONS asking to carry on,
    #  a use-after-free prints its report and the test still passes, exit 0.
    #  The child gets no options at all, and the caller's are put back after.
    $asanOptionsWas = $env:ASAN_OPTIONS
    Remove-Item Env:ASAN_OPTIONS -ErrorAction SilentlyContinue

    try {
        if ($runSerial) {
            & $vstestPath @vstestArgs 2>&1 | Tee-Object -Variable vstestOutput
        } else {
            & (Join-Path $PSScriptRoot 'RunTestShards.ps1') -TestDll $testAssemblies -Shards $Shards -VSTestPath $vstestPath -Filter $shardFilter -TimeoutMinutes $TimeoutMinutes -ResultsDirectory $resultsDir -RunName $shardRun 2>&1 |
                Tee-Object -Variable vstestOutput
        }
        $testExit = $LASTEXITCODE
    } finally {
        if ($null -ne $asanOptionsWas) { $env:ASAN_OPTIONS = $asanOptionsWas }
    }

    #  A report fails the run even when vstest exits 0.
    if ($testExit -eq 0 -and ($vstestOutput | Select-String -SimpleMatch 'ERROR: AddressSanitizer' -Quiet)) {
        Write-Host ''
        Write-Host 'ADDRESSSANITIZER REPORTED AN ERROR (see above), so this run fails.' -ForegroundColor Red
        $testExit = 1
    }
}
elseif ($runSerial) {
    & $vstestPath @vstestArgs | Tee-Object -Variable vstestOutput
    $testExit = $LASTEXITCODE
}
else {
    & (Join-Path $PSScriptRoot 'RunTestShards.ps1') -TestDll $testAssemblies -Shards $Shards -VSTestPath $vstestPath -Filter $shardFilter -TimeoutMinutes $TimeoutMinutes -ResultsDirectory $resultsDir -RunName $shardRun
    $testExit = $LASTEXITCODE
}

if ($runSerial) {
    & (Join-Path $PSScriptRoot 'SummarizeTestResults.ps1') -TrxPath @(Join-Path $serialTrx 'serial.trx') -OutputCsv $resultsCsv

    if ($LASTEXITCODE -ne 0) {
        $testExit = 1
    }
}

if ($insideGit) {
    $stateAfter = Get-TrackedFileState
    $touched    = @()

    foreach ($relative in $stateAfter.Keys) {
        if (-not $stateBefore.ContainsKey($relative)) {
            $touched += "created  $relative"
        }
        elseif ($stateBefore[$relative] -ne $stateAfter[$relative]) {
            $touched += "written  $relative"
        }
    }

    foreach ($relative in $stateBefore.Keys) {
        if (-not $stateAfter.ContainsKey($relative)) {
            $touched += "deleted  $relative"
        }
    }

    if ($touched.Count -gt 0) {
        Write-Host ''
        Write-Host 'THE TEST RUN TOUCHED THE SOURCE TREE.' -ForegroundColor Red
        Write-Host 'A unit test may not write into it, even the same bytes back:' -ForegroundColor Red
        Write-Host ''

        foreach ($line in ($touched | Sort-Object)) {
            Write-Host "  $line" -ForegroundColor Yellow
        }

        Write-Host ''
        Restore-CassoHostLoad -Priority $priorityWas
        exit 1
    }
}

Restore-CassoHostLoad -Priority $priorityWas

#  List the failed tests again after the totals. RunTestShards.ps1 does the
#  same for a sharded run.
if ($runSerial -and $vstestOutput) {
    $failedNames = @($vstestOutput | Select-String '^\s*Failed\s+(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique)

    if ($failedNames.Count -gt 0) {
        Write-Host ''
        Write-Host 'Failed tests:' -ForegroundColor Red
        $failedNames | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    }

    Write-TestMemoryFailures (Get-TestMemoryFailures $vstestOutput)
}

#  The time limits are for a plain Debug build. The other builds run at
#  different speeds, and a scenario test has no limit.
if ($Configuration -eq 'Debug' -and -not $Sanitize -and -not $Scenario -and -not $NoTimeLimit) {
    #  Its results go to %TEMP%, not $resultsDir, because RemoteJob.ps1 counts
    #  every test result in its job folder and would count these tests twice.
    $runAlone = {
        param([string]$AloneFilter)

        $aloneDir = Join-Path ([System.IO.Path]::GetTempPath()) 'CassoTestResults'
        $aloneRun = "$shardRun-alone-$PID"

        & (Join-Path $PSScriptRoot 'RunTestShards.ps1') -TestDll $testAssemblies -Shards 1 -VSTestPath $vstestPath -Filter $AloneFilter -TimeoutMinutes $TimeoutMinutes -ResultsDirectory $aloneDir -RunName $aloneRun | Out-Host

        return ($LASTEXITCODE -eq 0) ? (Join-Path $aloneDir "$aloneRun.csv") : ''
    }

    $isWithinLimit = Test-UnitTestTimes -ResultsCsv $resultsCsv -BaselinePath (Join-Path $PSScriptRoot 'SlowUnitTests.txt') -MaxSeconds $MaxTestSeconds -DllLimits @{ MachineTests = $MaxMachineTestSeconds } -RunAlone ($runSerial ? $null : $runAlone)

    if (-not $isWithinLimit -and $testExit -eq 0) {
        $testExit = 1
    }
}

if ($testExit -ne 0) {
    exit $testExit
}
