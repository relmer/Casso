<#
.SYNOPSIS
    Downloads the stock Apple operating-system masters the scenario suite
    boots, if this machine does not already have them.

.DESCRIPTION
    `ScenarioTests.dll` boots real guests from the DOS 3.3 System Master and
    the ProDOS Users Disk. Neither is committed: they are Apple's, and the
    repository redistributes nothing it does not own. Without them every
    guest-visible case FAILS, which is the intended signal but a poor
    welcome for a fresh clone, so `RunTests.ps1 -Scenario` runs this first.

    The Kermit-65 3.87 disk is fetched the same way, into `Disks/ThirdParty/`,
    for the scenario case that runs Kermit. It is not Apple's, but it contains
    ProDOS, so it is not committed either.

    Commercial disks of third parties, Gutenberg, Jr., the Wizardry disks and
    Zork I, and the disks of Apple Pascal and Apple /// Pascal are fetched outside the tree, into
    `%USERPROFILE%\Downloads\Casso\TestDisks` or the folder CASSO_TEST_DISKS is
    set to, where the scenario cases read them.

    The Apple /// cases boot Apple's SOS disks, fetched into `Disks/Apple/` as
    `apple3-*.dsk`: a disk for each release of Business BASIC, System Utilities,
    the Confidence Test and the Apple II Emulation disk. `apple3-system-demo.woz`
    is Apple's System Demonstration with its copy protection. A user group's disk of
    SOS drivers, for the 10 MB ProFile's, goes into `Disks/ThirdParty/`.

    LOOKS BEFORE IT FETCHES, in the two places the tests themselves read, so
    a machine that already has an image never touches the network:

      1. `Disks/Apple/<name>` under the repo root, which is where this script
         puts what it downloads and where the tests look first.
      2. `CassoData\Disks\<name>` under the repo root, the data folder a
         developer build from this checkout uses as its download cache.
         Picking the DOS 3.3 or ProDOS row in Casso's Boot Disk or Insert
         Disk picker fills it, and that copy counts.

    NOTHING IS WRITTEN TO THE EMULATOR'S CACHE. A test run must not alter
    what the application installed for the user, so a missing image is
    fetched into the repository instead. Both names are `.gitignore`d, so a
    fetched image never becomes a commit and never trips CI's clean-tree
    check.

    The files land beside the repo rather than in a temp directory so the
    download survives between runs. The archive is a volunteer mirror; asking
    it for 280 KB once per checkout is courteous, once per test run is not.

    Source: the Asimov archive, the same host and paths the emulator's own
    downloader uses (`Casso/AssetBootstrap.cpp`, `s_kDos33Disk` and
    `s_kProDOSDisk`). The SHA1s below are that file's, recorded there against
    the copies this project has always tested with.

.PARAMETER Force
    Re-download even when a verified copy is already in the repo. Ignores a
    copy in the emulator's cache as well, so this always refreshes what the
    repository holds.

.PARAMETER Quiet
    Print only failures. Used by RunTests.ps1, which has its own banner.

.NOTES
    Exit codes: 0 = every image is available, 1 = at least one is missing.

    RunTests.ps1 treats a non-zero exit as fatal, and the asymmetry above is
    why that is safe: a machine holding an image never reaches the network,
    so being offline exits 0. What is left is a run that cannot boot the
    guests it exists to boot.
