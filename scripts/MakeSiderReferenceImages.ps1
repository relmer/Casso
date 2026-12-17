<#
.SYNOPSIS
    Reproduces the two Sider reference drive images by running SiderWare's
    installer in MAME.

.DESCRIPTION
    The default image uses the installer's default partitions. The variant has
    no large DOS volumes, a 454-track CP/M volume D, 96-block ProDOS volumes and
    an 11,872-block Pascal unit 12. docs\file-formats\sider-layout.md, "How this
    was found", is the procedure this script automates.

    MAME runs an enhanced //e with the Sider 1 card in slot 7 and a blank CHD of
    612 cylinders, 4 heads and 32 sectors of 256 bytes, with no video and no
    sound, at full speed. The installer disk boots from slot 6 with C600G,
    since slot 7 boots first. Midway through, the installer prompts for the DOS
    3.3 support utilities disk. Its host adapter tests fail under MAME, so the
    script loads a patched copy: each listed BNE becomes two NOPs, after the
    script checks that the CMP is in front of it.

    The script types into MAME through SiderInstall.lua (in this folder), which
    writes the text screen to a file for the script to read. Every wait is
    bounded. MAME is ended through its process ID: a quit file makes it exit
    and, after 30 seconds without an exit, the process is stopped.
    -seconds_to_run is not a wall-clock limit, since it counts emulated
    seconds.

    With the CASSO_SIDER_LOG environment variable set to a file path,
    SiderInstall.lua writes every controller command of the install to that
    file, one line per command.

    scripts\FetchRoms.ps1 -Fixtures fetches the SiderWare disks and the card's
    ROM. The ROM is copied to MAME's roms\a2sider1 if it isn't there.

.PARAMETER MameDir
    The folder with mame.exe and chdman.exe. The default is
    %LOCALAPPDATA%\Programs\MAME.

.PARAMETER DiskDir
    The folder with SIDERWARE_INSTALLATION_UTILS.dsk and
    SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk. The default is
    ScenarioTests\Fixtures\Sider.

.PARAMETER OutputDir
    The folder that receives default.raw and variant.raw. The default is
    ScenarioTests\Fixtures\Sider.

.PARAMETER Image
    Default, Variant or Both. The default is Both.

.PARAMETER TimeoutMinutes
    The longest the install of one image may take. The default is 25.

.EXAMPLE
    scripts\MakeSiderReferenceImages.ps1 -Image Default
#>

[CmdletBinding()]
param (
    [string] $MameDir        = (Join-Path $env:LOCALAPPDATA 'Programs\MAME'),
    [string] $DiskDir        = (Join-Path $PSScriptRoot '..\ScenarioTests\Fixtures\Sider'),
    [string] $OutputDir      = (Join-Path $PSScriptRoot '..\ScenarioTests\Fixtures\Sider'),
    [ValidateSet ('Default', 'Variant', 'Both')]
    [string] $Image          = 'Both',
    [int]    $TimeoutMinutes = 25
)

$ErrorActionPreference = 'Stop'

$mame    = Join-Path $MameDir 'mame.exe'
$chdman  = Join-Path $MameDir 'chdman.exe'
$luaFile = Join-Path $PSScriptRoot 'EmuTargets\SiderInstall.lua'

#  Offsets in the DOS 3.3 support utilities disk of each CMP whose BNE is
#  replaced, and the CMP's immediate operand. Both copies of the code are listed.
$patches = @(
    @{ Offset = 0x0AC1E; Operand = 0x28 }, @{ Offset = 0x1761E; Operand = 0x28 },
    @{ Offset = 0x0ABDC; Operand = 0x20 }, @{ Offset = 0x0AC8D; Operand = 0x20 },
    @{ Offset = 0x175DC; Operand = 0x20 }, @{ Offset = 0x1768D; Operand = 0x20 },
    @{ Offset = 0x0AB62; Operand = 0xE8 }, @{ Offset = 0x17562; Operand = 0xE8 }
)

#  The keys that run the installer. Each step is the text to type, with \r for
#  Return, and the seconds to wait afterward. The variant steps edit the
#  partition sizes first.
$bootSteps    = @(@('C600G\r', 12), @('\r', 4), @('\r', 4), @('1\r', 5), @('2\r', 6))
$variantSteps = @(@('S', 3), @('\r', 3), @('\r', 3), @('S', 3), @('\r', 3), @('L', 3))
$installSteps = @(@('I', 5), @('Y\r', 20))


