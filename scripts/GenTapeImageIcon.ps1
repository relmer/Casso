<#
.SYNOPSIS
    Draws Casso Explorer's icon for a tape recording (.wav .aif .mp3 .flac
    .ogg) and packs every size into one .ico.

.DESCRIPTION
    A compact cassette seen from the label side, matching the one in the 3D
    desk scene's cassette recorder (scripts/modelgen/cad_rq309ds.py): a dark
    shell with a screw in each corner, a cream paper label with a colored
    stripe, two writing lines and Casso's silhouette left of the hubs, where
    a cassette's maker puts its logo, two hub holes with white toothed hubs, the
    window between them with brown tape wound on the spools, and the tape
    across the open edge at the bottom.

    Positions are the model's millimeters, the cassette 99 x 62 mm, scaled to
    fill the icon's width. The shell and its border use the disk image
    icon's colors, so the two icons match. The label, stripe, window, hubs
    and tape use the model's.

    The silhouette is cut from Resources/Icons/Casso-0-silhouette.png, as the
    disk image icon's is, and drawn in that icon's color from BirdFrom px up.
    Below FullFrom px the teeth, screws and writing lines are too small to
    read, so the hubs become plain white dots and the label a cream band.

    THE OUTPUT IS CHECKED IN. CassoExplorer.rc embeds
    Resources/Icons/Casso-tape-image.ico as IDI_TAPE_IMAGE; run this after
    changing the design and commit what it writes.

.PARAMETER Out
    The .ico to write. Default: Resources/Icons/Casso-tape-image.ico.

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
$iconDir  = Join-Path $repoRoot 'Resources/Icons'

if ([string]::IsNullOrEmpty($Out))
{
    $Out = Join-Path $iconDir 'Casso-tape-image.ico'
}

Add-Type -AssemblyName System.Drawing

