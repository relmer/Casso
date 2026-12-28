<#
.SYNOPSIS
    Provisions the copyrighted machine ROMs Casso does not ship.

.DESCRIPTION
    Downloads each ROM from its upstream home and places it where Casso, or
    the unit suite, expects it. Nothing in this table is committed to the
    repository: the ROMs are Apple's, and the repository carries the
    emulator, the configuration that names each ROM, and this script.

    The ROMs are the rows of Resources/AssetCatalog.json that have a folder,
    the same table the emulator compiles in to provision the same files on
    first launch. Each row's sources are tried in order, and a download is
    kept only when its SHA-256 matches the row's.

    Default layout is the data folder a developer build uses, CassoData under
    the repo root. A build run from this checkout reads its ROMs from there:

      CassoData/Machines/<MachineName>/<rom>   per-machine system + character ROMs
      CassoData/Devices/DiskII/<rom>           shared device firmware

    Every checkout and worktree has its own CassoData folder, so a new
    worktree gets its ROMs by running this script once.

    -Fixtures writes the flat layout the unit suite reads instead:

      UnitTest/Fixtures/<rom>

    It also fetches each disk row with a scenarioFixture folder, such as the
    SiderWare disks the Sider scenario tests read, into that folder.

    A file already present at the right size is left alone unless -Force is
    given.

    When a download fails from every source, the script repeats it for about
    five minutes, after the other files.

.PARAMETER Fixtures
    Write into UnitTest/Fixtures/ (flat) rather than into CassoData.

.PARAMETER Verify
    Download nothing. Report which files are present at the right size and
    exit 1 if any is not. RunTests.ps1 runs this before launching vstest so
    a missing ROM fails the run with its name rather than letting the tests
    that need it go quietly untested.

.PARAMETER Force
    Re-download files that already exist.

.NOTES
    The catalog's AppleWin URLs are pinned to a commit so a rename upstream
    cannot break a fresh clone or a CI run without someone choosing to take
    it. Bump the SHA deliberately, then run scripts/TestRemoteAssets.ps1.
#>

param (
    [switch]$Fixtures,
    [switch]$Verify,
    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$repoRoot  = Split-Path -Parent $scriptDir
$dataRoot  = Join-Path $repoRoot 'CassoData'

. (Join-Path $scriptDir 'AssetCatalog.ps1')

#  Every catalog row with a folder under the data folder is a ROM a machine or
#  card reads. The same upstream file can appear more than once under
#  different destinations: the ][ and ][+ share a character generator, the
#  //e, Enhanced //e and //c share the MouseText one, and each machine's
#  folder is kept self-contained.
$romFiles = @(Get-AssetCatalog | Where-Object { (Get-AssetProperty $_ 'dir') -ne '' })

#  The flat fixture layout wants each file once. Two rows that differ only in
#  folder collapse to one here, and a row only a running build reads is left
#  out.
if ($Fixtures) {
    $seen     = @{}
    $romFiles = @($romFiles | Where-Object {
        $keep = (Get-AssetProperty $_ 'fixture' $false) -and -not $seen.ContainsKey($_.file)
        $seen[$_.file] = $true
        $keep
    })

    #  The disks the scenario tests read, each into its own fixture folder.
    #  -Verify checks only the unit suite's ROMs.
    if (-not $Verify) {
        $romFiles += @(Get-AssetCatalog | Where-Object { (Get-AssetProperty $_ 'scenarioFixture') -ne '' })
    }
}

$downloaded = 0
$present    = 0
$failed     = 0
$pending    = @()

foreach ($rom in $romFiles) {
    $fixtureDir = if ($Fixtures) { Get-AssetProperty $rom 'scenarioFixture' 'UnitTest/Fixtures' } else { '' }
    $destDir    = if ($Fixtures) { Join-Path $repoRoot $fixtureDir } else { Join-Path $dataRoot $rom.dir }
    $destPath   = Join-Path $destDir $rom.file
    $label      = if ($Fixtures) { "$fixtureDir/$($rom.file)" } else { "CassoData/$($rom.dir)/$($rom.file)" }

    if (-not $Verify -and -not (Test-Path $destDir)) {
        New-Item -ItemType Directory -Path $destDir -Force | Out-Null
    }

    if ((Test-Path $destPath) -and -not $Force) {
        $fileSize = (Get-Item $destPath).Length

        if ($fileSize -eq $rom.size) {
            if (-not $Verify) {
                Write-Host "  OK    $label ($($rom.description)) -- already present" -ForegroundColor DarkGray
            }
            $present++
            continue
        }

        if ($Verify) {
            Write-Host "  SIZE  $label -- $fileSize bytes, expected $($rom.size)" -ForegroundColor Red
            $failed++
            continue
        }

        Write-Host "  SIZE  $label -- wrong size ($fileSize, expected $($rom.size)), re-downloading" -ForegroundColor Yellow
    }
    elseif ($Verify) {
        Write-Host "  MISSING  $label ($($rom.description))" -ForegroundColor Red
        $failed++
        continue
    }

    $pending += [pscustomobject]@{ Rom = $rom; Path = $destPath; Label = $label; Reasons = @() }
}

#  The first pass downloads every file, and each later one only the files that
#  failed. A server outage usually ends within a few minutes, so the pauses
#  add up to about five.
foreach ($delay in 0, 5, 10, 20, 40, 60, 60, 60, 60) {
    if ($pending.Count -eq 0) {
        break
    }

    if ($delay -gt 0) {
        Write-Host "  $($pending.Count) file(s) failed. Trying again in $delay seconds." -ForegroundColor Yellow
        Start-Sleep -Seconds $delay
    }

    $stillPending = @()

    foreach ($item in $pending) {
        Write-Host "  GET   $($item.Label) ($($item.Rom.description))..." -NoNewline

        $served       = $null
        $item.Reasons = @()

        foreach ($source in $item.Rom.sources) {
            try {
                $bytes  = Get-AssetSourceBytes $source
                $reason = Test-AssetBytes $item.Rom $source $bytes
            }
            catch {
                $reason = "$_"
            }

            if (-not $reason) {
                [System.IO.File]::WriteAllBytes($item.Path, $bytes)
                $served = $source.label
                break
            }

            $item.Reasons += "$($source.label): $reason"
        }

        if ($served) {
            Write-Host " OK (from $served)" -ForegroundColor Green
            $downloaded++
        }
        else {
            Write-Host " FAILED" -ForegroundColor Red
            $item.Reasons | ForEach-Object { Write-Host "        $_" -ForegroundColor Red }
            $stillPending += $item
        }
    }

    $pending = $stillPending
}

$failed += $pending.Count

Write-Host ""

if ($Verify) {
    if ($failed -gt 0) {
        Write-Host "$failed ROM file(s) missing from UnitTest/Fixtures. Run: scripts/FetchRoms.ps1 -Fixtures" -ForegroundColor Red
        exit 1
    }
    Write-Host "All $present fixture ROMs present."
    exit 0
}

Write-Host "Downloaded: $downloaded  Present: $present  Failed: $failed"

if ($failed -gt 0) {
    exit 1
}