#>
[CmdletBinding()]
param (
    [switch]$Force,
    [switch]$Quiet
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$repoRoot  = Split-Path -Parent $scriptDir

$baseUrl = 'https://www.apple.asimov.net'
$destDir = Join-Path $repoRoot 'Disks/Apple'

#  Where a third party's commercial disk goes: outside the tree, so it can't
#  be committed. CASSO_TEST_DISKS replaces the default folder.
$outsideDir = if ($env:CASSO_TEST_DISKS) { $env:CASSO_TEST_DISKS } else { Join-Path $env:USERPROFILE 'Downloads/Casso/TestDisks' }

#
#  Hashes are pinned, and they are the whole of the check.
#
#  FetchMerlin.ps1 also probes each image's volume structure, because those
#  disks are an oracle for byte-comparison and a second check there is worth
#  its cost. An exact hash already establishes identity, so a structural probe
#  after it could only fail on bytes the hash has already accepted.
#
#  RepoName is what the tests look for under Disks/Apple, or under RepoDir
#  when an entry has one; CacheName is what the emulator saves the same image
#  as. The two differ, and both differ from the name on the archive, so all
#  three appear here. BaseUrl replaces the default host for one entry. An
#  entry with Outside goes to $outsideDir instead of the repo.
#
$assets = @(
    @{ RepoName  = 'dos33-master.dsk'
       CacheName = 'DOS 3.3 System Master.dsk'
       UrlPath   = '/images/masters/DOS%203.3%20System%20Master%20-%20680-0210-A%20%281982%29.dsk'
       Size      = 143360
       Sha1      = '27EA2EE7114EBFA91DA0A16B7B8EBFF24EB8EE88'
       Desc      = 'DOS 3.3 System Master (680-0210-A, 1982)' },

    @{ RepoName  = 'prodos-users.dsk'
       CacheName = 'ProDOS Users Disk.dsk'
       UrlPath   = '/images/masters/prodos/ProDOS%20Users%20Disk%20-%20680-0224-C.dsk'
       Size      = 143360
       Sha1      = '40DC1A16E3F234857A29B49CA0B996E1B14D38B9'
       Desc      = 'ProDOS Users Disk (680-0224-C)' },

    #  Kermit-65 3.87 for ProDOS. The emulator never downloads it, so it has
    #  no cache name, and its URL is on a mirror of the Asimov archive.
    @{ RepoName  = 'kermit-65.dsk'
       RepoDir   = 'Disks/ThirdParty'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/communications/kermit_protocol.dsk'
       Size      = 143360
       Sha1      = '9928F056472E0F46F4652BB4C7FED9B52545572A'
       Desc      = 'Kermit-65 3.87 for ProDOS' },

    #  Apple /// boot disks for the Apple /// scenario cases, from the same
    #  mirror. The emulator never downloads them, so they have no cache name.
    @{ RepoName  = 'apple3-business-basic.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/basic/Apple3BusBasic1.23.dsk'
       Size      = 143360
       Sha1      = '5D6933EA8F6D14E1D029F5CF071DF4301D8B40A0'
       Desc      = 'Apple /// Business BASIC 1.23' },

    #  The other releases of Business BASIC. 1.2 and 1.3 are on disks of the
    #  Washington Apple Pi library.
    @{ RepoName  = 'apple3-business-basic-1.0.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/basic/Apple3SOS1.0Basic.dsk'
       Size      = 143360
       Sha1      = '0D857E3949EC76C9180F0872A2A3CB24F4AA83A5'
       Desc      = 'Apple /// Business BASIC 1.0' },

    @{ RepoName  = 'apple3-business-basic-1.1.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/basic/Apple3BusBasic1.1.dsk'
       Size      = 143360
       Sha1      = 'D142ED3033CDD7CCF09C3ED3E9E85A4C9C274747'
       Desc      = 'Apple /// Business BASIC 1.1' },

    @{ RepoName  = 'apple3-business-basic-1.2.dsk'
       CacheName = $null
       BaseUrl   = 'https://apple3.org'
       UrlPath   = '/Software/wap/images/APPLE-3-WAP-pcl-06b.dsk'
       Size      = 143360
       Sha1      = '8C3764521F271833B1B6D2F29B8340527AC4B89C'
       Desc      = 'Apple /// Business BASIC 1.2 (Washington Apple Pi PCL-06)' },

    @{ RepoName  = 'apple3-business-basic-1.3.dsk'
       CacheName = $null
       BaseUrl   = 'https://apple3.org'
       UrlPath   = '/Software/wap/images/APPLE-3-WAP-bsb-19a.dsk'
       Size      = 143360
       Sha1      = '3D60ABC161037CD4D7993F8AAE06AAF73977AB1B'
       Desc      = 'Apple /// Business BASIC 1.3 (Washington Apple Pi BSB-19)' },

    @{ RepoName  = 'apple3-system-utilities.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/system/Apple3SOS1.3SysUtils.dsk'
       Size      = 143360
       Sha1      = '450D2CB602692FAE61202914F512769F91454539'
       Desc      = 'Apple /// System Utilities for SOS 1.3' },

    @{ RepoName  = 'apple3-confidence-test.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/system/Apple3Confidence.dsk'
       Size      = 143360
       Sha1      = '8BE26F2EC7F0B8425DC4F0C44A48DCDA105F8C9A'
       Desc      = 'Apple /// Confidence Test' },

    @{ RepoName  = 'apple3-apple2-emulation.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/system/Apple3Apple%5D%5Bemulation.dsk'
       Size      = 143360
       Sha1      = '7D3495D6795B85776CBC22A90DD3D41801EE58DC'
       Desc      = 'Apple /// Apple II Emulation' },

    #  A WOZ of the System Demo, with its copy protection. The sector copy,
    #  sos-demo.dsk below, stops in system failure $06.
    @{ RepoName  = 'apple3-system-demo.woz'
       CacheName = $null
       BaseUrl   = 'https://archive.org'
       UrlPath   = '/download/apple-iii-system-demonstration-681-0007-c/Apple%20III%20System%20Demonstration%20681-0007-C.woz'
       Size      = 234496
       Sha1      = 'B4950034976CA75DB0983F13B7710A75552FBD46'
       Desc      = 'Apple /// System Demonstration (WOZ)' },

    #  A Washington Apple Pi library disk of SOS driver files. Its PROFILE10MEG
    #  is Apple's universal .PROFILE driver, version 2.00, which a 10 MB
    #  ProFile requires. The disk also has other companies' drivers, so it goes
    #  into ThirdParty.
    @{ RepoName  = 'apple3-wap-drivers.dsk'
       RepoDir   = 'Disks/ThirdParty'
       CacheName = 'Apple III SOS Drivers.dsk'
       BaseUrl   = 'https://apple3.org'
       UrlPath   = '/Software/wap/images/APPLE-3-WAP-sys-02b.dsk'
       Size      = 143360
       Sha1      = '625CD525E9CF713C27FBBF9B8E7F87273D4B72C9'
       Desc      = 'Apple /// drivers (Washington Apple Pi III.SYS.02)' },

    #  Gutenberg, Jr.'s side A, the word processor the Gutenberg scenario
    #  cases run. It is a third party's, so it is fetched outside the tree.
    @{ RepoName  = 'gutenberg-jr.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/productivity/word_processing/gutenberg/Gutenberg_Jr_f1.dsk'
       Size      = 143360
       Sha1      = '8B6BF2E62A935A07DE3E4FDFE809EFAA10594F1D'
       Desc      = 'Gutenberg, Jr. side A' },

    #  Troll Sports Math (1991), a copy-protected 800K WOZ disk from the
    #  woz-a-day collection, for the 3.5-inch drives' protected boot. It is a
    #  third party's, so it is fetched outside the tree.
    @{ RepoName  = 'TrollSportsMath.woz'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://archive.org'
       UrlPath   = '/download/wozaday_Troll_Sports_Math_800K/00playable.woz'
       Size      = 1296307
       Sha1      = '4313B2CECAB98701FAC6C6724013FD2CC3908A06'
       Desc      = 'Troll Sports Math 800K (woz-a-day)' },

    #  The Wizardry I to III scenario disks and Zork I, for the game data
    #  viewers' scenario cases. They are third parties', so they are fetched
    #  outside the tree.
    @{ RepoName  = 'wizardry1-scenario.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/rpg/wizardry/wizardry_I/Wizardry-Proving-Grounds-Original-Scenario.dsk'
       Size      = 143360
       Sha1      = '053F49CF3048412CBCC666417456883EF427F4BB'
       Desc      = 'Wizardry I scenario disk' },

    @{ RepoName  = 'wizardry2-scenario.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/rpg/wizardry/wizardry_II/wizardry_ii_2.dsk'
       Size      = 143360
       Sha1      = 'BF57D3552C0C032517252B298F3F6D2492120291'
       Desc      = 'Wizardry II scenario disk' },

    @{ RepoName  = 'wizardry3-scenario.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/rpg/wizardry/wizardry_III/wizardry_iii_2.dsk'
       Size      = 143360
       Sha1      = 'A2E2A1F2B0887412BFAD7AF52675B38C0DB7A8A9'
       Desc      = 'Wizardry III scenario disk' },

    @{ RepoName  = 'zork1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/adventure/infocom/zork_1/Zork%20I%20r88%20%28clean%20copy%20from%20retail%20disk%29.dsk'
       Size      = 143360
       Sha1      = 'FA6BFAAAF165891CB5773544432DADB2E3275A4D'
       Desc      = 'Zork I, release 88' },

    #  Apple Pascal 1.3's boot disk, for the Sider's Pascal case: the Sider
    #  menu boots it with the Sider's units attached.
    @{ RepoName  = 'apple-pascal-1.3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za'
       UrlPath   = '/Apple%20II%20Diskware/Pascal/Apple%20II%20Pascal%201.3%20APPLE1%3A%20680-0283-A.dsk'
       Size      = 143360
       Sha1      = '8BBF47DCE65AB672928AC16FE31E883AFCF36F8A'
       Desc      = 'Apple Pascal 1.3, APPLE1: boot disk' },

    #  The rest of the Apple Pascal disks, for the Pascal debugging cases and
    #  BuildPascalFixtures.ps1. The archive's 1.2 boot disk has a damaged
    #  editor, so this is the repaired copy beside it, whose editor equals the
    #  one on APPLE0:. The 1.0 boot disk has a past user's work file on it.
    @{ RepoName  = 'apple-pascal-1.0-apple0.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.0_0.DSK'
       Size      = 143360
       Sha1      = '8073548CB53E2F84C0FC94F9ADB98E1F77701F5C'
       Desc      = 'Apple Pascal 1.0, APPLE0: compiler disk' },

    @{ RepoName  = 'apple-pascal-1.0-apple1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.0_1.DSK'
       Size      = 143360
       Sha1      = '27156D55C42CC5C0A4D64BB4A38C3AA75300D905'
       Desc      = 'Apple Pascal 1.0, APPLE1: boot disk' },

    @{ RepoName  = 'apple-pascal-1.0-apple2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.0_2.DSK'
       Size      = 143360
       Sha1      = 'CAF7A075E5046E2C291D048E053406E645179780'
       Desc      = 'Apple Pascal 1.0, APPLE2: assembler and linker disk' },

    @{ RepoName  = 'apple-pascal-1.0-apple3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.0_3.DSK'
       Size      = 143360
       Sha1      = '345F6CDCA1E65F8DACF88BBBD2F62AAAEBF0F8B7'
       Desc      = 'Apple Pascal 1.0, APPLE3: utilities disk' },

    @{ RepoName  = 'apple-pascal-1.1-apple0.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.1_0.dsk'
       Size      = 143360
       Sha1      = '4BB99D9D91F2486EEF8964A36B467C69BD35727E'
       Desc      = 'Apple Pascal 1.1, APPLE0: compiler disk' },

    @{ RepoName  = 'apple-pascal-1.1-apple1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.1_1.dsk'
       Size      = 143360
       Sha1      = '1CBB3BFC0D1157D0AA9442A2E0702C4B17F8FD40'
       Desc      = 'Apple Pascal 1.1, APPLE1: boot disk' },

    @{ RepoName  = 'apple-pascal-1.1-apple2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.1_2.dsk'
       Size      = 143360
       Sha1      = '6AA55B582AFA91ABB950EC57ACA7A0A2FEB2752B'
       Desc      = 'Apple Pascal 1.1, APPLE2: assembler and linker disk' },

    @{ RepoName  = 'apple-pascal-1.1-apple3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.1_3.dsk'
       Size      = 143360
       Sha1      = '11EE20129E7CDC08B36DE6D50F3048E8DD4637A0'
       Desc      = 'Apple Pascal 1.1, APPLE3: utilities disk' },

    @{ RepoName  = 'apple-pascal-1.2-apple0.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.2_0.DSK'
       Size      = 143360
       Sha1      = 'B9088C9B6763C33F55367478F572232D44EA9C0B'
       Desc      = 'Apple Pascal 1.2, APPLE0: compiler disk' },

    @{ RepoName  = 'apple-pascal-1.2-apple1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.2_1%20Patched.DSK'
       Size      = 143360
       Sha1      = '6876D52486962E53B72523F6BAC64F495B30A8FD'
       Desc      = 'Apple Pascal 1.2, APPLE1: boot disk' },

    @{ RepoName  = 'apple-pascal-1.2-apple2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.2_2.DSK'
       Size      = 143360
       Sha1      = '28E109E508F73CB03BFE7A13258B170E286F3E64'
       Desc      = 'Apple Pascal 1.2, APPLE2: assembler and linker disk' },

    @{ RepoName  = 'apple-pascal-1.2-apple3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/programming/pascal/ucsd/UCSD%20Pascal%201.2_3.DSK'
       Size      = 143360
       Sha1      = '0068FF3A198DD7B50A0995C15BFDE068D9FE6656'
       Desc      = 'Apple Pascal 1.2, APPLE3: utilities disk' },

    #  This image has seven damaged bytes in SYSTEM.COMPILER, and the compiler
    #  reports errors in correct programs. APPLE2's copy is not damaged.
    @{ RepoName  = 'apple-pascal-1.3-apple0.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za'
       UrlPath   = '/Apple%20II%20Diskware/Pascal/Apple%20II%20Pascal%201.3%20APPLE0%3A%20680-0282-A.dsk'
       Size      = 143360
       Sha1      = '58023A7E41623250213B9AB60B47798DCAB00031'
       Desc      = 'Apple Pascal 1.3, APPLE0: compiler disk' },

    @{ RepoName  = 'apple-pascal-1.3-apple2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za'
       UrlPath   = '/Apple%20II%20Diskware/Pascal/Apple%20II%20Pascal%201.3%20APPLE2%3A%20680-0284-A.dsk'
       Size      = 143360
       Sha1      = 'F46B04BDA181CB0B6C79088D0F9EFA8DD5B1DB83'
       Desc      = 'Apple Pascal 1.3, APPLE2: assembler and linker disk' },

    @{ RepoName  = 'apple-pascal-1.3-apple3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za'
       UrlPath   = '/Apple%20II%20Diskware/Pascal/Apple%20II%20Pascal%201.3%20APPLE3%3A%20680-0290-A.dsk'
       Size      = 143360
       Sha1      = '10D2187111A1CCAB8ED5B8141DB81329E3E30768'
       Desc      = 'Apple Pascal 1.3, APPLE3: utilities disk' },

    #  Apple /// Pascal, for the same cases and script. The 1.0 boot disk's Filer is
    #  damaged, which no case runs. 1.2 is 1.1's disks with the files of its two
    #  update disks.
    @{ RepoName  = 'apple3-pascal-1.0-1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.0Disk1BadFiler.dsk'
       Size      = 143360
       Sha1      = 'FF2C0DC39967B1DDD5DD1DD769DD11D8D916D0E8'
       Desc      = 'Apple /// Pascal 1.0, PASCAL1: boot disk' },

    @{ RepoName  = 'apple3-pascal-1.0-2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.0Disk2.dsk'
       Size      = 143360
       Sha1      = '31796584AEC644164E7A38C409E5386BDA9D4573'
       Desc      = 'Apple /// Pascal 1.0, PASCAL2' },

    @{ RepoName  = 'apple3-pascal-1.0-3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.0Disk3.dsk'
       Size      = 143360
       Sha1      = 'B5718073DE0B3E17F34CDA9C4A745341B316737B'
       Desc      = 'Apple /// Pascal 1.0, PASCAL3' },

    @{ RepoName  = 'apple3-pascal-1.1-1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.1Disk1.dsk'
       Size      = 143360
       Sha1      = '1D7F3BBA9646C010462B18246649A029AAD9B425'
       Desc      = 'Apple /// Pascal 1.1, PASCAL1: boot disk' },

    @{ RepoName  = 'apple3-pascal-1.1-2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.1Disk2.dsk'
       Size      = 143360
       Sha1      = 'DF08271D6A5086C92172DB9CD1BCFFD4C6690EDD'
       Desc      = 'Apple /// Pascal 1.1, PASCAL2' },

    @{ RepoName  = 'apple3-pascal-1.1-3.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.1Disk3.dsk'
       Size      = 143360
       Sha1      = '8714321F70CB2C34B32F475B80D175F9C6BDD5DA'
       Desc      = 'Apple /// Pascal 1.1, PASCAL3' },

    @{ RepoName  = 'apple3-pascal-1.2-update1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.2UpdateDisk1.dsk'
       Size      = 143360
       Sha1      = '3ABDC0DE4329BF8C9E1772619931166F96952AC4'
       Desc      = 'Apple /// Pascal 1.2, update disk 1' },

    @{ RepoName  = 'apple3-pascal-1.2-update2.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/apple3/programming/pascal/Apple3Pascal1.2UpdateDisk2.dsk'
       Size      = 143360
       Sha1      = 'C809392F957C508AD4B7A4648DDA89E4C246AAAE'
       Desc      = 'Apple /// Pascal 1.2, update disk 2' },

    #  The Wizardry I to III boot disks, which have Apple's run-time Pascal
    #  interpreter.
    @{ RepoName  = 'wizardry1-boot.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/rpg/wizardry/wizardry_I/Wizardry-Proving-Grounds-Original-Boot.dsk'
       Size      = 143360
       Sha1      = '06F1ED7820857E88F5270F91C755FF53E2FED5E4'
       Desc      = 'Wizardry I boot disk' },

    @{ RepoName  = 'wizardry2-boot.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/rpg/wizardry/wizardry_II/wizardry_ii_1.dsk'
       Size      = 143360
       Sha1      = 'B921B3233AA98EF315A1AAFE00117F8324C2AAB1'
       Desc      = 'Wizardry II boot disk' },

    @{ RepoName  = 'wizardry3-boot.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/games/rpg/wizardry/wizardry_III/wizardry_iii_1.dsk'
       Size      = 143360
       Sha1      = 'CE30D1AE61929BE762DC4C94D3ECEA65C4BB459D'
       Desc      = 'Wizardry III boot disk' },

    #  CP/M for each Z80 card, the same images the emulator downloads.
    @{ RepoName  = 'cpm-2.23-softcard.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/cpm/os/CPM2.23%2860k%29.dsk'
       Size      = 143360
       Sha1      = '7F5CBD552AFA407AB8B49DA973AF53EE1DB179A1'
       Desc      = 'CP/M 2.23 for the Microsoft SoftCard' },

    @{ RepoName  = 'cpam-5.1.dsk'
       Outside   = $true
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za/ftp.apple.asimov.net'
       UrlPath   = '/images/cpm/os/CPAM51A.dsk'
       Size      = 143360
       Sha1      = 'D97D9935B59511784D3310E2E5135F73C9B0DC19'
       Desc      = 'CP/AM 5.1 for the Applied Engineering Z-RAM' },

    #  SOS 1.1 for the Apple ///, for the SOS scenario cases. System Utilities
    #  is the disk the emulator downloads for SOS; System Demo has directory
    #  blocks of 12 entries.
    @{ RepoName  = 'sos-utilities.dsk'
       CacheName = 'Apple III System Utilities.dsk'
       BaseUrl   = 'https://mirrors.apple2.org.za'
       UrlPath   = '/Apple%20II%20Documentation%20Project/Computers/Apple%20III/Apple%20III/Disk%20Images/Apple%20III%20System%20Utilities.dsk'
       Size      = 143360
       Sha1      = 'B517DB1C50491B893D274B718C63F66DBA98FCD5'
       Desc      = 'Apple /// System Utilities (SOS 1.1)' },

    @{ RepoName  = 'sos-demo.dsk'
       CacheName = $null
       BaseUrl   = 'https://mirrors.apple2.org.za'
       UrlPath   = '/Apple%20II%20Documentation%20Project/Computers/Apple%20III/Apple%20III/Disk%20Images/Apple%20III%20System%20Demo.dsk'
       Size      = 143360
       Sha1      = '4198E768EA0BE357675107A8A9E0FB9657E25568'
       Desc      = 'Apple /// System Demo (SOS 1.1)' }
)

#
#  Why the file on disk is not the image it claims to be, or $null if it is.
#  Shared by the already-present and the just-downloaded cases so the two
#  cannot drift apart.
#
function Get-AssetProblem {
    param([string]$Path, [hashtable]$Asset)

    $size = (Get-Item -LiteralPath $Path).Length

    if ($size -ne $Asset.Size) {
        return "wrong size ($size bytes, expected $($Asset.Size))"
    }

    $hash = (Get-FileHash -LiteralPath $Path -Algorithm SHA1).Hash

    if ($hash -ne $Asset.Sha1) {
        return "hash mismatch (got $hash)"
    }

    return $null
}

#
#  The cache path for an image in this checkout's data folder, or $null when
#  the image has no cache name. Read-only: nothing here creates that directory.
#
function Get-CachedImagePath {
    param([hashtable]$Asset)

    if (-not $Asset.CacheName) {
        return $null
    }

    return Join-Path $repoRoot "CassoData/Disks/$($Asset.CacheName)"
}

function Write-Status {
    param([string]$Text, [string]$Color = 'Gray', [switch]$NoNewline)

    if ($Quiet) {
        return
    }

    if ($NoNewline) {
        Write-Host $Text -ForegroundColor $Color -NoNewline
    }
    else {
        Write-Host $Text -ForegroundColor $Color
    }
}

$present = 0
$fetched = 0
$missing = 0

foreach ($asset in $assets) {
    $assetDir = if ($asset['Outside']) { $outsideDir } elseif ($asset['RepoDir']) { Join-Path $repoRoot $asset['RepoDir'] } else { $destDir }
    $where    = if ($asset['Outside']) { 'outside the tree' } else { 'in the repo' }
    $assetUrl = if ($asset['BaseUrl']) { $asset['BaseUrl'] } else { $baseUrl }
    $destPath = Join-Path $assetDir $asset.RepoName

    #  Already in the repo, and still the right bytes.
    if ((Test-Path -LiteralPath $destPath) -and -not $Force) {
        $problem = Get-AssetProblem -Path $destPath -Asset $asset

        if (-not $problem) {
            Write-Status "  HAVE  $($asset.RepoName) -- $where, verified" 'DarkGray'
            $present++
            continue
        }

        Write-Status "  BAD   $($asset.RepoName) -- $problem, re-downloading" 'Yellow'
    }

    #  Already installed by the emulator. Left where it is: a test run has no
    #  business rewriting the application's own cache, and the tests read it.
    if (-not $Force) {
        $cachePath = Get-CachedImagePath -Asset $asset

        if ($cachePath -and (Test-Path -LiteralPath $cachePath)) {
            $problem = Get-AssetProblem -Path $cachePath -Asset $asset

            if (-not $problem) {
                Write-Status "  HAVE  $($asset.RepoName) -- in the emulator's cache, verified" 'DarkGray'
                $present++
                continue
            }

            Write-Status "  BAD   $($asset.CacheName) in the cache -- $problem, downloading a fresh copy" 'Yellow'
        }
    }

    if (-not (Test-Path -LiteralPath $assetDir)) {
        New-Item -ItemType Directory -Path $assetDir -Force | Out-Null
    }

    Write-Status "  GET   $($asset.RepoName) ($($asset.Desc))..." 'Gray' -NoNewline

    try {
        Invoke-WebRequest -Uri "$assetUrl$($asset.UrlPath)" -OutFile $destPath `
                          -MaximumRedirection 10 -UseBasicParsing

        $problem = Get-AssetProblem -Path $destPath -Asset $asset

        if ($problem) {
            #
            #  Delete rather than leave it. A wrong image that sits on disk
            #  looking downloaded is worse than none: the next run accepts it
            #  and every guest booted from it proves nothing.
            #
            Write-Status " REJECTED -- $problem" 'Red'
            Remove-Item -LiteralPath $destPath -Force
            $missing++
            continue
        }

        Write-Status " OK ($($asset.Size) bytes, hash verified)" 'Green'
        $fetched++
    }
    catch {
        #  Partial transfers leave a file behind, and it would be accepted on
        #  the next run only if it happened to hash correctly -- but a stray
        #  file in Disks/Apple is worth removing regardless.
        if (Test-Path -LiteralPath $destPath) {
            Remove-Item -LiteralPath $destPath -Force
        }

        Write-Status " FAILED: $_" 'Red'
        $missing++
    }
}

if ($missing -gt 0) {
    Write-Host ''
    Write-Host "Stock disks: $missing of $($assets.Count) could not be fetched." -ForegroundColor Yellow
    Write-Host '  The scenario suite boots these, so it cannot run without them.' -ForegroundColor DarkGray
    Write-Host '  Picking DOS 3.3 or ProDOS in the emulator disk picker also installs one,' -ForegroundColor DarkGray
    Write-Host '  as does dropping a copy at Disks/Apple/ under the repo root.' -ForegroundColor DarkGray
    Write-Host ''
    exit 1
}

if (-not $Quiet -and ($fetched -gt 0 -or $present -gt 0)) {
    Write-Host "Stock disks: $present already here, $fetched downloaded." -ForegroundColor DarkGray
}

exit 0
