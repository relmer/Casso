<#
.SYNOPSIS
    The time limit on one unit test or machine test.

.DESCRIPTION
    Dot-source this file. RunTests.ps1 calls Test-UnitTestTimes after a Debug
    run of the unit and machine suites. The tests listed in SlowUnitTests.txt took too long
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
#  The limit for a result's test. DllLimits maps a test DLL to its limit, and a
#  DLL that isn't in it has the default, MaxSeconds.
#
function Get-TestLimit {
    param([object]$Result, [double]$MaxSeconds, [hashtable]$DllLimits)

    return ($Result.Dll -and $DllLimits.ContainsKey($Result.Dll)) ? [double] $DllLimits[$Result.Dll] : $MaxSeconds
}





#
#  Splits the passed tests over the limit into Offenders and Debt, which are on
#  the baseline. Each result has a Test, its Outcome and its Seconds, and both
#  lists are slowest first. A test that did not pass fails the run anyway.
#
function Get-SlowTest {
    param([object[]]$Results, [System.Collections.Generic.HashSet[string]]$Baseline, [double]$MaxSeconds, [hashtable]$DllLimits = @{})

    $slow = @($Results | Where-Object { $_.Outcome -eq 'Passed' -and [double] $_.Seconds -gt (Get-TestLimit $_ $MaxSeconds $DllLimits) } | Sort-Object { [double] $_.Seconds } -Descending)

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
    param([string]$ResultsCsv, [string]$BaselinePath, [double]$MaxSeconds, [hashtable]$DllLimits = @{}, [scriptblock]$RunAlone = $null, [int]$MaxRerun = 100)

    $maxFilterLength = 15000
    $results         = @((Test-Path -LiteralPath $ResultsCsv) ? (Import-Csv -LiteralPath $ResultsCsv) : @())

    if ($results.Count -eq 0) {
        Write-Host ''
        Write-Host "No test times to check against the limit in $ResultsCsv." -ForegroundColor Red
        return $false
    }

    $baseline  = Get-SlowTestBaseline $BaselinePath
    $slow      = Get-SlowTest -Results $results -Baseline $baseline -MaxSeconds $MaxSeconds -DllLimits $DllLimits
    $limits    = (@("$MaxSeconds s") + @($DllLimits.Keys | ForEach-Object { "$($DllLimits[$_]) s in $_" })) -join ', '
    $offenders = $slow.Offenders

    if ($slow.Debt.Count -gt 0) {
        Write-Host ("Slow test debt: {0} of the {1} tests in {2} took over the limit." -f $slow.Debt.Count, $baseline.Count, (Split-Path $BaselinePath -Leaf)) -ForegroundColor DarkGray
    }

    if ($offenders.Count -eq 0) {
        return $true
    }

    Write-Host ''

    if (-not $RunAlone) {
        Write-Host ("TESTS OVER THE LIMIT ({0}), so this run fails:" -f $limits) -ForegroundColor Red
        Write-SlowTest $offenders
        Write-Host 'Shorten each one. See docs/testing.md.' -ForegroundColor Red
        return $false
    }

    $filter = Get-ExactTestFilter @($offenders.Test)

    if ($offenders.Count -gt $MaxRerun -or $filter.Length -gt $maxFilterLength) {
        Write-Host ("{0} TESTS OVER THE LIMIT ({1}), too many to run again alone, so this run fails:" -f $offenders.Count, $limits) -ForegroundColor Red
        Write-SlowTest $offenders
        return $false
    }

    Write-Host ("Tests over the limit ({0}) in the sharded run: {1}. Running them again alone, in one process." -f $limits, $offenders.Count) -ForegroundColor Yellow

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

    $over = @($offenders | Where-Object { $aloneSeconds[$_.Test] -gt (Get-TestLimit $_ $MaxSeconds $DllLimits) })

    Write-Host ''
    Write-Host '   Sharded       Alone'

    foreach ($test in ($offenders | Sort-Object { $aloneSeconds[$_.Test] } -Descending)) {
        $isOver = $aloneSeconds[$test.Test] -gt (Get-TestLimit $test $MaxSeconds $DllLimits)
        Write-Host ("  {0,8:N3} s  {1,8:N3} s  {2}  {3}" -f [double] $test.Seconds, $aloneSeconds[$test.Test], ($isOver ? 'OVER' : 'ok  '), $test.Test) -ForegroundColor ($isOver ? 'Red' : 'DarkGray')
    }

    if ($over.Count -eq 0) {
        Write-Host 'Every one is within its limit alone, so the time limit passes.'
        return $true
    }

    Write-Host ''
    Write-Host ("TESTS OVER THE LIMIT ALONE ({0}): {1}, so this run fails." -f $limits, $over.Count) -ForegroundColor Red
    Write-Host 'Shorten each one. See docs/testing.md.' -ForegroundColor Red
    return $false
}
