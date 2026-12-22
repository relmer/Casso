<#
.SYNOPSIS
    Starts or stops one of CassoLink's MAME targets on Windows: a IIgs on its
    modem port, a IIgs with a Super Serial Card, a //c Plus, a //e with the 3.5-inch
    disk controller card, a //e with a Sider hard disk, or an Apple ///.

.DESCRIPTION
    MAME is the one in %LOCALAPPDATA%\Programs\MAME, with the ROM sets in its
    roms folder. Each target has its serial port on a TCP socket at -Port:

      IIgsModem  apple2gs, the modem port connecting to a listening Wi-Fi
                 modem connection, which the universal disk dials.
      IIgsSsc    apple2gs with a Super Serial Card in slot 7, which the IIgs
                 has set to "Your card" by default. The card's socket listens,
                 since no modem answers a dial, and Casso connects to it with a
                 TCP connection once the universal disk waits. The card's ROM,
                 341-0065-A, is copied to MAME's roms\a2ssc from Casso's data
                 folder if it isn't there; scripts\FetchRoms.ps1 fetches it.
      IIcPlus    apple2cp, the modem port's socket listening as the IIgsSsc
                 target's does. Disk 2 is in the internal 3.5-inch drive, as
                 an 800K block device; the universal disk boots from the
                 external 5.25-inch drive, since a ProDOS volume with no PRODOS
                 file is passed over. MAME's //c with ROM 4 and the UniDisk
                 3.5 //c have no 3.5-inch drive, so they aren't targets.
      IIeSuperDrive
                 apple2ee with a Super Serial Card in slot 2, its socket
                 listening as the IIgsSsc target's does, and the Apple II
                 3.5" Disk Controller Card in slot 7, which the //e boots
                 first. The card's drives are flop3 and flop4.
      IIeSider   apple2ee with a Super Serial Card in slot 2, its socket
                 listening as the IIgsSsc target's does, and the Sider 1
                 card in slot 7, which the //e boots first. The card's ROM is
                 the Multi-OS ROM, 103684C. Disk1 and Disk2 are optional and
                 are in the slot 6 drives, so a test can boot a floppy with
                 C600G. -HardImage supplies the hard disk and -ExtractHard
                 copies it back out. The ROM, xebec-103684c.rom, is copied to
                 MAME's roms\a2sider1 from Casso's data folder if it isn't
                 there; scripts\FetchRoms.ps1 fetches it. The serial link
                 runs at 115,200 baud: MAME reads its configuration from
                 %TEMP%\CassoEmuTargets\cfg-IIeSider, which sets the null
                 modem's speed, so MAME's cfg folder isn't changed.
      AppleIII   apple3, the serial port connecting to a listening Wi-Fi modem
                 connection.

    MAME runs until it is stopped, for an hour at most, and this script waits
    for it. The process ID is written to %TEMP%\CassoEmuTargets, so -Stop ends
    the MAME this script started and no other.

    CassoLinkIIgsTests starts and stops the IIgs targets through this script,
    and CassoLinkBlockEmulatorTests the //c Plus.

.PARAMETER Target
    IIgsModem, IIgsSsc, IIcPlus, IIeSuperDrive, IIeSider or AppleIII.

.PARAMETER Disk1
    The disk image for drive 1.

.PARAMETER Disk2
    The disk image for drive 2.

.PARAMETER Port
    The TCP port.

.PARAMETER Disks35
    Disk1 and Disk2 are in the two 3.5-inch drives, and the 5.25-inch drives
    are empty, so the machine boots from Disk1. For IIcPlus and the IIgs
    targets. IIeSuperDrive always has them in the 3.5-inch drives.

.PARAMETER Script
    A Lua file MAME runs at start, with -autoboot_script.

.PARAMETER Headless
    No window and no sound.

.PARAMETER Unthrottled
    MAME runs as fast as the PC allows, not at the machine's speed.

.PARAMETER Baud
    IIgsModem only. The speed of MAME's null modem: 9600, the default, 19200 or
    115200. MAME reads it from a configuration in
    %TEMP%\CassoEmuTargets\cfg-IIgsModem. At 115200, IIgsModem115200.lua is run
    unless -Script is given.

.PARAMETER Listen
    IIgsModem only. The modem port's socket listens, as the IIgsSsc target's
    does, for a universal disk with no dial command.

.PARAMETER HardImage
    IIeSider only. A raw Sider image: 20,054,016 bytes (612 cylinders) or
    10,027,008 bytes (306 cylinders), with 4 heads, 32 sectors a track and
    256-byte sectors. The script converts it to a CHD in %TEMP%\CassoEmuTargets
    with chdman and passes the CHD to MAME, so the raw file isn't written. Any
    other size is an error.

.PARAMETER ExtractHard
    IIeSider only. The path of a raw image to write from the CHD after MAME
    stops: either when the MAME this invocation started exits, or, with -Stop,
    after the MAME that -Stop ends has exited. Use it on one of the two
    invocations, not both.

