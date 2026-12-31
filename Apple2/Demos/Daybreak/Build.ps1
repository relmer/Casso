<#
.SYNOPSIS
    Builds daybreak.dsk and daybreak.dbg.

.DESCRIPTION
    A direct-boot disk with a picture that never stops moving, for trying the
    debugger. The source is assembled with -g, which writes daybreak.dbg beside
    daybreak.a65. The debugger finds the source from the debug file, so the two
    stay in this folder together. The disk goes up to Apple2\Demos, like every
    other demo disk.

    daybreak.inc is written by gen-daybreak-data.py, and is generated again
    when the generator is newer. That needs Python with Pillow.

.PARAMETER Force
    Rebuild even when the .dsk is newer than its sources.

.PARAMETER Configuration
    Which CassoCli build to use. Default: Release.
#>
[CmdletBinding()]
param(
    [switch]$Force,
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'

$here     = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here '..\..\..')).Path
$demoDir  = Join-Path $repoRoot 'Apple2\Demos'
$cli      = Join-Path $repoRoot "x64\$Configuration\CassoCli.exe"
$source   = Join-Path $here 'daybreak.a65'
$gen      = Join-Path $here 'gen-daybreak-data.py'
$inc      = Join-Path $here 'daybreak.inc'
$outBin   = Join-Path $here 'daybreak.bin'
$outDbg   = Join-Path $here 'daybreak.dbg'
$outDsk   = Join-Path $demoDir 'daybreak.dsk'

if (-not (Test-Path $cli))
{
    throw "CassoCli.exe not found at $cli. Run scripts/Build.ps1 first."
}

if ($Force -or -not (Test-Path $inc) -or
    (Get-Item $gen).LastWriteTimeUtc -gt (Get-Item $inc).LastWriteTimeUtc)
{
    Push-Location $here

    try
    {
        python $gen

        if ($LASTEXITCODE -ne 0)
        {
            throw "gen-daybreak-data.py failed with exit code $LASTEXITCODE."
        }
    }
    finally
    {
        Pop-Location
    }
}

$newest = (Get-Item $source, $inc | Measure-Object LastWriteTimeUtc -Maximum).Maximum

if (-not $Force -and (Test-Path $outDsk) -and (Test-Path $outDbg) -and
    $newest -le (Get-Item $outDsk).LastWriteTimeUtc)
{
    Write-Host "  up to date: daybreak.dsk"
    return
}

#  `disk create` refuses to overwrite, so clear the artifacts first.
Remove-Item $outBin, $outDbg, $outDsk -ErrorAction SilentlyContinue

#  CassoCli exits non-zero on warnings (an unused label) but still writes the
#  binary, so check for the files rather than the exit code.
Push-Location $here

try
{
    & $cli as65 daybreak.a65 -g -o daybreak.bin -q | Out-Null
}
finally
{
    Pop-Location
}

if (-not (Test-Path $outBin) -or -not (Test-Path $outDbg))
{
    throw "Assembly produced no output for daybreak.a65."
}

& $cli disk create $outDsk --boot $outBin --load 0x6000
if ($LASTEXITCODE -ne 0)
{
    throw "disk create failed ($LASTEXITCODE)."
}

Remove-Item $outBin
Write-Host "Wrote $outDsk and $outDbg"
