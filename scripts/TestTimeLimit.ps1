<#
.SYNOPSIS
    The time limit on one unit test.

.DESCRIPTION
    Dot-source this file. RunTests.ps1 calls Test-UnitTestTimes after a Debug
    run of the unit suite. The tests listed in SlowUnitTests.txt took too long
    before the limit was added, and are exempt.
#>





#
#  The tests in a baseline file, one per line. Blank lines and lines that start
#  with # are skipped. A missing file is an error: without it, every slow test
#  would fail the run.
#
function Get-SlowTestBaseline {
    param([string]$Path)

    if (-not (Test-Path -LiteralPath $Path)) {
        throw "Slow test list not found: $Path"
    }

    $tests = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)

    foreach ($line in (Get-Content -LiteralPath $Path)) {
        $test = $line.Trim()

        if ($test -and -not $test.StartsWith('#')) {
            $tests.Add($test) | Out-Null
        }
    }

    return ,$tests
}





#
#  Splits the results over the limit into Offenders, which fail the run, and
#  Debt, which are on the baseline. Each result has a Test and its Seconds, and
#  both lists are slowest first.
#
function Get-SlowTest {
    param([object[]]$Results, [System.Collections.Generic.HashSet[string]]$Baseline, [double]$MaxSeconds)

    $slow = @($Results | Where-Object { [double] $_.Seconds -gt $MaxSeconds } | Sort-Object { [double] $_.Seconds } -Descending)

    return [pscustomobject]@{
        Offenders = @($slow | Where-Object { -not $Baseline.Contains($_.Test) })
        Debt      = @($slow | Where-Object { $Baseline.Contains($_.Test) })
    }
}





#
#  Prints the tests over the limit. Returns false if any of them is not on the
#  baseline, or if there are no results to check.
#
function Test-UnitTestTimes {
    param([string]$ResultsCsv, [string]$BaselinePath, [double]$MaxSeconds)

    $results = @((Test-Path -LiteralPath $ResultsCsv) ? (Import-Csv -LiteralPath $ResultsCsv) : @())

    if ($results.Count -eq 0) {
        Write-Host ''
        Write-Host "No test times to check against the limit in $ResultsCsv." -ForegroundColor Red
        return $false
    }

    $baseline = Get-SlowTestBaseline $BaselinePath
    $slow     = Get-SlowTest -Results $results -Baseline $baseline -MaxSeconds $MaxSeconds

    if ($slow.Debt.Count -gt 0) {
        Write-Host ("Slow test debt: {0} of the {1} tests in {2} took over {3} s." -f $slow.Debt.Count, $baseline.Count, (Split-Path $BaselinePath -Leaf), $MaxSeconds) -ForegroundColor DarkGray
    }

    if ($slow.Offenders.Count -eq 0) {
        return $true
    }

    Write-Host ''
    Write-Host ("UNIT TESTS OVER THE {0} s LIMIT, so this run fails:" -f $MaxSeconds) -ForegroundColor Red

    foreach ($test in $slow.Offenders) {
        Write-Host ("  {0,8:N3} s  {1}" -f [double] $test.Seconds, $test.Test) -ForegroundColor Red
    }

    Write-Host 'Shorten each one, or move it to ScenarioTests/. See docs/testing.md.' -ForegroundColor Red
    return $false
}
