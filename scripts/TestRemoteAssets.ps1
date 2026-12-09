<#
.SYNOPSIS
    Downloads every source of every asset in Resources/AssetCatalog.json and
    checks each against the asset's pinned SHA-256.

.DESCRIPTION
    The emulator falls back through an asset's sources in order, so a dead
    backup goes unnoticed until the primary also fails. This script fetches
    each source in turn and reports any that is unreachable, the wrong size,
    or has a different hash.

    It uses the network, so nothing runs it automatically. Run it after
    editing the catalog, and now and then to catch a source that moved.

    A source with "decode": "woz" requires a built CassoCli.exe. Without one, that
    source is reported as failed rather than passed over.

.PARAMETER Id
    Check only the assets whose id contains this text.

.EXAMPLE
    scripts/TestRemoteAssets.ps1
    scripts/TestRemoteAssets.ps1 -Id Pascal
#>

param (
    [string]$Id = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'AssetCatalog.ps1')

$assets  = @(Get-AssetCatalog | Where-Object { $_.id -like "*$Id*" })
$checked = 0
$failed  = 0

if ($assets.Count -eq 0) {
    Write-Host "No asset id contains '$Id'." -ForegroundColor Red
    exit 1
}

foreach ($asset in $assets) {
    Write-Host $asset.id

    if (@($asset.sources).Count -eq 0) {
        Write-Host '  FAIL  no sources' -ForegroundColor Red
        $failed++
        continue
    }

    foreach ($source in $asset.sources) {
        $checked++

        try {
            $bytes  = Get-AssetSourceBytes $source
            $reason = Test-AssetBytes $asset $source $bytes
        }
        catch {
            $reason = "$_"
        }

        if ($reason) {
            Write-Host "  FAIL  $($source.label): $reason" -ForegroundColor Red
            Write-Host "        $($source.url)" -ForegroundColor DarkGray
            $failed++
        }
        else {
            Write-Host "  OK    $($source.label)" -ForegroundColor Green
        }
    }
}

Write-Host ''
Write-Host "Sources checked: $checked  Failed: $failed"

if ($failed -gt 0) {
    exit 1
}
