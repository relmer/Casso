<#
.SYNOPSIS
    Writes scripts/TestTimes.csv, the seconds each test class takes, from a
    test run's results.

.DESCRIPTION
    RunTestShards.ps1 divides the tests by these times on CI, which has no
    record of an earlier run. Wrong or missing times make a CI job slower.
    They don't change which tests run, so this is needed only when the
    "predicted" and "actual" seconds in CI's test output are far apart.

    Run the Debug unit tests with RunTests.ps1 first, when the PC isn't busy
    with other work.

.PARAMETER ResultsCsv
    One or more results files with Test and Seconds columns, separated by
    commas. Default: the record of the last passing Debug run.

.PARAMETER MinSeconds
    Classes that take less time than this are left out. Default: 0.25.

.EXAMPLE
    .\UpdateTestTimes.ps1
#>
param(
    [string[]]$ResultsCsv = @(Join-Path ([System.IO.Path]::GetTempPath()) 'CassoTestTimes\UnitTest-Debug.csv'),

    [double]$MinSeconds = 0.25
)

$ErrorActionPreference = 'Stop'

$secondsOf = @{}

foreach ($row in (Import-Csv -LiteralPath $ResultsCsv)) {
    $className = $row.Test.Substring(0, $row.Test.LastIndexOf('::'))
    $secondsOf[$className] += [double] $row.Seconds
}

$classes = [string[]] @($secondsOf.Keys | Where-Object { $secondsOf[$_] -ge $MinSeconds })

if ($classes.Count -eq 0) {
    throw "No class in $($ResultsCsv -join ', ') takes $MinSeconds seconds."
}

[Array]::Sort($classes, [StringComparer]::Ordinal)

$path = Join-Path $PSScriptRoot 'TestTimes.csv'

$classes | ForEach-Object {
    [pscustomobject]@{
        Class   = $_
        Seconds = $secondsOf[$_].ToString('0.0', [cultureinfo]::InvariantCulture)
    }
} | Export-Csv -Path $path -UseQuotes AsNeeded

Write-Host "$($classes.Count) classes written to $path"
