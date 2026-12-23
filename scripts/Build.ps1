<#
.SYNOPSIS
    Builds the Casso solution using MSBuild.

.PARAMETER Configuration
    The build configuration. Valid values are 'Debug', 'Release', or 'All'.
    'All' builds Debug and then Release, for the selected platform only --
    the quick "is Release still good" pass, without the ARM64 legs that
    -Target BuildAll adds. A -Target that names its own configurations
    (BuildAll, RebuildAll, CleanAll, BuildAllRelease, RebuildAllRelease)
    overrides this.
    Default: Debug

.PARAMETER Platform
    The target platform. Valid values are 'x64', 'ARM64', or 'Auto'.
    'Auto' detects the current OS architecture.
    Default: Auto

.PARAMETER Target
    The build target. Valid values are:
      - Build            Build the solution (default)
      - Clean            Clean build outputs
      - Rebuild          Clean and rebuild
      - BuildAllRelease  Build Release for all platforms (x64 and ARM64)
      - CleanAll         Clean all configurations and platforms
      - RebuildAllRelease  Rebuild Release for all platforms
      - BuildAll         Build both configurations for both platforms
      - RebuildAll       Rebuild both configurations for both platforms
    Default: Build

.PARAMETER RunCodeAnalysis
    If set, enables C++ Core Check code analysis during build, with analysis
    warnings treated as errors. These are the same three MSBuild properties CI
    sets, and it compiles on the 64-bit compiler as CI does, so a clean
    run here is the same verdict CI reaches FOR THE CONFIGURATION AND
    PLATFORM BUILT. Use -Target Rebuild: an incremental build does not
    reanalyze unchanged files.

    CI analyzes x64 Debug only. On its 4-core runners, analysis took most of
    every job.
    The other three configurations, Release and ARM64, are analyzed nowhere
    but here. Pair this with -Target RebuildAll before merging; the analyzers
    can disagree between configurations, and a single-configuration run can
    pass where another fails.

.PARAMETER ProgramsOnly
    Build only the projects that ship (Casso, CassoCli, CassoExplorer,
    CassoShellExtension, CassoStorageCardBroker) and the libraries they link,
    leaving out UnitTest, DebuggerUnitTest, MachineTests and ScenarioTests. For
    a platform that can't run the tests, such as ARM64 on an x64 machine: a
    clean ARM64 Release build takes 2.4 minutes this way and 7.5 minutes
    without it. CI builds the same set.

.PARAMETER Sanitize
    Build the AddressSanitizer flavor (-p:CassoSanitize=Address) into
    x64\DebugAsan\ or x64\ReleaseAsan\, beside the plain build rather than over
    it. x64 only, with -Target Build, Clean or Rebuild. With -Configuration All
    it builds DebugAsan and ReleaseAsan, and not the plain builds. It builds the
    whole solution, so Casso.exe and CassoCli.exe land beside the test DLLs,
    which the suite runs. Run it with RunTests.ps1 -Build -Sanitize. See
    docs/testing.md.

.PARAMETER BinaryLog
    Write an MSBuild binary log to this path (-bl). Open it in MSBuild
    Structured Log Viewer for the project timeline and per-target times. A run
    with more than one leg writes one log per leg, with the configuration and
    platform inserted before the extension.

.PARAMETER Property
    Extra MSBuild properties, each as Name=Value, passed as -p:Name=Value.
    For build experiments, for example -Property WholeProgramOptimization=false.

.PARAMETER NormalPriority
    Run at the shell's own priority instead of below it. For CI, which has
    no foreground to protect.

.PARAMETER LowPriority
    Run at Idle instead of BelowNormal: no progress at all while anything
    else wants the CPU. For a run you genuinely do not care about finishing
    soon.

.EXAMPLE
    .\Build.ps1
    Builds Debug configuration for x64.

.EXAMPLE
    .\Build.ps1 -Configuration Release -Target Rebuild
    Rebuilds Release configuration for x64.

.EXAMPLE
    .\Build.ps1 -Configuration All
    Builds Debug and then Release, both for x64.
