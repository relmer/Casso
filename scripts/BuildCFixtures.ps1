<#
.SYNOPSIS
    Rebuilds the llvm-mos C fixtures the C source debugging tests read.

.DESCRIPTION
    Builds each program in UnitTest/Fixtures/Debugger/LlvmMos with
    mos-apple2-clang from llvm-mos-sdk v23.4.0, and copies the resulting
    <name>.sys and <name>.sys.elf back into that folder.

    The SDK is not in the repository. This script downloads
    llvm-mos-windows.7z (about 208 MB) from the project's GitHub release into
    %LOCALAPPDATA%\Programs\llvm-mos-sdk-23.4.0, checks it against a pinned
    SHA-256, and extracts it. A copy that is already installed is reused. On a
    hash mismatch the script stops before it extracts anything or changes any
    fixture.

    Each program is built in a temporary folder with -ffile-prefix-map options
    for the build folder and the SDK folder, so no path from the machine that
    built it is in the ELF.

    Windows tar (bsdtar) extracts the archive when it can read the format.
    Otherwise 7-Zip is required: https://www.7-zip.org/

.PARAMETER Force
    Download and extract the SDK again even when a copy is installed.

.NOTES
    This script and FetchRoms.ps1 are the only scripts that fetch a binary.
#>
[CmdletBinding()]
param (
    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$repoRoot  = Split-Path -Parent $scriptDir

$sdkVersion = '23.4.0'
$sdkUrl     = "https://github.com/llvm-mos/llvm-mos-sdk/releases/download/v$sdkVersion/llvm-mos-windows.7z"
$sdkSha256  = '1ccfee003fd0cbbe9311b285ebb8c46548f036d3a32ac9cf2881fe46e9cb0a52'
$sdkDir     = Join-Path $env:LOCALAPPDATA "Programs\llvm-mos-sdk-$sdkVersion"
$fixtureDir = Join-Path $repoRoot 'UnitTest\Fixtures\Debugger\LlvmMos'

#  Each program: output name and the sources it links, relative to $fixtureDir.
$programs = @(
    @{ Name = 'bounce'; Sources = @('bounce.c') },
    @{ Name = 'calls';  Sources = @('calls.c', 'area.c') }
)


function Find-Compiler
{
    param ([string]$Root)

    $found = $null

    if (Test-Path $Root)
    {
        $found = Get-ChildItem -Path $Root -Recurse -Include 'mos-apple2-clang.exe', 'mos-apple2-clang.bat' -File -ErrorAction SilentlyContinue |
                 Select-Object -First 1
    }

    return $found
}


function Expand-Sdk
{
    param ([string]$Archive, [string]$Destination)

    $tar = Join-Path $env:SystemRoot 'System32\tar.exe'

    New-Item -ItemType Directory -Force -Path $Destination | Out-Null

    if (Test-Path $tar)
    {
        & $tar -xf $Archive -C $Destination 2>$null

        if ($LASTEXITCODE -eq 0)
        {
            return
        }

        Write-Host 'Windows tar could not read the archive; trying 7-Zip.'
    }

    $sevenZip = @(
        (Join-Path $env:ProgramFiles '7-Zip\7z.exe'),
        (Join-Path ${env:ProgramFiles(x86)} '7-Zip\7z.exe')
    ) | Where-Object { Test-Path $_ } | Select-Object -First 1

    if (-not $sevenZip)
    {
        $onPath = Get-Command 7z.exe -ErrorAction SilentlyContinue

        if ($onPath)
        {
            $sevenZip = $onPath.Source
        }
    }

    if (-not $sevenZip)
    {
        throw 'Cannot extract llvm-mos-windows.7z: Windows tar cannot read it and 7-Zip is not installed. Get 7-Zip from https://www.7-zip.org/ and run this script again.'
    }

    & $sevenZip x $Archive "-o$Destination" -y | Out-Null

    if ($LASTEXITCODE -ne 0)
    {
        throw "7-Zip failed to extract the archive (exit $LASTEXITCODE)."
    }
}


function Install-Sdk
{
    $work    = Join-Path ([IO.Path]::GetTempPath()) ("llvm-mos-fetch-" + [guid]::NewGuid().ToString('N'))
    $archive = Join-Path $work 'llvm-mos-windows.7z'
    $staging = Join-Path $work 'extracted'

    New-Item -ItemType Directory -Force -Path $work | Out-Null

    try
    {
        Write-Host "Downloading $sdkUrl"
        Invoke-WebRequest -Uri $sdkUrl -OutFile $archive -UseBasicParsing

        $actual = (Get-FileHash -Path $archive -Algorithm SHA256).Hash.ToLowerInvariant()

        if ($actual -ne $sdkSha256)
        {
            throw "SHA-256 mismatch for llvm-mos-windows.7z. The hash should be $sdkSha256 but is $actual. No fixture was changed."
        }

        Expand-Sdk -Archive $archive -Destination $staging

        if (-not (Find-Compiler -Root $staging))
        {
            throw 'The extracted SDK has no mos-apple2-clang.'
        }

        if (Test-Path $sdkDir)
        {
            Remove-Item -Recurse -Force $sdkDir
        }

        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $sdkDir) | Out-Null
        Move-Item -Path $staging -Destination $sdkDir
    }
    finally
    {
        Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
    }
}