function Get-ScreenText ([string] $WorkDir)
{
    $path = Join-Path $WorkDir 'screen.txt'

    try
    {
        return [System.IO.File]::ReadAllText($path)
    }
    catch
    {
        return ''
    }
}


function Send-Keys ([string] $WorkDir, [string] $Keys, [int] $Seconds)
{
    $keyFile = Join-Path $WorkDir 'keys.txt'

    Set-Content -NoNewline -Path $keyFile -Value $Keys

    #  The Lua script deletes the file when it types the keys.
    for ($i = 0; $i -lt 60 -and (Test-Path $keyFile); $i++)
    {
        Start-Sleep -Seconds 1
    }

    if (Test-Path $keyFile)
    {
        throw "MAME did not take the keys '$Keys' within 60 seconds."
    }

    Start-Sleep -Seconds $Seconds
}


function Wait-ForScreen ([string] $WorkDir, [string] $Pattern, [int] $TimeoutSeconds, [int] $ProcessId)
{
    $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)

    while ([DateTime]::UtcNow -lt $deadline)
    {
        if ((Get-ScreenText $WorkDir) -match $Pattern)
        {
            return
        }

        if (-not (Get-Process -Id $ProcessId -ErrorAction SilentlyContinue))
        {
            throw "MAME exited while waiting for the screen text '$Pattern'."
        }

        Start-Sleep -Seconds 3
    }

    throw "The screen text '$Pattern' did not appear within $TimeoutSeconds seconds. Last screen:`n$(Get-ScreenText $WorkDir)"
}


function Stop-Mame ([System.Diagnostics.Process] $Process, [string] $WorkDir)
{
    if ($Process.HasExited)
    {
        return
    }

    Set-Content -NoNewline -Path (Join-Path $WorkDir 'quit.txt') -Value 'quit'

    if (-not $Process.WaitForExit(30000))
    {
        $Process.Kill()
        $Process.WaitForExit(30000) | Out-Null
    }
}


function New-PatchedSupportDisk ([string] $SourcePath, [string] $TargetPath)
{
    $bytes = [System.IO.File]::ReadAllBytes($SourcePath)

    foreach ($patch in $patches)
    {
        $at = $patch.Offset

        if ($at + 3 -ge $bytes.Length -or $bytes[$at] -ne 0xC9 -or $bytes[$at + 1] -ne $patch.Operand -or $bytes[$at + 2] -ne 0xD0)
        {
            throw ('{0} is not the disk this script patches: CMP #${1:X2} followed by BNE is not at offset ${2:X}.' -f $SourcePath, $patch.Operand, $at)
        }

        $bytes[$at + 2] = 0xEA
        $bytes[$at + 3] = 0xEA
    }

    [System.IO.File]::WriteAllBytes($TargetPath, $bytes)
}


