<#
.SYNOPSIS
    Finds the tests that failed because memory ran out.

.DESCRIPTION
    Dot-source this file. vstest reports a failed allocation as "Unhandled C++
    Exception", the same as any other exception, and only the stack trace has
    the cause. When the PC runs out of memory, any test that is running can fail
    this way.

    RunJob.ps1 looks for the first line Write-TestMemoryFailures prints, and
    runs the job again on the build machine.
#>

$kTestMemoryFailure = 'OUT OF MEMORY:'





#
#  Returns the failed tests in a vstest log whose stack trace starts in a failed
#  allocation.
#
function Get-TestMemoryFailures {
    param([string[]]$Log)

    $test  = ''
    $tests = @()

    foreach ($line in $Log) {
        if ($line -match '^\s*(Passed|Failed|Skipped)\s+(\S+)') {
            $test = $Matches[1] -eq 'Failed' ? $Matches[2] : ''
        }
        elseif ($test -and $line -match '__scrt_throw_std_bad_alloc') {
            $tests += $test
            $test   = ''
        }
    }

    return $tests
}





function Write-TestMemoryFailures {
    param([string[]]$Tests)

    if ($Tests.Count -eq 0) {
        return
    }

    Write-Host ''
    Write-Host "$kTestMemoryFailure a memory allocation failed in these tests. Either the PC ran out of memory, or the allocation was too large:" -ForegroundColor Red
    $Tests | Sort-Object -Unique | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
}