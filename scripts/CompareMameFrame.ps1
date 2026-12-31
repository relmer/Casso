<#
.SYNOPSIS
    Compares the picture an Apple /// disk draws in Casso with MAME's.

.DESCRIPTION
    Boots each disk headless in MAME and in Casso for the same number of
    emulated seconds, and compares the two frames dot by dot by color number.
    A run with a difference prints the first dots that differ and exits 1.

    MAME's picture is matched to the Apple ///'s color numbers by its palettes.
    The better match of the two is reported. MAME draws 80-column text in green
    and the mode is black and white in Apple's manuals, so a picture that
    is only green in MAME and only white in Casso is compared as white.

    Casso's frames come from the OnDemand_ tests in Apple3FrameTests, so
    ScenarioTests.dll has to be built. -MakeDisks writes a disk for each video
    mode first, and with no -Disk those are the disks compared. A disk whose
    picture moves, or has a cursor or flashing text, differs when the two
    machines aren't at the same frame.

.PARAMETER Disk
    The 5.25-inch disk images to compare, as .dsk or .woz files.
.PARAMETER Seconds
    Emulated seconds from power-on. Defaults to 20.
.PARAMETER MakeDisks
    Makes a Business BASIC disk for each video mode and compares those too.
.PARAMETER Out
    The folder for the disks and both sets of frames. Defaults to a new
    folder in the temp folder.

.EXAMPLE
    scripts\CompareMameFrame.ps1 -Disk Disks\Apple\sos-demo.dsk -Seconds 20
.EXAMPLE
    scripts\CompareMameFrame.ps1 -MakeDisks -Seconds 90
#>

param (
    [string[]] $Disk      = @(),
    [int]      $Seconds   = 20,
    [switch]   $MakeDisks,
    [string]   $Out       = (Join-Path ([IO.Path]::GetTempPath()) ('CassoFrames-' + [Guid]::NewGuid().ToString('N')))
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$width  = 560
$height = 192
$listed = 10

#  MAME's colors for each Apple /// color number. It has one palette for the
#  280-dot color mode and another for color text and the 140-dot mode, and the
#  two grays are the other way around in the second. The second palette was read
#  from the color text disk, whose program sets each line's colors by number.
$palettes = @(
    @('000000', 'DD0033', '000099', 'DD22DD', '007722', '555555', '2222FF', '66AAFF',
      '885500', 'FF6600', 'AAAAAA', 'FF9988', '11DD00', 'FFFF00', '44FF99', 'FFFFFF'),
    @('000000', '550055', '000099', 'DD22DD', '007722', 'AAAAAA', '2222FF', '66AAFF',
      '885500', 'FF6600', '555555', 'FF99FF', '11DD00', 'EEEE00', '44EEDD', 'FFFFFF'))

$white     = 15
$mameGreen = '11DD00'

if (-not $Disk -and -not $MakeDisks) {
    Write-Error 'A disk image, -MakeDisks or both is required'
}

New-Item -ItemType Directory -Path $Out -Force | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path

if (Get-ChildItem -LiteralPath $Out | Where-Object Extension -In '.dsk', '.woz') {
    Write-Error "$Out already has disk images in it"
}

foreach ($image in $Disk) {
    Copy-Item -LiteralPath $image -Destination (Join-Path $Out ([IO.Path]::GetFileName($image)))
}

$env:CASSO_FRAME_FOLDER  = $Out
$env:CASSO_FRAME_SECONDS = "$Seconds"

function Invoke-FrameTest ([string] $Name) {
    $log = Join-Path $Out "$Name.log"

    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'RunTests.ps1') -Scenario -Filter "FullyQualifiedName~$Name" *> $log

    if ($LASTEXITCODE -ne 0 -or -not (Select-String -LiteralPath $log -Pattern "Passed .*$Name" -Quiet)) {
        Get-Content -LiteralPath $log -Tail 30
        Write-Error "$Name failed"
    }
}

if ($MakeDisks) {
    Invoke-FrameTest 'OnDemand_WriteModeDisks'
}

$images = @(Get-ChildItem -LiteralPath $Out | Where-Object Extension -In '.dsk', '.woz' | Sort-Object Name)
$script = Join-Path $PSScriptRoot 'MameSnapshot.ps1'

#  MAME runs beside Casso, a few machines at a time.
$mame = $images | ForEach-Object -ThrottleLimit 4 -AsJob -Parallel {
    & $using:script -Machine apple3 -Disk $_.FullName -Seconds $using:Seconds -Out ([IO.Path]::ChangeExtension($_.FullName, '.png'))
}

Invoke-FrameTest 'OnDemand_WriteFrames'
$mame | Receive-Job -Wait -AutoRemoveJob | Out-Null

Add-Type -AssemblyName System.Drawing
$failed = 0

foreach ($image in $images) {
    $casso  = [IO.File]::ReadAllBytes([IO.Path]::ChangeExtension($image.FullName, '.idx'))
    $bitmap = [Drawing.Bitmap]::new([IO.Path]::ChangeExtension($image.FullName, '.png'))

    if ($bitmap.Width -ne $width -or $bitmap.Height -ne $height) {
        Write-Error "MAME's picture of $($image.Name) is $($bitmap.Width) by $($bitmap.Height)"
    }

    $data   = $bitmap.LockBits([Drawing.Rectangle]::new(0, 0, $width, $height), 'ReadOnly', 'Format32bppArgb')
    $pixels = [int[]]::new($width * $height)
    [Runtime.InteropServices.Marshal]::Copy($data.Scan0, $pixels, 0, $pixels.Length)
    $bitmap.UnlockBits($data)
    $bitmap.Dispose()

    $used   = @($pixels | Sort-Object -Unique | ForEach-Object { ($_ -band 0xFFFFFF).ToString('X6') } | Where-Object { $_ -ne '000000' })
    $inks   = @($casso | Sort-Object -Unique | Where-Object { $_ -ne 0 })
    $isMono = $used.Count -eq 1 -and $used[0] -eq $mameGreen -and $inks.Count -eq 1 -and $inks[0] -eq $white
    $drawn  = @($casso | Where-Object { $_ -ne 0 }).Count
    $best   = $null

    foreach ($palette in $palettes) {
        $numbers = @{}
        $bad     = [Collections.Generic.List[string]]::new()
        $count   = 0

        for ($number = 0; $number -lt $palette.Count; $number++) {
            $numbers[[Convert]::ToInt32($palette[$number], 16)] = $number
        }

        if ($isMono) {
            $numbers[[Convert]::ToInt32($mameGreen, 16)] = $white
        }

        for ($i = 0; $i -lt $pixels.Length; $i++) {
            $color = $pixels[$i] -band 0xFFFFFF
            $index = $numbers[$color]

            if ($null -eq $index -or $index -ne $casso[$i]) {
                $count++

                if ($bad.Count -lt $listed) {
                    $bad.Add("  ($($i % $width), $([Math]::Floor($i / $width))): Casso $($casso[$i]), MAME $index ($($color.ToString('X6')))")
                }
            }
        }

        if ($null -eq $best -or $count -lt $best.Count) {
            $best = @{ Count = $count; Bad = $bad }
        }
    }

    $note = $isMono ? ', MAME green compared as white' : ''

    Write-Host "$($image.BaseName): $($best.Count) of $($pixels.Length) dots differ, $drawn drawn$note"
    $best.Bad | ForEach-Object { Write-Host $_ }

    $failed += ($best.Count -gt 0) ? 1 : 0
}

Write-Host "Frames are in $Out"
exit ($failed -gt 0 ? 1 : 0)
