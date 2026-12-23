<#
.SYNOPSIS
    Computes or measures CassoLink's throughput on each emulated Apple and
    writes a column of specs/058-cassolink-heartbeat/throughput.md.

.DESCRIPTION
    A row of the table is a machine, transport, speed, and operation. Only the
    chosen column of the rows with a figure from this run is written: the other
    column, the other rows, and the text outside the table stay in the file.

    Casso's rows with the speed "Guest time" come from the unit tests of
    CassoLinkGuestThroughputTests, which compute them from the Apple's cycles
    at 1 MHz. They take seconds, and are the same on each run and on any PC.

    With -Mame, the MAME rows are measured as well, in real time: each
    OnDemand_Throughput scenario of CassoLinkThroughputTests is run by itself,
    under a time limit. The unthrottled ones depend on the PC, so run them with
    the PC otherwise idle, on the same PC for both columns. They are skipped
    when MAME isn't installed.

.PARAMETER Column
    Before or After. After by default.

.PARAMETER Configuration
    The build to run. Release by default.

.PARAMETER Mame
    Measures the MAME rows as well.

.PARAMETER Tests
    A wildcard for the MAME scenarios to run, such as *_35_*. All by default.

.PARAMETER TimeoutMinutes
    The time limit of each scenario. One past it is stopped, by its process
    ID, and the figures it wrote are used.

.PARAMETER Build
    Builds first.

.PARAMETER FromLog
    Reads the figures from a log an earlier run wrote, and runs nothing.

.EXAMPLE
    scripts/LinkThroughput.ps1 -Build
    Builds, and writes the rows in guest time.

.EXAMPLE
    scripts/LinkThroughput.ps1 -Mame -Tests *_35_*
#>

[CmdletBinding()]
param (
    [ValidateSet ('Before', 'After')]
    [string] $Column = 'After',

    [ValidateSet ('Debug', 'Release')]
    [string] $Configuration = 'Release',

    [string] $Tests = '*',
    [int]    $TimeoutMinutes = 30,
    [switch] $Mame,
    [switch] $Build,
    [string] $FromLog
)

$ErrorActionPreference = 'Stop'

$root       = Split-Path $PSScriptRoot
$table      = Join-Path $root 'specs/058-cassolink-heartbeat/throughput.md'
$source     = Join-Path $root 'ScenarioTests/CassoLinkThroughputTests.cpp'
$mamePath   = Join-Path $env:LOCALAPPDATA 'Programs\MAME\mame.exe'
$mameScript = Join-Path $PSScriptRoot 'EmuTargets/Mame.ps1'
$beginMark  = '<!-- throughput:begin -->'
$endMark    = '<!-- throughput:end -->'
$headings   = 'Machine', 'Transport', 'Speed', 'Operation', 'Before', 'After'