#>
param(
    [ValidateSet('Debug', 'Release', 'All')]
    [string]$Configuration = 'Debug',

    [ValidateSet('x64', 'ARM64', 'Auto')]
    [string]$Platform = 'Auto',

    [ValidateSet('Build', 'Clean', 'Rebuild', 'BuildAllRelease', 'CleanAll', 'RebuildAllRelease',
                 'BuildAll', 'RebuildAll')]
    [string]$Target = 'Build',

    [switch]$RunCodeAnalysis,

    [switch]$ProgramsOnly,

    [switch]$Sanitize,

    [string]$BinaryLog,

    [string[]]$Property = @(),

    [switch]$NormalPriority,

    [switch]$LowPriority
)

if ($Platform -eq 'Auto') {
    if ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq [System.Runtime.InteropServices.Architecture]::Arm64) {
        $Platform = 'ARM64'
    } else {
        $Platform = 'x64'
    }
}

$ErrorActionPreference = 'Stop'

if ($Sanitize -and $Platform -ne 'x64') {
    throw '-Sanitize builds x64 only.'
}

if ($Sanitize -and $Target -notin @('Build', 'Clean', 'Rebuild')) {
    throw '-Sanitize takes a single-configuration target: Build, Clean or Rebuild.'
}

$repoRoot     = Split-Path $PSScriptRoot -Parent
$solutionPath = Join-Path $repoRoot 'Casso.sln'

#
#  OFF THE FOREGROUND'S BACK. This saturates every core and the disk with
#  it, and nothing about it is latency-sensitive -- nobody watches a build.
#  Lowered here rather than around the tool because Windows hands a child
#  its parent's priority class, so this reaches MSBuild, every cl.exe it
#  fans out, and vstest and its hosts. See scripts/HostLoad.ps1.
#
. (Join-Path $PSScriptRoot 'HostLoad.ps1')

$priorityWas = $null

#
#  There are exactly two ways this script runs:
#
#      default            BelowNormal (or Idle with -LowPriority), and
#                         MSBuild node reuse OFF
#      -NormalPriority    the shell's own priority, node reuse ON
#
#  Nothing else decides it -- no CI sniffing, no environment variable. If
#  you want a build at full priority you ask for one.
#
#  NODE REUSE IS NOT A SEPARATE PERFORMANCE KNOB HERE. It is off only
#  because it is what makes the lowering reach the compiler, and it rides
#  the same flag for that reason alone. A child inherits its parent's
#  priority AT CREATION, and MSBuild's reusable workers are not children of
#  this build: they outlive the build that made them, were started at
#  Normal by whichever build came first, and are handed this build's work
#  as they already are. Sampled mid-build with reuse on, exactly one
#  MSBuild was BelowNormal -- the one we launched -- while six workers and
#  every cl.exe under them ran at Normal, which is to say the entire
#  compile. With reuse off: seven MSBuild and eighteen cl.exe, all
#  BelowNormal.
#
#  So when we are NOT lowering there is nothing for reuse to defeat, and it
#  stays on and keeps its roughly one second per build.
#
$msbuildNodeArgs = @()

if (-not $NormalPriority) {
    $priorityWas      = Set-CassoHostLoad -Priority ($LowPriority ? 'Idle' : 'BelowNormal')
    $msbuildNodeArgs += '-nr:false'
}

#  Put it back on the way out however this ends -- these are run from an
#  interactive shell as often as from a fresh one, and a session left at
#  BelowNormal for the rest of the day is a slow shell nobody can explain.
trap { Restore-CassoHostLoad -Priority $priorityWas; break }

$toolsScript = Join-Path $PSScriptRoot 'VSTools.ps1'
if (-not (Test-Path $toolsScript)) {
    throw "Tool helper script not found: $toolsScript"
}

. $toolsScript

if (-not (Test-Path $solutionPath)) {
    throw "Solution not found: $solutionPath"
}

