<#
.SYNOPSIS
    Functions over Resources/AssetCatalog.json, dot-sourced by FetchRoms.ps1
    and TestRemoteAssets.ps1.

.DESCRIPTION
    The catalog lists every ROM and disk Casso downloads, each with an ordered
    list of sources. The emulator compiles the same file in, so a source added
    here is one the emulator also falls back to.

    A source may specify a zip entry to extract and a decode step. The only
    decode is "woz", which converts a WOZ image to a 143,360-byte DOS-order
    image through CassoCli's sectorread command, so CassoCli.exe must be built
    for that source.
#>

Set-StrictMode -Version Latest

$script:assetRepoRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition)

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.Net.Http





function Get-AssetCatalog {
    $path = Join-Path $script:assetRepoRoot 'Resources/AssetCatalog.json'

    return (Get-Content -Raw -LiteralPath $path | ConvertFrom-Json).assets
}





function Get-AssetProperty ($object, [string]$name, $default = '') {
    $property = $object.PSObject.Properties[$name]

    if ($null -eq $property) {
        return $default
    }

    return $property.Value
}





function Get-ExpectedSha256 ($asset, $source) {
    $override = Get-AssetProperty $source 'sha256' $null

    if ($null -ne $override) {
        return $override.ToLowerInvariant()
    }

    return (Get-AssetProperty $asset 'sha256').ToLowerInvariant()
}





function Get-Sha256Hex ([byte[]]$bytes) {
    $sha = [System.Security.Cryptography.SHA256]::Create()

    try {
        return ([System.BitConverter]::ToString($sha.ComputeHash($bytes)) -replace '-', '').ToLowerInvariant()
    }
    finally {
        $sha.Dispose()
    }
}





function Find-CassoCli {
    foreach ($config in 'x64/Debug', 'x64/Release', 'ARM64/Debug', 'ARM64/Release') {
        $candidate = Join-Path $script:assetRepoRoot "$config/CassoCli.exe"

        if (Test-Path -LiteralPath $candidate) {
            return $candidate
        }
    }

    return $null
}





function Expand-ZipEntry ([byte[]]$archive, [string]$entryName) {
    $stream = [System.IO.MemoryStream]::new($archive)
    $zip    = [System.IO.Compression.ZipArchive]::new($stream, [System.IO.Compression.ZipArchiveMode]::Read)

    try {
        $entry = $zip.GetEntry($entryName)

        if ($null -eq $entry) {
            throw "zip entry '$entryName' not found"
        }

        $reader = $entry.Open()
        $output = [System.IO.MemoryStream]::new()

        try {
            $reader.CopyTo($output)
            return ,$output.ToArray()
        }
        finally {
            $reader.Dispose()
            $output.Dispose()
        }
    }
    finally {
        $zip.Dispose()
        $stream.Dispose()
    }
}





function ConvertFrom-WozImage ([byte[]]$woz) {
    $cli = Find-CassoCli

    if ($null -eq $cli) {
        throw 'CassoCli.exe must be built to decode a WOZ image'
    }

    $work = Join-Path ([System.IO.Path]::GetTempPath()) ("CassoAsset-" + [guid]::NewGuid())
    New-Item -ItemType Directory -Path $work | Out-Null

    try {
        $wozPath = Join-Path $work 'image.woz'
        $outPath = Join-Path $work 'image.dsk'

        [System.IO.File]::WriteAllBytes($wozPath, $woz)
        & $cli disk sectorread $wozPath --logical --track 0 --sector 0 --count 560 --out $outPath | Out-Null

        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $outPath)) {
            throw "CassoCli could not decode the WOZ image (exit $LASTEXITCODE)"
        }

        return ,[System.IO.File]::ReadAllBytes($outPath)
    }
    finally {
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    }
}





function Get-AssetSourceBytes ($source) {
    $client = [System.Net.Http.HttpClient]::new()

    try {
        $client.DefaultRequestHeaders.UserAgent.ParseAdd('Casso-scripts/1.0')
        $response = $client.GetAsync($source.url).GetAwaiter().GetResult()

        if (-not $response.IsSuccessStatusCode) {
            throw "HTTP $([int]$response.StatusCode)"
        }

        $bytes = $response.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult()
    }
    finally {
        $client.Dispose()
    }

    $zipEntry = Get-AssetProperty $source 'zipEntry'

    if ($zipEntry) {
        $bytes = Expand-ZipEntry $bytes $zipEntry
    }

    if ((Get-AssetProperty $source 'decode') -eq 'woz') {
        $bytes = ConvertFrom-WozImage $bytes
    }

    return ,$bytes
}





#  Returns an empty string when the bytes are the asset, or the reason they
#  are not.
function Test-AssetBytes ($asset, $source, [byte[]]$bytes) {
    $expected = Get-ExpectedSha256 $asset $source

    if ($bytes.Length -ne $asset.size) {
        return "size $($bytes.Length), expected $($asset.size)"
    }

    if (-not $expected) {
        return 'no SHA-256 pinned'
    }

    $actual = Get-Sha256Hex $bytes

    if ($actual -ne $expected) {
        return "SHA-256 $actual, expected $expected"
    }

    return ''
}
