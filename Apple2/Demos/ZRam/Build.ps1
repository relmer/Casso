<#
.SYNOPSIS
    Builds every disk in this folder.

.DESCRIPTION
    zram-test measures the Z80 on an Applied Engineering Z-RAM in a //c: the
    $Cn page that starts it, and how fast it runs. zram-timing times single Z80
    instructions on the same board.

    The finished .dsk image goes up to Apple2\Demos, beside the other demo
    disks.

    Each build is skipped when the .dsk is already newer than its source.
    Pass -Force to rebuild regardless.

.PARAMETER Force
    Rebuild even when the source has not changed.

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
$rel      = 'ZRam'

$disks = @(
    @{ Src = 'zram-test.a65';   Script = 'BuildDirectBootDisk.ps1' }
    @{ Src = 'zram-timing.a65'; Script = 'BuildDirectBootDisk.ps1' }
)

foreach ($d in $disks)
{
    $src    = $d.Src
    $stem   = [IO.Path]::GetFileNameWithoutExtension($src)
    $target = Join-Path $demoDir "$stem.dsk"
    $source = Join-Path $here $src

    if (-not $Force -and (Test-Path $target) -and
        (Get-Item $source).LastWriteTimeUtc -le (Get-Item $target).LastWriteTimeUtc)
    {
        Write-Host "  up to date: $stem.dsk"
        continue
    }

    & (Join-Path $repoRoot "scripts\$($d.Script)") `
        -Source "$rel/$src" -Configuration $Configuration
}