#
#  Point this clone at the repo's hooks, so the pre-push style gate actually
#  runs.
#
#  Git deliberately refuses to let a repository configure its own clones --
#  core.hooksPath arriving with a checkout would make cloning any repo an
#  arbitrary-code-execution hazard -- so .git/config never syncs and the
#  setting has to be applied locally, once per clone. Documenting that step
#  is not enough: a clone whose owner did not read the docs pushes style
#  violations that CI then catches after the fact, which is the slow way to
#  learn something the hook reports in a second.
#
#  Doing it here rather than in a setup script means it self-heals. Everyone
#  builds, so every clone and every new worktree acquires the hook without
#  anyone remembering to. It announces itself the one time it changes
#  anything, because a build script quietly rewriting git config is the sort
#  of thing that should be findable later.
#
#  Not fatal on failure: a missing git, a detached checkout, or an exported
#  tree with no .git are all reasons the build should still run. CI's
#  tree-wide style job is the real backstop regardless.
#
$hooksDir = '.githooks'
if (Test-Path (Join-Path $repoRoot '.git')) {
    try {
        $currentHooks = git -C $repoRoot config --local --get core.hooksPath 2>$null
        if ($currentHooks -ne $hooksDir) {
            git -C $repoRoot config --local core.hooksPath $hooksDir 2>$null
            if ($LASTEXITCODE -eq 0) {
                Write-Host "Enabled the pre-push style hook for this clone (core.hooksPath -> $hooksDir)." -ForegroundColor DarkGray
            }
        }
    } catch {
        Write-Host "Could not set core.hooksPath; pushes will not be style-gated locally." -ForegroundColor DarkYellow
    }
}

# GPL/copyleft guard for vendored shader ports. Runs before the
# msbuild invocation so a license drift fails the build with a clear
# error before any compile output is produced. Skipped for Clean/CleanAll
# targets (no source compile -> nothing to taint).
if ($Target -ne 'Clean' -and $Target -ne 'CleanAll')
{
    $shaderCheckScript = Join-Path $PSScriptRoot 'CheckShaderLicenses.ps1'
    if (Test-Path $shaderCheckScript)
    {
        & $shaderCheckScript
        if ($LASTEXITCODE -ne 0)
        {
            Write-Host "CheckShaderLicenses pre-build step failed (see errors above)." -ForegroundColor Red
            exit $LASTEXITCODE
        }
    }
}

$msbuildPath = Get-VS2026MSBuildPath
if (-not $msbuildPath) {
    $msbuildPath = Get-VS2026MSBuildPath -IncludePrerelease
}

if (-not $msbuildPath) {
    throw 'VS 2026 (v18.x) MSBuild not found (via vswhere). Install VS 2026 with MSBuild.'
}

Write-Host "Using MSBuild: $msbuildPath"

$preferredArch = 'x64'
if ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq [System.Runtime.InteropServices.Architecture]::Arm64) {
    $preferredArch = 'ARM64'
}

#
#  EVERY BUILD, ANALYSIS INCLUDED, RUNS ON THE 64-BIT TOOLS, AS CI'S DO
#  (PreferredToolArchitecture=x64 in ci.yml). Analysis once ran here on the
#  x86-hosted compiler to match CI's default, since the two hosts' analyzers
#  can disagree (on b6154afb the x86 host reported three C6011s the x64 host
#  did not); CI moved to the 64-bit tools when link-time code generation
#  outgrew a 32-bit process. The same host on both sides is what makes a
#  local pass mean a CI pass.
#

$scriptExitCode = 0

