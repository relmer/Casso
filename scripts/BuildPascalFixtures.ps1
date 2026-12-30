<#
.SYNOPSIS
    Rebuilds the Pascal fixtures that the Pascal source debugging tests read.

.DESCRIPTION
    Compiles each program in UnitTest/Fixtures/Debugger/Pascal with every
    version of Apple Pascal, on the Apple II and the Apple ///, in a headless Casso, and copies the listing and
    the code file into the folder of that version. The tests read those files
    and never run a compiler.

    Apple's disks are not in the repository. scripts/FetchStockDisks.ps1
    downloads them, and this script stops when one is absent. Nothing is
    written to them: each run starts from a boot disk made from copies.

    Each command is typed only after its prompt is on the text
    screen. When a prompt doesn't appear, the script stops with the text of
    the screen, which has the compiler's message on it.

    No checked-in file changes unless every program of every version compiled.

    With -RoundTrip, the script checks the decompiler in place of that. It
    makes Pascal from each checked-in code file with PASCAL DECOMPILE, compiles
    that text with the version that compiled the original, and compares the
    p-code of every procedure. The alignment bytes and the bytes after a
    procedure's return can differ. The text that passes is written to
    <program>.expected.pas, which the scenario tests compare with.

.PARAMETER RoundTrip
    Check the decompiler, and write <program>.expected.pas.

.PARAMETER Version
    The versions to build. All of them by default.

.PARAMETER Program
    The programs to build. All of them by default.

.PARAMETER Cli
    The CassoCli to run. The Release build by default, since the Debug build
    is many times slower.

.PARAMETER KeepWork
    Don't delete the folder with the disks, and print its path.

.NOTES
    Exit codes: 0 = every fixture was rebuilt or passed the round trip, 1 = one
    failed and nothing changed.
