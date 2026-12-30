<#
.SYNOPSIS
    Run the ZEXDOC and ZEXALL Z80 instruction exercisers on Casso's Z80.

.DESCRIPTION
    The exercisers run every Z80 instruction over long series of operands and
    compare a CRC of the registers and flags with the CRC from a real Z80. The
    per-instruction vectors check one instruction at a time, so run both after
    a change to CassoCore/Z80. See docs/testing.md.

    1. Downloads Frank Cringle's exercisers from mdfs.net and checks their
       SHA-256. They are CP/M programs, which Windows can't execute.
    2. Builds the solution, unless -SkipBuild is given
    3. Runs the Z80ExerciserTests scenario class
    4. Deletes the download. The exercisers are GPL, so they aren't committed.

.PARAMETER Configuration
    Build configuration (default: Release, since a run is billions of
    instructions)

.PARAMETER SkipBuild
    Run the test DLL that is already built

.NOTES
    Exit codes: 0 = success, 1 = failure
#>
[CmdletBinding()]
param (
    [string] $Configuration = 'Release',
    [switch] $SkipBuild
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$url      = 'https://mdfs.net/Software/Z80/Exerciser/CPM.zip'
$programs = @{
    'zexdoc.com' = 'AE5CAF315612EC8814272583F5CA3FA64DDBB10340C0C53899AC334BCB330E10'
    'zexall.com' = 'D2242B91EE8845102CAB989163CAFD24BAA64290B3D16485A90CAAB435763A67'
}

$folder = Join-Path ([System.IO.Path]::GetTempPath()) "CassoZ80Exercisers-$PID"

try {
    New-Item -ItemType Directory -Path $folder | Out-Null

    $archive = Join-Path $folder 'exercisers.zip'

    curl.exe --fail -sL -o $archive $url
    if ($LASTEXITCODE -ne 0) { throw "Could not download $url (curl exit $LASTEXITCODE)." }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [System.IO.Compression.ZipFile]::OpenRead($archive)

    try {
        foreach ($name in $programs.Keys) {
            $target = Join-Path $folder $name
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($zip.GetEntry($name), $target)

            $hash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
            if ($hash -ne $programs[$name]) { throw "$name has SHA-256 $hash, and it should be $($programs[$name])." }
        }
    }
    finally {
        $zip.Dispose()
    }

    if (-not $SkipBuild) {
        & pwsh -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\Build.ps1" -Configuration $Configuration
        if ($LASTEXITCODE -ne 0) { throw 'The build failed.' }
    }

    $env:CASSO_Z80_EXERCISER_DIR = $folder

    & pwsh -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\RunTests.ps1" -Scenario -Configuration $Configuration -Filter Z80Exerciser
    if ($LASTEXITCODE -ne 0) { throw 'The exercisers failed.' }
}
catch {
    Write-Host $_ -ForegroundColor Red
    exit 1
}
finally {
    Remove-Item Env:CASSO_Z80_EXERCISER_DIR -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $folder -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host "`nSUCCESS" -ForegroundColor Green
exit 0