#
#  Deletes a Release build's link-time code generation cache, the .iobj and
#  .ipdb files, when HEAD isn't the commit of the previous Release build. The
#  linker reuses the cache across a branch switch or a merge, and a stale one
#  has produced programs that crash.
#
#  The commit is recorded before the build: once the cache is deleted, a build
#  that fails partway leaves nothing older than this commit in it. An exported
#  tree has no commit, and its cache isn't touched.
#
function Clear-StaleLinkCache {
    param(
        [Parameter(Mandatory)] [string]$ObjFolder
    )

    $stampFile = Join-Path $ObjFolder 'LinkCacheCommit.txt'
    $head      = git -C $repoRoot rev-parse HEAD 2>$null

    if (-not $head) {
        return
    }

    $previous = if (Test-Path $stampFile) { (Get-Content $stampFile -Raw).Trim() } else { '' }

    if ($previous -eq $head) {
        return
    }

    $cacheFiles = @(Get-ChildItem $ObjFolder -Recurse -File -Include '*.iobj', '*.ipdb' -ErrorAction Ignore)

    if ($cacheFiles.Count -gt 0) {
        $cacheFiles | Remove-Item -Force -Confirm:$false
        Write-Host 'Cleared the Release link cache: HEAD changed since the last Release build.' -ForegroundColor DarkGray
    }

    New-Item -ItemType Directory -Force $ObjFolder | Out-Null
    Set-Content $stampFile $head
}

#
#  Stops the MCP servers that run from the folder being built, and deletes the
#  copies of CassoCli.exe that were renamed while in use. Every Claude
#  session starts a server and keeps it running, and the linker can't replace
#  a program that is running. A session's next Casso call starts the new build.
#
#  A Casso.exe that a server launched keeps running, and a new server can
#  attach to it. Other CassoCli commands, and servers in other folders, are
#  not stopped.
#
function Stop-McpServers {
    param(
        [Parameter(Mandatory)] [string]$OutputFolder
    )

    $servers = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'CassoCli%'" -ErrorAction Ignore | Where-Object {
        $_.ExecutablePath -and
        (Split-Path $_.ExecutablePath -Parent) -eq $OutputFolder -and
        $_.CommandLine -match '^\s*("[^"]*"|\S+)\s+mcp(\s|$)'
    })

    foreach ($server in $servers) {
        try {
            Stop-Process -Id $server.ProcessId -Force -Confirm:$false -ErrorAction Stop
            Wait-Process -Id $server.ProcessId -Timeout 5 -ErrorAction Ignore
            Write-Host "Stopped the Casso MCP server $($server.ProcessId), which was running from the folder being built." -ForegroundColor DarkGray
        } catch {
            Write-Host "Could not stop the Casso MCP server $($server.ProcessId): $($_.Exception.Message)" -ForegroundColor DarkYellow
        }
    }

    Get-ChildItem $OutputFolder -File -Filter 'CassoCli.running-*.exe' -ErrorAction Ignore |
        Remove-Item -Force -Confirm:$false -ErrorAction Ignore
}

#
#  ONE LOOP FOR EVERY SHAPE OF BUILD. All that varies between a plain
#  `.\Build.ps1` and `-Target RebuildAll` is which configurations to build,
#  which platforms, and which msbuild target, so those three are resolved
#  here and the invocation below is written once. It was two copies of the
#  invocation before, and -Configuration All would have made it three.
#
#  -Configuration All widens the configuration list and leaves the platform
#  where it was: it answers "does Release still build" on the machine in
#  front of you, without paying for the ARM64 legs. The -Target *All*
#  values are the CI-coverage ones, and each one names its own
#  configurations and both platforms, so when a target and -Configuration
#  All are both given, the target decides.
#
$platformsToBuild = @($Platform)
$configsToBuild   = if ($Configuration -eq 'All') { @('Debug', 'Release') } else { @($Configuration) }
$msbuildTarget    = $Target

switch ($Target) {
    'BuildAllRelease'   { $platformsToBuild = @('x64', 'ARM64'); $configsToBuild = @('Release');           $msbuildTarget = 'Build' }
    'RebuildAllRelease' { $platformsToBuild = @('x64', 'ARM64'); $configsToBuild = @('Release');           $msbuildTarget = 'Rebuild' }
    'BuildAll'          { $platformsToBuild = @('x64', 'ARM64'); $configsToBuild = @('Debug', 'Release');  $msbuildTarget = 'Build' }
    'RebuildAll'        { $platformsToBuild = @('x64', 'ARM64'); $configsToBuild = @('Debug', 'Release');  $msbuildTarget = 'Rebuild' }
    'CleanAll'          { $platformsToBuild = @('x64', 'ARM64'); $configsToBuild = @('Debug', 'Release');  $msbuildTarget = 'Clean' }
}

