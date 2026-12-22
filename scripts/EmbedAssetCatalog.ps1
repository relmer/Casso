<#
.SYNOPSIS
    Writes Resources/AssetCatalog.json into a C++ header as a string constant.

.DESCRIPTION
    CassoEmuCore.vcxproj runs this as a custom build step, so every program
    and test that links CassoEmuCore compiles in the same catalog the scripts
    read. Each line of the JSON becomes one string literal, so every literal
    stays far below the compiler's per-literal limit.
#>

param (
    [Parameter(Mandatory)][string]$In,
    [Parameter(Mandatory)][string]$Out
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

#  MSVC rejects a concatenated string literal over this many bytes (C2026).
$maxBytes = 65535

$text  = [System.IO.File]::ReadAllText($In)
$lines = $text -split "`r?`n"

if ([System.Text.Encoding]::UTF8.GetByteCount($text) -ge $maxBytes) {
    throw "$In is too large to embed as one string constant"
}

$builder = [System.Text.StringBuilder]::new()
[void]$builder.AppendLine('#pragma once')
[void]$builder.AppendLine('')
[void]$builder.AppendLine('//  Generated from Resources/AssetCatalog.json by scripts/EmbedAssetCatalog.ps1.')
[void]$builder.AppendLine('inline constexpr char kAssetCatalogJson[] =')

foreach ($line in $lines) {
    $escaped = $line.Replace('\', '\\').Replace('"', '\"')
    [void]$builder.AppendLine("    `"$escaped\n`"")
}

[void]$builder.AppendLine('    ;')

New-Item -ItemType Directory -Path (Split-Path -Parent $Out) -Force | Out-Null
[System.IO.File]::WriteAllText($Out, $builder.ToString(), [System.Text.UTF8Encoding]::new($false))