function Build-Program
{
    param ($Program, [string]$Clang)

    $build = Join-Path ([IO.Path]::GetTempPath()) ("casso-cfixture-" + $Program.Name + '-' + [guid]::NewGuid().ToString('N'))
    $out   = "$($Program.Name).sys"

    New-Item -ItemType Directory -Force -Path $build | Out-Null

    try
    {
        foreach ($source in $Program.Sources)
        {
            # The ELF contains an MD5 of each source, so the bytes must be the
            # same whether the checkout converted line endings or not.
            $text = (Get-Content -Raw -Path (Join-Path $fixtureDir $source)) -replace "`r`n", "`n"
            [IO.File]::WriteAllText((Join-Path $build $source), $text, (New-Object Text.UTF8Encoding $false))
        }

        $buildFull = (Resolve-Path $build).Path
        $sdkFull   = (Resolve-Path $sdkDir).Path

        Push-Location $build

        try
        {
            $clangArgs = @('-Os', '-g',
                           "-ffile-prefix-map=$buildFull=.",
                           "-ffile-prefix-map=$sdkFull=llvm-mos-sdk",
                           '-o', $out) + $Program.Sources

            & $Clang @clangArgs

            if ($LASTEXITCODE -ne 0)
            {
                throw "mos-apple2-clang failed for $($Program.Name) (exit $LASTEXITCODE)."
            }
        }
        finally
        {
            Pop-Location
        }

        foreach ($file in @($out, "$out.elf"))
        {
            $path = Join-Path $build $file

            if (-not (Test-Path $path))
            {
                throw "The build of $($Program.Name) did not produce $file."
            }

            Copy-Item -Path $path -Destination (Join-Path $fixtureDir $file) -Force
            Write-Host "  $file"
        }
    }
    finally
    {
        Remove-Item -Recurse -Force $build -ErrorAction SilentlyContinue
    }
}


$compiler = $null

if (-not $Force)
{
    $compiler = Find-Compiler -Root $sdkDir
}

if (-not $compiler)
{
    Install-Sdk
    $compiler = Find-Compiler -Root $sdkDir
}

if (-not $compiler)
{
    throw "No mos-apple2-clang under $sdkDir."
}

Write-Host "Using $($compiler.FullName)"

foreach ($program in $programs)
{
    Write-Host "Building $($program.Name)"
    Build-Program -Program $program -Clang $compiler.FullName
}

Write-Host 'Done.'
