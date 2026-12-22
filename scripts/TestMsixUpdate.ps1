<#
.SYNOPSIS
    Sets up an MSIX update test in Windows Sandbox: an installed package one
    version behind, and a local update feed offering the next one.

.DESCRIPTION
    An MSIX upgrade otherwise runs for the first time on a live release.
    This script builds the working tree, signs it with a throwaway test
    certificate, and packs two bundles: the version in CassoCore/Version.h
    and the patch after it, built with Version.h bumped for the duration.
    The sandbox trusts the test certificate, installs the first bundle,
    points CASSO_UPDATE_FEED at the second and starts Casso. Check for
    updates there and choose Update now.

    THE TEST CERTIFICATE HAS THE REAL PUBLISHER'S SUBJECT. Casso compares the
    signer's subject to AuthenticodeVerifier::kpszOfficialPublisher, and
    Windows derives the package family name from it, so no other subject
    exercises the real path. The certificate is exported to the output folder
    and deleted from the certificate store, and only the sandbox trusts it.
    This machine never does.

    The feed's CHANGELOG is this tree's, with [Unreleased] as the offered
    version, so release notes appear in the dialog. Casso rejects a
    CHANGELOG without a section for the offered version.

    Windows Sandbox discards everything when it closes, so every run starts
    from a clean machine. Only one sandbox runs at a time.

.PARAMETER OutputDirectory
    Where the bundles, the certificate and the sandbox configuration go.
    Default: artifacts/MsixUpdateTest.

.PARAMETER SkipBuild
    Pack the Release x64 binaries already built into both bundles instead
    of building twice. The relaunched copy then reports the older version
    and offers the update again.

.PARAMETER NoLaunch
    Prepare everything but do not start the sandbox. Start it later by
    opening CassoUpdateTest.wsb in the output folder.

.OUTPUTS
    The path of CassoUpdateTest.wsb, last line. Exit code 0 on success.
#>
param(
    [string]  $OutputDirectory = "",
    [switch]  $SkipBuild,
    [switch]  $NoLaunch
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path $PSScriptRoot -Parent

if ([string]::IsNullOrEmpty($OutputDirectory)) { $OutputDirectory = Join-Path $repoRoot 'artifacts/MsixUpdateTest' }

$publisher    = 'CN=Robert Elmer, O=Robert Elmer, L=Redmond, S=Washington, C=US'
$pfxPassword  = 'casso-update-test'
$sandboxRoot  = 'C:\CassoUpdateTest'
$sandboxExe   = Join-Path $env:windir 'System32\WindowsSandbox.exe'

if (-not $NoLaunch -and -not (Test-Path $sandboxExe))
{
    throw 'Windows Sandbox is not installed. Turn on the "Windows Sandbox" optional feature, or pass -NoLaunch.'
}

#-----------------------------------------------------------------------------
# Versions
#-----------------------------------------------------------------------------

$versionHeader = Get-Content (Join-Path $repoRoot 'CassoCore/Version.h') -Raw
$parts         = foreach ($field in 'MAJOR', 'MINOR', 'PATCH')
{
    if ($versionHeader -notmatch "#define VERSION_$field (\d+)") { throw "VERSION_$field missing from CassoCore/Version.h" }
    [int] $Matches[1]
}

$oldVersion = "$($parts[0]).$($parts[1]).$($parts[2])"
$newVersion = "$($parts[0]).$($parts[1]).$($parts[2] + 1)"

Write-Host "installed: $oldVersion"
Write-Host "offered:   $newVersion"
Write-Host ""

#-----------------------------------------------------------------------------
# Folders
#-----------------------------------------------------------------------------

# From scratch: a leftover bundle would end up in the feed.
if (Test-Path $OutputDirectory) { Remove-Item $OutputDirectory -Recurse -Force }

$stagingOld   = Join-Path $OutputDirectory 'staging-old'
$stagingNew   = Join-Path $OutputDirectory 'staging-new'
$installDir   = Join-Path $OutputDirectory 'install'
$feedDir      = Join-Path $OutputDirectory 'feed'
$dataDir      = Join-Path $OutputDirectory 'Data'
$intermediate = Join-Path $OutputDirectory 'msix'

foreach ($dir in @($installDir, $feedDir))
{
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
}

#-----------------------------------------------------------------------------
# Build and stage
#-----------------------------------------------------------------------------

function Invoke-ReleaseBuild
{
    & (Join-Path $PSScriptRoot 'Build.ps1') -Configuration Release -Platform x64 -ProgramsOnly
    if ($LASTEXITCODE -ne 0) { throw "The Release x64 build failed ($LASTEXITCODE)." }
}

function Invoke-Stage
{
    param([string] $destination)

    & (Join-Path $PSScriptRoot 'StageRelease.ps1') -Platforms x64 -Destination $destination | Out-Null
}

if ($SkipBuild)
{
    Invoke-Stage $stagingOld
    Copy-Item $stagingOld $stagingNew -Recurse
}
else
{
    # The offered version first, so the tree ends on its own version.
    $versionPath  = Join-Path $repoRoot 'CassoCore/Version.h'
    $versionBytes = [IO.File]::ReadAllBytes($versionPath)

    try
    {
        $bumped = $versionHeader -replace '#define VERSION_PATCH \d+', "#define VERSION_PATCH $($parts[2] + 1)"
        [IO.File]::WriteAllText($versionPath, $bumped, (New-Object Text.UTF8Encoding $false))

        Invoke-ReleaseBuild
        Invoke-Stage $stagingNew
    }
    finally
    {
        [IO.File]::WriteAllBytes($versionPath, $versionBytes)
    }

    Invoke-ReleaseBuild
    Invoke-Stage $stagingOld
}

#-----------------------------------------------------------------------------
# Test certificate
#-----------------------------------------------------------------------------

# Code signing EKU, and no CA: what an MSIX test certificate needs.
$cert = New-SelfSignedCertificate -Type Custom `
                                  -Subject $publisher `
                                  -KeyUsage DigitalSignature `
                                  -FriendlyName 'Casso MSIX update test' `
                                  -CertStoreLocation 'Cert:\CurrentUser\My' `
                                  -NotAfter (Get-Date).AddDays(7) `
                                  -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}')

