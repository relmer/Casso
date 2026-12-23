<#
.SYNOPSIS
    Builds ca65 source sets with cc65's tools and with CassoCli's, and compares
    the programs.

.DESCRIPTION
    A source set is one source file, or a folder whose .s files are linked
    into one program. The .s files of each subfolder are put into a library
    with ar65, and the libraries are linked after the program's files, in the
    order of the folders. CassoCli ar65 must write the same bytes for each
    library, and CassoCli od65 must print the same text for each object file.
    Each set is built four ways:

        cc65     ca65 and ld65
        object   CassoCli ca65 and ld65
        linker   ca65 and CassoCli ld65
        casso    CassoCli ca65 and CassoCli ld65

    The four programs must be equal, or all four builds must fail. A build
    that uses CassoCli ld65 is skipped when CassoCli has no ld65 command.

    A source with a construct CassoCli does not support is counted apart from
    the failures.

.PARAMETER Cc65Root
    The folder of an installed cc65. It has the bin, cfg, and asminc folders.

.PARAMETER Source
    The source sets, with wildcards. Default: each source in
    UnitTest/Fixtures/Ca65, and each folder in UnitTest/Fixtures/Cc65Library.

.PARAMETER Library
    Libraries to link after the files of each set, such as an apple2.lib from
    scripts/BuildCc65TestLibrary.ps1.

.PARAMETER LinkerConfig
    The linker configuration. Default: cc65's cfg/apple2-asm.cfg.

.PARAMETER Configuration
    Which CassoCli build to use. Default: whichever is found, Debug first.

.EXAMPLE
    scripts/RunCc65Oracles.ps1 -Cc65Root C:\cc65

.NOTES
    Exit codes: 0 = no differences, 1 = a difference or a failure
