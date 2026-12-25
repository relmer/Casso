<#
.SYNOPSIS
    Builds bootable disks from other people's ca65 projects with CassoCli.

.DESCRIPTION
    Assembles and links programs from five public ca65 projects with
    `CassoCli ca65` and `CassoCli ld65`, and puts each one on a disk image
    that starts it. docs/ca65-samples.md lists the programs and their keys.

    The disks go to `Disks\ca65 samples` in the data folder, and the folder is
    added to the list the disk picker and Casso Explorer read, so the disks
    are in both the next time either one opens.

    The projects' files are never copied into the repository, and the disks
    must not be shared: two of the projects have no license, and some of the
    programs contain commercial material.

    None of the projects' Makefiles or scripts are run. An existing checkout
    is only read: every file this script writes is in the work folder, the
    disk folder, or the data folder's list of folders.

.PARAMETER Sample
    The programs to build, with wildcards. Default: all of them.

.PARAMETER List
    List the programs and stop.

.PARAMETER Clone
    Clone each project the chosen programs need that is not in the source
    folder. It gets the commit this script was written for, without history.
    DeskTop also needs cc65's include files, so it clones cc65 unless
    CC65_HOME or -Cc65Root is set.

.PARAMETER SourceRoot
    The folder with the projects, each in <owner>\<repository>. Default:
    Ca65Samples\src in the data folder.

.PARAMETER DataFolder
    Casso's data folder. Default: CASSO_PROFILE_DIR when it is set, or else
    CassoData in the repo root. An installed Casso uses %LOCALAPPDATA%\Casso.

.PARAMETER DiskFolder
    Where the disk images go. Default: Disks\ca65 samples in the data folder.

.PARAMETER Cc65Root
    The folder of an installed cc65. When it is given, each program is also
    built with cc65's ca65 and ld65, and the two must be the same.

.PARAMETER Configuration
    Which CassoCli build to use. Default: whichever is found, Debug first.

.EXAMPLE
    scripts/BuildCa65Samples.ps1 -Clone

.EXAMPLE
    scripts/BuildCa65Samples.ps1 -SourceRoot C:\repos -Sample DeskTop*, Plasma

.NOTES
    Exit codes: 0 = every disk was built, 1 = at least one was not