$pfxPath = Join-Path $OutputDirectory 'CassoUpdateTest.pfx'
$cerPath = Join-Path $OutputDirectory 'CassoUpdateTest.cer'

try
{
    Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password (ConvertTo-SecureString $pfxPassword -AsPlainText -Force) | Out-Null
    Export-Certificate    -Cert $cert -FilePath $cerPath | Out-Null
}
finally
{
    # The certificate impersonates the real publisher, so it does not stay in a store here.
    Remove-Item (Join-Path 'Cert:\CurrentUser\My' $cert.Thumbprint) -DeleteKey
}

#-----------------------------------------------------------------------------
# Sign
#-----------------------------------------------------------------------------

$kitRoots = @(
    "${env:ProgramFiles(x86)}\Windows Kits\10\bin",
    "$env:ProgramFiles\Windows Kits\10\bin"
) | Where-Object { Test-Path $_ }

$signtool = @(foreach ($root in $kitRoots)
{
    Get-ChildItem $root -Directory |
        Where-Object { $_.Name -match '^10\.\d+\.\d+\.\d+$' } |
        ForEach-Object { [pscustomobject] @{
            Version = [version] $_.Name
            Path    = Join-Path $_.FullName 'x64\signtool.exe'
        } }
}) | Where-Object { Test-Path $_.Path } |
     Sort-Object Version -Descending |
     Select-Object -First 1 -ExpandProperty Path
if (-not $signtool) { throw 'signtool.exe not found. Install the Windows 10/11 SDK.' }

function Invoke-Sign
{
    param([string[]] $files)

    & $signtool sign /q /fd SHA256 /f $pfxPath /p $pfxPassword @files
    if ($LASTEXITCODE -ne 0) { throw "signtool failed ($LASTEXITCODE)." }
}

# Casso's binaries only: the C runtime's DLLs are signed by Microsoft.
foreach ($staging in @($stagingOld, $stagingNew))
{
    $payload = Join-Path $staging 'Casso-x64'
    Invoke-Sign @(
        (Join-Path $payload 'Casso.exe'),
        (Join-Path $payload 'CassoCli.exe'),
        (Join-Path $payload 'CassoExplorer.exe'),
        (Join-Path $payload 'CassoStorageCardBroker.exe'),
        (Join-Path $payload 'CassoShellExtension.dll')
    )
}

#-----------------------------------------------------------------------------
# Bundles and feed
#-----------------------------------------------------------------------------