.PARAMETER Stop
    Ends the MAME this script started for the target.

.EXAMPLE
    scripts\EmuTargets\Mame.ps1 -Target IIgsSsc -Disk1 universal.dsk -Disk2 data.dsk -Port 19802
#>

[CmdletBinding()]
param (
    [Parameter (Mandatory)]
    [ValidateSet ('IIgsModem', 'IIgsSsc', 'IIcPlus', 'IIeSuperDrive', 'IIeSider', 'AppleIII')]
    [string] $Target,
    [string] $Disk1,
    [string] $Disk2,
    [int]    $Port = 19802,
    [switch] $Disks35,
    [string] $Script,
    [switch] $Headless,
    [switch] $Unthrottled,
    [ValidateSet (9600, 19200, 115200)]
    [int]    $Baud = 9600,
    [switch] $Listen,
    [string] $HardImage,
    [string] $ExtractHard,
    [switch] $Stop
)

$ErrorActionPreference = 'Stop'

$mame    = Join-Path $env:LOCALAPPDATA 'Programs\MAME\mame.exe'
$chdman  = Join-Path (Split-Path $mame) 'chdman.exe'
$pidFile = Join-Path $env:TEMP "CassoEmuTargets\mame-$Target.pid"
$hardChd = Join-Path $env:TEMP "CassoEmuTargets\mame-$Target.chd"

#  The sizes of a 612-cylinder and a 306-cylinder Sider, each with 4 heads and
#  32 sectors of 256 bytes a track.
$siderSizes = @{ 20054016 = 612; 10027008 = 306 }

function Export-HardImage
{
    if (-not (Test-Path $hardChd))
    {
        throw "There is no hard disk CHD at $hardChd to extract."
    }

    & $chdman extracthd -f -i $hardChd -o $ExtractHard 2>&1 | Out-Null

    if ($LASTEXITCODE -ne 0)
    {
        throw "chdman extracthd failed with exit code $LASTEXITCODE."
    }
}

#  MAME's null modem runs at 9,600 baud unless the machine's configuration sets
#  another speed. The file is written again for each run, since MAME writes its
#  settings back when it exits.
function Add-NullModemConfig ([string] $System, [string] $Tag, [int] $Speed)
{
    $cfgFolder = Join-Path $env:TEMP "CassoEmuTargets\cfg-$Target"
    $value     = @{ 9600 = 7; 19200 = 9; 115200 = 13 }[$Speed]

    New-Item -ItemType Directory -Force $cfgFolder | Out-Null
    Set-Content (Join-Path $cfgFolder "$System.cfg") @"
<?xml version="1.0"?>
<mameconfig version="10">
    <system name="$System">
        <input>
            <port tag="$($Tag):RS232_TXBAUD" type="CONFIG" mask="255" defvalue="7" value="$value" />
            <port tag="$($Tag):RS232_RXBAUD" type="CONFIG" mask="255" defvalue="7" value="$value" />
        </input>
    </system>
</mameconfig>
"@

    $script:machine += @('-cfg_directory', "`"$cfgFolder`"")
}

if ($Stop)
{
    if (Test-Path $pidFile)
    {
        $id = [int] (Get-Content $pidFile)

        Get-Process -Id $id -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -eq 'mame' } | ForEach-Object {
            $_ | Stop-Process -Force
            $_.WaitForExit(30000) | Out-Null
        }

        Remove-Item $pidFile
    }

    if ($ExtractHard)
    {
        Export-HardImage
    }

    return
}

if (-not (Test-Path $mame))
{
    throw "MAME isn't installed at $mame."
}

if ($Target -ne 'IIeSider' -and (-not $Disk1 -or -not $Disk2))
{
    throw 'Give -Disk1 and -Disk2.'
}

if (($HardImage -or $ExtractHard) -and $Target -ne 'IIeSider')
{
    throw '-HardImage and -ExtractHard are for the IIeSider target.'
}

switch ($Target)
{
    'IIgsModem' { $machine = @('apple2gs', '-modem', 'null_modem', '-bitb', "socket.$($Listen ? '0.0.0.0' : '127.0.0.1'):$Port") }
    'IIgsSsc'   { $machine = @('apple2gs', '-sl7', 'ssc', '-sl7:ssc:rs232', 'null_modem', '-bitb', "socket.0.0.0.0:$Port") }
    'IIcPlus'   { $machine = @('apple2cp', '-modem', 'null_modem', '-bitb', "socket.0.0.0.0:$Port") }
    'IIeSuperDrive' { $machine = @('apple2ee', '-sl2', 'ssc', '-sl2:ssc:rs232', 'null_modem', '-bitb', "socket.0.0.0.0:$Port", '-sl7', 'superdrive') }
    'IIeSider'  { $machine = @('apple2ee', '-sl2', 'ssc', '-sl2:ssc:rs232', 'null_modem', '-bitb', "socket.0.0.0.0:$Port", '-sl7', 'sider1') }
    'AppleIII'  { $machine = @('apple3', '-rs232', 'null_modem', '-bitb', "socket.127.0.0.1:$Port") }
}

if ($Target -eq 'IIeSider')
{
    $siderRom = Join-Path (Split-Path $mame) 'roms\a2sider1\xebec-103684c-1986.bin'

    if (-not (Test-Path $siderRom))
    {
        $cassoRom = Join-Path $PSScriptRoot '..\..\CassoData\Devices\SiderCard\xebec-103684c.rom'

        if (-not (Test-Path $cassoRom))
        {
            throw "The Sider card's ROM isn't in MAME's roms\a2sider1 or in CassoData. Run scripts\FetchRoms.ps1."
        }

        New-Item -ItemType Directory -Force (Split-Path $siderRom) | Out-Null
        Copy-Item $cassoRom $siderRom
    }

    if ($HardImage)
    {
        $rawPath   = (Resolve-Path $HardImage).Path
        $rawLength = (Get-Item $rawPath).Length

        if (-not $siderSizes.ContainsKey([int] $rawLength))
        {
            throw "$rawPath is $rawLength bytes. A Sider image is 20054016 bytes (612 cylinders) or 10027008 bytes (306 cylinders)."
        }

        if (-not (Test-Path (Split-Path $hardChd)))
        {
            New-Item -ItemType Directory -Force (Split-Path $hardChd) | Out-Null
        }

        & $chdman createhd -f -i $rawPath -o $hardChd -chs "$($siderSizes[[int] $rawLength]),4,32" -ss 256 -c none 2>&1 | Out-Null

        if ($LASTEXITCODE -ne 0)
        {
            throw "chdman createhd failed with exit code $LASTEXITCODE."
        }

        $machine += @('-hard', "`"$hardChd`"")
    }

    Add-NullModemConfig 'apple2ee' ':sl2:ssc:rs232:null_modem' 115200
}

