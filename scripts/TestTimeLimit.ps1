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
#  Splits the passed tests over the limit into Offenders and Debt, which are on
#  the baseline. Each result has a Test, its Outcome and its Seconds, and both
#  lists are slowest first. A test that did not pass fails the run anyway.
#
function Get-SlowTest {
    param([object[]]$Results, [System.Collections.Generic.HashSet[string]]$Baseline, [double]$MaxSeconds)

    $slow = @($Results | Where-Object { $_.Outcome -eq 'Passed' -and [double] $_.Seconds -gt $MaxSeconds } | Sort-Object { [double] $_.Seconds } -Descending)

    return [pscustomobject]@{
        Offenders = @($slow | Where-Object { -not $Baseline.Contains($_.Test) })
        Debt      = @($slow | Where-Object { $Baseline.Contains($_.Test) })
    }
}





#
#  A vstest filter that matches exactly these tests. The results have a dot
#  between a namespace and its class, and the filter needs :: there.
#
function Get-ExactTestFilter {
    param([string[]]$Tests)

    return ($Tests | ForEach-Object { 'FullyQualifiedName=' + $_.Replace('.', '::') }) -join '|'
}





function Write-SlowTest {
    param([object[]]$Tests)

    foreach ($test in $Tests) {
        Write-Host ("  {0,8:N3} s  {1}" -f [double] $test.Seconds, $test.Test) -ForegroundColor Red
    }
}





#
#  Prints the tests over the limit. Returns false if any of them is not on the
#  baseline, or if there are no results to check.
#
#  Load from other shards makes a test several times slower. For a sharded run,
#  RunAlone is a script block that gets a filter, runs those tests in one
#  process, and returns the path of the results, or an empty string if the run
#  failed. Only a test that is over the limit in that run counts.
#
#  A list longer than MaxRerun fails without a second run. Load alone has put
#  58 on it. The filter's length is limited too, because a Windows command line
#  can't be longer than 32,767 characters, and RunTestShards.ps1 adds a class
#  filter that can be as long as this one.
#
function Test-UnitTestTimes {
    param([string]$ResultsCsv, [string]$BaselinePath, [double]$MaxSeconds, [scriptblock]$RunAlone = $null, [int]$MaxRerun = 100)

    $maxFilterLength = 15000
    $results         = @((Test-Path -LiteralPath $ResultsCsv) ? (Import-Csv -LiteralPath $ResultsCsv) : @())

    if ($results.Count -eq 0) {
        Write-Host ''
        Write-Host "No test times to check against the limit in $ResultsCsv." -ForegroundColor Red
        return $false
    }

    $baseline  = Get-SlowTestBaseline $BaselinePath
    $slow      = Get-SlowTest -Results $results -Baseline $baseline -MaxSeconds $MaxSeconds
    $offenders = $slow.Offenders

    if ($slow.Debt.Count -gt 0) {
        Write-Host ("Slow test debt: {0} of the {1} tests in {2} took over {3} s." -f $slow.Debt.Count, $baseline.Count, (Split-Path $BaselinePath -Leaf), $MaxSeconds) -ForegroundColor DarkGray
    }

    if ($offenders.Count -eq 0) {
        return $true
    }

    Write-Host ''

    if (-not $RunAlone) {
        Write-Host ("UNIT TESTS OVER THE {0} s LIMIT, so this run fails:" -f $MaxSeconds) -ForegroundColor Red
        Write-SlowTest $offenders
        Write-Host 'Shorten each one, or move it to ScenarioTests/. See docs/testing.md.' -ForegroundColor Red
        return $false
    }

    $filter = Get-ExactTestFilter @($offenders.Test)

    if ($offenders.Count -gt $MaxRerun -or $filter.Length -gt $maxFilterLength) {
        Write-Host ("{0} UNIT TESTS OVER THE {1} s LIMIT, too many to run again alone, so this run fails:" -f $offenders.Count, $MaxSeconds) -ForegroundColor Red
        Write-SlowTest $offenders
        return $false
    }

    Write-Host ("Tests over the {0} s limit in the sharded run: {1}. Running them again alone, in one process." -f $MaxSeconds, $offenders.Count) -ForegroundColor Yellow

    $aloneCsv     = & $RunAlone $filter
    $aloneSeconds = @{}

    if ($aloneCsv) {
        foreach ($row in (Import-Csv -LiteralPath $aloneCsv)) {
            $aloneSeconds[$row.Test] = [double] $row.Seconds
        }
    }

    $unmeasured = @($offenders | Where-Object { -not $aloneSeconds.ContainsKey($_.Test) })

    if ($unmeasured.Count -gt 0) {
        Write-Host ''
        Write-Host 'THE SECOND RUN FAILED (see above), so this run fails. Tests with no second time:' -ForegroundColor Red
        Write-SlowTest $unmeasured
        return $false
    }

    $over = @($offenders | Where-Object { $aloneSeconds[$_.Test] -gt $MaxSeconds })

    Write-Host ''
    Write-Host '   Sharded       Alone'

    foreach ($test in ($offenders | Sort-Object { $aloneSeconds[$_.Test] } -Descending)) {
        $isOver = $aloneSeconds[$test.Test] -gt $MaxSeconds
        Write-Host ("  {0,8:N3} s  {1,8:N3} s  {2}  {3}" -f [double] $test.Seconds, $aloneSeconds[$test.Test], ($isOver ? 'OVER' : 'ok  '), $test.Test) -ForegroundColor ($isOver ? 'Red' : 'DarkGray')
    }

    if ($over.Count -eq 0) {
        Write-Host ("Every one takes {0} s or less alone, so the time limit passes." -f $MaxSeconds)
        return $true
    }

    Write-Host ''
    Write-Host ("UNIT TESTS OVER THE {0} s LIMIT ALONE: {1}, so this run fails." -f $MaxSeconds, $over.Count) -ForegroundColor Red
    Write-Host 'Shorten each one, or move it to ScenarioTests/. See docs/testing.md.' -ForegroundColor Red
    return $false
}