#  Timed around the whole run, not around each leg, so a multi-leg build
#  reports what it cost rather than what its last leg cost.
$stopwatch = [System.Diagnostics.Stopwatch]::StartNew()

$programProjects = @('Casso', 'CassoCli', 'CassoExplorer', 'CassoShellExtension', 'CassoStorageCardBroker')

foreach ($config in $configsToBuild) {
    foreach ($platformToBuild in $platformsToBuild) {
        #  -m builds projects that do not depend on each other at the same
        #  time; /MP (Directory.Build.props) parallelizes the files within a
        #  project. Neither was set, so a full build used one core out of
        #  eight.
        $targetArg = "-t:$msbuildTarget"

        #  A solution builds a project under its bare name. Only Clean,
        #  Rebuild and Publish take a ":target" suffix, so "Casso:Build"
        #  fails with MSB4057.
        if ($ProgramsOnly) {
            $suffix    = if ($msbuildTarget -eq 'Build') { '' } else { ":$msbuildTarget" }
            $targetArg = '-t:' + (($programProjects | ForEach-Object { "$_$suffix" }) -join ';')
        }

        $msbuildArgs = @(
            $solutionPath,
            "-m",
            "-p:Configuration=$config",
            "-p:Platform=$platformToBuild",
            "-p:PreferredToolArchitecture=$preferredArch",
            $targetArg
        ) + $msbuildNodeArgs

        if ($RunCodeAnalysis) {
            $msbuildArgs += '-p:EnableCppCoreCheck=true'
            $msbuildArgs += '-p:RunCodeAnalysis=true'
            $msbuildArgs += '-p:CodeAnalysisTreatWarningsAsErrors=true'
        }

        if ($Sanitize) {
            $msbuildArgs += '-p:CassoSanitize=Address'
        }

        foreach ($extraProperty in $Property) {
            $msbuildArgs += "-p:$extraProperty"
        }

        if ($BinaryLog) {
            $binaryLogPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BinaryLog)

            if ($configsToBuild.Count * $platformsToBuild.Count -gt 1) {
                $binaryLogPath = Join-Path ([System.IO.Path]::GetDirectoryName($binaryLogPath)) `
                    ("{0}-{1}-{2}.binlog" -f [System.IO.Path]::GetFileNameWithoutExtension($binaryLogPath), $config, $platformToBuild)
            }

            $msbuildArgs += "-bl:$binaryLogPath"
        }

        $flavorText = if ($Sanitize) { ' AddressSanitizer' } else { '' }

        $outputName = if ($Sanitize) { "${config}Asan" } else { $config }
        Stop-McpServers -OutputFolder (Join-Path $repoRoot "$platformToBuild\$outputName")

        if ($config -eq 'Release' -and -not $Sanitize -and $msbuildTarget -ne 'Clean') {
            Clear-StaleLinkCache -ObjFolder (Join-Path $repoRoot "$platformToBuild\Release\obj")
        }

        Write-Host "Building: $solutionPath ($config|$platformToBuild$flavorText) Target=$msbuildTarget" -ForegroundColor Cyan

        & $msbuildPath @msbuildArgs

        if ($LASTEXITCODE -ne 0) {
            $scriptExitCode = $LASTEXITCODE
            break
        }
    }

    if ($scriptExitCode -ne 0) { break }
}

$stopwatch.Stop()

$minutes  = [int][Math]::Floor($stopwatch.Elapsed.TotalMinutes)
$timeText = "{0:00}:{1:00}.{2:000}" -f $minutes, $stopwatch.Elapsed.Seconds, $stopwatch.Elapsed.Milliseconds

Restore-CassoHostLoad -Priority $priorityWas

if ($scriptExitCode -ne 0) {
    Write-Host "FAILED ($timeText)" -ForegroundColor Red
    exit $scriptExitCode
}

Write-Host "SUCCEEDED ($timeText)" -ForegroundColor Green