#  One scenario in a separate process, stopped with its children at the time
#  limit. Its output goes to a file beside the log.
function Invoke-Scenario ([string] $Name, [string] $Log)
{
    $output    = "$Log.$Name.txt"
    $arguments = @('-NoProfile', '-File', "`"$(Join-Path $PSScriptRoot 'RunTests.ps1')`"", '-Scenario', '-Serial', '-NormalPriority', '-Configuration', $Configuration, '-Filter', "Name=$Name")
    $process   = Start-Process pwsh -ArgumentList $arguments -WorkingDirectory $root -WindowStyle Hidden -PassThru -RedirectStandardOutput $output
    $finished  = $process.WaitForExit($TimeoutMinutes * 60 * 1000)

    if (-not $finished)
    {
        taskkill /T /F /PID $process.Id | Out-Null
    }

    & $mameScript -Target IIgsModem -Stop

    $outcome = -not $finished ? "stopped after $TimeoutMinutes minutes" : $process.ExitCode -eq 0 ? 'passed' : "failed; see $output"
    Write-Host "$Name`: $outcome"
}

#  The unit tests' figures, added to the log. Each is on a line of their output.
#  CASSO_LINK_THROUGHPUT_FULL has them move enough of a disk for the table; without
#  it each moves a short sample.
function Add-GuestFigures ([string] $Log)
{
    $env:CASSO_LINK_THROUGHPUT_FULL = '1'

    try
    {
        $output = & (Join-Path $PSScriptRoot 'RunTests.ps1') -Serial -Configuration $Configuration -Filter CassoLinkGuestThroughputTests | Out-String -Stream
    }
    finally
    {
        Remove-Item Env:CASSO_LINK_THROUGHPUT_FULL
    }

    $lines  = $output | ForEach-Object { $_.Trim() } | Where-Object { $_ -like 'THROUGHPUT|*' } | Select-Object -Unique

    if ($LASTEXITCODE -ne 0 -or -not $lines)
    {
        throw "The unit tests failed:`n$($output -join "`n")"
    }

    Add-Content $Log $lines
}

#  A log line's fields as a table row's key and its cell. A rate in guest time is
#  from a part of the disk, so its cell has no time.
function ConvertFrom-Figure ([string] $Line)
{
    $fields = $Line.Split('|')
    $trace  = $fields[7]
    $cell   = $fields[6]

    if ($trace -match '\(([\d.]+) KB/s\), \d+ bytes from it \(([\d.]+) KB/s\), ([\d.]+) s(?:, line busy ([\d.]+)%)?')
    {
        $cell  = "$($Matches[1]) to, $($Matches[2]) from"
        $cell += $Matches[4] ? ", $([Math]::Round([double] $Matches[4]))% busy" : ''
        $cell += $fields[3] -ne 'Guest time' ? ", $([Math]::Round([double] $Matches[3], 1)) s" : ''
        $cell += $fields[6] -ne 'ok' ? ('; ' + $fields[6].Replace(' )', ')')) : ''
    }

    [pscustomobject] @{ Key = $fields[1..4] -join '|'; Cell = $cell }
}

#  The table's rows by key, in the file's order.
function Read-Rows ([string[]] $Lines)
{
    $rows = [ordered] @{}

    foreach ($line in $Lines | Where-Object { $_ -match '^\|' } | Select-Object -Skip 2)
    {
        $cells = $line.Trim('|').Split('|').Trim()
        $rows[($cells[0..3] -join '|')] = @{ Before = $cells[4]; After = $cells[5] }
    }

    return $rows
}

function Format-Rows ($Rows)
{
    $lines  = @("| $($headings -join ' | ') |", "|$('---|' * $headings.Count)")
    $lines += foreach ($key in $Rows.Keys)
    {
        "| $($key.Split('|') -join ' | ') | $($Rows[$key].Before) | $($Rows[$key].After) |"
    }

    return $lines
}

if ($Build)
{
    & (Join-Path $PSScriptRoot 'Build.ps1') -Configuration $Configuration

    if ($LASTEXITCODE -ne 0)
    {
        throw 'The build failed.'
    }
}

$log = $FromLog

if (-not $FromLog)
{
    $folder    = Join-Path $env:TEMP 'CassoLinkThroughput'
    $log       = Join-Path $folder "$($Column.ToLower())-$(Get-Date -Format 'yyyyMMdd-HHmmss').log"
    $scenarios = [regex]::Matches((Get-Content $source -Raw), 'TEST_METHOD \((OnDemand_Throughput_\w+)\)') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $Mame -and $_ -like $Tests }

    New-Item -ItemType Directory -Force $folder | Out-Null
    Add-GuestFigures $log

    if ($scenarios -and -not (Test-Path $mamePath))
    {
        Write-Host "MAME isn't installed at $mamePath, so its rows aren't measured."
        $scenarios = @()
    }

    $env:CASSO_LINK_THROUGHPUT_LOG = $log

    try
    {
        foreach ($name in $scenarios)
        {
            Invoke-Scenario $name $log
        }
    }
    finally
    {
        Remove-Item Env:CASSO_LINK_THROUGHPUT_LOG
    }

    Write-Host "The figures are in $log."
}

if (-not (Test-Path $log))
{
    throw 'The log has no figures.'
}

$text  = (Test-Path $table) ? (Get-Content $table -Raw).Replace("`r`n", "`n") : "# CassoLink Throughput`n`n$beginMark`n$endMark`n"
$begin = $text.IndexOf($beginMark)
$end   = $text.IndexOf($endMark)

if ($begin -lt 0 -or $end -lt $begin)
{
    throw "$table has no $beginMark and $endMark lines around its table."
}

$rows = Read-Rows ($text.Substring($begin, $end - $begin).Split("`n"))

foreach ($line in Get-Content $log | Where-Object { $_ -like 'THROUGHPUT|*' })
{
    $figure = ConvertFrom-Figure $line

    if (-not $rows.Contains($figure.Key))
    {
        $rows[$figure.Key] = @{ Before = 'not measured'; After = 'not measured' }
    }

    $rows[$figure.Key][$Column] = $figure.Cell
}

$text = $text.Substring(0, $begin) + "$beginMark`n" + ((Format-Rows $rows) -join "`n") + "`n" + $text.Substring($end)
Set-Content $table $text -NoNewline
Write-Host "Wrote the $Column column of $table."
