<#
.SYNOPSIS
    Draws the icon Casso Explorer shows for a Full Send reads file (.reads)
    and packs every size into one .ico.

.DESCRIPTION
    A disk platter in the style of Disk Inspector's: a dark disc with a thin
    lighter rim, a light hub with the spindle hole, and a few track segments
    in gray and blue between the hub and the rim. Sizes below
    32 px draw fewer segments so each one stays visible.

    THE OUTPUT IS CHECKED IN. CassoExplorer.rc embeds
    Resources/Icons/Casso-disk-reads.ico as IDI_DISK_READS; run this after
    changing the design and commit what it writes.

.PARAMETER Out
    The .ico to write. Default: Resources/Icons/Casso-disk-reads.ico.

.PARAMETER Sheet
    Optional preview PNG: every size at 1:1 on a dark and a light background.

.OUTPUTS
    One line per file written. Exit code 0 on success.
#>
param(
    [string] $Out   = "",
    [string] $Sheet = ""
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path $PSScriptRoot -Parent

if ([string]::IsNullOrEmpty($Out))
{
    $Out = Join-Path $repoRoot 'Resources/Icons/Casso-disk-reads.ico'
}

Add-Type -AssemblyName System.Drawing

$sizes = @(16, 20, 24, 32, 40, 48, 64, 96, 128, 256)

# Radii are fractions of the icon's edge.
$design = @{
    Disc      = 0.48
    Rim       = 0.035
    Hub       = 0.15
    Spindle   = 0.06
    DiscColor = [System.Drawing.Color]::FromArgb(255, 0x26, 0x2A, 0x31)
    RimColor  = [System.Drawing.Color]::FromArgb(255, 0x5A, 0x61, 0x6C)
    HubColor  = [System.Drawing.Color]::FromArgb(255, 0xC9, 0xCE, 0xD6)
    HoleColor = [System.Drawing.Color]::FromArgb(255, 0x26, 0x2A, 0x31)
    # Each segment: its track's middle radius, its width, its start angle and
    # sweep in degrees, and its color.
    Tracks    = @(
        @{ R = 0.41;  W = 0.03; A = 200; S = 80;  C = [System.Drawing.Color]::FromArgb(255, 0x3D, 0x9B, 0xF0) },
        @{ R = 0.41;  W = 0.03; A = 300; S = 60;  C = [System.Drawing.Color]::FromArgb(255, 0x9A, 0xA1, 0xAC) },
        @{ R = 0.41;  W = 0.03; A = 40;  S = 90;  C = [System.Drawing.Color]::FromArgb(255, 0x3D, 0x9B, 0xF0) },
        @{ R = 0.345; W = 0.03; A = 110; S = 90;  C = [System.Drawing.Color]::FromArgb(255, 0x9A, 0xA1, 0xAC) },
        @{ R = 0.345; W = 0.03; A = 230; S = 70;  C = [System.Drawing.Color]::FromArgb(255, 0x3D, 0x9B, 0xF0) },
        @{ R = 0.345; W = 0.03; A = 330; S = 60;  C = [System.Drawing.Color]::FromArgb(255, 0x9A, 0xA1, 0xAC) },
        @{ R = 0.28;  W = 0.03; A = 0;   S = 100; C = [System.Drawing.Color]::FromArgb(255, 0x3D, 0x9B, 0xF0) },
        @{ R = 0.28;  W = 0.03; A = 140; S = 80;  C = [System.Drawing.Color]::FromArgb(255, 0x9A, 0xA1, 0xAC) },
        @{ R = 0.28;  W = 0.03; A = 250; S = 70;  C = [System.Drawing.Color]::FromArgb(255, 0x3D, 0x9B, 0xF0) }
    )
}





function New-ReadsIcon
{
    param(
        [int] $size
    )

    $bitmap = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g      = [System.Drawing.Graphics]::FromImage($bitmap)

    try
    {
        $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $g.Clear([System.Drawing.Color]::Transparent)

        $c      = $size / 2.0
        $tracks = if ($size -lt 32) { @($design.Tracks[0], $design.Tracks[3], $design.Tracks[6]) } else { $design.Tracks }
        $minW   = if ($size -lt 32) { 1.5 } else { 1.0 }

        $fill = {
            param($radius, $color)

            $brush = New-Object System.Drawing.SolidBrush($color)
            $g.FillEllipse($brush, [float] ($c - $radius), [float] ($c - $radius), [float] (2 * $radius), [float] (2 * $radius))
            $brush.Dispose()
        }

        & $fill ($design.Disc * $size) $design.RimColor
        & $fill (($design.Disc - $design.Rim) * $size) $design.DiscColor

        foreach ($t in $tracks)
        {
            $w   = [Math]::Max($minW, $t.W * $size)
            $r   = $t.R * $size
            $pen = New-Object System.Drawing.Pen($t.C, [float] $w)
            $g.DrawArc($pen, [float] ($c - $r), [float] ($c - $r), [float] (2 * $r), [float] (2 * $r), [float] $t.A, [float] $t.S)
            $pen.Dispose()
        }

        & $fill ($design.Hub * $size) $design.HubColor
        & $fill ([Math]::Max(1.0, $design.Spindle * $size)) $design.HoleColor

        $stream = New-Object System.IO.MemoryStream
        $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
        return ,$stream.ToArray()
    }
    finally
    {
        $g.Dispose()
        $bitmap.Dispose()
    }
}





function Write-Ico
{
    param(
        [int[]]  $sizes,
        [object] $pngs,
        [string] $path
    )

    $stream = [System.IO.File]::Create($path)
    $writer = New-Object System.IO.BinaryWriter($stream)
    try
    {
        # ICONDIR: reserved, type 1 (icon), entry count.
        $writer.Write([uint16] 0)
        $writer.Write([uint16] 1)
        $writer.Write([uint16] $sizes.Count)

        $offset = 6 + 16 * $sizes.Count

        # ICONDIRENTRY per size; 256 is written as 0.
        for ($i = 0; $i -lt $sizes.Count; $i++)
        {
            $s = $sizes[$i]
            $d = $pngs[$i]

            $writer.Write([byte] ($s % 256))
            $writer.Write([byte] ($s % 256))
            $writer.Write([byte] 0)
            $writer.Write([byte] 0)
            $writer.Write([uint16] 1)
            $writer.Write([uint16] 32)
            $writer.Write([uint32] $d.Length)
            $writer.Write([uint32] $offset)

            $offset += $d.Length
        }

        foreach ($d in $pngs)
        {
            $writer.Write($d)
        }
    }
    finally
    {
        $writer.Close()
    }
}





function Write-Sheet
{
    param(
        [int[]]  $sizes,
        [object] $pngs,
        [string] $path
    )

    $gap    = 8
    $width  = [int] (($sizes | Measure-Object -Sum).Sum + $gap * ($sizes.Count + 1))
    $height = 2 * (256 + 2 * $gap)
    $sheet  = New-Object System.Drawing.Bitmap($width, $height)
    $g      = [System.Drawing.Graphics]::FromImage($sheet)

    try
    {
        $g.FillRectangle([System.Drawing.Brushes]::Black, 0, 0, $width, $height / 2)
        $g.FillRectangle([System.Drawing.Brushes]::White, 0, $height / 2, $width, $height / 2)

        foreach ($band in 0, 1)
        {
            $x = $gap

            for ($i = 0; $i -lt $sizes.Count; $i++)
            {
                $image = [System.Drawing.Image]::FromStream((New-Object System.IO.MemoryStream(,$pngs[$i])))
                $g.DrawImageUnscaled($image, $x, $band * $height / 2 + $gap)
                $image.Dispose()
                $x += $sizes[$i] + $gap
            }
        }

        $sheet.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally
    {
        $g.Dispose()
        $sheet.Dispose()
    }
}





$pngs = New-Object System.Collections.Generic.List[byte[]]

foreach ($size in $sizes)
{
    $pngs.Add((New-ReadsIcon $size))
}

Write-Ico $sizes $pngs $Out
Write-Host "Wrote $Out ($($sizes.Count) sizes)"

if (-not [string]::IsNullOrEmpty($Sheet))
{
    Write-Sheet $sizes $pngs $Sheet
    Write-Host "Wrote $Sheet"
}