if ($Target -eq 'IIgsModem' -and $Baud -ne 9600)
{
    Add-NullModemConfig 'apple2gs' ':modem:null_modem' $Baud

    if ($Baud -eq 115200 -and -not $Script)
    {
        $Script = Join-Path $PSScriptRoot 'IIgsModem115200.lua'
    }
}

if ($Target -in 'IIgsSsc', 'IIeSuperDrive')
{
    $sscRom = Join-Path (Split-Path $mame) 'roms\a2ssc\341-0065-a.bin'

    if (-not (Test-Path $sscRom))
    {
        $cassoRom = Join-Path $PSScriptRoot '..\..\CassoData\Devices\SuperSerialCard\SSC.rom'

        if (-not (Test-Path $cassoRom))
        {
            throw "The Super Serial Card's ROM isn't in MAME's roms\a2ssc or in CassoData. Run scripts\FetchRoms.ps1."
        }

        New-Item -ItemType Directory -Force (Split-Path $sscRom) | Out-Null
        Copy-Item $cassoRom $sscRom
    }
}

$firstDrive  = ($Disks35 -or $Target -eq 'IIeSuperDrive') ? '-flop3' : '-flop1'
$secondDrive = ($Disks35 -or $Target -eq 'IIeSuperDrive') ? '-flop4' : ($Target -eq 'IIcPlus') ? '-flop3' : '-flop2'
$arguments   = $machine

if ($Disk1)
{
    $arguments += @($firstDrive, "`"$((Resolve-Path $Disk1).Path)`"")
}

if ($Disk2)
{
    $arguments += @($secondDrive, "`"$((Resolve-Path $Disk2).Path)`"")
}

# MAME looks for the first unused file name at each snapshot, and with thousands
# of files in its snap folder that stops the machine for seconds. Each run has an
# empty folder instead.
$snapFolder = Join-Path $env:TEMP "CassoEmuTargets\snap-$Target"

Remove-Item $snapFolder -Recurse -Force -ErrorAction SilentlyContinue
$arguments += @('-snapshot_directory', "`"$snapFolder`"")

# The limit is emulated time, which passes faster when unthrottled.
$arguments += @('-skip_gameinfo', '-seconds_to_run', ($Unthrottled ? '36000' : '3600'))

if ($Script)
{
    $arguments += @('-autoboot_script', "`"$((Resolve-Path $Script).Path)`"")
}

if ($Headless)
{
    $arguments += @('-video', 'none', '-sound', 'none')
}

if ($Unthrottled)
{
    $arguments += '-nothrottle'
}

New-Item -ItemType Directory -Force (Split-Path $pidFile) | Out-Null

$process = Start-Process $mame -ArgumentList $arguments -WorkingDirectory (Split-Path $mame) -PassThru -WindowStyle ($Headless ? 'Hidden' : 'Normal')

Set-Content $pidFile $process.Id
$process.WaitForExit()

if ($ExtractHard)
{
    Export-HardImage
}