#>
[CmdletBinding()]
param (
    [string[]]$Sample = @('*'),

    [switch]$List,

    [switch]$Clone,

    [string]$SourceRoot,

    [string]$DataFolder,

    [string]$DiskFolder,

    [string]$Cc65Root,

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot

#  Each project, at the commit its programs were checked with.
$projects = @{
    dos33fsprogs = @{ Path = 'deater\dos33fsprogs'; Commit = '411cedab05f8f1cb42b99756ab60946b9931b28c' }
    adtpro       = @{ Path = 'ADTPro\adtpro';       Commit = '3580637b53fa6fba64cd0277bdf35404f6c5a4fa' }
    fs2          = @{ Path = 'a2stuff\fs2';         Commit = '447a620ea5cbe5f5f91e7e129b12c3d339653930' }
    a2d          = @{ Path = 'a2stuff\a2d';         Commit = '8a6e35fe452edafe9215b8db70618173c6e74c72' }
    msbasic      = @{ Path = 'mist64\msbasic';      Commit = '2a0bc2fe0db13f8cf1b5c40b1d5617263cdb9cb4' }
    cc65         = @{ Path = 'cc65\cc65';           Commit = '8d86ca7e7ed15300cc4bfaba61a40a3d00f3114d' }
}

#  A Dos33 program is one source file. DOS 3.3 starts it with BRUN from HELLO,
#  or Direct starts it with no DOS because it uses DOS's memory. The other
#  kinds each have a function below.
$samples = @(
    @{ Name = 'Mode7';         Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\mode7_demo';                      Source = 'mode7_demo.s';    Config = '../../linker_scripts/apple2_4000.inc';     Load = 0x4000; File = 'MODE7_DEMO'; Direct = $true }
    @{ Name = 'TomBombem';     Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'games\tb_6502';                         Source = 'tb_6502.s';       Config = './apple2_c00.inc';                         Load = 0x0C00; File = 'TB_6502' }
    @{ Name = 'StillAlive';    Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'music\still_alive';                     Source = 'still_alive.s';   Config = '../../linker_scripts/apple2_800.inc';      Load = 0x0800; File = 'STILL_ALIVE'; Data = 'SA.ED'; DataLoad = 0x3635; Setup = 'POKE 768,0: POKE 769,0' }
    @{ Name = 'RasterBars';    Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\kfest2018';                       Source = 'raster.s';        Config = '../../linker_scripts/apple2_2000.inc';     Load = 0x2000; File = 'RASTER' }
    @{ Name = 'Flying';        Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'games\tfv';                             Source = 'tfv_flying.s';    Config = '../../linker_scripts/apple2_2000.inc';     Load = 0x2000; File = 'TFV_FLYING' }
    @{ Name = 'FlyingDouble';  Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'graphics\dgr\dlowres_mode7';            Source = 'dlowres_mode7.s'; Config = './apple2_1000.inc';                        Load = 0x1000; File = 'DLOWRES_MODE7' }
    @{ Name = 'LoveDuck';      Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\lovebyte2023\loveduck_512';       Source = 'love_duck.s';     Config = '../../../linker_scripts/apple2_1000.inc';  Load = 0x1000; File = 'LOVE_DUCK' }
    @{ Name = 'Plasma';        Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\dni';                             Source = 'plasma.s';        Config = '../../linker_scripts/apple2_4000.inc';     Load = 0x4000; File = 'PLASMA' }
    @{ Name = 'AnotherMist';   Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\another_myst';                    Source = 'anothermist.s';   Config = '../../linker_scripts/apple2_1700.inc';     Load = 0x1700; File = 'ANOTHERMIST' }
    @{ Name = 'Fire';          Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\fire';                            Source = 'fire.s';          Config = '../../linker_scripts/apple2_1000.inc';     Load = 0x1000; File = 'FIRE' }
    @{ Name = 'Tree';          Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\xmas_2019';                       Source = 'tree.s';          Config = '../../linker_scripts/apple2_1000.inc';     Load = 0x1000; File = 'TREE' }
    @{ Name = 'DoubleModes';   Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'vaporlock\iie';                         Source = 'double.s';        Config = '../../linker_scripts/apple2_1000.inc';     Load = 0x1000; File = 'DOUBLE' }
    @{ Name = 'Portal';        Kind = 'Dos33';     Project = 'dos33fsprogs'; Folder = 'demos\lovebyte2024\dtv_1k';             Source = 'dont2.s';         Config = '../../../linker_scripts/apple2_c00.inc';   Load = 0x0C00; File = 'DONT2' }
    @{ Name = 'ADT';           Kind = 'Dos33';     Project = 'adtpro';       Folder = 'src\client\dos';                        Source = 'adt.s';           Config = $null;                                      Load = 0x0803; File = 'ADT' }
    @{ Name = 'FlightSim';     Kind = 'FlightSim'; Project = 'fs2';     Disks = @('Flight Simulator II.po') }
    @{ Name = 'DeskTop';       Kind = 'DeskTop';   Project = 'a2d';     Disks = @('Apple II DeskTop 800K.2mg', 'Apple II DeskTop 140K.po') }
    @{ Name = 'ApplesoftI';    Kind = 'Applesoft'; Project = 'msbasic'; Disks = @('Applesoft I.dsk') }
)

if ($List) {
    $samples | ForEach-Object {
        [pscustomobject]@{ Name    = $_.Name
                           Project = $projects[$_.Project].Path
                           Disk    = $_.ContainsKey('Disks') ? ($_.Disks -join ', ') : "$($_.File).dsk" }
    } | Format-Table -AutoSize
    exit 0
}

if (-not $DataFolder) {
    $DataFolder = $env:CASSO_PROFILE_DIR ? $env:CASSO_PROFILE_DIR : (Join-Path $repoRoot 'CassoData')
}

$DataFolder = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($DataFolder)
$SourceRoot = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($SourceRoot ? $SourceRoot : (Join-Path $DataFolder 'Ca65Samples\src'))
$DiskFolder = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($DiskFolder ? $DiskFolder : (Join-Path $DataFolder 'Disks\ca65 samples'))
$workRoot   = Join-Path $DataFolder 'Ca65Samples\build'

$configurations = $Configuration ? @($Configuration) : @('Debug', 'Release')
$cassoCli       = $configurations | ForEach-Object { Join-Path $repoRoot "x64\$_\CassoCli.exe" } |
                                    Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1

if (-not $cassoCli) {
    Write-Host 'CassoCli.exe not found. Run scripts/Build.ps1 first.' -ForegroundColor Red
    exit 1
}

if ($Cc65Root) {
    $Cc65Root      = (Resolve-Path -LiteralPath $Cc65Root).Path
    $env:CC65_HOME = $Cc65Root

    foreach ($tool in 'ca65.exe', 'ld65.exe') {
        if (-not (Test-Path -LiteralPath (Join-Path $Cc65Root "bin\$tool"))) {
            Write-Host "Not found: $(Join-Path $Cc65Root "bin\$tool")" -ForegroundColor Red
            exit 1
        }
    }
}

$chosen = @($samples | Where-Object { $entry = $_; $Sample | Where-Object { $entry.Name -like $_ } })

if ($chosen.Count -eq 0) {
    Write-Host "No program matches: $($Sample -join ', '). -List lists them." -ForegroundColor Red
    exit 1
}




#  Runs a program in a folder and returns its output. Any exit code that is not
#  in OkCodes is an error.
function Invoke-Tool {
    param ([string]$Tool, [string[]]$Arguments, [string]$Folder = $workRoot, [int[]]$OkCodes = @(0))

    Push-Location -LiteralPath $Folder

    try {
        $output = & $Tool @Arguments 2>&1 | ForEach-Object { "$_" }
        $code   = $LASTEXITCODE
    }
    finally {
        Pop-Location
    }

    if ($code -notin $OkCodes) {
        throw "$(Split-Path -Leaf $Tool) $($Arguments -join ' ')`nexit code $code`n$($output -join "`n")"
    }

    return $output
}




function Invoke-Disk {
    param ([string[]]$Arguments)

    Invoke-Tool -Tool $cassoCli -Arguments (@('disk') + $Arguments) | Out-Null
}




function Test-SameBytes {
    param ([string]$First, [string]$Second)

    return (Get-FileHash -LiteralPath $First).Hash -eq (Get-FileHash -LiteralPath $Second).Hash
}




function Get-Slice {
    param ([byte[]]$Bytes, [int]$Start, [int]$Count)

    $slice = [byte[]]::new($Count)
    [Array]::Copy($Bytes, $Start, $slice, 0, $Count)

    return , $slice
}




#  Assembles one source file and links it. With -Cc65Root, builds it again with
#  cc65's tools, from Cc65Folder when that is a different copy of the source,
#  and compares. CassoCli ca65 exits with 5 when it has only warnings.
function Build-Program {
    param (
        [string]$Folder,
        [string]$Source,
        [string]$Output,
        [string[]]$AssemblerArgs = @(),
        [string[]]$LinkerArgs    = @(),
        [string]$Cc65Folder      = $Folder
    )

    New-Item -ItemType Directory -Path (Split-Path -Parent $Output) -Force | Out-Null

    Invoke-Tool -Tool $cassoCli -Folder $Folder -OkCodes 0, 5 -Arguments (@('ca65') + $AssemblerArgs + @('-o', "$Output.o", $Source)) | Out-Null
    Invoke-Tool -Tool $cassoCli -Folder $Folder -OkCodes 0, 5 -Arguments (@('ld65') + $LinkerArgs + @('-o', $Output, "$Output.o")) | Out-Null

    if ($Cc65Root) {
        Invoke-Tool -Tool (Join-Path $Cc65Root 'bin\ca65.exe') -Folder $Cc65Folder -Arguments ($AssemblerArgs + @('-o', "$Output.cc65.o", $Source)) | Out-Null
        Invoke-Tool -Tool (Join-Path $Cc65Root 'bin\ld65.exe') -Folder $Cc65Folder -Arguments ($LinkerArgs + @('-o', "$Output.cc65", "$Output.cc65.o")) | Out-Null

        if (-not (Test-SameBytes $Output "$Output.cc65")) {
            throw "$Source is not the same as the program cc65 builds"
        }

        $script:compared++
    }
}




#  Returns the first image of a list that exists. The master disks are not in
#  the repository: Casso's disk picker downloads them to the data folder, and
#  FetchStockDisks.ps1 to Disks\Apple.
function Find-Master {
    param ([string]$What, [string[]]$Candidates)

    $found = $Candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1

    if (-not $found) {
        throw "There is no $What disk to copy the system from. Pick $What in Casso's disk picker to download it, or run scripts/FetchStockDisks.ps1."
    }

    return $found
}




function Find-Dos33Master {
    return Find-Master 'DOS 3.3' @((Join-Path $DataFolder 'Disks\DOS 3.3 System Master.dsk'),
                                   (Join-Path $repoRoot   'CassoData\Disks\DOS 3.3 System Master.dsk'),
                                   (Join-Path $repoRoot   'Disks\Apple\dos33-master.dsk'))
}




function Find-ProDosMaster {
    return Find-Master 'ProDOS' @((Join-Path $DataFolder 'Disks\ProDOS 2.4.3.po'),
                                  (Join-Path $DataFolder 'Disks\ProDOS Users Disk.dsk'),
                                  (Join-Path $repoRoot   'CassoData\Disks\ProDOS 2.4.3.po'),
                                  (Join-Path $repoRoot   'CassoData\Disks\ProDOS Users Disk.dsk'),
                                  (Join-Path $repoRoot   'Disks\Apple\prodos-users.dsk'))
}




function Build-Dos33 {
    param ([hashtable]$Entry, [string]$Source, [string]$Work)

    $folder  = Join-Path $Source $Entry.Folder
    $program = Join-Path $Work $Entry.File
    $image   = Join-Path $Work "$($Entry.File).dsk"
    $load    = '${0:X4}' -f $Entry.Load
    $target  = $Entry.Config ? @() : @('-t', 'none')
    $linker  = $Entry.Config ? @('-C', $Entry.Config) : $target

    Build-Program -Folder $folder -Source $Entry.Source -Output $program -AssemblerArgs $target -LinkerArgs $linker

    if ($Entry.ContainsKey('Direct')) {
        Invoke-Disk create, $image, '--boot', $program, '--load', $load
        return $image
    }

    $statements = @('HOME')

    if ($Entry.ContainsKey('Setup')) {
        $statements += $Entry.Setup
    }

    if ($Entry.ContainsKey('Data')) {
        $statements += 'PRINT CHR$(4);"BLOAD {0},A${1:X4}"' -f $Entry.Data, $Entry.DataLoad
    }

    $statements += "PRINT CHR`$(4);`"BRUN $($Entry.File)`""
    $hello       = Join-Path $Work 'hello.bas'
    $number      = 0
    Set-Content -LiteralPath $hello -Value ($statements | ForEach-Object { $number += 10; "$number $_" })

    Invoke-Disk create, $image, '--bootable', (Find-Dos33Master)
    Invoke-Disk put, $image, $program, '--as', $Entry.File, '--type', 'B', '--load', $load

    if ($Entry.ContainsKey('Data')) {
        Invoke-Disk put, $image, (Join-Path $folder $Entry.Data), '--as', $Entry.Data, '--type', 'B', '--load', ('${0:X4}' -f $Entry.DataLoad)
    }

    Invoke-Disk put, $image, $hello, '--as', 'HELLO', '--type', 'A', '--basic'
    Invoke-Disk boot, $image, 'HELLO'

    return $image
}




#  Applesoft I runs in RAM at $0800, where the direct-boot loader can't put it,
#  so a stub loads with it at $4000, moves it down, and starts it.
function Build-Applesoft {
    param ([hashtable]$Entry, [string]$Source, [string]$Work)

    $basic  = Join-Path $Work 'applesoft.bin'
    $labels = Join-Path $Work 'applesoft.lbl'
    $image  = Join-Path $Work $Entry.Disks[0]

    Build-Program -Folder $Source -Source 'msbasic.s' -Output $basic -AssemblerArgs '-D', 'applesoft' -LinkerArgs '-C', 'applesoft.cfg', '-Ln', $labels

    $start = Select-String -LiteralPath $labels -Pattern '^al ([0-9A-F]+) \.COLD_START$' | Select-Object -First 1

    if (-not $start) {
        throw 'The label file has no COLD_START'
    }

    Set-Content -LiteralPath (Join-Path $Work 'boot.s') -Value @"
SETNORM = `$FE84
INIT    = `$FB2F
HOME    = `$FC58
SETKBD  = `$FE89
SETVID  = `$FE93
START   = `$$($start.Matches[0].Groups[1].Value)

        .org    `$4000
        jsr     SETNORM
        jsr     INIT
        jsr     HOME
        jsr     SETKBD
        jsr     SETVID
        ldx     #>(basicend - basic + 255)
        ldy     #0
move:   lda     basic,y
        sta     `$0800,y
        iny
        bne     move
        inc     move+2
        inc     move+5
        dex
        bne     move
        jmp     START
basic:  .incbin "applesoft.bin"
basicend:
"@

    Build-Program -Folder $Work -Source 'boot.s' -Output (Join-Path $Work 'boot.bin') -LinkerArgs '-t', 'none', '-S', '$4000'
    Invoke-Disk create, $image, '--format', 'none', '--boot', (Join-Path $Work 'boot.bin'), '--load', '$4000'

    return $image
}




#  Replaces the literal bytes of an aPLib stream that is read from its end
#  toward its start, and leaves its matches alone. The replaced stream expands
#  to the new bytes only when they agree with the matches, which Refill
#  checks.
class LiteralRefiller {
    [byte[]] $Stream
    [int]    $Position
    [int]    $Tag
    [int]    $BitsLeft
    [byte[]] $Out
    [int]    $Count

    LiteralRefiller([byte[]] $stream, [int] $end) {
        $this.Stream   = $stream
        $this.Position = $end
    }

    [int] NextByte() {
        $this.Position--
        return $this.Stream[$this.Position]
    }

    [int] NextBit() {
        if ($this.BitsLeft -eq 0) {
            $this.Tag      = $this.NextByte()
            $this.BitsLeft = 8
        }

        $this.BitsLeft--
        return ($this.Tag -shr $this.BitsLeft) -band 1
    }

    [int] NextGamma() {
        $value = 1

        do {
            $value = $value * 2 + $this.NextBit()
        } while ($this.NextBit())

        return $value
    }

    [void] Add([int] $value) {
        if ($this.Count -ge $this.Out.Length) {
            throw 'The packed program expands to more bytes than the built one has'
        }

        $this.Out[$this.Count++] = $value
    }

    [void] Literal([byte[]] $plain) {
        $this.Position--
        $this.Stream[$this.Position] = $plain[$plain.Length - 1 - $this.Count]
        $this.Add($this.Stream[$this.Position])
    }

    [void] Match([int] $offset, [int] $length) {
        for ($i = 0; $i -lt $length; $i++) {
            $this.Add($this.Out[$this.Count - $offset])
        }
    }

    [void] Refill([byte[]] $plain) {
        $offset     = 0
        $afterMatch = 0
        $done       = $false

        $this.Out      = [byte[]]::new($plain.Length)
        $this.Count    = 0
        $this.BitsLeft = 0
        $this.Literal($plain)

        while (-not $done) {
            if (-not $this.NextBit()) {
                $this.Literal($plain)
                $afterMatch = 0
            }
            elseif (-not $this.NextBit()) {
                $high = $this.NextGamma()

                if ($afterMatch -eq 0 -and $high -eq 2) {
                    $this.Match($offset, $this.NextGamma())
                }
                else {
                    $offset = ($high - 3 + $afterMatch) * 256 + $this.NextByte()
                    $length = $this.NextGamma()
                    $length += [int]($offset -ge 32000) + [int]($offset -ge 1280) + 2 * [int]($offset -lt 128)
                    $this.Match($offset, $length)
                }

                $afterMatch = 1
            }
            elseif (-not $this.NextBit()) {
                $value = $this.NextByte()

                if ($value -lt 2) {
                    $done = $true
                }
                else {
                    $offset = $value -shr 1
                    $this.Match($offset, 2 + ($value -band 1))
                    $afterMatch = 1
                }
            }
            else {
                $near = 0

                for ($i = 0; $i -lt 4; $i++) {
                    $near = $near * 2 + $this.NextBit()
                }

                if ($near) {
                    $this.Match($near, 1)
                }
                else {
                    $this.Add(0)
                }

                $afterMatch = 0
            }
        }

        [Array]::Reverse($this.Out)

        if ($this.Count -ne $plain.Length -or -not [System.Linq.Enumerable]::SequenceEqual($this.Out, $plain)) {
            throw 'The packed program does not expand to the built one'
        }
    }
}




#  The project packs its program with acme and apultra. This replaces the
#  packed bytes in the program on the project's disk image instead, so it
#  needs neither. The scenery and ProDOS on the disk come from that image.
function Build-FlightSim {
    param ([hashtable]$Entry, [string]$Source, [string]$Work)

    $assembler = @('--target', 'apple2', '--list-bytes', '0')
    $linker    = @('--config', (Join-Path $Source 'src\asm.cfg'))
    $complete  = Join-Path $Work 'complete.bin'
    $loader    = Join-Path $Work 'loader.system.bin'
    $packed    = Join-Path $Work 'fs2.bin'
    $image     = Join-Path $Work $Entry.Disks[0]

    Build-Program -Folder $Source -Source 'src/complete.s'         -Output $complete -AssemblerArgs $assembler -LinkerArgs $linker
    Build-Program -Folder $Source -Source 'loader/loader.system.s' -Output $loader   -AssemblerArgs $assembler -LinkerArgs $linker

    $built  = [IO.File]::ReadAllBytes($complete)
    $chunks = [ordered]@{
        '1_4000-5fff' = [IO.File]::ReadAllBytes((Join-Path $Source 'res\loading_panel.bin'))
        '2_f600-fbff' = Get-Slice $built 0     1536
        '3_d300-f3ff' = Get-Slice $built 1536  8448
        '4_0200-25ff' = Get-Slice $built 9984  9216
        '5_6000-b3df' = Get-Slice $built 19200 21472
    }

    foreach ($name in $chunks.Keys) {
        $path = Join-Path $Work $name
        [IO.File]::WriteAllBytes($path, $chunks[$name])

        if (-not (Test-SameBytes $path (Join-Path $Source "orig\$name"))) {
            throw "The built $name is not the same as the original"
        }
    }

    Copy-Item -LiteralPath (Join-Path $Source 'orig\flight simulator 2 with scenery PRODOS (san inc pack).po') -Destination $image -Force
    (Get-Item -LiteralPath $image).IsReadOnly = $false
    Invoke-Disk get, $image, 'Fs2', '--out', $packed

    #  The packed data runs from the start of the loader's code to 8 bytes from
    #  the end, except that the last $2000 bytes of it are stored first, at
    #  offset $1B67. Put them back in order, replace the bytes, and redo it.
    $file  = [IO.File]::ReadAllBytes($packed)
    $head  = 0x1B67
    $moved = 0x2000
    $tail  = 8
    $rest  = $file.Length - $head - $moved - $tail
    $flat  = [byte[]]$file.Clone()

    [Array]::Copy($file, $head + $moved, $flat, $head, $rest)
    [Array]::Copy($file, $head, $flat, $head + $rest, $moved)

    $refiller = [LiteralRefiller]::new($flat, $flat.Length - $tail)

    foreach ($name in $chunks.Keys) {
        $refiller.Refill($chunks[$name])
    }

    [Array]::Copy($refiller.Stream, 0, $file, 0, $head)
    [Array]::Copy($refiller.Stream, $head, $file, $head + $moved, $rest)
    [Array]::Copy($refiller.Stream, $head + $rest, $file, $head, $moved)

    [IO.File]::WriteAllBytes($packed, $file)

    Invoke-Disk delete, $image, 'Fs2'
    Invoke-Disk put, $image, $packed, '--as', 'Fs2', '--type', 'BIN', '--load', '$2499'
    Invoke-Disk delete, $image, 'Loader.System'
    Invoke-Disk put, $image, $loader, '--as', 'Loader.System', '--type', 'SYS', '--load', '$2000'

    return $image
}




#  Rewrites a source file's 65816 code as .byte data, since CassoCli ca65 has
#  no 65816. The bytes are the ones cc65 assembles, which -Cc65Root checks.
function Convert-65816 {
    param ([string]$Path)

    $latin1 = [Text.Encoding]::Latin1
    $text   = [IO.File]::ReadAllText($Path, $latin1)

    if ($text -notmatch '(?im)^\s*\.(p816|setcpu\s*"65816")') {
        return
    }

    $lines  = $text -split "`r?`n"
    $active = $false
    $wide   = $false
    $long   = { param ($opcode, $address) ".byte `$$opcode, <($address), >($address), ^($address)" }

    for ($i = 0; $i -lt $lines.Count; $i++) {
        $code = ($lines[$i] -split ';')[0].Trim()
        $new  = $null

        switch -Regex ($code) {
            '^\.(p816|setcpu\s*"65816")$'                { $new = '.pc02'; $active = $true; $wide = $false; break }
            '^\.popcpu$'                                 { $active = $false; $wide = $false; break }
            { -not $active }                             { break }
            '^\.[ai]16$'                                 { $new = ''; $wide = $true; break }
            '^\.[ai]8$'                                  { $new = ''; break }
            '^xce$'                                      { $new = '.byte $FB'; break }
            '^phb$'                                      { $new = '.byte $8B'; break }
            '^plb$'                                      { $new = '.byte $AB'; break }
            '^rep\s+#(.+)$'                              { $new = ".byte `$C2, $($Matches[1])"; break }
            '^sep\s+#(.+)$'                              { $new = ".byte `$E2, $($Matches[1])"; break }
            '^jsl\s+(.+)$'                               { $new = & $long '22' $Matches[1]; break }
            '^sta\s+(\$[0-9A-F]{6})$'                    { $new = & $long '8F' $Matches[1]; break }
            '^mvn\s+#([^,]+),\s*#(.+)$'                  { $new = ".byte `$54, $($Matches[2]), $($Matches[1])"; break }
            '^copy8\s+(#[^,]+),\s*(SHR_SCREEN)$'         { $new = "lda $($Matches[1])`n        $(& $long '8F' $Matches[2])"; break }
            '^copy16\s+(NumBanks0?),\s*(memory)$'        { $from = $Matches[1]
                                                           $to   = $Matches[2]
                                                           $new  = "$(& $long 'AF' $from)`n        sta $to`n        $(& $long 'AF' "$from+1")`n        sta $to+1"
                                                           break }
            '^ld([axy])\s+#(.+)$'                        { if ($wide) {
                                                               $opcode = @{ a = 'A9'; x = 'A2'; y = 'A0' }[$Matches[1]]
                                                               $new    = ".byte `$$opcode`n        .word $($Matches[2])"
                                                           }
                                                           break }
        }

        if ($null -ne $new) {
            $lines[$i] = "        $new"
        }
    }

    [IO.File]::WriteAllText($Path, ($lines -join "`n"), $latin1)
}




#  Reads the project's tables of which character each language has in place of
#  an ASCII one, as { language = { Apple code = Unicode } }. '*' is for all.
function Read-CharacterTables {
    param ([string]$Path)

    $tables   = @{ '*' = @{}; 'en' = @{} }
    $language = ''
    $expand   = {
        param ($set)

        $codes = [System.Collections.Generic.List[int]]::new()
        $range = $false

        foreach ($match in [regex]::Matches($set, '\\x([0-9A-Fa-f]{2})|\\(.)|(.)')) {
            $code = $match.Groups[1].Success ? [Convert]::ToInt32($match.Groups[1].Value, 16) :
                    $match.Groups[2].Success ? [int][char]$match.Groups[2].Value : [int][char]$match.Groups[3].Value

            if ($match.Value -eq '-' -and $codes.Count -gt 0) {
                $range = $true
            }
            elseif ($range) {
                ($codes[-1] + 1)..$code | ForEach-Object { $codes.Add($_) }
                $range = $false
            }
            else {
                $codes.Add($code)
            }
        }

        return , $codes
    }

    foreach ($line in Get-Content -LiteralPath $Path -Encoding utf8) {
        if ($line -match "\`$lang eq '(\w+)'") {
            $language = $Matches[1]
            $tables[$language] ??= @{}
        }
        elseif ($line -match 'Unknown lang') {
            $language = '*'
        }

        if ($language -and $line -cmatch 'if \(\$decode\)\s*\{\s*tr/(.+?)/(.+?)/;') {
            $from = & $expand $Matches[1]
            $to   = & $expand $Matches[2]

            for ($i = 0; $i -lt $from.Count; $i++) {
                $tables[$language][$from[$i]] = $to[$i]
            }
        }
    }

    return $tables
}




#  Converts a font from the project's drawing of it to a DeskTop font file:
#  a type, the last character, the height, the width of each character, and
#  then a byte for each character of each row.
function Convert-Font {
    param ([string]$Path, [hashtable]$Tables, [string]$Language, [string]$Output)

    $lines  = Get-Content -LiteralPath $Path -Encoding utf8
    $height = [int]($lines[1] -split ' ')[1]
    $glyphs = @{}

    for ($i = 2; $i -lt $lines.Count -and $lines[$i].StartsWith('=='); $i += $height + 1) {
        $glyphs[[Convert]::ToInt32($lines[$i].Substring(5, 4), 16)] = @($lines[($i + 1)..($i + $height)] | ForEach-Object { $_.Trim() })
    }

    $rows = foreach ($code in 0..127) {
        $code = $Tables[$Language][$code] ?? $code
        $code = $Tables['*'][$code] ?? $code

        if (-not $glyphs.ContainsKey($code)) {
            throw ("The font {0} has no character U+{1:X4} for {2}" -f (Split-Path -Leaf $Path), $code, $Language)
        }

        , $glyphs[$code]
    }

    $bytes = [System.Collections.Generic.List[byte]]::new()
    $bytes.AddRange([byte[]]@(0, 127, $height))
    $rows | ForEach-Object { $bytes.Add($_[0].Length) }

    for ($y = 0; $y -lt $height; $y++) {
        foreach ($glyph in $rows) {
            $value = 0

            for ($x = 0; $x -lt $glyph[$y].Length; $x++) {
                if ($glyph[$y][$x] -eq '#') {
                    $value = $value -bor (1 -shl $x)
                }
            }

            $bytes.Add($value -band 255)
        }
    }

    [IO.File]::WriteAllBytes($Output, $bytes.ToArray())
}




#  Reads the files of a DeskTop disk from the project's packaging script, as
#  objects with the group, source, folder, name, and ProDOS type and aux type.
function Read-DeskTopManifest {
    param ([string]$Source)

    $names     = @{}
    $variables = @{}
    $loop      = @('')
    $files     = [System.Collections.Generic.List[object]]::new()

    foreach ($match in Select-String -LiteralPath (Join-Path $Source 'src\desk_acc\res\filenames.res.en') -Pattern '\.define res_filename_(\w+) "([^"]*)"') {
        $names[$match.Matches[0].Groups[1].Value] = $match.Matches[0].Groups[2].Value
    }

    $expand = { param ($text) [regex]::Replace($text, '\$(\w+)', { param ($match) $variables[$match.Groups[1].Value] }) }

    foreach ($line in Get-Content -LiteralPath (Join-Path $Source 'bin\manifest')) {
        $line = ($line -replace '\s#.*$', '').Trim()

        if ($line -match '^for line in') {
            foreach ($target in Get-Content -LiteralPath (Join-Path $Source 'src\desk_acc\TARGETS')) {
                $file, $folder, $group = ($target -replace '#.*$', '').Trim() -split '\s+'

                if (-not $file) {
                    continue
                }

                if ($folder -match '^(.*)/([^/]+)$') {
                    $last   = $Matches[2].ToLowerInvariant()
                    $folder = "$($Matches[1])/$($names[$last.Replace('.', '_')] ?? $last)"
                }

                $files.Add([pscustomobject]@{ Group = $group; Path = "out/$file.da"; Folder = $folder; Name = $names[$file.Replace('.', '_')] ?? $file; Type = 'F10642' })
            }
        }
        elseif ($line -match '^for l in (.+?);') {
            $loop = $Matches[1] -split '\s+'
        }
        elseif ($line -eq 'done') {
            $loop = @('')
        }
        elseif ($line -match '^(\w+)="([^"]*)"$' -and $line -notmatch '\$\{') {
            $variables[$Matches[1]] = & $expand $Matches[2]
        }
        elseif ($line -match '^emit add_file' -and $line -notmatch '\$file') {
            foreach ($value in $loop) {
                $variables['l'] = $value
                $words          = @([regex]::Matches($line, '"([^"]*)"|(\S+)') | ForEach-Object { & $expand ($_.Groups[1].Success ? $_.Groups[1].Value : $_.Value) })
                $files.Add([pscustomobject]@{ Group = $words[2]; Path = $words[3]; Folder = $words[4]; Name = $words[5]; Type = $words[6] })
            }
        }
    }

    return $files
}




function Write-DeskTopDisk {
    param ([string]$Image, [string]$Size, [string]$Volume, [object[]]$Files, [string]$Tree, [string]$Work)

    $blocks  = Join-Path $Work 'boot-blocks.bin'
    $folders = [System.Collections.Generic.HashSet[string]]::new()

    if (Test-Path -LiteralPath $Image) {
        Remove-Item -LiteralPath $Image
    }

    Invoke-Disk create, $Image, '--format', 'prodos', '--volume', $Volume, '--size', $Size
    Invoke-Disk blockread, (Find-ProDosMaster), '--block', '0', '--count', '2', '--out', $blocks
    Invoke-Disk blockwrite, $Image, $blocks, '--block', '0'

    foreach ($file in $Files) {
        #  put takes the ProDOS type and aux type from the end of the file name.
        $copy  = Join-Path $Work "file#$($file.Type)"
        $bytes = [IO.File]::ReadAllBytes((Join-Path $Tree $file.Path))

        if ($file.Type -eq '040000') {
            $text  = [Text.Encoding]::Latin1.GetString($bytes) -replace "`r?`n", "`r"
            $bytes = [Text.Encoding]::Latin1.GetBytes($text)
        }

        [IO.File]::WriteAllBytes($copy, $bytes)

        if ($file.Folder -and $folders.Add($file.Folder)) {
            Invoke-Disk mkdir, $Image, $file.Folder

            #  mkdir makes the folders above it too.
            for ($parent = $file.Folder; $parent -match '^(.*)/[^/]+$'; $parent = $Matches[1]) {
                $folders.Add($Matches[1]) | Out-Null
            }
        }

        Invoke-Disk put, $Image, $copy, '--as', ($file.Folder ? "$($file.Folder)/$($file.Name)" : $file.Name)
    }
}




function Build-DeskTop {
    param ([hashtable]$Entry, [string]$Source, [string]$Work)

    #  DeskTop includes apple2.inc and opcodes.inc, which are part of cc65.
    if (-not $env:CC65_HOME) {
        $env:CC65_HOME = Get-ProjectFolder $projects['cc65']
    }

    $tree   = Join-Path $Work 'tree'
    $stock  = Join-Path $Work 'cc65-tree'
    $tables = Read-CharacterTables (Join-Path $Source 'bin\Transcode.pm')
    $commit = (Invoke-Tool -Tool git -Arguments '-C', $Source, 'log', '-1', '--format=%H %ad', '--date=format:%Y-%m-%d') -split ' '
    $date   = [datetime]::ParseExact($commit[1], 'yyyy-MM-dd', [cultureinfo]::InvariantCulture)
    $info   = @(
        ".define kBuildDate `"$($date.ToString('MMMM d, yyyy', [cultureinfo]::InvariantCulture))`""
        "kBuildYYYY = $($date.Year)"
        "kBuildYY   = $($date.Year % 100)"
        "kBuildMM   = $($date.Month)"
        "kBuildDD   = $($date.Day)"
        ".define kDeskTopVersionSuffix `"-build-$($commit[0].Substring(0, 8))`"") -join "`n"

    #  The source is changed below, and it includes files from ../../out.
    foreach ($copy in $Cc65Root ? @($tree, $stock) : @($tree)) {
        New-Item -ItemType Directory -Path (Join-Path $copy 'out') -Force | Out-Null
        Copy-Item -LiteralPath (Join-Path $Source 'src'), (Join-Path $Source 'res') -Destination $copy -Recurse -Force
        [IO.File]::WriteAllText((Join-Path $copy 'out\buildinfo.inc'), "$info`n")

        foreach ($font in 'System', 'Monaco') {
            foreach ($language in $tables.Keys | Where-Object { $_ -ne '*' }) {
                Convert-Font -Path (Join-Path $Source "res\fonts\$font.unicode.txt") -Tables $tables -Language $language -Output (Join-Path $copy "out\$font.$language.font")
            }
        }
    }

    Get-ChildItem -LiteralPath (Join-Path $tree 'src') -Recurse -Filter '*.s' | ForEach-Object { Convert-65816 $_.FullName }

    $programs  = @(Get-Content -LiteralPath (Join-Path $Source 'src\desk_acc\TARGETS') | ForEach-Object { ($_ -replace '#.*$', '').Trim() } | Where-Object { $_ } |
                   ForEach-Object { , @('desk_acc', ($_ -split '\s+')[0], '.da') })
    $programs += , @('desktop',   'desktop',         '.built')
    $programs += , @('disk_copy', 'disk_copy',       '.built')
    $programs += , @('selector',  'selector',        '.built')
    $programs += , @('launcher',  'desktop.system',  '.SYS')
    $programs += , @('extras',    'awlaunch.system', '.SYS')

    #  Each thread needs the functions and variables Build-Program uses.
    $builder = ${function:Build-Program}.ToString()
    $runner  = ${function:Invoke-Tool}.ToString()
    $matcher = ${function:Test-SameBytes}.ToString()

    $script:compared += ($programs | ForEach-Object -ThrottleLimit 8 -Parallel {
        $ErrorActionPreference     = 'Stop'
        ${function:Build-Program}  = $using:builder
        ${function:Invoke-Tool}    = $using:runner
        ${function:Test-SameBytes} = $using:matcher

        $cassoCli = $using:cassoCli
        $Cc65Root = $using:Cc65Root
        $workRoot = $using:workRoot
        $compared = 0
        $tree     = $using:tree
        $stock    = $using:stock

        $folder, $name, $extension = $_
        Build-Program -Folder (Join-Path $tree "src\$folder") -Cc65Folder (Join-Path $stock "src\$folder") -Source "$name.s" -Output (Join-Path $tree "out\$name$extension") `
                      -AssemblerArgs '--target', 'apple2', '--list-bytes', '0' -LinkerArgs '--config', '../common/asm.cfg'
        $compared
    } | Measure-Object -Sum).Sum

    $files  = @(Read-DeskTopManifest $Source)
    $images = @($Entry.Disks | ForEach-Object { Join-Path $Work $_ })

    Write-DeskTopDisk -Image $images[0] -Size '800K' -Volume 'A2.DeskTop'   -Tree $tree -Work $Work -Files $files
    Write-DeskTopDisk -Image $images[1] -Size '140K' -Volume 'A2.DeskTop.1' -Tree $tree -Work $Work -Files @($files | Where-Object Group -in 'boot', 'required')

    return $images
}




#  Returns the folder of a project, and clones it first when -Clone is given
#  and it is missing.
function Get-ProjectFolder {
    param ([hashtable]$Project)

    $folder = Join-Path $SourceRoot $Project.Path
    $url    = "https://github.com/$($Project.Path.Replace('\', '/')).git"

    if (-not (Test-Path -LiteralPath $folder)) {
        if (-not $Clone) {
            throw "$folder is missing. Use -Clone to clone it, or -SourceRoot for another folder."
        }

        Write-Host "  Cloning $url" -ForegroundColor DarkGray

        #  The files are the same on every machine with autocrlf off. The clone
        #  is made beside its folder, so one that stops partway is not used.
        $partial = "$folder.partial"

        if (Test-Path -LiteralPath $partial) {
            Remove-Item -LiteralPath $partial -Recurse -Force
        }

        New-Item -ItemType Directory -Path $partial -Force | Out-Null
        Invoke-Tool -Tool git -Folder $partial -Arguments 'init', '--quiet' | Out-Null
        Invoke-Tool -Tool git -Folder $partial -Arguments 'config', 'core.autocrlf', 'false' | Out-Null
        Invoke-Tool -Tool git -Folder $partial -Arguments 'config', 'core.longpaths', 'true' | Out-Null
        Invoke-Tool -Tool git -Folder $partial -Arguments 'remote', 'add', 'origin', $url | Out-Null
        Invoke-Tool -Tool git -Folder $partial -Arguments 'fetch', '--quiet', '--depth', '1', 'origin', $Project.Commit | Out-Null
        Invoke-Tool -Tool git -Folder $partial -Arguments 'checkout', '--quiet', '--detach', 'FETCH_HEAD' | Out-Null
        Move-Item -LiteralPath $partial -Destination $folder
    }

    $commit = Invoke-Tool -Tool git -Arguments '-C', $folder, 'rev-parse', 'HEAD'

    if ($commit -ne $Project.Commit) {
        Write-Host "  $folder is at $("$commit".Substring(0, 8)). The programs were checked at $($Project.Commit.Substring(0, 8))." -ForegroundColor Yellow
    }

    return $folder
}




#  Adds a folder to the list in KnownFolders.json that the disk picker and
#  Casso Explorer share. Casso replaces the file under the same mutex.
function Add-KnownFolder {
    param ([string]$Folder)

    $path  = Join-Path $DataFolder 'KnownFolders.json'
    $mutex = [System.Threading.Mutex]::new($false, 'Local\CassoKnownFolders')
    $taken = $false

    try {
        try {
            $taken = $mutex.WaitOne(5000)
        }
        catch [System.Threading.AbandonedMutexException] {
            $taken = $true
        }

        if (-not $taken) {
            throw "$path is in use. Open a disk from $Folder in Casso to add the folder."
        }

        $entries = @()

        if (Test-Path -LiteralPath $path) {
            $entries = @((Get-Content -LiteralPath $path -Raw | ConvertFrom-Json).folders | Where-Object { $_.path -ne $Folder })
        }

        $entries += [pscustomobject]@{ path = $Folder; lastUsedUnix = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() }
        $json     = [ordered]@{ folders = $entries } | ConvertTo-Json -Depth 4

        [IO.File]::WriteAllText("$path.new", $json)
        Move-Item -LiteralPath "$path.new" -Destination $path -Force
    }
    finally {
        if ($taken) {
            $mutex.ReleaseMutex()
        }

        $mutex.Dispose()
    }
}




New-Item -ItemType Directory -Path $workRoot, $DiskFolder -Force | Out-Null

$compared = 0
$failed   = @()
$disks    = @()

foreach ($entry in $chosen) {
    Write-Host $entry.Name

    try {
        $source = Get-ProjectFolder $projects[$entry.Project]
        $work   = Join-Path $workRoot $entry.Name

        if (Test-Path -LiteralPath $work) {
            Remove-Item -LiteralPath $work -Recurse -Force
        }

        New-Item -ItemType Directory -Path $work | Out-Null

        foreach ($image in & "Build-$($entry.Kind)" -Entry $entry -Source $source -Work $work) {
            $disk = Join-Path $DiskFolder (Split-Path -Leaf $image)
            Move-Item -LiteralPath $image -Destination $disk -Force
            $disks += $disk
            Write-Host "  $disk" -ForegroundColor Green
        }
    }
    catch {
        $failed += $entry.Name
        Write-Host "  FAILED: $_" -ForegroundColor Red
    }
}

if ($disks.Count -gt 0) {
    Add-KnownFolder $DiskFolder
}

Write-Host ''
Write-Host "Disks built: $($disks.Count), in $DiskFolder"

if ($Cc65Root) {
    Write-Host "Programs the same as cc65's: $compared"
}

if ($failed.Count -gt 0) {
    Write-Host "Failed: $($failed -join ', ')" -ForegroundColor Red
    exit 1
}

exit 0
