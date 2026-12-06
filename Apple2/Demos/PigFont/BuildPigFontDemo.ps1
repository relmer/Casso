<#
.SYNOPSIS
    Builds the Pigfont test disks with CassoCli.

.DESCRIPTION
    Assembles CharSetAsm.a65 and writes CharSetAsm.dsk, a direct-boot disk with
    no DOS. When a DOS 3.3 master image is available, also writes CharSet.dsk,
    a bootable DOS 3.3 disk whose HELLO program is CharSet.bas.

    The DOS 3.3 disk contains Apple's DOS, so it is built only on request and
    should not be committed. CharSetAsm.dsk contains only the assembled
    program.

    Both disks draw all 256 text screen codes. Run them with:

        Casso.exe --videorom <Pigfont.rom> --disk1 CharSetAsm.dsk

.PARAMETER CassoCli
    Path to CassoCli.exe. By default the script looks for x64\Release and then
    x64\Debug at the repository root.

.PARAMETER DosMaster
    Path to a DOS 3.3 master disk image. When given, or when
    Disks\Apple\dos33-master.dsk exists at the repository root, CharSet.dsk is
    built too.

.PARAMETER OutDir
    Folder for the disks and the assembled binary. Defaults to this folder.
#>

param (
    [string]$CassoCli,
    [string]$DosMaster,
    [string]$OutDir
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$repoRoot  = (& git -C $scriptDir rev-parse --show-toplevel 2>$null)

if (-not $repoRoot)
{
    $repoRoot = $scriptDir
}

if (-not $OutDir) { $OutDir = $scriptDir }


function Find-CassoCli
{
    foreach ($config in 'Release', 'Debug')
    {
        $candidate = Join-Path $repoRoot "x64\$config\CassoCli.exe"

        if (Test-Path -LiteralPath $candidate)
        {
            return $candidate
        }
    }

    throw 'CassoCli.exe not found. Build it, or pass -CassoCli <path>.'
}


function Invoke-CassoCli
{
    param ([string[]]$Arguments)

    & $CassoCli @Arguments

    if ($LASTEXITCODE -ne 0)
    {
        throw "CassoCli $($Arguments -join ' ') failed with exit code $LASTEXITCODE."
    }
}


if (-not $CassoCli)
{
    $CassoCli = Find-CassoCli
}

if (-not (Test-Path -LiteralPath $CassoCli))
{
    throw "CassoCli not found: $CassoCli"
}

New-Item -ItemType Directory -Force $OutDir | Out-Null

$source  = Join-Path $scriptDir 'CharSetAsm.a65'
$binary  = Join-Path $OutDir    'CharSetAsm.bin'
$asmDisk = Join-Path $OutDir    'CharSetAsm.dsk'

# Direct boot: the program loads and starts at $0900, with no DOS.
Invoke-CassoCli @('as65', $source, "-o$binary")

Remove-Item -LiteralPath $asmDisk -ErrorAction SilentlyContinue
Invoke-CassoCli @('disk', 'create', $asmDisk, '--boot', $binary, '--load', '$0900', '--exec', '$0900')

if (-not $DosMaster)
{
    $defaultMaster = Join-Path $repoRoot 'Disks\Apple\dos33-master.dsk'

    if (Test-Path -LiteralPath $defaultMaster)
    {
        $DosMaster = $defaultMaster
    }
}

if ($DosMaster)
{
    $basic   = Join-Path $scriptDir 'CharSet.bas'
    $dosDisk = Join-Path $OutDir    'CharSet.dsk'

    Remove-Item -LiteralPath $dosDisk -ErrorAction SilentlyContinue
    Invoke-CassoCli @('disk', 'create', $dosDisk, '--bootable', $DosMaster)
    Invoke-CassoCli @('disk', 'put', $dosDisk, $basic, '--as', 'HELLO', '--basic')
}
else
{
    Write-Host 'No DOS 3.3 master image found, so CharSet.dsk was not built. Pass -DosMaster <image> to build it.'
}

Write-Host "Done. Disks are in $OutDir"