#>
[CmdletBinding()]
param (
    [string[]]$Version = @('1.0', '1.1', '1.2', '1.3', 'Apple3-1.0', 'Apple3-1.1', 'Apple3-1.2'),
    [string[]]$Program = @(),
    [string]$Cli,
    [switch]$KeepWork,
    [switch]$RoundTrip
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$scriptDir  = Split-Path -Parent $MyInvocation.MyCommand.Definition
$repoRoot   = Split-Path -Parent $scriptDir
$fixtureDir = Join-Path $repoRoot 'UnitTest/Fixtures/Debugger/Pascal'
$disksDir   = if ($env:CASSO_TEST_DISKS) { $env:CASSO_TEST_DISKS } else { Join-Path $env:USERPROFILE 'Downloads/Casso/TestDisks' }
$workRoot   = Join-Path ([IO.Path]::GetTempPath()) ('casso-pascal-' + [guid]::NewGuid().ToString('N'))

if (-not $Cli)
{
    $Cli = Join-Path $repoRoot 'x64/Release/CassoCli.exe'
}

#  With pwsh -File, a list such as 1.0,1.1 arrives as one string.
$Version = @($Version -split ',')
$Program = @($Program -split ',' | Where-Object { $_ })

#  The cycles a prompt has to appear in. The longest compile is well inside it.
$promptCycles = 1500000000

#  A program's source, the other text files it needs on the work disk, the
#  units compiled before it, and the assembly source linked into it. Routines
#  has the identifiers the decompiler makes for the assembly source's.
$programs = @(
    @{ Name = 'loops' },
    @{ Name = 'loops2' },
    @{ Name = 'types' },
    @{ Name = 'layouts' },
    @{ Name = 'builtins' },
    @{ Name = 'forms' },
    @{ Name = 'figures' },
    @{ Name = 'segments'; Texts = @('common.pas'); Units = @('figures') },
    @{ Name = 'asmcall';  Assembly = 'peek.asm'; Routines = @{ PEEK = 'FUNC2'; POKE = 'PROC3' } },
    @{ Name = 'errors' },
    @{ Name = 'tour' }
)

#  The files each boot disk has. 6500.* is 6502.* on 1.3.
$systemFiles   = @('SYSTEM.APPLE', 'SYSTEM.PASCAL', 'SYSTEM.MISCINFO', 'SYSTEM.LIBRARY', 'SYSTEM.CHARSET', 'SYSTEM.SYNTAX')
$compilerFiles = @('SYSTEM.COMPILER')

#  Apple /// Pascal's boot disk has no room for the compiler, so the work disk
#  has the compiler, the assembler, and the linker, which the system finds on
#  either drive. 1.2 is two update disks for 1.1.
$apple3Files       = @('SOS.KERNEL', 'SOS.DRIVER', 'SOS.INTERP', 'SYSTEM.PASCAL', 'SYSTEM.MISCINFO')
$apple3Compiler    = @('SYSTEM.COMPILER')
$apple3Linker      = @('SYSTEM.ASSMBLER', 'SYSTEM.LINKER', 'OPCODES.6502', 'ERRORS.6502')
$apple3SourceDisks = @{
    'Apple3-1.0' = @('1.0-1', '1.0-2')
    'Apple3-1.1' = @('1.1-1', '1.1-2')
    'Apple3-1.2' = @('1.2-update1', '1.2-update2', '1.1-1')
}

#  The ProDOS types of an Apple /// Pascal text file, code file, and data file.
$apple3TextType = '$03'
$apple3CodeType = '$02'
$apple3DataType = '$05'

#  Where a file comes from. 1.3's APPLE0 image has seven damaged bytes in its
#  compiler, so the compiler is read from APPLE2, where it is not damaged. The
#  other versions' compilers are the same on every disk that has one.
$sourceDisks = @(1, 2, 0, 3)


function Test-Apple3
{
    param ([string]$PascalVersion)

    return $PascalVersion.StartsWith('Apple3-')
}


function Get-Apple3StockDisk
{
    param ([string]$Disk)

    $path = Join-Path $disksDir "apple3-pascal-$Disk.dsk"

    if (-not (Test-Path $path))
    {
        throw "$path is not there. Run scripts/FetchStockDisks.ps1."
    }

    return $path
}


function Get-StockDisk
{
    param ([string]$PascalVersion, [int]$Disk)

    $name = if ($PascalVersion -eq '1.3' -and $Disk -eq 1) { 'apple-pascal-1.3.dsk' } else { "apple-pascal-$PascalVersion-apple$Disk.dsk" }
    $path = Join-Path $disksDir $name

    if (-not (Test-Path $path))
    {
        throw "$path is not there. Run scripts/FetchStockDisks.ps1."
    }

    return $path
}


function Invoke-Disk
{
    param ([string[]]$Arguments)

    $output = & $Cli disk @Arguments 2>&1

    if ($LASTEXITCODE -ne 0)
    {
        throw "CassoCli disk $($Arguments -join ' ') failed: $($output -join ' ')"
    }

    return $output
}


function Get-DiskFileNames
{
    param ([string]$Image)

    $names = foreach ($line in (Invoke-Disk @('list', $Image)))
    {
        if ("$line" -match '^[ *]?([A-Z0-9][A-Z0-9./]*)\s+(?:\$[0-9A-F]{2}\s+)?\d+\s')
        {
            $Matches[1]
        }
    }

    return @($names)
}


#  A copy of the version's boot disk with only the files that $Wanted lists,
#  the missing ones copied from the version's other disks.
function New-BootDisk
{
    param ([string]$PascalVersion, [string]$Path, [string[]]$Wanted)

    $temp = "$Path.file"

    Copy-Item (Get-StockDisk $PascalVersion 1) $Path

    foreach ($name in (Get-DiskFileNames $Path))
    {
        if ($Wanted -notcontains $name)
        {
            Invoke-Disk @('delete', $Path, $name) | Out-Null
        }
    }

    Invoke-Disk @('krunch', $Path) | Out-Null

    $present = Get-DiskFileNames $Path

    foreach ($name in $Wanted)
    {
        if ($present -contains $name)
        {
            continue
        }

        $source = $sourceDisks | ForEach-Object { Get-StockDisk $PascalVersion $_ } |
                  Where-Object { (Get-DiskFileNames $_) -contains $name } | Select-Object -First 1

        if (-not $source)
        {
            throw "No Apple Pascal $PascalVersion disk has $name."
        }

        $type = if ($name -like '65*') { 'DATA' } else { 'CODE' }

        Invoke-Disk @('get', $source, $name, '--out', $temp) | Out-Null
        Invoke-Disk @('put', $Path, $temp, '--as', $name, '--type', $type) | Out-Null
    }
}


#  Copies files from the version's Apple /// disks to a disk.
function Copy-Apple3File
{
    param ([string]$PascalVersion, [string]$Path, [string[]]$Wanted)

    $temp = "$Path.file"

    foreach ($name in $Wanted)
    {
        $source = $apple3SourceDisks[$PascalVersion] | ForEach-Object { Get-Apple3StockDisk $_ } |
                  Where-Object { (Get-DiskFileNames $_) -contains $name } | Select-Object -First 1

        if (-not $source)
        {
            throw "No $PascalVersion disk has $name."
        }

        $type = if ($apple3Compiler -contains $name -or $name -in 'SYSTEM.ASSMBLER', 'SYSTEM.LINKER') { $apple3CodeType } else { $apple3DataType }

        Invoke-Disk @('get', $source, $name, '--out', $temp) | Out-Null
        Invoke-Disk @('put', $Path, $temp, '--as', $name, '--type', $type) | Out-Null
    }
}


#  An Apple /// boot disk with only the files that start Pascal, so it has room
#  for a listing.
function New-Apple3BootDisk
{
    param ([string]$PascalVersion, [string]$Path)

    $boot     = $apple3SourceDisks[$PascalVersion] | Where-Object { $_ -like '*-1' } | Select-Object -First 1
    $updates  = @($apple3SourceDisks[$PascalVersion] | Where-Object { $_ -like '*update*' } |
                  ForEach-Object { Get-DiskFileNames (Get-Apple3StockDisk $_) })
    $replaced = @($apple3Files | Where-Object { $updates -contains $_ })

    Copy-Item (Get-Apple3StockDisk $boot) $Path

    foreach ($name in (Get-DiskFileNames $Path))
    {
        if ($apple3Files -notcontains $name -or $replaced -contains $name)
        {
            Invoke-Disk @('delete', $Path, $name) | Out-Null
        }
    }

    if ($replaced.Count -gt 0)
    {
        Copy-Apple3File $PascalVersion $Path $replaced
    }
}


#  A work disk for drive 2.
function New-WorkDisk
{
    param ([string]$PascalVersion, [string]$Path)

    if (Test-Path $Path)
    {
        Remove-Item $Path
    }

    $format = if (Test-Apple3 $PascalVersion) { 'prodos' } else { 'pascal' }

    Invoke-Disk @('create', $Path, '--format', $format, '--volume', 'WORK') | Out-Null
}


function Add-TextFile
{
    param ([string]$PascalVersion, [string]$Image, [string]$Source, [string]$Name)

    $temp = "$Image.txt"
    $text = [IO.File]::ReadAllText($Source) -replace "`r`n", "`n"

    [IO.File]::WriteAllText($temp, $text, (New-Object Text.ASCIIEncoding))

    if (-not (Test-Apple3 $PascalVersion))
    {
        Invoke-Disk @('put', $Image, $temp, '--as', "$Name.TEXT", '--text') | Out-Null
        return
    }

    #  An Apple /// text file has the same bytes as one on an Apple II Pascal
    #  disk, so such a disk makes them.
    $pages = "$Image.pages.dsk"

    New-WorkDisk '1.1' $pages
    Invoke-Disk @('put', $pages, $temp, '--as', "$Name.TEXT", '--text') | Out-Null
    Invoke-Disk @('get', $pages, "$Name.TEXT", '--out', $temp) | Out-Null
    Invoke-Disk @('put', $Image, $temp, '--as', "$Name.TEXT", '--type', $apple3TextType) | Out-Null
}


#  Reads a text file that a Pascal program wrote.
function Get-TextFile
{
    param ([string]$PascalVersion, [string]$Image, [string]$Name, [string]$Path)

    if (-not (Test-Apple3 $PascalVersion))
    {
        Invoke-Disk @('get', $Image, $Name, '--text', '--out', $Path) | Out-Null
        return
    }

    $temp  = "$Image.txt"
    $pages = "$Image.pages.dsk"

    New-WorkDisk '1.1' $pages
    Invoke-Disk @('get', $Image, $Name, '--out', $temp) | Out-Null
    Invoke-Disk @('put', $pages, $temp, '--as', $Name, '--type', 'TEXT') | Out-Null
    Invoke-Disk @('get', $pages, $Name, '--text', '--out', $Path) | Out-Null
}


#  The debugger command that stops when $Text is on the text screen at a row's
#  start: a write breakpoint on its last character, with a condition on the
#  others. The Apple II's screen has 40 columns, with letters stored as $81 to
#  $9A. The Apple ///'s has 80, with the odd columns $400 above the even ones.
function Get-PromptBreakpoint
{
    param ([string]$PascalVersion, [string]$Text, [int]$Row)

    $isApple3 = Test-Apple3 $PascalVersion
    $start    = 0x400 + ($Row % 8) * 0x80 + [int][math]::Floor($Row / 8) * 40
    $last     = $Text.Length - 1
    $terms    = @()

    for ($i = 0; $i -le $last; $i++)
    {
        $cell = if ($isApple3) { $start + [int][math]::Floor($i / 2) + ($i % 2) * 0x400 } else { $start + $i }
        $code = [int][char]$(if ($isApple3) { $Text[$i] } else { [char]::ToUpperInvariant($Text[$i]) })
        $code = if ($code -ge 0x40 -and -not $isApple3) { ($code -band 0x3F) -bor 0x80 } else { $code -bor 0x80 }

        if ($Text[$i] -eq ' ')
        {
            continue
        }

        $terms += if ($i -eq $last) { 'VALUE=={0:X2}' -f $code } else { '*{0:X}=={1:X2}' -f $cell, $code }
    }

    return 'BPMW {0:X} IF {1}' -f $cell, ($terms -join ' && ')
}


function Get-ScreenText
{
    param ([string]$PascalVersion, [string]$Path)

    $isApple3 = Test-Apple3 $PascalVersion
    $columns  = if ($isApple3) { 80 } else { 40 }
    $bytes    = [IO.File]::ReadAllBytes($Path)
    $rows     = for ($row = 0; $row -lt 24; $row++)
    {
        $start = ($row % 8) * 0x80 + [int][math]::Floor($row / 8) * 40
        $chars = for ($i = 0; $i -lt $columns; $i++)
        {
            $cell = if ($isApple3) { $start + [int][math]::Floor($i / 2) + ($i % 2) * 0x400 } else { $start + $i }
            $code = $bytes[$cell] -band 0x7F
            [char]$(if ($code -lt 0x20) { $code + 0x40 } else { $code })
        }

        (-join $chars).TrimEnd()
    }

    return ($rows | Where-Object { $_ }) -join "`n"
}


#  Boots the disk and answers each prompt. A step is a prompt, its row, and
#  the keys typed once it is on the screen.
function Invoke-Pascal
{
    param ([string]$PascalVersion, [string]$Folder, [string]$BootDisk, [string]$WorkDisk, [object[]]$Steps)

    $script  = Join-Path $Folder 'steps.txt'
    $screen  = Join-Path $Folder 'screen.bin'
    $lines   = @("BUDGET $promptCycles")
    $machine = if (Test-Apple3 $PascalVersion) { 'Apple3' } else { 'Apple2Plus' }
    $size    = if (Test-Apple3 $PascalVersion) { '800' } else { '400' }

    foreach ($step in $Steps)
    {
        $lines += 'BPC *', (Get-PromptBreakpoint $PascalVersion $step.Prompt $step.Row), 'G', "BSAVE `"$screen`" 400,$size"

        if ($step.Keys)
        {
            $lines += 'KEY ' + (($step.Keys.ToCharArray() | ForEach-Object { '{0:X2}' -f ([int]$_ -bor 0x80) }) -join ' ')
        }
    }

    [IO.File]::WriteAllLines($script, $lines)

    $output = & $Cli debug --machine $machine --disk1 $BootDisk --disk2 $WorkDisk --script $script --write-disks 2>&1

    if ($LASTEXITCODE -ne 0 -or ($output -match '^Budget at'))
    {
        $text = if (Test-Path $screen) { Get-ScreenText $PascalVersion $screen } else { $output -join "`n" }

        throw "A prompt did not appear. The screen was:`n$text"
    }

    return Get-ScreenText $PascalVersion $screen
}


function Get-CompileSteps
{
    param ([string]$PascalVersion, [string]$Name)

    $command = @{ Prompt = 'COMMAND:'; Row = 0; Keys = 'C' }
    $end     = @{ Prompt = 'COMMAND:'; Row = 0; Keys = '' }

    if (Test-Apple3 $PascalVersion)
    {
        $command.Prompt = $end.Prompt = 'Command:'

        if ($PascalVersion -eq 'Apple3-1.2')
        {
            return @($command,
                     @{ Prompt = 'Compile what text'; Row = 3; Keys = "#5:$Name`r" },
                     @{ Prompt = 'To what codefile';  Row = 5; Keys = "#5:$Name`r" },
                     @{ Prompt = 'Listing file';      Row = 7; Keys = "`r" },
                     $end)
        }

        $steps = @($command,
                   @{ Prompt = 'Compile what text'; Row = 1; Keys = "#5:$Name`r" },
                   @{ Prompt = 'To what codefile';  Row = 2; Keys = "#5:$Name`r" })

        if ($PascalVersion -eq 'Apple3-1.1')
        {
            $steps += @{ Prompt = 'Listing file'; Row = 4; Keys = "`r" }
        }

        return $steps + $end
    }

    if ($PascalVersion -eq '1.3')
    {
        return @($command,
                 @{ Prompt = 'COMPILE WHAT TEXTFILE'; Row = 1; Keys = "#5:$Name`r" },
                 @{ Prompt = 'TO WHAT CODEFILE';      Row = 3; Keys = "#5:$Name`r" },
                 @{ Prompt = 'LISTING FILE';          Row = 5; Keys = "`r" },
                 $end)
    }

    return @($command,
             @{ Prompt = 'COMPILE WHAT TEXT'; Row = 1; Keys = "#5:$Name`r" },
             @{ Prompt = 'TO WHAT CODEFILE';  Row = 2; Keys = "#5:$Name`r" },
             $end)
}


function Get-AssembleSteps
{
    param ([string]$PascalVersion, [string]$Name)

    $command = @{ Prompt = 'COMMAND:'; Row = 0; Keys = 'A' }
    $end     = @{ Prompt = 'COMMAND:'; Row = 0; Keys = '' }

    if (Test-Apple3 $PascalVersion)
    {
        $command.Prompt = $end.Prompt = 'Command:'

        if ($PascalVersion -eq 'Apple3-1.2')
        {
            return @($command,
                     @{ Prompt = 'Assemble what text'; Row = 3; Keys = "#5:$Name`r" },
                     @{ Prompt = 'To what codefile';   Row = 5; Keys = "#5:$Name`r" },
                     @{ Prompt = 'Listing file';       Row = 7; Keys = "`r" },
                     $end)
        }

        return @($command,
                 @{ Prompt = 'Assemble what text'; Row = 1; Keys = "#5:$Name`r" },
                 @{ Prompt = 'To what codefile';   Row = 2; Keys = "#5:$Name`r" },
                 @{ Prompt = 'Output file for';    Row = 6; Keys = "`r" },
                 $end)
    }

    if ($PascalVersion -eq '1.3')
    {
        return @($command,
                 @{ Prompt = 'ASSEMBLE WHAT TEXTFILE'; Row = 1; Keys = "#5:$Name`r" },
                 @{ Prompt = 'TO WHAT CODEFILE';       Row = 3; Keys = "#5:$Name`r" },
                 @{ Prompt = 'OUTPUT FILE FOR';        Row = 5; Keys = "`r" },
                 $end)
    }

    return @($command,
             @{ Prompt = 'ASSEMBLE WHAT TEXT'; Row = 1; Keys = "#5:$Name`r" },
             @{ Prompt = 'TO WHAT CODEFILE';   Row = 2; Keys = "#5:$Name`r" },
             @{ Prompt = 'OUTPUT FILE FOR';    Row = 4; Keys = "`r" },
             $end)
}


function Get-LinkSteps
{
    param ([string]$PascalVersion, [string]$HostName, [string]$Library, [string]$Output)

    $command   = @{ Prompt = 'COMMAND:'; Row = 0; Keys = 'L' }
    $end       = @{ Prompt = 'COMMAND:'; Row = 0; Keys = '' }
    $mapPrompt = 'MAP FILE'

    #  1.0's linker doesn't add the suffix to the output file.
    if ($PascalVersion -eq '1.0')
    {
        $mapPrompt = 'MAP NAME'
        $Output    = "$Output.CODE"
    }

    if (Test-Apple3 $PascalVersion)
    {
        $command.Prompt = $end.Prompt = 'Command:'

        if ($PascalVersion -eq 'Apple3-1.2')
        {
            return @($command,
                     @{ Prompt = 'Link what host file';    Row = 3;  Keys = "#5:$HostName`r" },
                     @{ Prompt = 'With what library file'; Row = 5;  Keys = "#5:$Library`r" },
                     @{ Prompt = 'With what library file'; Row = 6;  Keys = "`r" },
                     @{ Prompt = 'Link map file';          Row = 8;  Keys = "`r" },
                     @{ Prompt = 'Output code file';       Row = 10; Keys = "#5:$Output`r" },
                     $end)
        }

        return @($command,
                 @{ Prompt = 'Host file';   Row = 9;  Keys = "#5:$HostName`r" },
                 @{ Prompt = 'Lib file';    Row = 11; Keys = "#5:$Library`r" },
                 @{ Prompt = 'Lib file';    Row = 13; Keys = "`r" },
                 @{ Prompt = 'Map file';    Row = 14; Keys = "`r" },
                 @{ Prompt = 'Output file'; Row = 17; Keys = "#5:$Output`r" },
                 $end)
    }

    if ($PascalVersion -eq '1.3')
    {
        return @($command,
                 @{ Prompt = 'LINK WHAT HOST CODEFILE';  Row = 10; Keys = "#5:$HostName`r" },
                 @{ Prompt = 'USING WHAT LIBRARY FILE';  Row = 12; Keys = "#5:$Library`r" },
                 @{ Prompt = 'ANOTHER LIBRARY FILE';     Row = 14; Keys = "`r" },
                 @{ Prompt = 'MAP FILE';                 Row = 15; Keys = "`r" },
                 @{ Prompt = 'OUTPUT FILE';              Row = 18; Keys = "#5:$Output`r" },
                 $end)
    }

    return @($command,
             @{ Prompt = 'HOST FILE';   Row = 9;  Keys = "#5:$HostName`r" },
             @{ Prompt = 'LIB FILE';    Row = 11; Keys = "#5:$Library`r" },
             @{ Prompt = 'LIB FILE';    Row = 13; Keys = "`r" },
             @{ Prompt = $mapPrompt;    Row = 14; Keys = "`r" },
             @{ Prompt = 'OUTPUT FILE'; Row = 17; Keys = "#5:$Output`r" },
             $end)
}


#  Compiles one program with one version and writes its listing and code file
#  to $OutDir.
function Build-Fixture
{
    param ([string]$PascalVersion, $Definition, [string]$Folder, [string]$CompileDisk, [string]$LinkDisk, [string]$SourceDir, [string]$OutDir)

    $name     = $Definition.Name
    $upper    = $name.ToUpperInvariant()
    $boot     = Join-Path $Folder 'boot.dsk'
    $work     = Join-Path $Folder $(if (Test-Apple3 $PascalVersion) { 'work.po' } else { 'work.dsk' })
    $units    = @(if ($Definition.ContainsKey('Units')) { $Definition.Units })
    $texts    = @(if ($Definition.ContainsKey('Texts')) { $Definition.Texts })
    $assembly = if ($Definition.ContainsKey('Assembly')) { $Definition.Assembly } else { $null }
    $library  = $null
    $result   = $upper

    New-Item -ItemType Directory -Force -Path $Folder | Out-Null
    New-WorkDisk $PascalVersion $work

    if (Test-Apple3 $PascalVersion)
    {
        Copy-Apple3File $PascalVersion $work $(if ($assembly -or $units) { $apple3Compiler + $apple3Linker } else { $apple3Compiler })
    }

    foreach ($file in @($units | ForEach-Object { "$_.pas" }) + $texts + "$name.pas" + @($assembly))
    {
        if ($file)
        {
            Add-TextFile $PascalVersion $work (Join-Path $SourceDir $file) ([IO.Path]::GetFileNameWithoutExtension($file).ToUpperInvariant())
        }
    }

    foreach ($unit in $units)
    {
        $library = $unit.ToUpperInvariant()
        Copy-Item $CompileDisk $boot -Force
        Invoke-Pascal $PascalVersion $Folder $boot $work (Get-CompileSteps $PascalVersion $library) | Out-Null
    }

    #  The compiler writes the listing to SYSTEM.LST.TEXT on the boot disk.
    Copy-Item $CompileDisk $boot -Force
    Invoke-Pascal $PascalVersion $Folder $boot $work (Get-CompileSteps $PascalVersion $upper) | Out-Null

    #  The decompiler's text doesn't ask for one.
    if ((Get-DiskFileNames $boot) -contains 'SYSTEM.LST.TEXT')
    {
        Get-TextFile $PascalVersion $boot 'SYSTEM.LST.TEXT' (Join-Path $OutDir "$name.listing.txt")
    }
    elseif (-not $RoundTrip)
    {
        throw "The compiler wrote no listing of $name."
    }

    if ($assembly)
    {
        $library = [IO.Path]::GetFileNameWithoutExtension($assembly).ToUpperInvariant()
        Copy-Item $LinkDisk $boot -Force
        $screen = Invoke-Pascal $PascalVersion $Folder $boot $work (Get-AssembleSteps $PascalVersion $library)

        if ($screen -notmatch '(?m)^\s*0\s+ERRORS FLAGGED')
        {
            throw "The assembler reported an error:`n$screen"
        }
    }

    if ($library)
    {
        $result = 'LINKED'
        Copy-Item $LinkDisk $boot -Force
        Invoke-Pascal $PascalVersion $Folder $boot $work (Get-LinkSteps $PascalVersion $upper $library $result) | Out-Null
    }

    if ((Get-DiskFileNames $work) -notcontains "$result.CODE")
    {
        throw "The compiler wrote no $result.CODE."
    }

    Invoke-Disk @('get', $work, "$result.CODE", '--out', (Join-Path $OutDir "$name.code")) | Out-Null
}


#  Runs debugger commands with one code file on a disk, and returns the replies.
function Invoke-Casso
{
    param ([string]$Folder, [string]$CodeFile, [string]$Name, [string[]]$Commands)

    $disk   = Join-Path $Folder 'code.dsk'
    $script = Join-Path $Folder 'commands.txt'

    if (Test-Path $disk)
    {
        Remove-Item $disk
    }

    Invoke-Disk @('create', $disk, '--format', 'pascal', '--volume', 'CODE') | Out-Null
    Invoke-Disk @('put', $disk, $CodeFile, '--as', "$Name.CODE", '--type', 'CODE') | Out-Null
    [IO.File]::WriteAllLines($script, $Commands)

    $output = & $Cli debug --machine Apple2Plus --disk1 $disk --script $script 2>&1

    if ($LASTEXITCODE -ne 0)
    {
        throw "CassoCli debug failed: $($output -join "`n")"
    }

    return @($output | ForEach-Object { "$_" })
}


function Get-DecompiledText
{
    param ([string]$Folder, [string]$CodeFile, [string]$Name)

    $lines = foreach ($line in (Invoke-Casso $Folder $CodeFile $Name @("PASCAL DECOMPILE $Name.CODE")))
    {
        if ($line -match '^[> ][ \d]{5}  (.*)$')
        {
            $Matches[1]
        }
    }

    if (-not $lines)
    {
        throw "Casso made no Pascal from $CodeFile."
    }

    return @($lines)
}


#  The p-code procedures of a code file: a segment number and a procedure number
#  each. The first block has each segment's first block and size, and a segment's
#  last two bytes are its number and how many procedures it has.
function Get-PCodeProcedures
{
    param ([string]$CodeFile)

    $bytes = [IO.File]::ReadAllBytes($CodeFile)

    for ($slot = 0; $slot -lt 16; $slot++)
    {
        $first = [BitConverter]::ToUInt16($bytes, $slot * 4) * 512
        $size  = [BitConverter]::ToUInt16($bytes, $slot * 4 + 2)

        if ($size -eq 0)
        {
            continue
        }

        for ($number = 1; $number -le $bytes[$first + $size - 1]; $number++)
        {
            $at = $first + $size - 2 - 2 * $number
            $at = $at - [BitConverter]::ToUInt16($bytes, $at)

            #  An assembly procedure has 0 in place of its number.
            if ($bytes[$at] -ne 0)
            {
                [pscustomobject]@{ Segment = $bytes[$first + $size - 2]; Number = $number }
            }
        }
    }
}


#  A procedure's instructions up to its return, without the alignment bytes. A
#  jump's operand is the index of the instruction it goes to.
function Get-PCode
{
    param ([string[]]$Lines)

    $code    = [Collections.Generic.List[object]]::new()
    $indexes = @{}

    foreach ($line in $Lines)
    {
        if ($line -notmatch '^[> ]\s*(\d+)  (?:[0-9A-F]{2} )+\s*(\S+)\s*(.*)$')
        {
            continue
        }

        $indexes[$Matches[1]] = $code.Count

        if ($Matches[2] -ne 'NOP')
        {
            $code.Add([pscustomobject]@{ Offset = $Matches[1]; Mnemonic = $Matches[2]; Operand = $Matches[3] })
        }

        if ($Matches[2] -in 'RNP', 'RBP')
        {
            break
        }
    }

    foreach ($line in $code)
    {
        if ($line.Mnemonic -in 'UJP', 'FJP', 'DW')
        {
            $line.Operand = "to $($indexes[$line.Operand])"
        }

        [pscustomobject]@{ Offset = $line.Offset; Text = "$($line.Mnemonic) $($line.Operand)".TrimEnd() }
    }
}


#  Stops at the first procedure whose p-code is not the same in both files.
function Compare-PCode
{
    param ([string]$Folder, [string]$Name, [string]$Expected, [string]$Actual)

    $procedures = @(Get-PCodeProcedures $Expected)
    $commands   = @($procedures | ForEach-Object { "PASCAL PCODE $($_.Segment) $($_.Number)" })
    $replies    = foreach ($file in $Expected, $Actual)
    {
        $parts = ((Invoke-Casso $Folder $file $Name $commands) -join "`n") -split '(?m)^>PASCAL PCODE .*$'

        , @($parts | Select-Object -Skip 1)
    }

    if ($procedures.Count -eq 0)
    {
        throw "$Expected has no procedures."
    }

    for ($i = 0; $i -lt $procedures.Count; $i++)
    {
        $place = "procedure $($procedures[$i].Number) of segment $($procedures[$i].Segment)"
        $a     = @(Get-PCode ($replies[0][$i] -split "`n"))
        $b     = @(Get-PCode ($replies[1][$i] -split "`n"))

        if ($a.Count -eq 0)
        {
            throw "${Name}: Casso did not list the p-code of $place."
        }

        for ($line = 0; $line -lt [math]::Max($a.Count, $b.Count); $line++)
        {
            $one = if ($line -lt $a.Count) { $a[$line].Text } else { 'nothing' }
            $two = if ($line -lt $b.Count) { $b[$line].Text } else { 'nothing' }

            if ($one -ne $two)
            {
                $offset = if ($line -lt $a.Count) { $a[$line].Offset } else { 'the end' }

                throw "${Name}: $place differs at $offset. The original has $one, and the decompiled text compiled to $two."
            }
        }
    }

    return $procedures.Count
}


#  Decompiles a checked-in code file, compiles the text, and compares.
function Test-RoundTrip
{
    param ([string]$PascalVersion, $Definition, [string]$Folder, [string]$CompileDisk, [string]$LinkDisk, [string]$OutDir)

    $name     = $Definition.Name
    $original = Join-Path $fixtureDir "$PascalVersion/$name.code"
    $sources  = Join-Path $Folder 'source'
    $result   = Join-Path $Folder 'result'

    New-Item -ItemType Directory -Force -Path $Folder, $sources, $result | Out-Null

    $text     = Get-DecompiledText $Folder $original $name.ToUpperInvariant()
    $programs = @{}
    $current  = $name

    #  The units linked into a program are ahead of it in the text. Each compiles
    #  from a file of its own, which the program then uses.
    foreach ($line in $text)
    {
        if ($line -match '^UNIT (\w+);')
        {
            $current = $Matches[1].ToLowerInvariant()
        }

        #  The compiler needs the swapping option for the longer programs.
        if (-not $programs.ContainsKey($current))
        {
            $programs[$current] = [Collections.Generic.List[string]]@('(*$S+*)')
        }

        if ($current -eq $name -and $line -match '^USES (\w+);' -and $programs.Count -gt 1)
        {
            $line = $line.Replace('USES ', "USES (*`$U #5:$($Matches[1]).CODE*) ")
        }

        $programs[$current].Add($line)

        if ($line -eq 'END.')
        {
            $current = $name
        }
    }

    foreach ($file in $programs.Keys)
    {
        [IO.File]::WriteAllLines((Join-Path $sources "$file.pas"), $programs[$file])
    }

    foreach ($file in @(if ($Definition.ContainsKey('Texts')) { $Definition.Texts }))
    {
        [IO.File]::WriteAllText((Join-Path $sources $file), "`n")
    }

    if ($Definition.ContainsKey('Assembly'))
    {
        $assembly = [IO.File]::ReadAllText((Join-Path $fixtureDir $Definition.Assembly))

        foreach ($routine in $Definition.Routines.Keys)
        {
            $assembly = $assembly.Replace($routine, $Definition.Routines[$routine])
        }

        [IO.File]::WriteAllText((Join-Path $sources $Definition.Assembly), $assembly)
    }

    Build-Fixture $PascalVersion $Definition $Folder $CompileDisk $LinkDisk $sources $result

    $count = Compare-PCode $Folder $name.ToUpperInvariant() $original (Join-Path $result "$name.code")

    [IO.File]::WriteAllText((Join-Path $OutDir "$name.expected.pas"), ($text -join "`r`n") + "`r`n")
    Write-Host "  $count procedures are the same"
}


#  The machine definitions and ROMs, in a data folder of the script's, so a
#  run neither needs a first launch of the emulator nor reads its settings.
function New-DataFolder
{
    param ([string]$Path)

    New-Item -ItemType Directory -Force -Path $Path | Out-Null
    Copy-Item (Join-Path $repoRoot 'Resources/Machines') $Path -Recurse -Force

    foreach ($name in 'Machines', 'Devices')
    {
        $source = Join-Path $repoRoot "CassoData/$name"

        if (-not (Test-Path $source))
        {
            throw "$source is not there. Run scripts/FetchRoms.ps1."
        }

        Copy-Item $source $Path -Recurse -Force
    }
}


$previousProfile = $env:CASSO_PROFILE_DIR
$status          = 0

try
{
    if (-not (Test-Path $Cli))
    {
        throw "$Cli is not there. Run scripts/Build.ps1 -Configuration Release -ProgramsOnly."
    }

    $selected = @($programs | Where-Object { $Program.Count -eq 0 -or $Program -contains $_.Name })
    $staging  = Join-Path $workRoot 'out'

    New-DataFolder (Join-Path $workRoot 'data')
    $env:CASSO_PROFILE_DIR = Join-Path $workRoot 'data'

    foreach ($pascal in $Version)
    {
        $folder    = Join-Path $workRoot $pascal
        $outDir    = Join-Path $staging $pascal
        $compile   = Join-Path $folder 'compile.dsk'
        $link      = Join-Path $folder 'link.dsk'
        $processor = if ($pascal -eq '1.3') { '6502' } else { '6500' }

        New-Item -ItemType Directory -Force -Path $folder, $outDir | Out-Null

        if (Test-Apple3 $pascal)
        {
            New-Apple3BootDisk $pascal $compile
            $link = $compile
        }
        else
        {
            New-BootDisk $pascal $compile ($systemFiles + $compilerFiles)
            New-BootDisk $pascal $link    ($systemFiles + @('SYSTEM.ASSMBLER', 'SYSTEM.LINKER', "$processor.OPCODES", "$processor.ERRORS"))
        }

        foreach ($definition in $selected)
        {
            Write-Host "Pascal ${pascal}: $($definition.Name)"

            if ($RoundTrip)
            {
                Test-RoundTrip $pascal $definition (Join-Path $folder $definition.Name) $compile $link $outDir
            }
            else
            {
                Build-Fixture $pascal $definition (Join-Path $folder $definition.Name) $compile $link $fixtureDir $outDir
            }
        }
    }

    foreach ($pascal in $Version)
    {
        $target = Join-Path $fixtureDir $pascal

        New-Item -ItemType Directory -Force -Path $target | Out-Null
        Copy-Item (Join-Path $staging "$pascal/*") $target -Force
    }
}
catch
{
    Write-Host "$_" -ForegroundColor Red
    Write-Host 'No fixture was changed.' -ForegroundColor Red
    $status = 1
}
finally
{
    $env:CASSO_PROFILE_DIR = $previousProfile

    if ($KeepWork)
    {
        Write-Host "The work folder is $workRoot"
    }
    elseif (Test-Path $workRoot)
    {
        Remove-Item -Recurse -Force $workRoot -ErrorAction SilentlyContinue
    }
}

exit $status
