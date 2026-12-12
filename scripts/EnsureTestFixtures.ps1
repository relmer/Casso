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

.PARAMETER Scenario
    Also fetch what the scenario suite needs.
#>
param(
    [switch]$Scenario
)

$ErrorActionPreference = 'Stop'

$fetches = @(
    , @('FetchRoms.ps1', @('-Fixtures'))
)

if ($Scenario) {
    $fetches += , @('FetchRoms.ps1',                 @())
    $fetches += , @('FetchCiderPressTestFiles.ps1',  @())
    $fetches += , @('FetchAsimovSamples.ps1',        @())
    $fetches += , @('FetchStockDisks.ps1',           @())
    $fetches += , @('FetchNetworkDisks.ps1',         @())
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