$sizes    = @(16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
$fullFrom = 40   # icon size in px from which the teeth, screws and lines are drawn

# The cassette in the model's millimeters, from its center, y up.
$mm = @{
    Width       = 99.0
    Height      = 62.0
    ShellRadius = 2.5
    Margin      = 1.5     # transparent margin each side of the shell
    LabelHalfW  = 44.0
    LabelBottom = -20.0
    LabelTop    = 27.0
    LabelRadius = 2.0
    StripeLow   = 18.0
    StripeHigh  = 22.0
    HubX        = 21.25
    HubY        = 3.0
    HoleRadius  = 6.6
    HubOuter    = 6.0
    HubInner    = 4.2
    PackRadius  = 15.0
    WindowHalfW = 12.0
    WindowHalfH = 5.5
    LineY       = @(-9.58, -17.33)
    LineHalfW   = 40.0
    LineHeight  = 0.35
    ScrewInset  = 4.0
    ScrewRadius = 1.3
    TapeHalfW   = 38.0
    TapeHeight  = 0.8
    BirdX       = -36.5   # the silhouette's center, on the label left of the left hub
    BirdY       = 7.0
    BirdHeight  = 15.0
}

$birdFrom = 32   # icon size in px from which the silhouette is drawn

function ConvertTo-Color ([double[]] $rgb)
{
    return [System.Drawing.Color]::FromArgb(255, [int] ($rgb[0] * 255), [int] ($rgb[1] * 255), [int] ($rgb[2] * 255))
}

$colors = @{
    Shell  = [System.Drawing.Color]::FromArgb(255, 38, 38, 42)
    Border = [System.Drawing.Color]::FromArgb(255, 70, 70, 78)
    Hole   = [System.Drawing.Color]::FromArgb(255, 18, 18, 20)
    Label  = ConvertTo-Color @(0.930, 0.900, 0.800)
    Stripe = ConvertTo-Color @(0.780, 0.270, 0.150)
    Line   = ConvertTo-Color @(0.550, 0.540, 0.500)
    Window = ConvertTo-Color @(0.420, 0.420, 0.400)
    Tape   = ConvertTo-Color @(0.300, 0.180, 0.100)
    Hub    = ConvertTo-Color @(0.920, 0.920, 0.910)
    Screw  = ConvertTo-Color @(0.760, 0.765, 0.770)
    Bird   = [System.Drawing.Color]::FromArgb(255, 22, 20, 26)   # the disk image icon's silhouette
}

# The cream silhouette of the dark-background logo turned into a dark bird on
# a transparent ground, cropped to the bird. Brightness 20 is clear and 230 is
# solid, as in the disk image icon.
Add-Type -TypeDefinition @'
public static class TapeIconBird
{
    public static byte[] Cut (byte[] bgra, int width, int height, byte r, byte g, byte b, out int left, out int top, out int cutW, out int cutH)
    {
        float[] cover = new float[width * height];
        int     right = 0;
        int     bottom = 0;

        left = width;
        top  = height;

        for (int i = 0; i < width * height; i++)
        {
            double level = (bgra[i * 4] + bgra[i * 4 + 1] + bgra[i * 4 + 2]) / 3.0;
            double c     = System.Math.Max (0.0, System.Math.Min (1.0, (level - 20.0) / 210.0));

            cover[i] = (float) (c * bgra[i * 4 + 3] / 255.0);

            if (cover[i] >= 0.5f)
            {
                left   = System.Math.Min (left, i % width);
                top    = System.Math.Min (top, i / width);
                right  = System.Math.Max (right, i % width + 1);
                bottom = System.Math.Max (bottom, i / width + 1);
            }
        }

        cutW = right - left;
        cutH = bottom - top;

        byte[] result = new byte[cutW * cutH * 4];

        for (int y = 0; y < cutH; y++)
        {
            for (int x = 0; x < cutW; x++)
            {
                int o = (y * cutW + x) * 4;

                result[o]     = b;
                result[o + 1] = g;
                result[o + 2] = r;
                result[o + 3] = (byte) System.Math.Round (255.0 * cover[(top + y) * width + left + x]);
            }
        }

        return result;
    }
}
'@

function New-BirdImage
{
    $source = New-Object System.Drawing.Bitmap (Join-Path $iconDir 'Casso-0-silhouette.png')
    $format = [System.Drawing.Imaging.PixelFormat]::Format32bppArgb
    $data   = $source.LockBits((New-Object System.Drawing.Rectangle(0, 0, $source.Width, $source.Height)), [System.Drawing.Imaging.ImageLockMode]::ReadOnly, $format)
    $bytes  = New-Object byte[] ($source.Width * $source.Height * 4)
    $left   = 0
    $top    = 0
    $cutW   = 0
    $cutH   = 0

    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $source.UnlockBits($data)

    $cut = [TapeIconBird]::Cut($bytes, $source.Width, $source.Height, $colors.Bird.R, $colors.Bird.G, $colors.Bird.B, [ref] $left, [ref] $top, [ref] $cutW, [ref] $cutH)
    $source.Dispose()

    if ($cutW -le 0 -or $cutH -le 0)
    {
        throw "No silhouette found in Casso-0-silhouette.png"
    }

    $bird = New-Object System.Drawing.Bitmap($cutW, $cutH, $format)
    $data = $bird.LockBits((New-Object System.Drawing.Rectangle(0, 0, $cutW, $cutH)), [System.Drawing.Imaging.ImageLockMode]::WriteOnly, $format)
    [System.Runtime.InteropServices.Marshal]::Copy($cut, 0, $data.Scan0, $cut.Length)
    $bird.UnlockBits($data)

    return ,$bird
}

$birdImage = New-BirdImage





# A rounded rectangle as a path, in pixels.
function New-RoundedPath
{
    param([float] $x, [float] $y, [float] $w, [float] $h, [float] $r)

    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d    = [Math]::Max(0.1, $r * 2)

    $path.AddArc($x,          $y,          $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y,          $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d,   0, 90)
    $path.AddArc($x,          $y + $h - $d, $d, $d,  90, 90)
    $path.CloseFigure()

    return ,$path
}





# Maps the model's millimeters to the icon's pixels: x from the left, y down.
function New-Frame
{
    param([int] $size)

    $scale = $size / ($mm.Width + 2 * $mm.Margin)

    return @{ Scale = $scale; CenterX = $size / 2.0; CenterY = $size / 2.0 }
}

function Get-Px  ($f, [double] $x) { return [float] ($f.CenterX + $x * $f.Scale) }
function Get-Py  ($f, [double] $y) { return [float] ($f.CenterY - $y * $f.Scale) }
function Get-Len ($f, [double] $v) { return [float] ($v * $f.Scale) }





# A rectangle in millimeters, from its left, right, bottom and top.
function Add-Box
{
    param($g, $f, $brush, [double] $x0, [double] $x1, [double] $y0, [double] $y1, [double] $r = 0)

    $x = Get-Px $f $x0
    $y = Get-Py $f $y1
    $w = Get-Len $f ($x1 - $x0)
    $h = Get-Len $f ($y1 - $y0)

    if ($r -gt 0)
    {
        $g.FillPath($brush, (New-RoundedPath $x $y $w $h (Get-Len $f $r)))
    }
    else
    {
        $g.FillRectangle($brush, $x, $y, $w, $h)
    }
}

function Add-Disc
{
    param($g, $f, $brush, [double] $cx, [double] $cy, [double] $r)

    $g.FillEllipse($brush, (Get-Px $f ($cx - $r)), (Get-Py $f ($cy + $r)), (Get-Len $f (2 * $r)), (Get-Len $f (2 * $r)))
}





# A hub: a white ring with six teeth pointing in, around the dark spindle hole.
function Add-Hub
{
    param($g, $f, [double] $cx, [double] $cy, [bool] $full)

    $white = New-Object System.Drawing.SolidBrush($colors.Hub)
    $dark  = New-Object System.Drawing.SolidBrush($colors.Hole)

    Add-Disc $g $f $white $cx $cy $mm.HubOuter

    if (-not $full)
    {
        return
    }

    Add-Disc $g $f $dark $cx $cy $mm.HubInner

    for ($k = 0; $k -lt 6; $k++)
    {
        $state = $g.Save()
        $g.TranslateTransform((Get-Px $f $cx), (Get-Py $f $cy))
        $g.RotateTransform(60 * $k)
        $g.FillRectangle($white, (Get-Len $f -0.6), (Get-Len $f -4.4), (Get-Len $f 1.2), (Get-Len $f 1.6))
        $g.Restore($state)
    }
}





function Add-Cassette
{
    param($g, [int] $size)

    $f      = New-Frame $size
    $full   = $size -ge $fullFrom
    $halfW  = $mm.Width / 2
    $halfH  = $mm.Height / 2
    $shell  = New-RoundedPath (Get-Px $f (-$halfW)) (Get-Py $f $halfH) (Get-Len $f $mm.Width) (Get-Len $f $mm.Height) (Get-Len $f $mm.ShellRadius)
    $border = [Math]::Max(1.0, (Get-Len $f 0.8))
    $tape   = New-Object System.Drawing.SolidBrush($colors.Tape)
    $window = New-Object System.Drawing.Drawing2D.GraphicsPath
    $state  = $null

    $g.FillPath((New-Object System.Drawing.SolidBrush($colors.Shell)), $shell)

    # The label, cut by the hub holes and the window, which are drawn over it.
    Add-Box $g $f (New-Object System.Drawing.SolidBrush($colors.Label)) (-$mm.LabelHalfW) $mm.LabelHalfW $mm.LabelBottom $mm.LabelTop $mm.LabelRadius
    Add-Box $g $f (New-Object System.Drawing.SolidBrush($colors.Stripe)) (-$mm.LabelHalfW) $mm.LabelHalfW $mm.StripeLow $mm.StripeHigh

    if ($full)
    {
        foreach ($y in $mm.LineY)
        {
            $low  = $y - $mm.LineHeight / 2
            $high = $low + [Math]::Max($mm.LineHeight, 1.0 / $f.Scale)
            Add-Box $g $f (New-Object System.Drawing.SolidBrush($colors.Line)) (-$mm.LineHalfW) $mm.LineHalfW $low $high
        }
    }

    # Casso's silhouette, where a cassette's maker puts its logo.
    if ($size -ge $birdFrom)
    {
        $birdH = Get-Len $f $mm.BirdHeight
        $birdW = $birdH * $birdImage.Width / $birdImage.Height
        $mode  = $g.InterpolationMode

        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($birdImage, (Get-Px $f $mm.BirdX) - $birdW / 2, (Get-Py $f $mm.BirdY) - $birdH / 2, $birdW, $birdH)
        $g.InterpolationMode = $mode
    }

    # The window, with the tape wound on each spool showing through it.
    $window = New-RoundedPath (Get-Px $f (-$mm.WindowHalfW)) (Get-Py $f ($mm.HubY + $mm.WindowHalfH)) (Get-Len $f (2 * $mm.WindowHalfW)) (Get-Len $f (2 * $mm.WindowHalfH)) (Get-Len $f 2.0)
    $g.FillPath((New-Object System.Drawing.SolidBrush($colors.Window)), $window)

    $state = $g.Save()
    $g.SetClip($window)

    foreach ($sx in @(-1, 1))
    {
        Add-Disc $g $f $tape ($sx * $mm.HubX) $mm.HubY $mm.PackRadius
    }

    $g.Restore($state)

    foreach ($sx in @(-1, 1))
    {
        Add-Disc $g $f (New-Object System.Drawing.SolidBrush($colors.Hole)) ($sx * $mm.HubX) $mm.HubY $mm.HoleRadius
        Add-Hub  $g $f ($sx * $mm.HubX) $mm.HubY $full
    }

    if ($full)
    {
        foreach ($corner in @(@(-1, -1), @(-1, 1), @(1, -1), @(1, 1)))
        {
            Add-Disc $g $f (New-Object System.Drawing.SolidBrush($colors.Screw)) ($corner[0] * ($halfW - $mm.ScrewInset)) ($corner[1] * ($halfH - $mm.ScrewInset)) $mm.ScrewRadius
        }
    }

    # The tape across the open edge, then the border over the shell's edge.
    Add-Box $g $f $tape (-$mm.TapeHalfW) $mm.TapeHalfW (-$halfH) (-$halfH + [Math]::Max($mm.TapeHeight, 1.0 / $f.Scale))
    $g.DrawPath((New-Object System.Drawing.Pen($colors.Border, $border)), $shell)
}





function New-TapeIcon
{
    param([int] $size)

    $bitmap = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g      = [System.Drawing.Graphics]::FromImage($bitmap)

    try
    {
        $g.SmoothingMode   = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
        $g.Clear([System.Drawing.Color]::Transparent)

        Add-Cassette $g $size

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
    param([int[]] $sizes, [object] $pngs, [string] $path)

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
            $writer.Write([byte] ($sizes[$i] % 256))
            $writer.Write([byte] ($sizes[$i] % 256))
            $writer.Write([byte] 0)
            $writer.Write([byte] 0)
            $writer.Write([uint16] 1)
            $writer.Write([uint16] 32)
            $writer.Write([uint32] $pngs[$i].Length)
            $writer.Write([uint32] $offset)

            $offset += $pngs[$i].Length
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
    param([int[]] $sizes, [object] $pngs, [string] $path)

    $width  = [int] (40 + ($sizes | Measure-Object -Sum).Sum + 24 * $sizes.Count)
    $sheet  = New-Object System.Drawing.Bitmap($width, 600)
    $g      = [System.Drawing.Graphics]::FromImage($sheet)

    try
    {
        $g.FillRectangle((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 25, 25, 25))), 0, 0, $width, 300)
        $g.FillRectangle([System.Drawing.Brushes]::White, 0, 300, $width, 300)

        foreach ($band in @(0, 300))
        {
            $x = 20

            for ($i = 0; $i -lt $sizes.Count; $i++)
            {
                $image = [System.Drawing.Image]::FromStream((New-Object System.IO.MemoryStream(, $pngs[$i])))
                $g.DrawImageUnscaled($image, $x, $band + 280 - $sizes[$i])
                $x += $sizes[$i] + 24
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
    $pngs.Add((New-TapeIcon $size))
}

Write-Ico $sizes $pngs $Out
Write-Host "Wrote $Out ($($sizes.Count) sizes)"

if (-not [string]::IsNullOrEmpty($Sheet))
{
    Write-Sheet $sizes $pngs $Sheet
    Write-Host "Wrote $Sheet"
}