#>
[CmdletBinding()]
param (
    [Parameter(Mandatory)]
    [string]$Cc65Root,

    [string[]]$Source,

    [string[]]$Library = @(),

    [string]$LinkerConfig,

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot       = Split-Path -Parent $PSScriptRoot
$ca65           = Join-Path $Cc65Root 'bin\ca65.exe'
$ld65           = Join-Path $Cc65Root 'bin\ld65.exe'
$ar65           = Join-Path $Cc65Root 'bin\ar65.exe'
$od65           = Join-Path $Cc65Root 'bin\od65.exe'
$includes       = Join-Path $Cc65Root 'asminc'
$configurations = $Configuration ? @($Configuration) : @('Debug', 'Release')
$cassoCli       = $configurations | ForEach-Object { Join-Path $repoRoot "x64\$_\CassoCli.exe" } |
                                    Where-Object { Test-Path $_ } | Select-Object -First 1
$tempDir        = Join-Path ([System.IO.Path]::GetTempPath()) "cc65-oracles-$PID"
$counts         = @{ Same = 0; Unsupported = 0; Failed = 0 }
$colors         = @{ Same = 'Green'; Unsupported = 'Yellow'; Failed = 'Red' }

if (-not $LinkerConfig) {
    $LinkerConfig = Join-Path $Cc65Root 'cfg\apple2-asm.cfg'
}

if (-not $cassoCli) {
    Write-Host "CassoCli.exe not found. Run scripts/Build.ps1 first." -ForegroundColor Red
    exit 1
}

foreach ($path in @($ca65, $ld65, $ar65, $od65, $LinkerConfig) + $Library) {
    if (-not (Test-Path $path)) {
        Write-Host "Not found: $path" -ForegroundColor Red
        exit 1
    }
}

if (-not $Source) {
    $Source = @((Join-Path $repoRoot 'UnitTest\Fixtures\Ca65\*.s'), (Join-Path $repoRoot 'UnitTest\Fixtures\Cc65Library\*'))
}

$Library = @($Library | ForEach-Object { (Resolve-Path $_).Path })

$sets = @(Get-Item -Path $Source)

if ($sets.Count -eq 0) {
    Write-Host "No sources found: $Source" -ForegroundColor Red
    exit 1
}

& $cassoCli ld65 --help *> $null
$hasLinker = $LASTEXITCODE -eq 0
$builds    = $hasLinker ? @('cc65', 'object', 'linker', 'casso') : @('cc65', 'object')

# Returns the path of a library with the sources of the folder, or nothing when
# a source does not assemble or the library of CassoCli ar65 is different.
function Build-Library {
    param ([System.IO.DirectoryInfo]$Folder)

    $target  = Join-Path $tempDir 'libraries' $Folder.Name
    $path    = "$target.lib"
    $objects = @()

    New-Item -ItemType Directory -Path $target -Force | Out-Null

    foreach ($file in Get-ChildItem -Path $Folder.FullName -Filter '*.s' -File | Sort-Object Name) {
        $objects += Join-Path $target ($file.BaseName + '.o')
        & $ca65 -I $includes -o $objects[-1] $file.FullName | Out-Host

        if ($LASTEXITCODE -ne 0) {
            return
        }
    }

    & $ar65 a $path @objects | Out-Host

    if ($LASTEXITCODE -eq 0 -and (Test-Library $path $objects)) {
        return $path
    }
}

# True when CassoCli ar65 writes the library that ar65 did.
function Test-Library {
    param ([string]$Path, [string[]]$Objects)

    $cassoPath = "$Path.casso"

    & $cassoCli ar65 a $cassoPath @Objects *> $null

    if ((Test-Path $cassoPath) -and (Get-FileHash $cassoPath).Hash -eq (Get-FileHash $Path).Hash) {
        return $true
    }

    Write-Host "CassoCli ar65 writes a different library: $Path" -ForegroundColor Red
    return $false
}

# True when CassoCli od65 prints the same text as od65 for every object.
function Test-Dump {
    param ([string[]]$Objects)

    $real  = @(& $od65 --dump-all @Objects 2>$null) -join "`n"
    $casso = @(& $cassoCli od65 --dump-all @Objects 2>$null) -join "`n"

    return $real -ceq $casso
}

function Build-Program {
    param ([string]$Build, [System.IO.FileInfo[]]$Files, [string[]]$Libraries)

    $folder      = Join-Path $tempDir $Build
    $program     = Join-Path $folder 'program.bin'
    $useCasso    = $Build -in 'object', 'casso'
    $linkCasso   = $Build -in 'linker', 'casso'
    $objects     = @()
    $unsupported = $null

    New-Item -ItemType Directory -Path $folder -Force | Out-Null
    Get-ChildItem $folder -File | Remove-Item

    foreach ($file in $Files) {
        $object   = Join-Path $folder ($file.BaseName + '.o')
        $objects += $object

        if ($useCasso) {
            $messages = @(& $cassoCli ca65 $file.FullName -I $includes -o $object 2>&1 | ForEach-Object { "$_" })
            $errors   = @($messages | Where-Object { $_ -match ': error: ' })

            if ($errors.Count -gt 0 -and @($errors | Where-Object { $_ -notmatch ' is not supported' }).Count -eq 0) {
                $unsupported = $errors[0]
            }
        }
        else {
            & $ca65 -I $includes -o $object $file.FullName *> $null
        }

        if (-not (Test-Path $object)) {
            return @{ Bytes = $null; Unsupported = $unsupported; Problem = $null }
        }
    }

    if (-not (Test-Dump $objects)) {
        return @{ Bytes = $null; Unsupported = $null; Problem = 'CassoCli od65 prints different text' }
    }

    if ($linkCasso) {
        & $cassoCli ld65 -C $LinkerConfig -o $program @objects @Libraries *> $null
    }
    else {
        & $ld65 -C $LinkerConfig -o $program @objects @Libraries *> $null
    }

    # CassoCli ld65 exits with 5 when it links with warnings.
    if ($LASTEXITCODE -notin ($linkCasso ? @(0, 5) : @(0)) -or -not (Test-Path $program)) {
        return @{ Bytes = $null; Unsupported = $null; Problem = $null }
    }

    return @{ Bytes = [System.IO.File]::ReadAllBytes($program); Unsupported = $null; Problem = $null }
}

function Compare-Set {
    param ([System.IO.FileSystemInfo]$Set)

    $files     = @($Set.PSIsContainer ? (Get-ChildItem -Path $Set.FullName -Filter '*.s' -File) : $Set)
    $folders   = @($Set.PSIsContainer ? (Get-ChildItem -Path $Set.FullName -Directory | Sort-Object Name) : @())
    $libraries = @()

    Remove-Item -Recurse -Force (Join-Path $tempDir 'libraries') -ErrorAction Ignore

    foreach ($folder in $folders) {
        $path = Build-Library $folder

        if (-not $path) {
            return @('Failed', "the library $($folder.Name) can't be built, or CassoCli ar65 writes a different one")
        }

        $libraries += $path
    }

    $libraries += $Library
    $first      = Build-Program 'cc65' $files $libraries
    $expected   = $first.Bytes

    if ($first.Problem) {
        return @('Failed', $first.Problem)
    }

    foreach ($build in $builds | Select-Object -Skip 1) {
        $result = Build-Program $build $files $libraries
        $actual = $result.Bytes

        if ($result.Problem) {
            return @('Failed', $result.Problem)
        }

        if ($null -eq $expected -and $null -eq $actual) {
            continue
        }

        if ($null -ne $expected -and $result.Unsupported) {
            return @('Unsupported', $result.Unsupported)
        }

        if ($null -eq $expected) {
            return @('Failed', "the $build build has a program and the cc65 build has an error")
        }

        if ($null -eq $actual) {
            return @('Failed', "the $build build has an error and the cc65 build has a program")
        }

        $length = [Math]::Min($expected.Length, $actual.Length)
        $offset = 0

        while ($offset -lt $length -and $expected[$offset] -eq $actual[$offset]) {
            $offset++
        }

        if ($offset -lt $length -or $expected.Length -ne $actual.Length) {
            return @('Failed', ("the {0} build differs at offset {1}. It has {2} bytes and the cc65 build has {3}" -f
                                $build, $offset, $actual.Length, $expected.Length))
        }
    }

    return @('Same', ($null -eq $expected ? 'an error in every build' : "$($expected.Length) bytes"))
}

try {
    New-Item -ItemType Directory -Path $tempDir -Force | Out-Null

    if (-not $hasLinker) {
        Write-Host "CassoCli has no ld65 command. Skipping the linker and casso builds." -ForegroundColor Yellow
    }

    foreach ($set in $sets) {
        $result, $detail = Compare-Set $set
        $counts[$result]++
        Write-Host ("  {0,-11} {1} - {2}" -f $result, $set.Name, $detail) -ForegroundColor $colors[$result]
    }
}
finally {
    if (Test-Path $tempDir) {
        Remove-Item -Recurse -Force $tempDir
    }
}

Write-Host ""
Write-Host ("Same: {0}  Unsupported: {1}  Failed: {2}" -f $counts.Same, $counts.Unsupported, $counts.Failed)

exit ($counts.Failed -eq 0 ? 0 : 1)
