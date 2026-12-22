<#
.SYNOPSIS
    Builds ca65 sources with CassoCli cl65 and with ca65 and ld65, and compares
    the output.

.DESCRIPTION
    ld65 uses cc65's apple2-asm configuration, and CassoCli uses its built-in
    configuration of the same title.

    A source with an error in ca65 or ld65 must fail in CassoCli too. A source with
    a construct CassoCli does not support is counted apart from the failures.

.PARAMETER Cc65Root
    The folder of an installed cc65. It has the bin, cfg, and asminc folders.

.PARAMETER Source
    The sources to assemble, with wildcards. Default: UnitTest/Fixtures/Ca65.

.PARAMETER Configuration
    Which CassoCli build to use. Default: whichever is found, Debug first.

.EXAMPLE
    scripts/RunCa65Oracles.ps1 -Cc65Root C:\cc65

.NOTES
    Exit codes: 0 = no differences, 1 = a difference or a failure
#>
[CmdletBinding()]
param (
    [Parameter(Mandatory)]
    [string]$Cc65Root,

    [string[]]$Source,

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot       = Split-Path -Parent $PSScriptRoot
$ca65           = Join-Path $Cc65Root 'bin\ca65.exe'
$ld65           = Join-Path $Cc65Root 'bin\ld65.exe'
$includes       = Join-Path $Cc65Root 'asminc'
$linkerConfig   = Join-Path $Cc65Root 'cfg\apple2-asm.cfg'
$configurations = $Configuration ? @($Configuration) : @('Debug', 'Release')
$cassoCli       = $configurations | ForEach-Object { Join-Path $repoRoot "x64\$_\CassoCli.exe" } |
                                    Where-Object { Test-Path $_ } | Select-Object -First 1
$tempDir        = Join-Path ([System.IO.Path]::GetTempPath()) "ca65-oracles-$PID"
$counts         = @{ Same = 0; Unsupported = 0; Failed = 0 }

if (-not $cassoCli) {
    Write-Host "CassoCli.exe not found. Run scripts/Build.ps1 first." -ForegroundColor Red
    exit 1
}

foreach ($path in $ca65, $ld65, $linkerConfig) {
    if (-not (Test-Path $path)) {
        Write-Host "Not found: $path" -ForegroundColor Red
        exit 1
    }
}

if (-not $Source) {
    $Source = Join-Path $repoRoot 'UnitTest\Fixtures\Ca65\*.s'
}

$files = @(Get-ChildItem -Path $Source -File)

if ($files.Count -eq 0) {
    Write-Host "No sources found: $Source" -ForegroundColor Red
    exit 1
}

function Compare-Output {
    param ([System.IO.FileInfo]$File)

    $objectPath   = Join-Path $tempDir 'reference.o'
    $expectedPath = Join-Path $tempDir 'reference.bin'
    $actualPath   = Join-Path $tempDir 'casso.bin'

    Get-ChildItem $tempDir -File | Remove-Item

    & $ca65 -t apple2 -I $includes -o $objectPath $File.FullName *> $null
    if ($LASTEXITCODE -eq 0) {
        & $ld65 -C $linkerConfig -o $expectedPath $objectPath *> $null
    }
    $isValid = $LASTEXITCODE -eq 0

    $messages = @(& $cassoCli cl65 $File.FullName -I $includes -o $actualPath 2>&1 | ForEach-Object { "$_" })
    $isMade   = Test-Path $actualPath
    $errors   = @($messages | Where-Object { $_ -match ': error: ' })
    $others   = @($errors   | Where-Object { $_ -notmatch ' is not supported' })

    if (-not $isValid) {
        return ($isMade ? @('Failed', 'ca65 has an error for this source and CassoCli does not')
                        : @('Same',   'an error in both'))
    }

    if (-not $isMade) {
        return ($errors.Count -gt 0 -and $others.Count -eq 0 ? @('Unsupported', $errors[0]) : @('Failed', ($others + $messages)[0]))
    }

    $expected = [System.IO.File]::ReadAllBytes($expectedPath)
    $actual   = [System.IO.File]::ReadAllBytes($actualPath)
    $length   = [Math]::Min($expected.Length, $actual.Length)
    $offset   = 0

    while ($offset -lt $length -and $expected[$offset] -eq $actual[$offset]) {
        $offset++
    }

    if ($offset -lt $length -or $expected.Length -ne $actual.Length) {
        return @('Failed', ("differs at offset {0}. CassoCli has {1} bytes and ld65 has {2}" -f $offset, $actual.Length, $expected.Length))
    }

    return @('Same', "$length bytes")
}

$colors = @{ Same = 'Green'; Unsupported = 'Yellow'; Failed = 'Red' }

try {
    New-Item -ItemType Directory -Path $tempDir -Force | Out-Null

    foreach ($file in $files) {
        $result, $detail = Compare-Output $file
        $counts[$result]++
        Write-Host ("  {0,-11} {1} - {2}" -f $result, $file.Name, $detail) -ForegroundColor $colors[$result]
    }
}
finally {
    if (Test-Path $tempDir) {
        Remove-Item -Recurse -Force $tempDir
    }
}

Write-Host ""
Write-Host ("Same: {0}  Unsupported: {1}  Failed: {2}" -f $counts.Same, $counts.Unsupported, $counts.Failed)

exit ($counts.Failed -gt 0 ? 1 : 0)
