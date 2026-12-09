<#
.SYNOPSIS
    Test-downloads every remote ROM, boot disk and stock disk Casso fetches
    from mirrors.apple2.org.za (and, optionally, the other hosts it uses).

.DESCRIPTION
    Nothing is written to disk. Each file is downloaded to memory, then its
    HTTP status, size, SHA-256 and elapsed time are reported. Where Casso pins
    a size or SHA-256 (AssetBootstrap.cpp, FetchStockDisks.ps1), the download
    is checked against it.

    Exit code is 0 if every download passed, 1 otherwise.

    The URL list is a copy of the catalogs in CassoEmuCore/AssetBootstrap.cpp
    and scripts/FetchStockDisks.ps1. Update it when those change.

.PARAMETER All
    Also test the non-mirror hosts (www.apple.asimov.net, raw.githubusercontent.com).

.PARAMETER TimeoutSec
    Per-file timeout. Default 120.

.PARAMETER Retries
    Extra attempts per file after a failure. Default 0, so flaky behavior shows.

.PARAMETER ShowHeaders
    Print the response headers of each failed request.

.EXAMPLE
    .\scripts\TestRemoteAssets.ps1
    .\scripts\TestRemoteAssets.ps1 -All -Retries 2
#>
[CmdletBinding()]
param (
    [switch] $All,
    [int]    $TimeoutSec = 120,
    [int]    $Retries    = 0,
    [switch] $ShowHeaders
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

try { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 -bor [Net.SecurityProtocolType]::Tls13 }
catch { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 }

Add-Type -AssemblyName System.Net.Http

$mirror  = 'mirrors.apple2.org.za'
$asimov  = 'www.apple.asimov.net'
$github  = 'raw.githubusercontent.com'
$docProj = '/Apple%20II%20Documentation%20Project'

#  Name, Host, Path, Size (0 = unchecked), Sha256 / Sha1 (optional)
$items = @(
    # ---- ROMs (AssetBootstrap.cpp s_kRomCatalog) ----
    @{ Name='Apple2e_Video.rom';      Host=$mirror; Size=4096
       Path="$docProj/Computers/Apple%20II/Apple%20IIe/ROM%20Images/Apple%20IIe%20Video%20ROM%20-%20342-0133-A%20-%20US%201982.bin" }
    @{ Name='Apple2c.rom';            Host=$mirror; Size=32768
       Path="$docProj/Computers/Apple%20II/Apple%20IIc/ROM%20Images/Apple%20IIc%20ROM%2004%20-%20341-0445-B.bin" }
    @{ Name='SSC.rom';                Host=$mirror; Size=2048
       Path="$docProj/Interface%20Cards/Serial/Apple%20II%20Super%20Serial%20Card/ROM%20Images/Apple%20II%20Super%20Serial%20Card%20ROM%20-%20341-0065-A.bin" }
    @{ Name='341-0437-A.rom';         Host=$mirror; Size=16384; Sha256='5e1efe51b2c8be901ab4283c671bd84364a574845b7269f92bdddc4dae9ae5d5'
       Path="$docProj/Interface%20Cards/SCSI%20Controllers/Apple%20II%20SCSI%20Card/ROM%20Images/Apple%20II%20SCSI%20Card%20ROM%20Rev.%20C%20-%20341-0437-A.bin" }
    @{ Name='341-0438-A.rom';         Host=$mirror; Size=32768; Sha256='084587835c1d2c92f5708a9745fdd43ba32136fcdb861a12ee7d690de22dc172'
       Path="$docProj/Interface%20Cards/Disk%20Drive%20Controllers/Apple%20II%203.5%20Disk%20Controller%20Card/ROM%20Images/Apple%20II%203.5%20Disk%20Controller%20Card%20ROM%20-%20341-0438-A.bin" }
    @{ Name='Liron.rom';              Host=$mirror; Size=4096;  Sha256='42c1ae66c6bec932669239599eb8989a5364752d56fa5c8997bb23d8dfc0b657'
       Path="$docProj/Interface%20Cards/Disk%20Drive%20Controllers/Apple%203.5%20Floppy%20Disk%20Drive%20Interface%20Card/ROM%20Images/Apple%203.5%20Floppy%20Disk%20Drive%20Interface%20Card%20ROM.bin" }
    @{ Name='UniDisk35.rom';          Host=$mirror; Size=8192;  Sha256='9f9f9160938f0b69c6f532f9acf194e3b48de8b195b6b47faad8423d6c1e3cce'
       Path="$docProj/Peripherals/Disk%20Drives/Apple%20UniDisk%203.5/ROM%20Images/Apple%20UniDisk%203.5%20ROM.bin" }
    @{ Name='341-0271-A.rom';         Host=$mirror; Size=2048;  Sha256='6cfb995ff58ac3414fdd9f905563e1c9d57bf8fc4066c08c2480a24538897ae3'
       Path="$docProj/Interface%20Cards/Hard%20Disk%20Drive%20Controllers/Apple%20II%20ProFile%20Interface%20Card/ROM%20Images/Apple%20II%20Interface%20341-0271-A%20ROM%202716%20for%205MB%20Profile.bin" }
    @{ Name='341-0299-B.rom';         Host=$mirror; Size=2048;  Sha256='b920145fb5999e35d73c1b861d770c7f02d96eb773ccb8de2b8491c6ca3272e2'
       Path="$docProj/Interface%20Cards/Hard%20Disk%20Drive%20Controllers/Apple%20II%20ProFile%20Interface%20Card/ROM%20Images/Apple%20II%20Interface%20341-0299-B%20ROM%202716%20for%2010MB%20Profile.bin" }
    @{ Name='Apple2cPlus.rom';        Host=$mirror; Size=32768; Sha256='5a62070f6a0b07784681d4df4bf2ce88b2809bec0cbaa65fcb963e804ed60374'
       Path="$docProj/Computers/Apple%20II/Apple%20IIc%20plus/ROM%20Images/Apple%20IIc%20plus%20ROM%2005%20-%20342-0625-A%20-%201988.bin" }
    @{ Name='Apple2cPlus_Video.rom';  Host=$mirror; Size=4096;  Sha256='52c3b87900ac939f6525402cab1ccfd8f8259290fc6df54da48fb4c98ae3ed0f'
       Path="$docProj/Computers/Apple%20II/Apple%20IIc%20plus/ROM%20Images/Apple%20IIc%20plus%20Video%20ROM%20-%20342-0265-A.bin" }
    @{ Name='IIgs ROM 01 (xgs.rom)';  Host=$mirror; Size=131072
       Path='/ftp.apple.asimov.net/emulators/rom_images/xgs.rom' }

    # ---- Boot disks on the mirror (AssetBootstrap.cpp) ----
    @{ Name='Apple Pascal 1.3';       Host=$mirror; Size=143360
       Path='/Apple%20II%20Diskware/Pascal/Apple%20II%20Pascal%201.3%20APPLE1%3A%20680-0283-A.dsk' }
    @{ Name='CP/AM 5.1';              Host=$mirror; Size=143360
       Path='/ftp.apple.asimov.net/images/cpm/os/CPAM51A.dsk' }
    @{ Name='CP/M 2.23 (SoftCard)';   Host=$mirror; Size=143360
       Path='/ftp.apple.asimov.net/images/cpm/os/CPM2.23%2860k%29.dsk' }
    @{ Name='Apple III System Utilities'; Host=$mirror; Size=143360; Sha1='B517DB1C50491B893D274B718C63F66DBA98FCD5'
       Path="$docProj/Computers/Apple%20III/Apple%20III/Disk%20Images/Apple%20III%20System%20Utilities.dsk" }
    @{ Name='IIgs SystemTools1';      Host=$mirror; Size=819200
       Path='/ftp.apple.asimov.net/images/gs/os/gsos/Apple_IIGS_System_6.0.3/SystemTools1.po' }
    @{ Name='IIgs Fonts';             Host=$mirror; Size=819200
       Path='/ftp.apple.asimov.net/images/gs/os/gsos/Apple_IIGS_System_6.0.3/Fonts.po' }

    # ---- Stock disks on the mirror (FetchStockDisks.ps1) ----
    @{ Name='Apple III System Demo';  Host=$mirror; Size=143360; Sha1='4198E768EA0BE357675107A8A9E0FB9657E25568'
       Path="$docProj/Computers/Apple%20III/Apple%20III/Disk%20Images/Apple%20III%20System%20Demo.dsk" }
    @{ Name='Kermit 65';              Host=$mirror; Size=143360; Sha1='9928F056472E0F46F4652BB4C7FED9B52545572A'
       Path='/ftp.apple.asimov.net/images/communications/kermit_protocol.dsk' }
    @{ Name='Gutenberg Jr.';          Host=$mirror; Size=143360; Sha1='8B6BF2E62A935A07DE3E4FDFE809EFAA10594F1D'
       Path='/ftp.apple.asimov.net/images/productivity/word_processing/gutenberg/Gutenberg_Jr_f1.dsk' }
    @{ Name='Wizardry I';             Host=$mirror; Size=143360; Sha1='053F49CF3048412CBCC666417456883EF427F4BB'
       Path='/ftp.apple.asimov.net/images/games/rpg/wizardry/wizardry_I/Wizardry-Proving-Grounds-Original-Scenario.dsk' }
    @{ Name='Wizardry II';            Host=$mirror; Size=143360; Sha1='BF57D3552C0C032517252B298F3F6D2492120291'
       Path='/ftp.apple.asimov.net/images/games/rpg/wizardry/wizardry_II/wizardry_ii_2.dsk' }
    @{ Name='Wizardry III';           Host=$mirror; Size=143360; Sha1='A2E2A1F2B0887412BFAD7AF52675B38C0DB7A8A9'
       Path='/ftp.apple.asimov.net/images/games/rpg/wizardry/wizardry_III/wizardry_iii_2.dsk' }
    @{ Name='Zork I r88';             Host=$mirror; Size=143360; Sha1='FA6BFAAAF165891CB5773544432DADB2E3275A4D'
       Path='/ftp.apple.asimov.net/images/games/adventure/infocom/zork_1/Zork%20I%20r88%20%28clean%20copy%20from%20retail%20disk%29.dsk' }
)

if ($All)
{
    $items += @(
        @{ Name='DOS 3.3 System Master'; Host=$asimov; Size=143360; Sha1='27EA2EE7114EBFA91DA0A16B7B8EBFF24EB8EE88'
           Path='/images/masters/DOS%203.3%20System%20Master%20-%20680-0210-A%20%281982%29.dsk' }
        @{ Name='ProDOS Users Disk';     Host=$asimov; Size=143360; Sha1='40DC1A16E3F234857A29B49CA0B996E1B14D38B9'
           Path='/images/masters/prodos/ProDOS%20Users%20Disk%20-%20680-0224-C.dsk' }
        @{ Name='ProDOS 2.4.3';          Host=$github; Size=143360; Sha256='398D333CB2AB92DF9F8BB2CF64B946F2567116910EB8359CF4BDEE5D4194F0FA'
           Path='/ProDOS-8/ProDOS8-Releases/master/ProDOS_2_4_3.po' }
    )
}


function Get-HostDiagnostics ([string] $HostName)
{
    $result = [ordered]@{ Host = $HostName; Dns = ''; Tcp443 = ''; Tls = '' }

    try
    {
        $addrs = [Net.Dns]::GetHostAddresses ($HostName)
        $result.Dns = ($addrs | ForEach-Object { $_.ToString() }) -join ', '
    }
    catch
    {
        $result.Dns = "FAIL: $($_.Exception.Message)"
        return $result
    }

    $sw  = [Diagnostics.Stopwatch]::StartNew()
    $tcp = New-Object Net.Sockets.TcpClient
    try
    {
        $iar = $tcp.BeginConnect ($HostName, 443, $null, $null)
        if (-not $iar.AsyncWaitHandle.WaitOne (10000)) { throw 'connect timed out (10 s)' }
        $tcp.EndConnect ($iar)
        $result.Tcp443 = "ok ($($sw.ElapsedMilliseconds) ms)"

        $ssl = New-Object Net.Security.SslStream ($tcp.GetStream ())
        $ssl.AuthenticateAsClient ($HostName)
        $cert = New-Object Security.Cryptography.X509Certificates.X509Certificate2 ($ssl.RemoteCertificate)
        $result.Tls = "ok, $($ssl.SslProtocol), cert '$($cert.Subject)' expires $($cert.NotAfter.ToString ('yyyy-MM-dd'))"
        $ssl.Dispose ()
    }
    catch
    {
        if ($result.Tcp443 -eq '') { $result.Tcp443 = "FAIL: $($_.Exception.Message)" }
        else                       { $result.Tls    = "FAIL: $($_.Exception.Message)" }
    }
    finally { $tcp.Close () }

    return $result
}


function Get-HashHex ([byte[]] $Bytes, [string] $Algorithm)
{
    $h = [Security.Cryptography.HashAlgorithm]::Create ($Algorithm)
    try     { return ([BitConverter]::ToString ($h.ComputeHash ($Bytes)) -replace '-', '') }
    finally { $h.Dispose () }
}


function Test-Download ([hashtable] $Item, [Net.Http.HttpClient] $Client)
{
    $url = "https://$($Item.Host)$($Item.Path)"
    $r   = [ordered]@{ Name = $Item.Name; Host = $Item.Host; Url = $url; Ok = $false
                       Status = ''; Bytes = 0; Ms = 0; Note = ''; Headers = '' }

    $sw = [Diagnostics.Stopwatch]::StartNew()
    try
    {
        $resp = $Client.GetAsync ([Uri]$url, [Net.Http.HttpCompletionOption]::ResponseContentRead).GetAwaiter ().GetResult ()
        $r.Status  = "$([int]$resp.StatusCode) $($resp.ReasonPhrase)"
        $r.Headers = ($resp.Headers | ForEach-Object { "$($_.Key): $($_.Value -join ',')" }) -join "`n"

        if (-not $resp.IsSuccessStatusCode)
        {
            $r.Note = 'HTTP error'
            return $r
        }

        $bytes     = $resp.Content.ReadAsByteArrayAsync ().GetAwaiter ().GetResult ()
        $r.Bytes   = $bytes.Length
        $problems  = @()

        if ($Item.Size -gt 0 -and $bytes.Length -ne $Item.Size)
        {
            $problems += "size $($bytes.Length) != expected $($Item.Size)"
        }
        if ($Item.ContainsKey ('Sha256') -and (Get-HashHex $bytes 'SHA256') -ine $Item.Sha256)
        {
            $problems += 'SHA-256 mismatch'
        }
        if ($Item.ContainsKey ('Sha1') -and (Get-HashHex $bytes 'SHA1') -ine $Item.Sha1)
        {
            $problems += 'SHA-1 mismatch'
        }

        # A mirror that answers a missing file with a 200 HTML page is a real failure mode.
        if ($bytes.Length -gt 5 -and [Text.Encoding]::ASCII.GetString ($bytes, 0, 5) -match '^(<!DOC|<html|<HTML)')
        {
            $problems += 'body is HTML, not a binary'
        }

        if ($problems.Count -eq 0) { $r.Ok = $true } else { $r.Note = $problems -join '; ' }
    }
    catch
    {
        $e = $_.Exception
        while ($e.InnerException) { $e = $e.InnerException }
        $r.Status = 'EXCEPTION'
        $r.Note   = $e.Message
    }
    finally { $r.Ms = $sw.ElapsedMilliseconds }

    return $r
}


$handler = New-Object Net.Http.HttpClientHandler
$handler.AllowAutoRedirect = $true
$client  = New-Object Net.Http.HttpClient ($handler)
$client.Timeout = [TimeSpan]::FromSeconds ($TimeoutSec)
$client.DefaultRequestHeaders.UserAgent.ParseAdd ('Casso-AssetTest/1.0')

Write-Host ''
Write-Host '== Host diagnostics ==' -ForegroundColor Cyan
foreach ($h in ($items | ForEach-Object { $_.Host } | Select-Object -Unique))
{
    $d = Get-HostDiagnostics $h
    Write-Host "  $($d.Host)"
    Write-Host "    DNS:   $($d.Dns)"
    if ($d.Tcp443) { Write-Host "    TCP:   $($d.Tcp443)" }
    if ($d.Tls)    { Write-Host "    TLS:   $($d.Tls)" }
}

Write-Host ''
Write-Host "== Downloads ($($items.Count)) ==" -ForegroundColor Cyan

$results = @()
foreach ($item in $items)
{
    $r = $null
    for ($attempt = 0; $attempt -le $Retries; $attempt++)
    {
        $r = Test-Download $item $client
        if ($r.Ok) { break }
        if ($attempt -lt $Retries) { Start-Sleep -Seconds 2 }
    }

    $tag   = if ($r.Ok) { 'PASS' } else { 'FAIL' }
    $color = if ($r.Ok) { 'Green' } else { 'Red' }
    Write-Host ('  [{0}] {1,-28} {2,-14} {3,9:N0} B {4,6} ms  {5}' -f $tag, $r.Name, $r.Status, $r.Bytes, $r.Ms, $r.Note) -ForegroundColor $color

    if (-not $r.Ok)
    {
        Write-Host "         $($r.Url)" -ForegroundColor DarkGray
        if ($ShowHeaders -and $r.Headers) { Write-Host ($r.Headers -replace '(?m)^', '         ') -ForegroundColor DarkGray }
    }

    $results += [pscustomobject]$r
}

$client.Dispose ()

$failed = @($results | Where-Object { -not $_.Ok })
Write-Host ''
Write-Host "== Summary ==" -ForegroundColor Cyan
Write-Host "  $($results.Count - $failed.Count) passed, $($failed.Count) failed"

foreach ($g in ($results | Group-Object Host))
{
    $bad = @($g.Group | Where-Object { -not $_.Ok }).Count
    Write-Host ("    {0,-28} {1}/{2} ok" -f $g.Name, ($g.Count - $bad), $g.Count)
}

if ($failed.Count -gt 0) { exit 1 }
exit 0
