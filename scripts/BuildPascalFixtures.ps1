<#
.SYNOPSIS
    Rebuilds the Pascal fixtures that the Pascal source debugging tests read.

.DESCRIPTION
    Compiles each program in UnitTest/Fixtures/Debugger/Pascal with every
    version of Apple Pascal, in a headless Casso, and copies the listing and
    the code file into the folder of that version. The tests read those files
    and never run a compiler.

    Apple's disks are not in the repository. scripts/FetchStockDisks.ps1
    downloads them, and this script stops when one is absent. Nothing is
    written to them: each run starts from a boot disk made from copies.

    Each command is typed only after its prompt is on the text
    screen. When a prompt doesn't appear, the script stops with the text of
    the screen, which has the compiler's message on it.

    No checked-in file changes unless every program of every version compiled.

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
    Exit codes: 0 = every fixture was rebuilt, 1 = one failed and nothing changed.
#>
[CmdletBinding()]
param (
    [string[]]$Version = @('1.0', '1.1', '1.2', '1.3'),
    [string[]]$Program = @(),
    [string]$Cli,
    [switch]$KeepWork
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
#  units compiled before it, the assembly source linked into it, and whether a
#  listing and a code file are checked in for it.
$programs = @(
    @{ Name = 'loops' },
    @{ Name = 'loops2' },
    @{ Name = 'types' },
    @{ Name = 'layouts' },
    @{ Name = 'figures' },
    @{ Name = 'segments'; Texts = @('common.pas'); Units = @('figures') },
    @{ Name = 'asmcall';  Assembly = 'peek.asm' },
    @{ Name = 'errors' },
    @{ Name = 'tour' }
)

#  The files each boot disk has. 6500.* is 6502.* on 1.3.
$systemFiles   = @('SYSTEM.APPLE', 'SYSTEM.PASCAL', 'SYSTEM.MISCINFO', 'SYSTEM.LIBRARY', 'SYSTEM.CHARSET', 'SYSTEM.SYNTAX')
$compilerFiles = @('SYSTEM.COMPILER')

#  Where a file comes from. 1.3's APPLE0 image has seven damaged bytes in its
#  compiler, so the compiler is read from APPLE2, where it is not damaged. The
#  other versions' compilers are the same on every disk that has one.
$sourceDisks = @(1, 2, 0, 3)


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
        if ("$line" -match '^([A-Z0-9][A-Z0-9./]*)\s+\d+\s')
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


function Add-TextFile
{
    param ([string]$Image, [string]$Source, [string]$Name)

    $temp = "$Image.txt"
    $text = [IO.File]::ReadAllText($Source) -replace "`r`n", "`n"

    [IO.File]::WriteAllText($temp, $text, (New-Object Text.ASCIIEncoding))
    Invoke-Disk @('put', $Image, $temp, '--as', "$Name.TEXT", '--text') | Out-Null
}


#  The debugger command that stops when $Text is on the 40-column text screen
#  at a row's start: a write breakpoint on its last character, with a condition
#  on the others. Letters are stored as $81 to $9A.
function Get-PromptBreakpoint
{
    param ([string]$Text, [int]$Row)

    $start = 0x400 + ($Row % 8) * 0x80 + [int][math]::Floor($Row / 8) * 40
    $last  = $Text.Length - 1
    $terms = @()

    for ($i = 0; $i -le $last; $i++)
    {
        $code = [int][char]::ToUpperInvariant($Text[$i])
        $code = if ($code -ge 0x40) { ($code -band 0x3F) -bor 0x80 } else { $code -bor 0x80 }

        if ($Text[$i] -eq ' ')
        {
            continue
        }

        $terms += if ($i -eq $last) { 'VALUE=={0:X2}' -f $code } else { '*{0:X}=={1:X2}' -f ($start + $i), $code }
    }

    return 'BPMW {0:X} IF {1}' -f ($start + $last), ($terms -join ' && ')
}


function Get-ScreenText
{
    param ([string]$Path)

    $bytes = [IO.File]::ReadAllBytes($Path)
    $rows  = for ($row = 0; $row -lt 24; $row++)
    {
        $start = ($row % 8) * 0x80 + [int][math]::Floor($row / 8) * 40
        $chars = for ($i = 0; $i -lt 40; $i++)
        {
            $code = $bytes[$start + $i] -band 0x7F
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
    param ([string]$Folder, [string]$BootDisk, [string]$WorkDisk, [object[]]$Steps)

    $script = Join-Path $Folder 'steps.txt'
    $screen = Join-Path $Folder 'screen.bin'
    $lines  = @("BUDGET $promptCycles")

    foreach ($step in $Steps)
    {
        $lines += 'BPC *', (Get-PromptBreakpoint $step.Prompt $step.Row), 'G', "BSAVE `"$screen`" 400,400"

        if ($step.Keys)
        {
            $lines += 'KEY ' + (($step.Keys.ToCharArray() | ForEach-Object { '{0:X2}' -f ([int]$_ -bor 0x80) }) -join ' ')
        }
    }

    [IO.File]::WriteAllLines($script, $lines)

    $output = & $Cli debug --machine Apple2Plus --disk1 $BootDisk --disk2 $WorkDisk --script $script --write-disks 2>&1

    if ($LASTEXITCODE -ne 0 -or ($output -match '^Budget at'))
    {
        $text = if (Test-Path $screen) { Get-ScreenText $screen } else { $output -join "`n" }

        throw "A prompt did not appear. The screen was:`n$text"
    }

    return Get-ScreenText $screen
}


function Get-CompileSteps
{
    param ([string]$PascalVersion, [string]$Name)

    $command = @{ Prompt = 'COMMAND:'; Row = 0; Keys = 'C' }
    $end     = @{ Prompt = 'COMMAND:'; Row = 0; Keys = '' }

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
    param ([string]$PascalVersion, $Definition, [string]$Folder, [string]$CompileDisk, [string]$LinkDisk, [string]$OutDir)

    $name     = $Definition.Name
    $upper    = $name.ToUpperInvariant()
    $boot     = Join-Path $Folder 'boot.dsk'
    $work     = Join-Path $Folder 'work.dsk'
    $units    = @(if ($Definition.ContainsKey('Units')) { $Definition.Units })
    $texts    = @(if ($Definition.ContainsKey('Texts')) { $Definition.Texts })
    $assembly = if ($Definition.ContainsKey('Assembly')) { $Definition.Assembly } else { $null }
    $library  = $null
    $result   = $upper

    New-Item -ItemType Directory -Force -Path $Folder | Out-Null
    Invoke-Disk @('create', $work, '--format', 'pascal', '--volume', 'WORK') | Out-Null

    foreach ($file in @($units | ForEach-Object { "$_.pas" }) + $texts + "$name.pas" + @($assembly))
    {
        if ($file)
        {
            Add-TextFile $work (Join-Path $fixtureDir $file) ([IO.Path]::GetFileNameWithoutExtension($file).ToUpperInvariant())
        }
    }

    foreach ($unit in $units)
    {
        $library = $unit.ToUpperInvariant()
        Copy-Item $CompileDisk $boot -Force
        Invoke-Pascal $Folder $boot $work (Get-CompileSteps $PascalVersion $library) | Out-Null
    }

    #  The compiler writes the listing to SYSTEM.LST.TEXT on the boot disk.
    Copy-Item $CompileDisk $boot -Force
    Invoke-Pascal $Folder $boot $work (Get-CompileSteps $PascalVersion $upper) | Out-Null
    Invoke-Disk @('get', $boot, 'SYSTEM.LST.TEXT', '--text', '--out', (Join-Path $OutDir "$name.listing.txt")) | Out-Null

    if ($assembly)
    {
        $library = [IO.Path]::GetFileNameWithoutExtension($assembly).ToUpperInvariant()
        Copy-Item $LinkDisk $boot -Force
        $screen = Invoke-Pascal $Folder $boot $work (Get-AssembleSteps $PascalVersion $library)

        if ($screen -notmatch '(?m)^\s*0\s+ERRORS FLAGGED')
        {
            throw "The assembler reported an error:`n$screen"
        }
    }

    if ($library)
    {
        $result = 'LINKED'
        Copy-Item $LinkDisk $boot -Force
        Invoke-Pascal $Folder $boot $work (Get-LinkSteps $PascalVersion $upper $library $result) | Out-Null
    }

    if ((Get-DiskFileNames $work) -notcontains "$result.CODE")
    {
        throw "The compiler wrote no $result.CODE."
    }

    Invoke-Disk @('get', $work, "$result.CODE", '--out', (Join-Path $OutDir "$name.code")) | Out-Null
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
        New-BootDisk $pascal $compile ($systemFiles + $compilerFiles)
        New-BootDisk $pascal $link    ($systemFiles + @('SYSTEM.ASSMBLER', 'SYSTEM.LINKER', "$processor.OPCODES", "$processor.ERRORS"))

        foreach ($definition in $selected)
        {
            Write-Host "Apple Pascal ${pascal}: $($definition.Name)"
            Build-Fixture $pascal $definition (Join-Path $folder $definition.Name) $compile $link $outDir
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
