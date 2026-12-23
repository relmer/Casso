<#
.SYNOPSIS
    Merges vstest TRX files into one CSV of every test's outcome and duration,
    and prints the slowest tests.

.DESCRIPTION
    RunTestShards.ps1 and RunTests.ps1 -Serial ask vstest for a TRX file per
    process. This reads them, writes one row per test (Shard, Dll, Test, Outcome,
    Seconds) to -OutputCsv, and prints the -Top slowest tests and each file's
    total. A TRX file that is missing or cannot be read fails the run, since
    a crashed test host writes none.

.PARAMETER TrxPath
    The TRX files, in shard order.

.PARAMETER OutputCsv
    Where the merged results go.

.PARAMETER Top
    How many of the slowest tests to print. Default: 10.
#>
param(
    [Parameter(Mandatory = $true)]
    [string[]]$TrxPath,

    [Parameter(Mandatory = $true)]
    [string]$OutputCsv,

    [int]$Top = 10
)

$ErrorActionPreference = 'Stop'

$rows    = [System.Collections.Generic.List[object]]::new()
$missing = @()

for ($i = 0; $i -lt $TrxPath.Count; $i++) {
    if (-not (Test-Path $TrxPath[$i])) {
        $missing += $TrxPath[$i]
        continue
    }

    try {
        $xml = [xml] (Get-Content $TrxPath[$i] -Raw)
    }
    catch {
        $missing += $TrxPath[$i]
        continue
    }

    $ns = [System.Xml.XmlNamespaceManager]::new($xml.NameTable)
    $ns.AddNamespace('t', 'http://microsoft.com/schemas/VisualStudio/TeamTest/2010')

    $classOf = @{}
    $dllOf   = @{}

    foreach ($definition in $xml.SelectNodes('//t:UnitTest', $ns)) {
        $method = $definition.SelectSingleNode('t:TestMethod', $ns)

        if ($method) {
            $classOf[$definition.id] = $method.className
            $dllOf[$definition.id]   = [System.IO.Path]::GetFileNameWithoutExtension($method.codeBase)
        }
    }

    foreach ($result in $xml.SelectNodes('//t:UnitTestResult', $ns)) {
        $seconds = 0.0

        if ($result.duration) {
            $seconds = [TimeSpan]::Parse($result.duration).TotalSeconds
        }

        $rows.Add([pscustomobject]@{
            Shard   = $i
            Dll     = $dllOf[$result.testId]
            Test    = $classOf[$result.testId] ? ($classOf[$result.testId] + '::' + $result.testName) : $result.testName
            Outcome = $result.outcome
            Seconds = [Math]::Round($seconds, 3)
        })
    }
}

New-Item -ItemType Directory -Force (Split-Path $OutputCsv -Parent) | Out-Null
$rows | Export-Csv -Path $OutputCsv -NoTypeInformation

$byOutcome = $rows | Group-Object Outcome | ForEach-Object { "{0} {1}" -f $_.Count, $_.Name }

Write-Host ("Results: {0} tests ({1}) in {2}" -f $rows.Count, ($byOutcome -join ', '), $OutputCsv)
Write-Host "Slowest tests:"

$rows | Sort-Object Seconds -Descending | Select-Object -First $Top | ForEach-Object {
    Write-Host ("  {0,8:N1} s  {1}  {2}" -f $_.Seconds, $_.Outcome, $_.Test)
}

Write-Host "Time by shard (sum of test durations):"

$rows | Group-Object Shard | Sort-Object { [int] $_.Name } | ForEach-Object {
    Write-Host ("  shard {0,2}: {1,7:N1} s over {2} tests" -f $_.Name, ($_.Group | Measure-Object Seconds -Sum).Sum, $_.Count)
}

if ($missing.Count -gt 0) {
    Write-Host 'No readable TRX file for:' -ForegroundColor Red
    $missing | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    exit 1
}

exit 0