foreach ($pair in @(@($oldVersion, $installDir, $stagingOld), @($newVersion, $feedDir, $stagingNew)))
{
    & (Join-Path $PSScriptRoot 'BuildMsix.ps1') -PayloadRoot $pair[2] `
                                                -OutputDirectory $pair[1] `
                                                -Version $pair[0] `
                                                -Platforms x64 `
                                                -IntermediateDirectory $intermediate | Out-Null

    Invoke-Sign @(Join-Path $pair[1] "Casso-$($pair[0]).msixbundle")
}

$changelog = (Get-Content (Join-Path $repoRoot 'CHANGELOG.md') -Raw) -replace '(?m)^## \[Unreleased\]', "## [$newVersion] - $(Get-Date -Format 'yyyy-MM-dd'): Update test"
[IO.File]::WriteAllText((Join-Path $feedDir 'CHANGELOG.md'), $changelog, (New-Object Text.UTF8Encoding $false))
Copy-Item (Join-Path $repoRoot 'README.md') $feedDir

& (Join-Path $PSScriptRoot 'MakeLocalUpdateFeed.ps1') -Folder $feedDir -Version $newVersion | Out-Null

Remove-Item $stagingOld, $stagingNew, $intermediate -Recurse -Force

# The ROMs and drive sounds this checkout fetched, so Casso in the sandbox
# does not offer to download them.
New-Item -ItemType Directory -Path $dataDir -Force | Out-Null

foreach ($folder in 'Machines', 'Devices', 'Drive Sounds')
{
    $source = Join-Path $repoRoot "CassoData/$folder"

    if (Test-Path $source)
    {
        Copy-Item $source (Join-Path $dataDir $folder) -Recurse
    }
    else
    {
        Write-Warning "CassoData/$folder is missing. Run scripts/FetchRoms.ps1, or Casso in the sandbox will offer to download it."
    }
}

#-----------------------------------------------------------------------------
# Sandbox
#-----------------------------------------------------------------------------

# Runs inside the sandbox, as its administrator.
$setup = @"
`$ErrorActionPreference = 'Stop'

Import-Certificate -FilePath '$sandboxRoot\CassoUpdateTest.cer' -CertStoreLocation 'Cert:\LocalMachine\Root'         | Out-Null
Import-Certificate -FilePath '$sandboxRoot\CassoUpdateTest.cer' -CertStoreLocation 'Cert:\LocalMachine\TrustedPeople' | Out-Null

New-Item -ItemType Directory -Path "`$env:LOCALAPPDATA\Casso" -Force | Out-Null
Copy-Item '$sandboxRoot\Data\*' "`$env:LOCALAPPDATA\Casso" -Recurse -Force

Add-AppxPackage -Path '$sandboxRoot\install\Casso-$oldVersion.msixbundle'

# A user variable, so the copy Windows relaunches after the update reads it too.
[Environment]::SetEnvironmentVariable('CASSO_UPDATE_FEED', '$sandboxRoot\feed\release.json', 'User')
`$env:CASSO_UPDATE_FEED = '$sandboxRoot\feed\release.json'

`$family = (Get-AppxPackage -Name 'relmer.Casso').PackageFamilyName
Start-Process "shell:AppsFolder\`$family!Casso"
"@

[IO.File]::WriteAllText((Join-Path $OutputDirectory 'SandboxSetup.ps1'), $setup, (New-Object Text.UTF8Encoding $false))

# No vGPU: with it enabled, the first launch hung the host. Casso draws
# through the software renderer instead.
$wsbPath = Join-Path $OutputDirectory 'CassoUpdateTest.wsb'
$wsb     = @"
<Configuration>
  <vGPU>Disable</vGPU>
  <Networking>Enable</Networking>
  <MappedFolders>
    <MappedFolder>
      <HostFolder>$((Resolve-Path $OutputDirectory).Path)</HostFolder>
      <SandboxFolder>$sandboxRoot</SandboxFolder>
      <ReadOnly>true</ReadOnly>
    </MappedFolder>
  </MappedFolders>
  <LogonCommand>
    <Command>powershell.exe -NoProfile -ExecutionPolicy Bypass -File $sandboxRoot\SandboxSetup.ps1</Command>
  </LogonCommand>
</Configuration>
"@

[IO.File]::WriteAllText($wsbPath, $wsb, (New-Object Text.UTF8Encoding $false))

if (-not $NoLaunch)
{
    Start-Process $wsbPath
}

Write-Host ""
Write-Host $wsbPath
