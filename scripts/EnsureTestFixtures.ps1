<#
.SYNOPSIS
    Fetches whatever a test run needs and this checkout does not have.

.DESCRIPTION
    The ROMs, disk images and test files the suites read are not committed.
    A fresh clone or worktree lacks them, and a test that needs one fails
    with an error that does not point at the cause. This runs each fetch
    script, which leaves present files alone, and fails with the script that
    could not fetch its files.

    RunTests.ps1 runs this before every test run. RunMergeGate.ps1 runs it
    once before its test steps, so steps that run at the same time do not
    download the same file.

    The unit suite needs the ROM fixtures. The scenario suite also needs the
    ROMs in CassoData, the CiderPress and Asimov test files, and the stock
    and network disks.

    Two kinds of scenario files are made, not downloaded. The tests that read
    them are skipped, and pass, when they are missing:

      - CiderPress II's cp2.exe extracts its test files, if it is installed.
      - The Sider drive images are copied from the Sider folder of the test
        disks folder: Downloads\Casso\TestDisks, or CASSO_TEST_DISKS. To make
        them, run MakeSiderReferenceImages.ps1 with that folder as -OutputDir.

.PARAMETER Scenario
    Also fetch what the scenario suite needs.

.PARAMETER Filter
    The run's test filter. The scenario ROMs and stock disks are fetched
    either way, since nearly every scenario class boots a guest. The
    CiderPress, Asimov, network and Sider files are fetched only when the
    filter matches a class listed for them in TestFixtures.json. A filter with
    operators, or no filter, fetches all of them.
#>
param(
    [switch]$Scenario,

    [string]$Filter = ''
)

$ErrorActionPreference = 'Stop'

$fetches = @(
    , @('FetchRoms.ps1', @('-Fixtures'))
)

#  Whether a fetch script's files are needed by the run. A bare word matches
#  as a substring of the fully qualified name, so it applies when it is part
#  of a listed class or a listed class is part of it.
function Test-FixtureNeeded ($Script)
{
    if (-not $Filter -or $Filter -match '[~=!&|()]') {
        return $true
    }

    $classes = @((Get-Content (Join-Path $PSScriptRoot 'TestFixtures.json') -Raw | ConvertFrom-Json).$Script)

    foreach ($class in $classes) {
        if ($class -like "*$Filter*" -or $Filter -like "*$class*") {
            return $true
        }
    }

    return $false
}

#
#  Copies the Sider drive images this checkout lacks from the test disks
#  folder. Two runs can do this at once, so each writes a separate file and
#  then renames it.
#
function Copy-SiderImage
{
    $testDisks = $env:CASSO_TEST_DISKS ? $env:CASSO_TEST_DISKS : (Join-Path $env:USERPROFILE 'Downloads\Casso\TestDisks')
    $folder    = Join-Path (Split-Path $PSScriptRoot -Parent) 'ScenarioTests\Fixtures\Sider'

    foreach ($name in 'default.raw', 'default-10mb.raw', 'variant.raw') {
        $source = Join-Path $testDisks "Sider\$name"
        $target = Join-Path $folder $name

        if (Test-Path -LiteralPath $target) {
            continue
        }

        if (-not (Test-Path -LiteralPath $source)) {
            Write-Host "  MISSING  $source. The tests that read it are skipped." -ForegroundColor Yellow
            continue
        }

        New-Item -ItemType Directory -Force $folder | Out-Null
        Copy-Item -LiteralPath $source -Destination "$target.$PID"
        Move-Item -LiteralPath "$target.$PID" -Destination $target -Force
        Write-Host "  COPY  $name from $testDisks\Sider"
    }
}

if ($Scenario) {
    $fetches += , @('FetchRoms.ps1',   @())
    $fetches += , @('FetchStockDisks.ps1', @())

    $hasCp2 = Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA 'Programs\CiderPress2\cp2.exe')

    foreach ($script in 'FetchCiderPressTestFiles.ps1', 'FetchAsimovSamples.ps1', 'FetchNetworkDisks.ps1') {
        if (Test-FixtureNeeded $script) {
            $options  = @($script -eq 'FetchCiderPressTestFiles.ps1' -and $hasCp2 ? '-Extract' : @())
            $fetches += , @($script, $options)
        }
    }

    if (Test-FixtureNeeded 'MakeSiderReferenceImages.ps1') {
        Copy-SiderImage
    }
}

foreach ($fetch in $fetches) {
    $script = Join-Path $PSScriptRoot $fetch[0]

    & pwsh -NoProfile -File $script @($fetch[1]) | Out-Host

    if ($LASTEXITCODE -ne 0) {
        Write-Host ("Cannot run the tests: {0} {1} failed." -f $fetch[0], ($fetch[1] -join ' ')) -ForegroundColor Red
        exit 1
    }
}

exit 0