function New-SiderImage ([string] $Name, [bool] $IsVariant, [string] $InstallerPath, [string] $PatchedPath, [string] $OutputPath)
{
    $workDir = Join-Path $env:TEMP "MakeSiderReferenceImages-$Name"
    $chd     = Join-Path $workDir 'sider.chd'

    Remove-Item $workDir -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force $workDir | Out-Null

    & $chdman createhd -f -o $chd -chs 612,4,32 -ss 256 -c none 2>&1 | Out-Null

    if ($LASTEXITCODE -ne 0)
    {
        throw "chdman createhd failed with exit code $LASTEXITCODE."
    }

    # The installer saves the drive's parameters on its disk, and a later run
    # skips the size question when they are there. Run from a copy.
    $installerCopy = Join-Path $workDir 'installer.dsk'

    Copy-Item $InstallerPath $installerCopy
    (Get-Item $installerCopy).IsReadOnly = $false

    $env:CASSO_SIDER_DIR = $workDir

    $arguments = @('apple2ee', '-rompath', "`"$(Join-Path $MameDir 'roms')`"", '-sl4', '""', '-sl7', 'sider1',
                   '-hard', "`"$chd`"", '-flop1', "`"$installerCopy`"",
                   '-video', 'none', '-sound', 'none', '-nothrottle', '-skip_gameinfo',
                   '-autoboot_script', "`"$luaFile`"")
    $process   = Start-Process $mame -ArgumentList $arguments -WorkingDirectory $workDir -PassThru -WindowStyle Hidden `
                               -RedirectStandardError (Join-Path $workDir 'mame.err') -RedirectStandardOutput (Join-Path $workDir 'mame.out')

    Write-Host "  $Name : MAME process $($process.Id)"

    try
    {
        $started = Get-Date

        Wait-ForScreen $workDir '\S' 120 $process.Id
        Start-Sleep -Seconds 4

        $steps = $bootSteps

        if ($IsVariant)
        {
            $steps += $variantSteps
        }

        foreach ($step in ($steps + $installSteps))
        {
            Send-Keys $workDir $step[0] $step[1]
        }

        1..8 | ForEach-Object { Send-Keys $workDir '\r' 4 }

        Wait-ForScreen $workDir 'DOS 3\.3\s+SUPPORT UTILITY' 300 $process.Id
        Set-Content -NoNewline -Path (Join-Path $workDir 'swap.txt') -Value "floppydisk1 $PatchedPath"
        Start-Sleep -Seconds 2
        Send-Keys $workDir 'GO\r' 30

        #  The install ends at the prompt for the backup utility.
        Wait-ForScreen $workDir "INSERT THE 'BACKUP" ($TimeoutMinutes * 60) $process.Id

        Write-Host ("  {0} : install finished after {1:N1} minutes" -f $Name, ((Get-Date) - $started).TotalMinutes)
    }
    finally
    {
        Stop-Mame $process $workDir
    }

    & $chdman extracthd -f -i $chd -o $OutputPath 2>&1 | Out-Null

    if ($LASTEXITCODE -ne 0)
    {
        throw "chdman extracthd failed with exit code $LASTEXITCODE."
    }

    Write-Host "  $Name : $OutputPath ($((Get-Item $OutputPath).Length) bytes)"
    Remove-Item $workDir -Recurse -Force -ErrorAction SilentlyContinue
}


foreach ($tool in $mame, $chdman, $luaFile)
{
    if (-not (Test-Path $tool))
    {
        throw "$tool does not exist."
    }
}

$installer = Join-Path $DiskDir 'SIDERWARE_INSTALLATION_UTILS.dsk'
$support   = Join-Path $DiskDir 'SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk'

foreach ($disk in $installer, $support)
{
    if (-not (Test-Path $disk))
    {
        throw "$disk does not exist. Run scripts\FetchRoms.ps1 -Fixtures."
    }
}

$siderRom = Join-Path $MameDir 'roms\a2sider1\xebec-103684c-1986.bin'

if (-not (Test-Path $siderRom))
{
    $cassoRom = Join-Path $PSScriptRoot '..\CassoData\Devices\SiderCard\xebec-103684c.rom'

    if (-not (Test-Path $cassoRom))
    {
        throw "The Sider card's ROM isn't in MAME's roms\a2sider1 or in CassoData. Run scripts\FetchRoms.ps1."
    }

    New-Item -ItemType Directory -Force (Split-Path $siderRom) | Out-Null
    Copy-Item $cassoRom $siderRom
}

New-Item -ItemType Directory -Force $OutputDir | Out-Null

$installer = (Resolve-Path $installer).Path
$outputDir = (Resolve-Path $OutputDir).Path
$patched   = Join-Path $env:TEMP 'MakeSiderReferenceImages-support-patched.dsk'

New-PatchedSupportDisk (Resolve-Path $support).Path $patched

try
{
    if ($Image -in 'Default', 'Both')
    {
        New-SiderImage 'default' $false $installer $patched (Join-Path $outputDir 'default.raw')
    }

    if ($Image -in 'Variant', 'Both')
    {
        New-SiderImage 'variant' $true $installer $patched (Join-Path $outputDir 'variant.raw')
    }
}
finally
{
    Remove-Item $patched -Force -ErrorAction SilentlyContinue
    Remove-Item Env:\CASSO_SIDER_DIR -ErrorAction SilentlyContinue
}
