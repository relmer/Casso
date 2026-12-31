#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "AssetBootstrap.h"
#include "Audio/Floppy35AudioSource.h"
#include "Shell/RepoCheckout.h"
#include "Config/GlobalUserPrefs.h"
#include "Config/UserConfigStore.h"
#include "Config/Win32FileSystem.h"
#include "Core/JsonParser.h"
#include "Core/JsonValue.h"
#include "Core/JsonWriter.h"
#include "Core/MachineConfig.h"
#include "Core/MachineConfigSource.h"
#include "Core/MachineConfigUpgrade.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Machines/Apple2/Common/StockBootDisks.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDefinitions.h"
#include "FileTypes/QuickDrawFontLibrary.h"
#include "EmbeddedMachineConfigs.h"
#include "External/StbVorbisWrapper.h"
#include "resource.h"
#include "Ui/ThemeManager.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/DriveWidgetState.h"
#include "Ui/Dialogs/StartupDownloadDialog.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/PickerBodyPanel.h"
#include "Ui/PickerDialog.h"
#include "Core/LongPath.h"
#include "Core/UnicodeSymbols.h"
#include "Net/WinHttpClient.h"
#include "Assets/AssetCatalog.h"
#include "Assets/AssetFetcher.h"

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "bcrypt.lib")


static constexpr LPCWSTR       s_kpszUserAgent    = WinHttpClient::kpszUserAgent;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDisplayName
//
//  Maps a machine id to the name a user would recognize.
//
//  The two are separate because the id is a filesystem-safe identifier used in
//  paths and prefs, while the display name carries the punctuation the real
//  machines were sold under -- "Apple ][+" and "Apple //e" cannot be directory
//  names.
//
//  An unrecognized id WIDENS AS-IS rather than falling back to a placeholder,
//  so a machine added to the catalog before it is listed here still shows
//  something recognizable instead of "(unknown)".
//
////////////////////////////////////////////////////////////////////////////////

static std::wstring MachineDisplayName (std::string_view machineId)
{
    // An id with no pretty name widens as-is, so a machine added to the
    // catalog still shows something recognizable before it is listed here.
    std::wstring  name = TextEncoding::Utf8ToWide (std::string (machineId));



    if      (machineId == "Apple2")          { name = L"Apple ]["; }
    else if (machineId == "Apple2Plus")      { name = L"Apple ][+"; }
    else if (machineId == "Apple2e")         { name = L"Apple //e"; }
    else if (machineId == "Apple2eEnhanced") { name = L"Apple //e Enhanced"; }
    else if (machineId == "Apple2c")         { name = L"Apple //c"; }
    else if (machineId == "Apple2cPlus")     { name = L"Apple //c Plus"; }
    else if (machineId == "Apple2eGs")       { name = L"Apple // Franken-GS"; }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmbeddedConfig / s_kEmbeddedConfigs
//
//  Moved to EmbeddedMachineConfigs.h (included above) so AssetBootstrapTests
//  reads the same stamp table and can assert in CI that each stamp matches
//  its embedded JSON's $cassoMachineVersion.
//
////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  PriorDefaultHashes
//
//  Normalized SHA-256 (BOM-stripped, CRLF→LF) of every embedded
//  machine config we've shipped in the past, keyed by machine name.
//  Used by EnsureMachineConfigs to detect unmodified on-disk extracts
//  from prior Casso releases so we can safely refresh them when the
//  embedded default changes shape (e.g. adding a Disk II to ][ /
//  ][+). On-disk files matching none of these hashes are presumed
//  user-edited and renamed aside before the current default is
//  installed.
//
//  When you bump an embedded config's currentVersion, hash the *old*
//  on-disk content (before the bump) and add an entry here so users
//  of the previous release get the upgrade automatically.
//
////////////////////////////////////////////////////////////////////////////////

static const MachineConfigPriorHash s_kPriorDefaultHashes[] =
{
    // v1 Apple2.json (no slots, no $cassoDefault stamp).
    { "Apple2",     "4045892d3410de8464430a2ce04386e4ca34a98a1a4d6163672fe22231daa942" },

    // v1 Apple2Plus.json (no slots, no $cassoDefault stamp).
    { "Apple2Plus", "ccb0046a31c57816d58634bdba2ce08f813806d2281fcbe6da94b4bf27242c8b" },

    // v1 Apple2e.json (had slot 6 already, but no $cassoDefault stamp).
    { "Apple2e",    "965f1f0fa55db9289000ddf9ff1e1416a9d85c0ebb5d35b8b8aa7f5ccf0da680" },

    // v3 Apple2.json (pre-releaseYear).
    { "Apple2",     "f2412b4d70c6847593af1aae5c310bb034dbfd38cc10594de402af75194cf671" },

    // v3 Apple2Plus.json (pre-releaseYear).
    { "Apple2Plus", "ebd7556e3cdfa3dd3fccc4993ec5d456e88063b0bd6d286372425f031b1c85df" },

    // v3 Apple2e.json (pre-releaseYear).
    { "Apple2e",    "9644241cca2e3220f520b8c13670f99a503a9dc3954dea514cf0a91aa9350040" },

    // v4 Apple2.json (added releaseYear; no cpuManufacturer).
    { "Apple2",     "15161b4c950923a667dd36fa00ebd56cfd983f1f43c44adbb84638443b29fab6" },

    // v4 Apple2Plus.json (added releaseYear; no cpuManufacturer).
    { "Apple2Plus", "832e16feb56939c03c9ac919d3159524577f9e033d846e69c008e945f92ba488" },

    // v4 Apple2e.json (added releaseYear; no cpuManufacturer).
    { "Apple2e",    "5be9af71ff3480c357e82512abae961966cc783767b1dbedc86b492a9cc72087" },

    // v5 Apple2.json (added cpuManufacturer = "MOS Technology").
    { "Apple2",     "c350e447e6c4e4bbaa307f9f5f11ee1cfe0eff2a8823fbb20d0a6eabcdd122ac" },

    // v5 Apple2Plus.json (added cpuManufacturer = "Synertek" -- wrong, fixed in v6).
    { "Apple2Plus", "32dbbce9904f47914f348f443e80df7b0b3b6c6dbf7f7193a943acc69b3f150d" },

    // v5 Apple2e.json (added cpuManufacturer = "Synertek" -- wrong, fixed in v6).
    { "Apple2e",    "51de42de280e38a1f0c9dfbe5f01e5cccb1498cdc20f14616e7821e99756891f" },

    // v6 Apple2.json (before adding apple2-gameport device).
    { "Apple2",     "4318ca7fe09b4f476216a26fbbeab96cdbc86a8ed74e70567e2f05ddfddb3ab2" },

    // v6 Apple2Plus.json (before adding apple2-gameport device).
    { "Apple2Plus", "a8796968d56185daf6a03bdebebdecc776dfc004003447a78f0bcc5dafaac3e1" },

    // v6 Apple2e.json (before the slot-4 Mockingboard / slot-1 printer).
    { "Apple2e",    "8593a47d87db9090ce001e439fea318854bdc6b255fa328f8ac2dabee1eb9f63" },

    // v7 Apple2Plus.json (master, before the slot-4 Mockingboard).
    { "Apple2Plus", "99824c2f34e40c9411d46d17c5a34d78b1bbd2a29e4487fc0326457b18986236" },

    // v7 Apple2e.json (master Mockingboard slot 4; superseded by v8, which
    // carries both the Mockingboard and the slot-1 parallel printer).
    { "Apple2e",    "294312b9acc832c022b14c9d2e38946b13f7baab9d149760f79a8ee75ec3178a" },

    // v8 Apple2Plus.json (master Mockingboard slot 4; superseded by v9, which
    // carries both the Mockingboard and the slot-1 parallel printer).
    { "Apple2Plus", "c3b3222ddfd2c08b65afb80ece15fa5fee87fa487e5e3f4ed661931ba323a9c4" },

    // The five configs as they stood before `ports` -- the drive attached to
    // a connector became the config's business rather than a hard-coded pair.
    //
    // ALL FIVE machines appear here, including the two that have never been
    // in this table before: Apple2eEnhanced (v2) and Apple2c (v1) shipped
    // after the last bump, so this is the first time their on-disk extracts
    // have needed recognizing. Leaving them out would present every existing
    // extract of those two as user-edited and rename it aside.
    { "Apple2",          "acbc87edad795b8f5d0e6f144f81e6953e10a2b8e65ab8086098d79938f32c35" },
    { "Apple2Plus",      "f8b8a241e5ada0575ffc47bf073c92eb1e68c4cf73333d9827458d754cd35df1" },
    { "Apple2e",         "1c355cafb7a8f301b9d34e9f718697c6208b2e93b3c21a109387a9f7c1fa6b89" },
    { "Apple2eEnhanced", "89355968f0683869a22fe7d2a564cb62b4783b7a675886420df9371a5bc4ca92" },
    { "Apple2c",         "ad85c6350233e5d5312c6ba9b4dc97e225583ad0de0c2b113f68d99b0be8bfd0" },

    // The four slotted machines before either card: Apple2 v10,
    // Apple2Plus v13, Apple2e v12, Apple2eEnhanced v7.
    { "Apple2",          "32b2d21a67494e91d9b232bc9d4e1777831fa2d0a99749f15c38842a99f6d49d" },
    { "Apple2Plus",      "9dda6064ecd6cd9af46091da47ada410bcc08a57fb49e8600e60f0c9620152a7" },
    { "Apple2e",         "08ef86bc0a3ecd79ea6475331a2a05d94873eafd72621ee3f646f6dee048d761" },
    { "Apple2eEnhanced", "0ee887a4b0b42660de16caf3b329cc4aea4effa5efcf7ced9d63cdf22132eec4" },

    // The same four with the Super Serial Card in slot 2 and before
    // the Uthernet II entry in slot 3: Apple2 v11, Apple2Plus v14,
    // Apple2e v13, Apple2eEnhanced v8.
    { "Apple2",          "8857e6dfd805a32967a8c7b5396014b3e78b7fa0f66f3980a6304c0a42c0ef3a" },
    { "Apple2Plus",      "5fd41292fb955256277ba6a4864b43e12c60ff7a8561974fc05fc74a8c0a8737" },
    { "Apple2e",         "3b5caa6968292ef27d89fa078781e7a477f9d842d95d31f27bf8f5144c921f9f" },
    { "Apple2eEnhanced", "30e5f9b9bf8352d9495e40f08241724d8eeacbd09feefc711c77eee42629de2f" },

    // All five at the crystal divided by 14 (1,022,727 Hz), before the
    // clock became the scanline average: Apple2 v12, Apple2Plus v15,
    // Apple2e v14, Apple2eEnhanced v9, Apple2c v5.
    { "Apple2",          "3c2b7e071afcf540a4f7bbe1ae7b7c33840131c78240246a22a6306c205c4d68" },
    { "Apple2Plus",      "b2995b59e6d5826dd620e0f5930a98f892eb29fd7eadde2100632c44583091b0" },
    { "Apple2e",         "3c7b492ad67ad8fd325a82a8f3c6080fdb07b9716368ce20922e941a30be0983" },
    { "Apple2eEnhanced", "bf6b8311abb1354116cd44e461f5a19a6eb14ab092637e466a0c3122d0df62a9" },
    { "Apple2c",         "001b5e57036ad0a34ff50418be0e794052c27b2746934eb6222736246319d93b" },
    // The //e and the enhanced //e before the SCSI card in slot 7: Apple2e
    // v15, Apple2eEnhanced v10.
    { "Apple2e",         "ba7106c242b21875c6430ddcdafdc512cb5d4ed7e4b8352ae9f6ffc06cbdb548" },
    { "Apple2eEnhanced", "5fddd5c15c4ae77358724182713209c301576e867f21d656505f548fecfb0ca6" },
    // The same two with the SCSI card, before the UniDisk 3.5 interface card
    // in slot 5: Apple2e v16, Apple2eEnhanced v11.
    { "Apple2e",         "b0f9dc454a3e6d3bf1a9e5461618ea79e6097b8c0a4c8d5e82f4e29cb0397bc2" },
    { "Apple2eEnhanced", "4638ca69a0eaef913b88b794884369627f92b832122a12d724998bedc584ed48" },
    // The ][ before the Mockingboard in slot 4, the ][+ before the UniDisk 3.5
    // interface card in slot 5, and the //e and the enhanced //e with the SCSI
    // card and a UniDisk 3.5: Apple2 v13, Apple2Plus v16, Apple2e v17,
    // Apple2eEnhanced v12.
    { "Apple2",          "ffd8186516ebda36d34c3b8f7588b11ec7ee77a0ea93cf0ba262ffff97a54db4" },
    { "Apple2Plus",      "e720b2281ffde29bc2067f8947ab54862cf8d40c247d037f5fd88bffaee29d0d" },
    { "Apple2e",         "9d51db710ea374ee1ce47865ea7f25669cfd3fc7f994a526098974860ee7b5eb" },
    { "Apple2eEnhanced", "4c83153f08222e05af6f25dcaa1310014d2c98d579d4588483b2899381c4b702" },
    // The //c and the //c Plus before the ImageWriter II on port 1.
    { "Apple2c",         "323b30760a2e87382b86c9be4bde25558b19ce4f4d33ca39a2a97cd6e86b60f8" },
    { "Apple2cPlus",     "ecd4aa783427ba27b2d436707540a97db6479f1766e070449319249d4579e209" },
    // The ][+ before the Language Card in slot 0: Apple2Plus v17.
    { "Apple2Plus",      "af00e700ba79999bd3a6012f6a264272e50a4d957fccec6c28a20924476cc431" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAudioSpec
//
//  fully-specified map of OpenEmulator OGG sample basenames to Casso
//  WAV filenames, keyed by mechanism. Files live under
//  `raw.githubusercontent.com/openemulator/libemulation/master/res/sounds/<Mechanism>/`.
//
//  The Alps 2124A drive doesn't have a door (the user just yanks the
//  disk out), so DoorOpen / DoorClose entries are Shugart-only.
//
//  *** Licensing note ***: the upstream OpenEmulator samples are
//  GPL-3. We only fetch them on explicit user consent through the
//  bootstrap dialog (T133); the consent body discloses GPL-3 and
//  links to OpenEmulator's `COPYING` file. The fetched bytes are
//  *not* redistributed by Casso (we re-encode to WAV under the
//  user's local install only).
//
////////////////////////////////////////////////////////////////////////////////

struct DiskAudioSpec
{
    string_view  mechanism;          // "Shugart" or "Alps"
    string_view  oggBasename;        // upstream filename inside the OGG sounds folder
    string_view  wavBasename;        // Casso target filename (matches Disk2AudioSource s_kpszSampleFiles)
};




static constexpr LPCWSTR  s_kpszOpenEmulatorHost      = L"raw.githubusercontent.com";
static constexpr LPCWSTR  s_kpszOpenEmulatorPathFmt   = L"/openemulator/libemulation/master/res/sounds/";

static constexpr DiskAudioSpec s_kDiskAudioCatalog[] =
{
    { "Shugart", "Shugart SA400 Drive.ogg", "MotorLoop.wav" },
    { "Shugart", "Shugart SA400 Head.ogg",  "HeadStep.wav"  },
    { "Shugart", "Shugart SA400 Stop.ogg",  "HeadStop.wav"  },
    { "Shugart", "Shugart SA400 Open.ogg",  "DoorOpen.wav"  },
    { "Shugart", "Shugart SA400 Close.ogg", "DoorClose.wav" },
    { "Alps",    "Alps 2124A Drive.ogg",    "MotorLoop.wav" },
    { "Alps",    "Alps 2124A Head.ogg",     "HeadStep.wav"  },
    { "Alps",    "Alps 2124A Stop.ogg",     "HeadStop.wav"  },
};




static constexpr string_view s_kDiskAudioMechanisms[] = { "Shugart", "Alps" };





////////////////////////////////////////////////////////////////////////////////
//
//  AsciiToWide
//
//  Widening for the catalog's string literals (descriptions, filenames).
//  They are ASCII today; decoding them as UTF-8 keeps a non-ASCII one intact
//  rather than turning each byte into its own character.
//
////////////////////////////////////////////////////////////////////////////////

static wstring AsciiToWide (string_view s)
{
    return TextEncoding::Utf8ToWide (std::string (s));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractResource
//
//  Locks an RCDATA resource and returns a non-owning span into the
//  module image (no free required). Returns an empty span on failure.
//
////////////////////////////////////////////////////////////////////////////////

static span<const Byte> ExtractResource (HINSTANCE hInstance, int resourceId)
{
    HRESULT           hr     = S_OK;
    HRSRC             hRes   = nullptr;
    HGLOBAL           hMem   = nullptr;
    DWORD             size   = 0;
    void            * data   = nullptr;
    span<const Byte>  result;



    hRes = FindResourceW (hInstance, MAKEINTRESOURCEW (resourceId), RT_RCDATA);
    CWRA (hRes != nullptr);

    size = SizeofResource (hInstance, hRes);
    CBRA (size > 0);

    hMem = LoadResource (hInstance, hRes);
    CWRA (hMem != nullptr);

    data = LockResource (hMem);
    CWRA (data);

    result = span<const Byte> (static_cast<const Byte *> (data), static_cast<size_t> (size));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NormalizeConfigBytes — moved to MachineConfigUpgrade::NormalizeBytes.
//  Kept locally only for the BCrypt wrapper below; ComputeSha256 expects
//  already-normalized input from the caller.





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeSha256
//
//  Thin BCrypt wrapper. Returns all-zeros on any BCrypt failure; the
//  caller treats that as "no match" since the hash list never
//  contains all-zeros.
//
////////////////////////////////////////////////////////////////////////////////

static array<uint8_t, 32> ComputeSha256 (const string & data)
{
    HRESULT             hr       = S_OK;
    array<uint8_t, 32>  result   = {};
    BCRYPT_ALG_HANDLE   hAlg     = nullptr;
    BCRYPT_HASH_HANDLE  hHash    = nullptr;
    NTSTATUS            status   = 0;



    status = BCryptOpenAlgorithmProvider (&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    CBR (BCRYPT_SUCCESS (status));

    status = BCryptCreateHash (hAlg, &hHash, nullptr, 0, nullptr, 0, 0);
    CBR (BCRYPT_SUCCESS (status));

    status = BCryptHashData (hHash,
                             reinterpret_cast<PUCHAR> (const_cast<char *> (data.data())),
                             static_cast<ULONG> (data.size()),
                             0);
    CBRF (BCRYPT_SUCCESS (status), result = {});

    status = BCryptFinishHash (hHash,
                               result.data(),
                               static_cast<ULONG> (result.size()),
                               0);
    CBRF (BCRYPT_SUCCESS (status), result = {});


Error:
    if (hHash != nullptr)
    {
        BCryptDestroyHash (hHash);
    }

    if (hAlg != nullptr)
    {
        BCryptCloseAlgorithmProvider (hAlg, 0);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileMatchesSha256
//
//  Whether the file at `path` hashes to `expectedHex`. An empty
//  expectation, an unreadable file, or a BCrypt failure all answer no,
//  which leaves the file alone -- the callers use this to decide whether
//  to REPLACE something, so uncertainty has to mean "keep what is there".
//
////////////////////////////////////////////////////////////////////////////////

static bool FileMatchesSha256 (const fs::path & path, string_view expectedHex)
{
    ifstream    file;
    string      bytes;
    string      actualHex;
    error_code  ec;
    bool        matches = false;



    if (expectedHex.empty())
    {
        return (false);
    }

    file.open (path, std::ios::binary);

    if (!file.is_open())
    {
        return (false);
    }

    bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char> ());

    actualHex = MachineConfigUpgrade::BytesToHex (ComputeSha256 (bytes));
    matches   = (actualHex == expectedHex);

    return (matches);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteFileBytes
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT WriteFileBytes (const fs::path & path, span<const Byte> bytes)
{
    HRESULT     hr        = S_OK;
    ofstream    out;
    bool        wroteWell = false;



    out.open (path, ios::binary | ios::trunc);

    wroteWell = out.good();
    CBRA (wroteWell);

    out.write (reinterpret_cast<const char *> (bytes.data()), static_cast<streamsize> (bytes.size()));

    wroteWell = out.good();
    CBRA (wroteWell);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadFileBytes
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT ReadFileBytes (const fs::path & path, vector<Byte> & outBytes)
{
    HRESULT     hr       = S_OK;
    ifstream    in;
    bool        readWell = false;



    in.open (path, ios::binary);

    readWell = in.good();
    CBREx (readWell, HRESULT_FROM_WIN32 (ERROR_OPEN_FAILED));

    outBytes.assign (istreambuf_iterator<char> (in), istreambuf_iterator<char>());

    readWell = !in.bad();
    CBREx (readWell, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BackupUserEditedConfig
//
//  Rename `target` aside with a timestamped suffix so it's preserved
//  but out of the way before the current embedded default takes its
//  place. Timestamp is local-time YYYYMMDD-HHMMSS to make the backup
//  set chronologically obvious in a file listing.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT BackupUserEditedConfig (const fs::path & target)
{
    HRESULT          hr          = S_OK;
    SYSTEMTIME       now         = {};
    wchar_t          stamp[32]   = {};
    fs::path         backupPath;
    error_code       ec;



    GetLocalTime (&now);
    swprintf_s (stamp,
                L".user-backup-%04u%02u%02u-%02u%02u%02u",
                now.wYear, now.wMonth, now.wDay,
                now.wHour, now.wMinute, now.wSecond);

    backupPath = target;
    backupPath += stamp;

    fs::rename (target, backupPath, ec);
    CBR (!ec);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsUnrequestedExperiment
//
////////////////////////////////////////////////////////////////////////////////

static bool IsUnrequestedExperiment (std::string_view machineName, const std::string & requestedMachine)
{
    const MachineDefinition  * definition = MachineDefinitions::Find (std::string (machineName));



    return definition != nullptr
           && definition->isExperimental
           && _stricmp (requestedMachine.c_str(), definition->id.c_str()) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureMachineConfigs
//
//  Make sure at least one Machines/ directory exists with the stock
//  JSON configs. Upgrade decision is delegated to the pure planner
//  in MachineConfigUpgrade::Plan — this wrapper does only the I/O
//  bits (read on-disk content, compute SHA-256 via BCrypt, perform
//  the backup rename, write the resource bytes).
//
//  An experimental machine's config is written only when it is
//  `requestedMachine` or an earlier launch wrote it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::EnsureMachineConfigs (
    HINSTANCE             hInstance,
    const std::string   & requestedMachine)
{
    HRESULT     hr           = S_OK;
    fs::path    machinesDir;
    error_code  ec;



#if defined(_DEBUG)
    // Self-check: each embedded config's currentVersion stamp must match the
    // $cassoMachineVersion baked into its JSON. If they drift, Plan() below
    // treats an unchanged on-disk extract as already current and silently
    // skips a real change -- the failure that once hid the slot-4 Mockingboard.
    for (const EmbeddedConfig & selfCheck : s_kEmbeddedConfigs)
    {
        span<const Byte>  scBytes   = ExtractResource (hInstance, selfCheck.resourceId);
        string            scJson    = string (reinterpret_cast<const char *> (scBytes.data()), scBytes.size());
        JsonValue         scRoot;
        JsonParseError    scErr;
        int               scVersion = 0;
        HRESULT           scParseHr = S_OK;
        HRESULT           scVerHr   = S_OK;



        scParseHr = JsonParser::Parse (scJson, scRoot, scErr);

        if (SUCCEEDED (scParseHr))
        {
            scVerHr = scRoot.GetInt ("$cassoMachineVersion", scVersion);

            _ASSERTE (SUCCEEDED (scVerHr)
                      && scVersion == selfCheck.currentVersion
                      && "s_kEmbeddedConfigs currentVersion out of sync with embedded $cassoMachineVersion");
        }
    }
#endif

    // Embedded machine JSONs always extract under the data folder,
    // not into whichever exe-adjacent Machines/ a dev happens to have
    // lying around.
    machinesDir = GetAssetBaseDirectory() / L"Machines";
    fs::create_directories (machinesDir, ec);

    for (const EmbeddedConfig & cfg : s_kEmbeddedConfigs)
    {
        // Embedded
        // defaults extract into the per-machine subdir,
        // Machines/<MachineName>/<MachineName>.json, so each machine's
        // assets (config + ROMs + future per-machine extras) live
        // together.
        fs::path                      machineSubdir   = machinesDir / cfg.machineName;
        fs::path                      target          = machineSubdir / cfg.fileName;
        span<const Byte>              bytes;
        HRESULT                       hrItem          = S_OK;
        bool                          diskExists      = false;
        string                        diskContent;
        string                        diskHashHex;
        string                        embeddedHashHex;
        MachineConfigUpgradeAction    action          = MachineConfigUpgradeAction::Skip;



        diskExists = fs::exists (target, ec);

        if (!diskExists && IsUnrequestedExperiment (cfg.machineName, requestedMachine))
        {
            continue;
        }

        fs::create_directories (machineSubdir, ec);

        if (diskExists)
        {
            stringstream        ss;
            array<uint8_t, 32>  diskHash;

            ifstream            diskFile (target);
            diskHash = {};

            if (!diskFile.good())
            {
                continue;
            }

            ss << diskFile.rdbuf();
            diskContent = ss.str();
            diskHash    = ComputeSha256 (MachineConfigUpgrade::NormalizeBytes (diskContent));
            diskHashHex = MachineConfigUpgrade::BytesToHex (diskHash);
        }

        // Digest of THIS build's embedded default: version stamps can
        // collide across feature branches, so Plan treats content
        // equality (not the stamp) as the up-to-date test.
        bytes = ExtractResource (hInstance, cfg.resourceId);

        if (bytes.empty())
        {
            hr = E_FAIL;
            continue;
        }

        {
            string              embeddedContent (reinterpret_cast<const char *> (bytes.data()), bytes.size());
            array<uint8_t, 32>  embeddedHash =
                ComputeSha256 (MachineConfigUpgrade::NormalizeBytes (embeddedContent));

            embeddedHashHex = MachineConfigUpgrade::BytesToHex (embeddedHash);
        }

        action = MachineConfigUpgrade::Plan (
            cfg.machineName,
            cfg.currentVersion,
            embeddedHashHex,
            diskExists ? &diskContent : nullptr,
            diskHashHex,
            span<const MachineConfigPriorHash> (s_kPriorDefaultHashes));

        if (action == MachineConfigUpgradeAction::Skip)
        {
            continue;
        }

        if (action == MachineConfigUpgradeAction::BackupAndReplace)
        {
            HRESULT hrBak = BackupUserEditedConfig (target);

            if (FAILED (hrBak))
            {
                // If we can't rename the user's file aside, do NOT
                // clobber it — bail on this machine and let the user
                // sort it out.
                hr = hrBak;
                continue;
            }
        }

        hrItem = WriteFileBytes (target, bytes);

        if (FAILED (hrItem))
        {
            hr = hrItem;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmbeddedThemeFile / EmbeddedTheme
//
//  Static catalog of every file (per built-in theme) that ships
//  embedded in Casso.exe. Each theme lists its files via a leaf
//  relative to the theme directory; `EnsureThemes` extracts them
//  into `<assetBase>/Themes/<dirName>/<relPath>` after the per-theme
//  install/skip decision (`ThemeBootstrapPlanner::Plan`).
//
//  Bump `currentVersion` in lockstep with the `$cassoThemeVersion`
//  field of the on-disk `theme.json` for that theme. Older built-in
//  copies on disk (same `dirName` + `$cassoBuiltIn: true` + lower
//  version) are upgraded in place; user themes (no built-in marker)
//  are never touched.
//
////////////////////////////////////////////////////////////////////////////////

struct EmbeddedThemeFile
{
    int          resourceId;
    const char * relativePath;       // POSIX-style; ASCII only
};




struct EmbeddedTheme
{
    const char *                       dirName;        // matches "name" in theme.json
    int                                currentVersion; // mirrors theme.json $cassoThemeVersion
    span<const EmbeddedThemeFile>      files;
};




static constexpr EmbeddedThemeFile s_kSkeuomorphicFiles[] =
{
    { IDR_THEME_SKEUO_THEME_JSON,         "theme.json"          },
};




static constexpr EmbeddedThemeFile s_kDarkModernFiles[] =
{
    { IDR_THEME_DARK_THEME_JSON,         "theme.json"          },
};




static constexpr EmbeddedThemeFile s_kRetroTerminalFiles[] =
{
    { IDR_THEME_RETRO_THEME_JSON,         "theme.json"          },
};




static constexpr EmbeddedThemeFile s_kPhosphorFiles[] =
{
    { IDR_THEME_PHOSPHOR_THEME_JSON,      "theme.json"          },
    { IDR_THEME_PHOSPHOR_FONT_TTF,        "fonts/VT323-Regular.ttf" },
    { IDR_THEME_PHOSPHOR_FONT_OFL,        "fonts/OFL.txt"       },
};




static const EmbeddedTheme s_kEmbeddedThemes[] =
{
    { "Skeuomorphic",  1, span<const EmbeddedThemeFile> (s_kSkeuomorphicFiles)  },
    { "DarkModern",    1, span<const EmbeddedThemeFile> (s_kDarkModernFiles)    },
    { "RetroTerminal", 1, span<const EmbeddedThemeFile> (s_kRetroTerminalFiles) },
    { "Phosphor",      1, span<const EmbeddedThemeFile> (s_kPhosphorFiles)      },
};





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureThemes
//
//  For each built-in theme, consult `ThemeBootstrapPlanner::Plan`
//  with the on-disk theme.json (if any) and either skip the
//  directory (user theme or up-to-date built-in) or re-extract
//  every embedded file. User-authored sibling themes are untouched
//  because their `theme.json` lacks the `$cassoBuiltIn: true`
//  marker — the planner only ever returns `InstallBuiltIn` for an
//  already-built-in directory whose version is stale, or for an
//  empty / corrupt directory belonging to one of *our* names.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::EnsureThemes (
    HINSTANCE hInstance)
{
    HRESULT     hr        = S_OK;
    fs::path    themesDir;
    error_code  ec;



    // Same logic as EnsureMachineConfigs: extract to the data folder,
    // not into an exe-adjacent Themes/ dir.
    themesDir = GetAssetBaseDirectory() / L"Themes";
    fs::create_directories (themesDir, ec);

    for (const EmbeddedTheme & theme : s_kEmbeddedThemes)
    {
        fs::path              themeSubdir      = themesDir / theme.dirName;
        bool                  diskExists       = false;
        string                diskJsonText;
        string                embeddedJsonText;
        int                   themeJsonResId   = 0;
        ThemeBootstrapAction  action           = {};
        fs::path              themeJsonPath     = themeSubdir / "theme.json";
        action = ThemeBootstrapAction::Skip;



        diskExists = fs::exists (themeJsonPath, ec);

        if (diskExists)
        {
            stringstream  ss;

            ifstream      file (themeJsonPath);

            if (file.good())
            {
                ss << file.rdbuf();
                diskJsonText = ss.str();
            }
        }

        // Find the embedded theme.json resource id so the planner can
        // diff disk vs canonical bytes. Built-in themes always have a
        // theme.json file as their first entry by convention; cope if
        // ever that stops being true by scanning.
        for (const EmbeddedThemeFile & f : theme.files)
        {
            if (std::string (f.relativePath) == "theme.json")
            {
                themeJsonResId = f.resourceId;
                break;
            }
        }

        if (themeJsonResId != 0)
        {
            span<const Byte>  embeddedBytes = ExtractResource (hInstance, themeJsonResId);
            embeddedJsonText.assign (reinterpret_cast<const char *> (embeddedBytes.data()),
                                     embeddedBytes.size());
        }

        action = ThemeBootstrapPlanner::Plan (diskExists ? &diskJsonText : nullptr,
                                              embeddedJsonText,
                                              theme.currentVersion);

        if (action == ThemeBootstrapAction::Skip)
        {
            continue;
        }

        // InstallBuiltIn: (re)extract every file. Create the theme
        // directory + any sub-dirs (e.g. fonts/) as we go.
        fs::create_directories (themeSubdir, ec);

        for (const EmbeddedThemeFile & f : theme.files)
        {
            fs::path          target = themeSubdir / f.relativePath;
            span<const Byte>  bytes;
            HRESULT           hrItem;

            fs::create_directories (target.parent_path(), ec);

            bytes = ExtractResource (hInstance, f.resourceId);

            // 0-byte resources are legal (the font placeholders).
            // bytes.data() can still be non-null because RC always
            // produces a tracked allocation. WriteFileBytes happily
            // writes a 0-byte file.
            hrItem = WriteFileBytes (target, bytes);

            if (FAILED (hrItem))
            {
                hr = hrItem;
            }
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureImageWriterSounds
//
//  Extract the embedded ImageWriter II mechanical sound grains to
//  <data folder>\ImageWriter II Sounds\ so PrinterAudioSource can decode
//  them by path (Media Foundation needs a file). Unlike machine configs /
//  themes there is no user-edit or versioning story: the grains are read-only
//  assets, so a missing file is (re)written and an existing one is left alone.
//  Best-effort throughout -- a failed write leaves that grain silent.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::EnsureImageWriterSounds (HINSTANCE hInstance)
{
    struct SoundAsset { int resourceId; const wchar_t * fileName; };

    static const SoundAsset  s_kSounds[] =
    {
        { IDR_SOUND_PRINT_DRAFT,       L"print_draft_loop.mp3"  },
        { IDR_SOUND_PRINT_MEDIUM,      L"print_medium_loop.mp3" },
        { IDR_SOUND_PRINT_NLQ,         L"print_nlq_loop.mp3"    },
        { IDR_SOUND_LINE_FEED_1,       L"line_feed_01.mp3"      },
        { IDR_SOUND_LINE_FEED_2,       L"line_feed_02.mp3"      },
        { IDR_SOUND_LINE_FEED_3,       L"line_feed_03.mp3"      },
        { IDR_SOUND_PAGE_FEED_SHORT,   L"page_feed_short.mp3"   },
        { IDR_SOUND_PAGE_FEED_MEDIUM,  L"page_feed_medium.mp3"  },
        { IDR_SOUND_PAGE_FEED_LONG,    L"page_feed_long.mp3"    },
        { IDR_SOUND_PAPER_TEAR_1,      L"paper_tear_01.mp3"     },
        { IDR_SOUND_PAPER_TEAR_2,      L"paper_tear_02.mp3"     },
        { IDR_SOUND_PAPER_TEAR_3,      L"paper_tear_03.mp3"     },
        { IDR_SOUND_PAPER_TEAR_4,      L"paper_tear_04.mp3"     },
        { IDR_SOUND_PAPER_TEAR_5,      L"paper_tear_05.mp3"     },
    };

    HRESULT     hr        = S_OK;
    fs::path    soundsDir;
    error_code  ec;

    soundsDir = GetAssetBaseDirectory() / L"ImageWriter II Sounds";
    fs::create_directories (soundsDir, ec);

    for (const SoundAsset & asset : s_kSounds)
    {
        fs::path          target = soundsDir / asset.fileName;
        span<const Byte>  bytes;
        HRESULT           hrItem;

        if (fs::exists (target, ec))
        {
            continue;   // already extracted; grains are immutable
        }

        bytes = ExtractResource (hInstance, asset.resourceId);

        if (bytes.empty())
        {
            hr = E_FAIL;   // resource missing from this build
            continue;
        }

        hrItem = WriteFileBytes (target, bytes);

        if (FAILED (hrItem))
        {
            hr = hrItem;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureDriveSounds
//
//  The drive sounds are read-only assets, so a missing file is written and an
//  existing one is left alone. After a failed write, that sound is silent.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::EnsureDriveSounds (HINSTANCE hInstance)
{
    struct SoundAsset { int resourceId; const wchar_t * folder; const wchar_t * fileName; };

    static const SoundAsset  s_kSounds[] =
    {
        { IDR_SOUND_SONY35_SPIN_START,  Floppy35AudioSource::kSampleFolder,  L"35_spin_start_loaded.wav" },
        { IDR_SOUND_SONY35_SPIN_LOOP,   Floppy35AudioSource::kSampleFolder,  L"35_spin_loaded.wav"       },
        { IDR_SOUND_SONY35_SPIN_END,    Floppy35AudioSource::kSampleFolder,  L"35_spin_end.wav"          },
        { IDR_SOUND_SONY35_STEP,        Floppy35AudioSource::kSampleFolder,  L"35_step_1_1.wav"          },
        { IDR_SOUND_SONY35_SEEK,        Floppy35AudioSource::kSampleFolder,  L"35_seek_12ms.wav"         },
    };

    HRESULT     hr = S_OK;
    error_code  ec;



    for (const SoundAsset & asset : s_kSounds)
    {
        fs::path          folder = GetDriveSoundsDirectory() / asset.folder;
        fs::path          target = folder / asset.fileName;
        span<const Byte>  bytes;
        HRESULT           hrItem = S_OK;



        if (fs::exists (target, ec))
        {
            continue;
        }

        fs::create_directories (folder, ec);

        bytes = ExtractResource (hInstance, asset.resourceId);

        if (bytes.empty())
        {
            hr = E_FAIL;
            continue;
        }

        hrItem = WriteFileBytes (target, bytes);

        if (FAILED (hrItem))
        {
            hr = hrItem;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriveSoundsDirectory
//
////////////////////////////////////////////////////////////////////////////////

fs::path AssetBootstrap::GetDriveSoundsDirectory()
{
    return GetAssetBaseDirectory() / L"Drive Sounds";
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterSymbolFont
//
//  Points DirectWrite at the embedded symbol font for the Apple keycap
//  codepoints, so `s_kpszOpenApple` and `s_kpszClosedApple` render as glyphs
//  wherever chrome puts them in a string.
//
//  Registered, not extracted: the theme fonts above go to disk because a theme
//  is a directory a user can edit, while this one is chrome that has to work
//  whatever became of the asset directory. The bytes come straight from the
//  module image and DirectWrite copies them, so nothing here outlives the call.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::RegisterSymbolFont (HINSTANCE hInstance)
{
    HRESULT           hr       = S_OK;
    span<const Byte>  bytes;
    bool              embedded = false;



    bytes    = ExtractResource (hInstance, IDR_FONT_SYMBOLS);
    embedded = !bytes.empty();
    CBRA (embedded);

    hr = DxuiTextRenderer::AddSymbolFont (bytes.data(),
                                          bytes.size(),
                                          s_kSymbolFontFirst,
                                          s_kSymbolFontLast);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBodyFaceBytes
//
//  The face is read from the module image rather than from the extracted
//  theme folder, for the same reason as RegisterSymbolFont: chrome text has
//  to draw whatever became of the asset directory. The resource is looked
//  for first, without the assertion ExtractResource has for a missing one,
//  since a test host links this code without Casso's resources.
//
////////////////////////////////////////////////////////////////////////////////

span<const Byte> AssetBootstrap::GetBodyFaceBytes (CassoTheme::BodyFace face)
{
    HRESULT           hr        = S_OK;
    HINSTANCE         hInstance = GetModuleHandleW (nullptr);
    bool              isVt323   = (face == CassoTheme::BodyFace::Vt323);
    bool              embedded  = false;
    span<const Byte>  bytes;



    CBR (isVt323);

    embedded = FindResourceW (hInstance, MAKEINTRESOURCEW (IDR_THEME_PHOSPHOR_FONT_TTF), RT_RCDATA) != nullptr;
    CBR (embedded);

    bytes = ExtractResource (hInstance, IDR_THEME_PHOSPHOR_FONT_TTF);

Error:
    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAssetBaseDirectory
//
//  Returns the data folder -- the single, user-writable root for
//  every file Casso reads or writes at runtime (Machines/, Themes/,
//  Disks/, UserPrefs.json, schema backups, downloaded ROMs,
//  captured audio, etc.). Created on first launch if missing.
//
//  The location is no longer a function of where the EXE lives. That
//  removes every Program Files write attempt and keeps user state out
//  of the install directory.
//
//  Read-only built-in defaults (machine JSONs, theme.json, fonts) are
//  embedded as RT_RCDATA in Casso.exe and extracted into this dir on
//  first launch via EnsureMachineConfigs / EnsureThemes.
//
////////////////////////////////////////////////////////////////////////////////

fs::path AssetBootstrap::GetAssetBaseDirectory()
{
    return PathResolver::GetDataFolder();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDiskDirectory
//
//  Returns <data folder>\Disks\ -- downloaded disk images land
//  here regardless of where the EXE was invoked from. Created on
//  demand.
//
////////////////////////////////////////////////////////////////////////////////

fs::path AssetBootstrap::GetDiskDirectory()
{
    fs::path     base   = GetAssetBaseDirectory();
    error_code   ec;
    fs::path     disks  = base / L"Disks";



    fs::create_directories (disks, ec);
    return disks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStateDirectory
//
//  Returns <localAppData>\Casso\SavedState\ -- the default folder for machine
//  state files, and the folder of the automatic states. Created on demand.
//
////////////////////////////////////////////////////////////////////////////////

fs::path AssetBootstrap::GetStateDirectory()
{
    fs::path     base   = GetAssetBaseDirectory();
    error_code   ec;
    fs::path     states = base / L"SavedState";



    fs::create_directories (states, ec);
    return states;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsForeignCheckoutDisk
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::IsForeignCheckoutDisk (const fs::path & p)
{
    // The %LOCALAPPDATA% recent-disks MRU is shared across every checkout of
    // the repo (the main tree plus each .claude/worktrees/<name> copy), so it
    // accumulates absolute paths from all of them -- the same disk then shows
    // once per checkout. Hide any MRU disk that belongs to a checkout OTHER
    // than the one this build runs from (a sibling worktree, or the main tree
    // when we run from a worktree); disks outside the repo entirely (the
    // user's own folders, %LOCALAPPDATA%) always pass. The classification is
    // pure/lexical and unit-tested in RepoCheckout.h.
    static const std::wstring  runningKey =
        RepoCheckout::GetWorktreeKey (PathResolver::GetExecutableDirectory());



    return RepoCheckout::IsForeignCheckoutDisk (p, runningKey);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDemosDirectory
//
//  The Apple2/Demos folder: beside the exe in a release, or up the walk from
//  a repo build. Empty when neither layout has one.
//
////////////////////////////////////////////////////////////////////////////////

const std::optional<fs::path> & AssetBootstrap::GetDemosDirectory()
{
    // Locate Apple2/Demos ONCE per process. Its location is purely a function
    // of the exe path and what sits around it -- neither changes while we run
    // -- so a miss can't change at runtime either and we record the absence
    // rather than re-walking. `std::nullopt` means "no demos dir"; a value is
    // the resolved directory.
    static const std::optional<fs::path>  s_demosDir = [] () -> std::optional<fs::path>
    {
        fs::path     cursor = PathResolver::GetExecutableDirectory();
        error_code   ecDir;

        // A release zip puts Apple2/Demos beside the exe, which is the first
        // candidate tried. A repo build runs from
        // <repo>/<platform>/<config>/Casso.exe, so keep walking up a few
        // levels (and also try the working directory).
        for (int i = 0; i < 4 && !cursor.empty(); ++i)
        {
            fs::path  candidate = cursor / L"Apple2" / L"Demos";

            if (fs::is_directory (candidate, ecDir))
            {
                return candidate;
            }

            cursor = cursor.parent_path();
        }

        fs::path  cwdCandidate = PathResolver::GetWorkingDirectory() / L"Apple2" / L"Demos";
        if (fs::is_directory (cwdCandidate, ecDir))
        {
            return cwdCandidate;
        }

        return std::nullopt;
    } ();



    return s_demosDir;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendBundledDemoDisks
//
//  Offers the Apple2/Demos images in the disk picker, so a build always has
//  something to boot. A repo build finds the source tree's copy up the walk;
//  a release zip carries its own next to the exe, which the i=0 pass finds
//  first. Both arrive here as the same directory, which is why the release
//  packaging needed no code and must keep staging the disks under that name.
//
//  Two different cache lifetimes are at work here, and the split is the point.
//
//  The DIRECTORY is located once per process and remembered, including its
//  absence. Its location is purely a function of the exe path and what was
//  shipped or checked out around it, and neither changes while the process
//  runs, so a miss is never re-attempted. std::nullopt records that absence
//  distinctly from "not yet looked".
//
//  The CONTENTS are enumerated fresh on every open, because a user can drop a
//  new image into that directory while Casso is running and the picker should
//  pick it up. The directory is small, so the listing is cheap.
//
//  The walk-up tries a few levels because the exe lives at
//  <repo>/<platform>/<config>/Casso.exe, and also tries the working directory
//  for a run launched from the repo root.
//
//  De-duplication uses fs::equivalent rather than string comparison, so the
//  same file reached through a different spelling -- a symlink, a mapped
//  drive, differing case -- is not listed twice.
//
////////////////////////////////////////////////////////////////////////////////

void AssetBootstrap::AppendBundledDemoDisks (std::vector<DiskMru::Entry> & mountable, MediaFilter isWanted)
{
    const std::optional<fs::path> &  demosDir = GetDemosDirectory();
    std::vector<fs::path>            demos;
    error_code                       ec;



    // Neither layout has one -- nothing to offer, and that will never change.
    if (!demosDir.has_value())
    {
        return;
    }

    // Enumerate the directory fresh on every open: the user can drop a new
    // disk image into Apple2/Demos while Casso is running, and the picker
    // should pick it up. Listing this small directory is cheap.
    for (const fs::directory_entry & entry : fs::directory_iterator (*demosDir, ec))
    {
        error_code  ecFile;

        if (entry.is_regular_file (ecFile) &&
            isWanted (entry.path().wstring()))
        {
            demos.push_back (entry.path().lexically_normal());
        }
    }

    std::sort (demos.begin(), demos.end());

    for (const fs::path & demo : demos)
    {
        bool        already = false;
        error_code  ecDup;

        for (const DiskMru::Entry & existing : mountable)
        {
            if (fs::equivalent (existing.path, demo, ecDup))
            {
                already = true;
                break;
            }
        }

        if (!already)
        {
            mountable.push_back (DiskMru::Entry { demo, 0 });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendSiblingDisksFromMruFolders
//
//  Surfaces disk images sitting NEXT TO recently-mounted ones, so a personal
//  disk stash appears in the picker without every image having been mounted
//  once first.
//
//  The folder set comes from the MRU rather than from a configured search
//  path: where the user keeps disks is revealed by where they have opened
//  them, and no setting has to be maintained.
//
//  Each folder is enumerated fresh on every open, since a user can drop a new
//  image beside a recent one -- or a tool can hand one back -- while Casso is
//  running. These are small directories (a disk stash or the Demos folder), so
//  the walk is cheap.
//
//  Foreign checkout disks are filtered out, which keeps a developer's picker
//  from filling with test images that happen to live under a build tree.
//
//  De-duplication matches AppendBundledDemoDisks: fs::equivalent against both
//  the existing entries and anything appended earlier in this same pass, so
//  two MRU folders that resolve to the same directory cannot double-list.
//
////////////////////////////////////////////////////////////////////////////////

void AssetBootstrap::AppendSiblingDisksFromMruFolders (
    std::vector<DiskMru::Entry>       & mountable,
    const std::vector<DiskMru::Entry> & scanFrom,
    MediaFilter                         isWanted)
{
    std::vector<fs::path>  folders = DiskMru::DistinctFolders (scanFrom);



    AppendSiblingDisksFromFolders (folders, mountable, isWanted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendSiblingDisksFromFolders
//
//  The scan AppendSiblingDisksFromMruFolders describes, over a folder list the
//  caller supplies.
//
////////////////////////////////////////////////////////////////////////////////

void AssetBootstrap::AppendSiblingDisksFromFolders (
    const std::vector<fs::path>    & folders,
    std::vector<DiskMru::Entry>    & mountable,
    MediaFilter                      isWanted)
{
    std::vector<fs::path>  discovered;



    // Enumerate each recent-disk folder fresh on every open: the user can
    // drop a new image next to a recent one (or hand one back from a tool)
    // while Casso runs, and the picker should surface it without a mount.
    // These folders are small (a personal disk stash or the Demos dir), so
    // the walk is cheap.
    for (const fs::path & dir : folders)
    {
        error_code  ecDir;

        for (const fs::directory_entry & entry : fs::directory_iterator (fs::path (LongPath::ToWin32 (dir.wstring())), ecDir))
        {
            error_code  ecFile;
            fs::path    found = LongPath::FromWin32 (entry.path().wstring());

            if (entry.is_regular_file (ecFile) &&
                isWanted (found.wstring()) &&
                !IsForeignCheckoutDisk (found))
            {
                discovered.push_back (found.lexically_normal());
            }
        }
    }

    std::sort (discovered.begin(), discovered.end());

    // Append the disks we don't already list, de-duplicating by filesystem
    // identity against the existing entries (and anything appended earlier
    // in this same pass), matching AppendBundledDemoDisks.
    for (const fs::path & disk : discovered)
    {
        bool        already = false;
        error_code  ecDup;

        for (const DiskMru::Entry & existing : mountable)
        {
            if (fs::equivalent (fs::path (LongPath::ToWin32 (existing.path.wstring())), fs::path (LongPath::ToWin32 (disk.wstring())), ecDup))
            {
                already = true;
                break;
            }
        }

        if (!already)
        {
            mountable.push_back (DiskMru::Entry { disk, 0 });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::SetCatalogDownload
//
//  The row shows the label of each source as it is tried, so a file a backup
//  served is credited to the backup.
//
////////////////////////////////////////////////////////////////////////////////

void AssetBootstrap::SetCatalogDownload (
    const AssetSpec      & asset,
    const fs::path       & destPath,
    StartupAssetEntry    & entry)
{
    auto  sourceIndex = std::make_shared<std::atomic<size_t>> (0);



    entry.sourceLabels.clear();

    for (const AssetSource & source : asset.sources)
    {
        entry.sourceLabels.push_back (TextEncoding::Utf8ToWide (source.label));
    }

    entry.source        = entry.sourceLabels.empty() ? wstring() : entry.sourceLabels.front();
    entry.sourceIndex   = sourceIndex;
    entry.expectedBytes = (std::uint64_t) asset.size;
    entry.destPaths.push_back (destPath);

    entry.downloadFn = [&asset, destPath, sourceIndex] (
        std::atomic<std::uint64_t> & bytesDone,
        std::atomic<bool>          & cancel,
        std::string                & err) -> HRESULT
    {
        HRESULT        hr      = S_OK;
        WinHttpClient  http;
        vector<Byte>   payload;
        size_t         served  = 0;
        error_code     ec;



        hr = AssetFetcher::Fetch (http, asset, payload, served, err, &bytesDone, &cancel, sourceIndex.get());
        CHR (hr);

        fs::create_directories (destPath.parent_path(), ec);

        hr = WriteFileBytes (destPath, payload);
        CHRF (hr, err = format ("Cannot write {}", destPath.string()));

    Error:
        return hr;
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::FetchCatalogAsset
//
//  A failed write removes the partial file, which a later existence check
//  would otherwise take for the download.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::FetchCatalogAsset (
    const AssetSpec  & asset,
    const fs::path   & destPath,
    string           & outError)
{
    HRESULT        hr        = S_OK;
    WinHttpClient  http;
    vector<Byte>   payload;
    size_t         served    = 0;
    bool           isWriting = false;
    error_code     ec;



    hr = AssetFetcher::Fetch (http, asset, payload, served, outError);
    CHR (hr);

    fs::create_directories (destPath.parent_path(), ec);

    isWriting = true;

    hr = WriteFileBytes (destPath, payload);
    CHRF (hr, outError = format ("Cannot write {}", destPath.string()));

Error:
    if (FAILED (hr) && isWriting)
    {
        fs::remove (destPath, ec);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DownloadHttp
//
//  Fetches `urlPath` from `host` over HTTPS into `outBytes`. Validates
//  HTTP status and exact size. `displayName` is woven into the error
//  text on failure so the user sees which asset failed.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT DownloadHttp (
    HINTERNET                  hSession,
    LPCWSTR                    host,
    LPCWSTR                    urlPath,
    size_t                     expectedSize,
    string_view                displayName,
    vector<Byte>             & outBytes,
    string                   & outError,
    std::atomic<std::uint64_t> * progressBytes  = nullptr,
    std::atomic<bool>          * cancelRequested = nullptr)
{
    HRESULT       hr           = S_OK;
    HttpRequest   request;
    HttpResponse  response;
    size_t        receivedSize = 0;
    bool          hasBytes     = false;



    outBytes.clear();

    request.host            = host;
    request.path            = urlPath;
    request.displayName     = displayName;
    request.progressBytes   = progressBytes;
    request.cancelRequested = cancelRequested;

    hr = WinHttpClient::GetWithSession (hSession, request, response, outError);
    CHR (hr);

    CBRF (response.statusCode == HTTP_STATUS_OK,
          outError = format ("HTTP {} fetching {}", response.statusCode, displayName));

    outBytes = std::move (response.body);

    // A non-zero `expectedSize` is treated as an integrity check
    // (used for ROM downloads where we know the exact byte count
    // ahead of time). Pass 0 to skip the size check -- used for the
    // OpenEmulator OGG fetch where the upstream file size is not
    // pinned (T134).
    receivedSize = outBytes.size();
    hasBytes     = !outBytes.empty();

    if (expectedSize > 0)
    {
        CBRF (receivedSize == expectedSize,
              outError = format ("Downloaded {} has wrong size: got {}, expected {}",
                                 displayName, receivedSize, expectedSize));
    }
    else
    {
        CBRF (hasBytes,
              outError = format ("Downloaded {} was empty", displayName));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindEmbeddedConfig
//
//  Case-insensitive match: the machine name can arrive from the
//  registry, the picker, or a `--machine` CLI flag with arbitrary
//  casing (filesystem lookups are case-insensitive on NTFS, so the
//  user has no reason to think otherwise).
//
////////////////////////////////////////////////////////////////////////////////

const EmbeddedConfig * AssetBootstrap::FindEmbeddedConfig (const wstring & machineName)
{
    const EmbeddedConfig  * result = nullptr;
    wstring                 wide;



    for (const EmbeddedConfig & cfg : s_kEmbeddedConfigs)
    {
        wide = AsciiToWide (cfg.machineName);

        if (_wcsicmp (wide.c_str(), machineName.c_str()) == 0)
        {
            result = &cfg;
            break;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::HasEmbeddedConfig
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::HasEmbeddedConfig (const wstring & machineName)
{
    return FindEmbeddedConfig (machineName) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::IsMachineListed
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::IsMachineListed (const wstring & machineName, bool showExperimental)
{
    const MachineDefinition  * definition = MachineDefinitions::Find (TextEncoding::WideToUtf8 (machineName));
    bool                       isHidden   = definition != nullptr && definition->isExperimental && !showExperimental;



    return HasEmbeddedConfig (machineName) && !isHidden;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadEmbeddedJson
//
//  Find the embedded RCDATA resource for `machineName`, narrow-copy a
//  best-effort ASCII version of the name into `outNarrowName` (for
//  use in error messages), and return the JSON bytes as a string.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT LoadEmbeddedJson (
    HINSTANCE         hInstance,
    const wstring   & machineName,
    string          & outJsonText,
    string          & outNarrowName,
    string          & outError)
{
    HRESULT                 hr       = S_OK;
    const EmbeddedConfig  * cfg      = nullptr;
    bool                    hasBytes = false;
    span<const Byte>        bytes;



    outJsonText.clear();
    outNarrowName.clear();
    outNarrowName = TextEncoding::WideToUtf8 (machineName);

    cfg = AssetBootstrap::FindEmbeddedConfig (machineName);
    CBRF (cfg != nullptr,
          outError = format ("No embedded config for machine '{}'", outNarrowName));

    bytes    = ExtractResource (hInstance, cfg->resourceId);
    hasBytes = !bytes.empty();

    CBRF (hasBytes,
          outError = format ("Embedded config resource for '{}' is empty",
                             string (cfg->machineName)));

    outJsonText.assign (reinterpret_cast<const char *> (bytes.data()),
                        bytes.size());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRequiredRoms
//
//  Returns the relative ROM filenames referenced by the embedded
//  default config for `machineName`. The embedded config is the
//  source of truth for the in-app downloader: any ROMs the user
//  added by editing their on-disk Machines/<name>.json are their
//  responsibility to source manually. Returns an error if
//  `machineName` doesn't match a known embedded config.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::GetRequiredRoms (
    HINSTANCE         hInstance,
    const wstring   & machineName,
    vector<string>  & outRomFiles,
    string          & outError)
{
    HRESULT  hr        = S_OK;
    string   jsonText;
    string   narrowName;



    outRomFiles.clear();

    hr = LoadEmbeddedJson (hInstance, machineName, jsonText, narrowName, outError);
    CHR (hr);

    hr = MachineConfigLoader::CollectRomFiles (jsonText, outRomFiles, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::LoadMergedConfig
//
//  The machine `machineName` as the user currently has it configured: the
//  embedded default config with the user's per-machine delta folded in, so
//  a slot the user disabled in Machine configuration ("enabled": false) reads
//  as it does when the machine is built (MachineConfig::Parse). Falls back
//  to the embedded config if the merge fails.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::LoadMergedConfig (
    HINSTANCE         hInstance,
    const wstring   & machineName,
    JsonValue       & outMerged,
    string          & outError)
{
    HRESULT          hr         = S_OK;
    HRESULT          hrMerge    = S_OK;
    string           jsonText;
    string           narrowName;
    JsonValue        root;
    JsonValue        mergedTmp;
    JsonParseError   parseError;
    Win32FileSystem  fsMerge;
    UserConfigStore  store      (GetAssetBaseDirectory().wstring());



    hr = LoadEmbeddedJson (hInstance, machineName, jsonText, narrowName, outError);
    CHR (hr);

    hr = JsonParser::Parse (jsonText, root, parseError);
    CHRF (hr,
          outError = format ("Embedded config for '{}' is malformed: {} at line {}",
                             narrowName, parseError.message, parseError.line));

    hrMerge = store.Load (narrowName, root, fsMerge, mergedTmp);

    if (SUCCEEDED (hrMerge) && mergedTmp.GetType() == JsonType::Object)
    {
        outMerged = std::move (mergedTmp);
    }
    else
    {
        outMerged = std::move (root);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasDiskController
//
//  True iff the machine `machineName`, as the user currently has it
//  configured, has an ENABLED Disk ][ controller slot. A slot the user
//  disabled in Machine configuration is reported as absent -- otherwise we'd
//  offer a boot-disk download / pop the boot-disk picker for a machine the
//  user deliberately stripped of its controller. Used to gate the boot-disk
//  flow.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::HasDiskController (
    HINSTANCE         hInstance,
    const wstring   & machineName,
    bool            & outHasDiskController,
    string          & outError)
{
    HRESULT             hr           = S_OK;
    JsonValue           merged;
    const JsonValue   * pSlots       = nullptr;
    HRESULT             hrOpt        = S_OK;
    size_t              idx          = 0;
    string              device;



    outHasDiskController = false;

    hr = LoadMergedConfig (hInstance, machineName, merged, outError);
    CHR (hr);

    // `slots` is optional (][/][+ omit it); a missing slots array
    // simply means there is no Disk ][ controller for this machine.
    hrOpt = merged.GetArray ("slots", pSlots);
    BAIL_OUT_IF (FAILED (hrOpt), S_OK);

    for (idx = 0; idx < pSlots->GetArraySize(); idx++)
    {
        const JsonValue  & entry   = pSlots->GetArrayElement (idx);
        bool               enabled = false;
        HRESULT            hrDev   = entry.GetString ("device", device);
        enabled = true; // optional key; defaults enabled

        if (SUCCEEDED (hrDev) && device == "disk-ii")
        {
            HRESULT  hrEnabled = entry.GetBool ("enabled", enabled);

            IGNORE_RETURN_VALUE (hrEnabled, S_OK);
            if (enabled)
            {
                outHasDiskController = true;
                break;
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::HasSlot6Drives
//
//  Whether the machine `machineName`, as the user currently has it
//  configured, has slot 6's drives.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::HasSlot6Drives (
    HINSTANCE         hInstance,
    const wstring   & machineName,
    bool            & outHasDrives,
    string          & outError)
{
    HRESULT    hr = S_OK;
    JsonValue  merged;



    outHasDrives = false;

    hr = LoadMergedConfig (hInstance, machineName, merged, outError);
    CHR (hr);

    outHasDrives = HasSlot6Drives (merged);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::HasSlot6Drives
//
//  Whether a machine config has slot 6's drives: an enabled Disk II card in
//  slot 6, or the //c's built-in drive. The //c is the only machine with a
//  banked system ROM, the same discriminator ShellDisks uses.
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::HasSlot6Drives (const JsonValue & config)
{
    const JsonValue  * pRom      = nullptr;
    const JsonValue  * pSlots    = nullptr;
    string             bankSize;
    string             device;
    int                slot      = 0;
    bool               isEnabled = true;
    bool               hasDrives = false;
    HRESULT            hrRom     = config.GetObject ("systemRom", pRom);
    HRESULT            hrSlots   = config.GetArray ("slots", pSlots);
    HRESULT            hrBank    = S_OK;
    HRESULT            hrDevice  = S_OK;
    HRESULT            hrSlot    = S_OK;
    HRESULT            hrEnabled = S_OK;
    size_t             idx       = 0;



    if (SUCCEEDED (hrRom) && pRom != nullptr)
    {
        hrBank    = pRom->GetString ("romBankSize", bankSize);
        hasDrives = SUCCEEDED (hrBank);
    }

    for (idx = 0; !hasDrives && SUCCEEDED (hrSlots) && pSlots != nullptr && idx < pSlots->GetArraySize(); idx++)
    {
        const JsonValue  & entry = pSlots->GetArrayElement (idx);

        isEnabled = true;
        hrDevice  = entry.GetString ("device", device);
        hrSlot    = entry.GetInt ("slot", slot);
        hrEnabled = entry.GetBool ("enabled", isEnabled);
        IGNORE_RETURN_VALUE (hrEnabled, S_OK);

        hasDrives = SUCCEEDED (hrDevice) && SUCCEEDED (hrSlot) && device == kpszDiskIiDevice && slot == 6 && isEnabled;
    }

    return hasDrives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetEmbeddedDisplayName
//
//  Pulls the styled top-level "name" field (e.g. "Apple //e") out of
//  the embedded JSON for `machineName`. Falls back to `machineName`
//  itself if the JSON can't be loaded or doesn't have a name field.
//
////////////////////////////////////////////////////////////////////////////////

wstring AssetBootstrap::GetEmbeddedDisplayName (HINSTANCE hInstance, const wstring & machineName)
{
    HRESULT         hr        = S_OK;
    string          jsonText;
    string          narrowName;
    string          dummyError;
    JsonValue       root;
    JsonParseError  parseError;
    string          name;
    wstring         result    = machineName;



    hr = LoadEmbeddedJson (hInstance, machineName, jsonText, narrowName, dummyError);

    if (SUCCEEDED (hr))
    {
        hr = JsonParser::Parse (jsonText, root, parseError);
    }

    if (SUCCEEDED (hr) && root.HasString ("name", name) && !name.empty())
    {
        result = TextEncoding::Utf8ToWide (std::string (name));
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DownloadStockBootDisk
//
//  Pure download helper behind the stock rows of the boot and insert disk
//  pickers and, through EnsureStockBootDisk, the Download button in Create
//  new disk. Returns at once when the file is already under `diskDir`;
//  otherwise fetches the catalog asset, trying each source in turn, writes
//  it there, and returns the absolute path in `outDiskPath`. No UI; the
//  caller owns the prompt and any error reporting.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT DownloadStockBootDisk (
    const AssetSpec        & asset,
    const fs::path         & destPath,
    wstring                & outDiskPath,
    string                 & outError)
{
    HRESULT     hr = S_OK;
    error_code  ec;



    outDiskPath.clear();

    if (fs::exists (destPath, ec))
    {
        outDiskPath = destPath.wstring();
        BAIL_OUT_IF (true, S_OK);
    }

    hr = AssetBootstrap::FetchCatalogAsset (asset, destPath, outError);
    CHR (hr);

    outDiskPath = destPath.wstring();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportStockDiskDownloadFailure
//
//  The one place a failed stock download is shown. Both pickers call it and
//  then come back up, so the user reads why and still has every alternative
//  in front of them. The reason is DownloadStockBootDisk's own text, which
//  states what went wrong for each source (no network, an HTTP status, a
//  wrong size or checksum, a file that could not be written) rather than
//  only that something did.
//
//  The reason goes through NarrowToWide rather than the file's AsciiToWide,
//  because a write failure interpolates the cache path, and that path carries
//  the user's account name in the process's narrow code page.
//
////////////////////////////////////////////////////////////////////////////////

static void ReportStockDiskDownloadFailure (
    HWND                     hwndParent,
    const IDxuiTheme       * theme,
    const wstring          & caption,
    const AssetSpec        & asset,
    string_view              error,
    const wchar_t          * choices)
{
    wstring  text;



    text  = L"Download failed\n\n";
    text += format (L"Casso could not download the {} master.\n",
                    TextEncoding::Utf8ToWide (asset.label));

    if (!error.empty())
    {
        text += TextEncoding::NarrowToWide (string (error));
        text += L".\n";
    }

    text += choices;

    DxuiMessageBox (hwndParent, theme, text.c_str(), caption.c_str(), MB_OK | MB_ICONWARNING);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::FindStockBootDiskAsset
//
//  The catalog row for a stock disk. The unit suite checks that every
//  StockBootDisks value has one, with the file StockBootDisks lists.
//
////////////////////////////////////////////////////////////////////////////////

const AssetSpec * AssetBootstrap::FindStockBootDiskAsset (StockBootDisk disk)
{
    const char  * id = "Dos33Master";



    switch (disk)
    {
        case AssetBootstrap::StockBootDisk::ProDosUsersDisk:    id = "ProDosUsersDisk";    break;
        case AssetBootstrap::StockBootDisk::ProDos243Disk:      id = "ProDos243Disk";      break;
        case AssetBootstrap::StockBootDisk::PascalBootDisk:     id = "PascalBootDisk";     break;
        case AssetBootstrap::StockBootDisk::CpamBootDisk:       id = "CpamBootDisk";       break;
        case AssetBootstrap::StockBootDisk::SoftCardBootDisk:   id = "SoftCardBootDisk";   break;
        case AssetBootstrap::StockBootDisk::SosSystemDisk:      id = "SosSystemDisk";      break;
        case AssetBootstrap::StockBootDisk::SosDriverDisk:      id = "SosDriverDisk";      break;
        case AssetBootstrap::StockBootDisk::Apple2EmulationDisk: id = "Apple2EmulationDisk"; break;
        case AssetBootstrap::StockBootDisk::SiderWareInstaller: id = "SiderWareInstaller"; break;
        case AssetBootstrap::StockBootDisk::SiderWareDos33:     id = "SiderWareDos33";     break;
        case AssetBootstrap::StockBootDisk::SiderWareProDos:    id = "SiderWareProDos";    break;
        case AssetBootstrap::StockBootDisk::SiderWareCpm:       id = "SiderWareCpm";       break;
        case AssetBootstrap::StockBootDisk::SiderWarePascal:    id = "SiderWarePascal";    break;
        default:                                                                           break;
    }

    return AssetCatalog::FindById (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStockBootDiskPath
//
////////////////////////////////////////////////////////////////////////////////

fs::path AssetBootstrap::GetStockBootDiskPath (StockBootDisk disk)
{
    return GetDiskDirectory() / StockBootDisks::GetFileName (disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsStockBootDiskCached
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::IsStockBootDiskCached (StockBootDisk disk)
{
    error_code  ec;



    return fs::exists (GetStockBootDiskPath (disk), ec);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstallClockDriverOnStockDisk
//
//  Puts the no-slot clock driver on a downloaded stock ProDOS disk, and on a
//  cached copy that matches the download. A disk that doesn't match the
//  catalog's hash, including one that already has the driver, is not changed.
//  The patched disk is written beside the original and renamed over it, so a
//  failed write doesn't change the original. After any failure the disk is as
//  downloaded, which boots without a clock.
//
////////////////////////////////////////////////////////////////////////////////

static void InstallClockDriverOnStockDisk (const AssetSpec & asset, const fs::path & diskPath)
{
    HRESULT                             hr            = S_OK;
    vector<Byte>                        original;
    vector<Byte>                        patched;
    CassoNscInstaller::StockDiskAction  action        = CassoNscInstaller::StockDiskAction::Skip;
    fs::path                            tempPath      = diskPath;
    bool                                isProDosOrder = false;
    error_code                          ec;



    hr = ReadFileBytes (diskPath, original);
    CHR (hr);

    isProDosOrder = _wcsicmp (diskPath.extension().c_str(), L".po") == 0;
    action        = CassoNscInstaller::PatchStockDisk (original, asset.sha256, isProDosOrder, patched);
    BAIL_OUT_IF (action == CassoNscInstaller::StockDiskAction::Skip, S_OK);
    CBRF (action == CassoNscInstaller::StockDiskAction::Install, DEBUGMSG (L"The no-slot clock driver could not be added to %s\n", diskPath.c_str()));

    tempPath += L".tmp";

    hr = WriteFileBytes (tempPath, patched);
    CHR (hr);

    fs::rename (tempPath, diskPath, ec);

    if (ec)
    {
        fs::remove (tempPath, ec);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureStockBootDisk
//
//  Downloads the stock master into the cache when absent (already-cached
//  returns immediately with the path). Blocking, no UI of its own -- the
//  caller owns the consenting click and any progress or error reporting.
//  Each stock ProDOS disk gets the no-slot clock driver, once.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::EnsureStockBootDisk (
    StockBootDisk   disk,
    wstring       & outDiskPath,
    string        & outError)
{
    HRESULT            hr       = S_OK;
    const AssetSpec  * asset    = FindStockBootDiskAsset (disk);
    bool               hasAsset = asset != nullptr;
    error_code         ec;



    CBRAF (hasAsset, outError = "Casso has no download source for this disk.");

    fs::create_directories (GetDiskDirectory(), ec);

    hr = DownloadStockBootDisk (*asset, GetStockBootDiskPath (disk), outDiskPath, outError);
    CHR (hr);

    if (disk == StockBootDisk::ProDos243Disk || disk == StockBootDisk::ProDosUsersDisk)
    {
        InstallClockDriverOnStockDisk (*asset, GetStockBootDiskPath (disk));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IIgs fonts disks
//
//  System 6.0.3's SystemTools1 disk, with Courier, Geneva, Helvetica, Times
//  and Venice from 9 to 24 points and Shaston 16, and its Fonts disk, with
//  the larger sizes. Apple's System 6.0.1 is posted only as Macintosh
//  self-extracting archives; these disks have the same Apple fonts as plain
//  ProDOS images. Shaston 8, the system font, is on neither disk; it's in
//  the IIgs ROM, and ROM 01 is the smaller of the two. The ROM is last.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr std::string_view  s_kIIgsFontAssetIds[] =
{
    "IIgsSystemTools1",
    "IIgsFonts",
    "IIgsRom",
};





////////////////////////////////////////////////////////////////////////////////
//
//  GetIIgsFontDiskPaths
//
////////////////////////////////////////////////////////////////////////////////

std::vector<fs::path> AssetBootstrap::GetIIgsFontDiskPaths()
{
    std::vector<fs::path>  paths;



    for (std::string_view id : s_kIIgsFontAssetIds)
    {
        const AssetSpec  * asset = AssetCatalog::FindById (id);



        if (asset != nullptr)
        {
            paths.push_back (GetDiskDirectory() / TextEncoding::Utf8ToWide (asset->file));
        }
    }

    return paths;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AreIIgsFontsCached
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::AreIIgsFontsCached()
{
    error_code  ec;



    for (const fs::path & path : GetIIgsFontDiskPaths())
    {
        if (!fs::exists (path, ec))
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OfferIIgsFonts
//
//  A file already downloaded isn't listed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::OfferIIgsFonts (
    HWND                 owner,
    const IDxuiTheme   * theme,
    bool               & outDownloaded,
    string             & outError)
{
    HRESULT                 hr      = S_OK;
    auto                    failure = std::make_shared<string>();
    StartupDownloadSet      set;
    StartupDownloadPrompt   prompt;
    StartupDownloadResult   result  = StartupDownloadResult::Exit;
    error_code              ec;



    outDownloaded = false;
    outError.clear();

    fs::create_directories (GetDiskDirectory(), ec);

    for (std::string_view id : s_kIIgsFontAssetIds)
    {
        const AssetSpec                * asset = AssetCatalog::FindById (id);
        StartupAssetEntry                entry;
        StartupAssetEntry::DownloadFn    fetch;
        fs::path                         destPath;



        if (asset == nullptr)
        {
            continue;
        }

        destPath = GetDiskDirectory() / TextEncoding::Utf8ToWide (asset->file);

        if (fs::exists (destPath, ec))
        {
            continue;
        }

        entry.kind          = StartupAssetKind::BootDisk;
        entry.groupLabel    = L"Apple IIgs fonts";
        entry.displayName   = TextEncoding::Utf8ToWide (asset->label);
        entry.kindLabel     = (asset->kind == AssetKind::Rom) ? L"ROM" : L"Disk";
        entry.selectable    = false;
        entry.selected      = true;

        SetCatalogDownload (*asset, destPath, entry);

        // The dialog reports a failed row only as "Failed", so the reason is
        // copied out for the caller.
        fetch            = entry.downloadFn;
        entry.downloadFn = [fetch, failure] (
            std::atomic<std::uint64_t> & bytesDone,
            std::atomic<bool>          & cancel,
            std::string                & err) -> HRESULT
        {
            HRESULT  hrFetch = fetch (bytesDone, cancel, err);



            if (FAILED (hrFetch))
            {
                *failure = err;
            }

            return hrFetch;
        };

        set.entries.push_back (std::move (entry));
    }

    BAIL_OUT_IF (set.IsEmpty(), S_OK);

    prompt.title = L"Download Apple fonts";
    prompt.intro = L"Casso uses Apple IIgs's fonts to render text in these pictures. Download these files?";
    prompt.theme = theme;

    result = StartupDownloadDialog::Show (GetModuleHandleW (nullptr), owner, "", L"", set, &prompt);

    if (result == StartupDownloadResult::PartialDone)
    {
        outError = failure->empty() ? string ("The download failed.") : *failure;
    }

Error:
    outDownloaded = AreIIgsFontsCached();
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadIIgsFonts
//
//  Adds the fonts on each fonts disk that has been downloaded, and the ROM's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::LoadIIgsFonts (QuickDrawFontLibrary & ioFonts)
{
    HRESULT                 hr    = S_OK;
    std::vector<fs::path>   paths = GetIIgsFontDiskPaths();
    error_code              ec;



    for (const fs::path & path : paths)
    {
        vector<Byte>  blocks;



        if (!fs::exists (path, ec))
        {
            continue;
        }

        hr = ReadFileBytes (path, blocks);
        CHR (hr);

        if (&path == &paths.back())
        {
            ioFonts.AddRom (blocks);
            continue;
        }

        hr = ioFonts.AddVolume (blocks);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DownloadOptionalRom
//
//  Downloads a catalog ROM that no machine config requires (the Super Serial
//  Card's firmware) into its device folder under the asset base, replacing
//  any file already there. Blocking, with no UI of its own: the caller owns
//  the user's consent and the reporting.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::DownloadOptionalRom (
    string_view   cassoName,
    fs::path    & outPath,
    string      & outError)
{
    HRESULT            hr        = S_OK;
    const AssetSpec  * asset     = AssetCatalog::FindRom ("", cassoName);
    bool               hasSource = asset != nullptr;
    fs::path           destPath;



    outPath.clear();

    CBRF (hasSource,
          outError = format ("Casso has no download source for {}.", cassoName));

    destPath = GetAssetBaseDirectory() / asset->dir / asset->file;

    hr = FetchCatalogAsset (*asset, destPath, outError);
    CHR (hr);

    outPath = destPath;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMissingCardRom
//
////////////////////////////////////////////////////////////////////////////////

string AssetBootstrap::GetMissingCardRom (const string & device, const vector<fs::path> & searchPaths)
{
    const BlockCardSpec  * card = BlockDeviceCatalog::FindCard (device);
    const AssetSpec      * spec = nullptr;
    string                 missing;



    if (card != nullptr && card->defaultFirmware != nullptr)
    {
        spec = AssetCatalog::FindRom ("", card->defaultFirmware);
    }

    if (spec != nullptr && PathResolver::FindFile (searchPaths, fs::path (spec->dir) / spec->file).empty())
    {
        missing = spec->file;
    }

    return missing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOptionalRomInstalled
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::IsOptionalRomInstalled (string_view cassoName)
{
    const AssetSpec  * spec      = AssetCatalog::FindRom ("", cassoName);
    error_code         ec;
    fs::path           path;
    uintmax_t          size      = 0;
    bool               installed = false;



    if (spec != nullptr)
    {
        path      = GetAssetBaseDirectory() / spec->dir / spec->file;
        size      = fs::file_size (path, ec);
        installed = !ec && size == spec->size;
    }

    return installed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchAndDecodeOgg
//
//  WinHTTP GET -> in-memory vector<uint8_t> -> stb_vorbis decode ->
//  int16 mono PCM at the source rate -> float32 -> linear-interp
//  resample to `targetSampleRate`. Discards the raw OGG bytes before
//  returning (NFR-006). Stereo input is downmixed to mono via simple
//  per-sample average; drive noise is broadband so we lose no
//  perceptual information.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::FetchAndDecodeOgg (
    HINTERNET                    hSession,
    LPCWSTR                      urlPath,
    uint32_t                     targetSampleRate,
    vector<float>              & outPcm,
    string                     & outError,
    std::atomic<std::uint64_t> * progressBytes,
    std::atomic<bool>          * cancelRequested)
{
    HRESULT          hr             = S_OK;
    vector<Byte>     oggBytes;
    vector<int16_t>  shortPcm;
    uint32_t         srcRate        = 0;
    uint32_t         channels       = 0;
    size_t           srcFrames      = 0;
    size_t           dstFrames      = 0;
    size_t           i              = 0;
    string           narrowName;



    outPcm.clear();

    CBRF (urlPath != nullptr,
          outError = "FetchAndDecodeOgg: null URL path");

    CBRF (targetSampleRate > 0,
          outError = "FetchAndDecodeOgg: target sample rate must be > 0");

    // Build a printable short name from the URL's last path component
    // so download errors are searchable in logs.
    {
        size_t   slash = 0;
        wstring  tail;

        wstring  wUrl (urlPath);
        slash = wUrl.find_last_of (L'/');
        tail = (slash == wstring::npos) ? wUrl : wUrl.substr (slash + 1);

        narrowName = TextEncoding::WideToNarrow (tail);
    }

    hr = DownloadHttp (hSession,
                       s_kpszOpenEmulatorHost,
                       urlPath,
                       0,                       // 0 == any size acceptable
                       narrowName,
                       oggBytes,
                       outError,
                       progressBytes,
                       cancelRequested);
    CHR (hr);

    hr = StbVorbisWrapper::DecodeOggToInterleavedShort (
        oggBytes.data(),
        oggBytes.size(),
        shortPcm,
        srcRate,
        channels,
        outError);
    CHR (hr);

    // The raw OGG bytes are not needed past this point; release them
    // before allocating the float buffer (NFR-006 -- no `.ogg` files
    // on disk, no in-memory hold past decode).
    oggBytes.clear();
    oggBytes.shrink_to_fit();

    CBRF (channels >= 1 && channels <= 2,
          outError = format ("Unsupported channel count {} (only mono and stereo handled)",
                             channels));

    srcFrames = shortPcm.size() / channels;

    CBRF (srcFrames > 0,
          outError = "OGG decoded to zero frames");

    // Downmix to mono float32 in a scratch buffer.
    {
        vector<float>  monoSrc;

        monoSrc.resize (srcFrames);

        for (i = 0; i < srcFrames; i++)
        {
            int32_t  sum = 0;
            uint32_t c   = 0;

            for (c = 0; c < channels; c++)
            {
                sum += static_cast<int32_t> (shortPcm[i * channels + c]);
            }

            // PCM 16-bit max swing is +/-32768; divide first to keep
            // the average inside a single int32 step, then normalize.
            monoSrc[i] = (float) sum / (32768.0f * (float) channels);
        }

        shortPcm.clear();
        shortPcm.shrink_to_fit();

        // Linear-interp resample (A-001: drive noise is broadband,
        // not pitch-critical, so we accept the cheap algorithm).
        if (srcRate == targetSampleRate)
        {
            outPcm = std::move (monoSrc);
        }
        else
        {
            double  ratio = (double) targetSampleRate / (double) srcRate;

            dstFrames = static_cast<size_t> ((double) srcFrames * ratio);

            outPcm.resize (dstFrames);

            for (i = 0; i < dstFrames; i++)
            {
                double  srcPos = (double) i / ratio;
                size_t  i0     = static_cast<size_t> (srcPos);
                size_t  i1     = (i0 + 1 < srcFrames) ? (i0 + 1) : i0;
                double  frac   = srcPos - (double) i0;

                outPcm[i] = (float) ((1.0 - frac) * (double) monoSrc[i0]
                                     +        frac * (double) monoSrc[i1]);
            }
        }
    }

Error:
    if (FAILED (hr))
    {
        outPcm.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WritePcmAsWav
//
//  16-bit PCM mono WAV. Samples outside [-1, +1] are clamped to int16
//  bounds; well-behaved drive samples won't hit the clamp but we lock
//  it in so a misbehaving source doesn't smear the entire WAV.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::WritePcmAsWav (
    const fs::path        & outPath,
    const vector<float>   & pcm,
    uint32_t                sampleRate,
    string                & outError)
{
    HRESULT     hr            = S_OK;
    ofstream    out;
    error_code  ec;
    size_t      sampleCount   = pcm.size();
    uint32_t    dataBytes     = static_cast<uint32_t> (sampleCount * sizeof (int16_t));
    uint32_t    fileSize      = 36 + dataBytes;     // RIFF chunk-content size: 4 + (8 + 16) + (8 + dataBytes)
    uint16_t    numChannels   = 1;
    uint16_t    bitsPerSample = 16;
    uint32_t    byteRate      = sampleRate * numChannels * (bitsPerSample / 8);
    uint16_t    blockAlign    = numChannels * (bitsPerSample / 8);
    uint16_t    formatPcm     = 1;
    uint16_t    fmtSizeWord   = 0;
    uint32_t    fmtSize       = 16;
    size_t      i             = 0;
    int16_t     sampleI16     = 0;
    float       sampleF       = 0.0f;
    bool        wroteWell     = false;



    CBRF (sampleRate > 0,
          outError = "WritePcmAsWav: sample rate must be > 0");

    fs::create_directories (outPath.parent_path(), ec);

    out.open (outPath, ios::binary | ios::trunc);

    wroteWell = out.good();
    CBRF (wroteWell,
          outError = format ("Cannot open {} for writing", outPath.string()));

    out.write ("RIFF", 4);
    out.write (reinterpret_cast<const char *> (&fileSize), sizeof (fileSize));
    out.write ("WAVE", 4);

    out.write ("fmt ", 4);
    out.write (reinterpret_cast<const char *> (&fmtSize),       sizeof (fmtSize));
    out.write (reinterpret_cast<const char *> (&formatPcm),     sizeof (formatPcm));
    out.write (reinterpret_cast<const char *> (&numChannels),   sizeof (numChannels));
    out.write (reinterpret_cast<const char *> (&sampleRate),    sizeof (sampleRate));
    out.write (reinterpret_cast<const char *> (&byteRate),      sizeof (byteRate));
    out.write (reinterpret_cast<const char *> (&blockAlign),    sizeof (blockAlign));
    out.write (reinterpret_cast<const char *> (&bitsPerSample), sizeof (bitsPerSample));

    out.write ("data", 4);
    out.write (reinterpret_cast<const char *> (&dataBytes), sizeof (dataBytes));

    for (i = 0; i < sampleCount; i++)
    {
        sampleF = pcm[i] * 32767.0f;

        if (sampleF >  32767.0f) { sampleF =  32767.0f; }
        if (sampleF < -32768.0f) { sampleF = -32768.0f; }

        sampleI16 = static_cast<int16_t> (sampleF);
        out.write (reinterpret_cast<const char *> (&sampleI16), sizeof (sampleI16));
    }

    wroteWell = out.good();
    CBRF (wroteWell,
          outError = format ("Write error on {}", outPath.string()));

    out.close();

    // `fmtSizeWord` is unused on Windows builds; silence the analyzer
    // by referencing it.
    (void) fmtSizeWord;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OfferOptionalRomDownload
//
//  The startup download dialog, opened for one catalog ROM that no machine
//  config requires: `title` and `intro` in place of the startup wording,
//  Cancel in place of Exit, and centered on `owner`. The row is locked on,
//  so the only choices are Download and Cancel.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::OfferOptionalRomDownload (
    HWND                 owner,
    const IDxuiTheme   * theme,
    string_view          cassoName,
    const wstring      & title,
    const wstring      & intro,
    bool               & outDownloaded,
    string             & outError)
{
    HRESULT                        hr        = S_OK;
    const AssetSpec              * spec      = AssetCatalog::FindRom ("", cassoName);
    bool                           hasSource = spec != nullptr;
    auto                           failure   = std::make_shared<string>();
    HINSTANCE                      hInst     = GetModuleHandleW (nullptr);
    StartupDownloadSet             set;
    StartupAssetEntry              entry;
    StartupDownloadPrompt          prompt;
    StartupDownloadResult          result    = StartupDownloadResult::Exit;
    StartupAssetEntry::DownloadFn  fetch;



    outDownloaded = false;
    outError.clear();

    CBRF (hasSource,
          outError = format ("Casso has no download source for {}.", cassoName));

    entry.kind          = StartupAssetKind::Rom;
    entry.groupLabel    = L"Firmware";
    entry.displayName   = TextEncoding::Utf8ToWide (spec->description);
    entry.kindLabel     = L"ROM";
    entry.selectable    = false;
    entry.selected      = true;
    SetCatalogDownload (*spec, GetAssetBaseDirectory() / spec->dir / spec->file, entry);

    // The dialog reports a failed row only as "Failed", so the reason is
    // copied out for the caller.
    fetch            = entry.downloadFn;
    entry.downloadFn = [fetch, failure] (
        std::atomic<std::uint64_t> & bytesDone,
        std::atomic<bool>          & cancel,
        std::string                & err) -> HRESULT
    {
        HRESULT  hrFetch = fetch (bytesDone, cancel, err);



        if (FAILED (hrFetch))
        {
            *failure = err;
        }

        return hrFetch;
    };

    set.entries.push_back (std::move (entry));

    prompt.title = title;
    prompt.intro = intro;
    prompt.theme = theme;

    result        = StartupDownloadDialog::Show (hInst, owner, "", L"", set, &prompt);
    outDownloaded = result == StartupDownloadResult::AllDone;

    if (result == StartupDownloadResult::PartialDone)
    {
        outError = failure->empty() ? string ("The download failed.") : *failure;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OfferApple2EmulationDisk
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::OfferApple2EmulationDisk (HWND owner, const IDxuiTheme * theme)
{
    HRESULT  hr     = S_OK;
    int      answer = IDOK;
    wstring  path;
    string   error;
    wstring  message;



    if (IsStockBootDiskCached (StockBootDisk::Apple2EmulationDisk))
    {
        return true;
    }

    answer = DxuiMessageBox (owner, theme,
                             L"Apple II emulation needs the Apple II Emulation disk, which hasn't been downloaded. Download it now?",
                             L"Apple II emulation", MB_OKCANCEL | MB_ICONQUESTION, { L"Download", L"Cancel" });

    if (answer != IDOK)
    {
        return false;
    }

    hr = EnsureStockBootDisk (StockBootDisk::Apple2EmulationDisk, path, error);

    if (FAILED (hr))
    {
        message = L"The Apple II Emulation disk could not be downloaded. " + TextEncoding::NarrowToWide (error);

        DxuiMessageBox (owner, theme, message.c_str(),
                        L"Apple II emulation", MB_OK | MB_ICONWARNING);
    }

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::OfferMachineRoms
//
//  A ROM two of the machines have is listed once, under the first of them.
//  A machine with no configuration, or a ROM with no download source, is
//  passed over.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::OfferMachineRoms (
    HWND                    owner,
    const IDxuiTheme      * theme,
    const vector<wstring> & machineNames,
    const wstring         & title,
    const wstring         & intro,
    bool                  & outDownloaded,
    string                & outError)
{
    HRESULT                hr          = S_OK;
    HINSTANCE              hInst       = GetModuleHandleW (nullptr);
    vector<fs::path>       searchPaths = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(), PathResolver::GetWorkingDirectory());
    fs::path               baseDir     = GetAssetBaseDirectory();
    StartupDownloadSet     set;
    StartupDownloadPrompt  prompt;
    StartupDownloadResult  result      = StartupDownloadResult::NothingToDo;
    std::set<fs::path>     listed;



    outDownloaded = false;
    outError.clear();

    for (const wstring & machineName : machineNames)
    {
        string          narrowMachine = TextEncoding::WideToUtf8 (machineName);
        fs::path        configPath    = PathResolver::FindFile (searchPaths, fs::path ("Machines") / narrowMachine / (narrowMachine + ".json"));
        vector<string>  romFiles;
        string          jsonText;
        string          ignored;
        HRESULT         hrRoms        = S_OK;

        //  The machine's installed configuration, as this is also called
        //  from a program with no machine configurations among its resources.
        if (configPath.empty())
        {
            continue;
        }

        hrRoms = MachineConfigSource::ReadConfigText (hInst, machineName, configPath, jsonText);

        if (FAILED (hrRoms))
        {
            continue;
        }

        hrRoms = MachineConfigLoader::CollectRomFiles (jsonText, romFiles, ignored);

        if (FAILED (hrRoms))
        {
            continue;
        }

        for (const string & romFile : romFiles)
        {
            const AssetSpec  * spec    = AssetCatalog::FindRom (narrowMachine, romFile);
            fs::path           relPath = (spec != nullptr) ? fs::path (spec->dir) / spec->file : fs::path();
            StartupAssetEntry  entry;

            if (spec == nullptr || !PathResolver::FindFile (searchPaths, relPath).empty() || !listed.insert (relPath).second)
            {
                continue;
            }

            entry.kind          = StartupAssetKind::Rom;
            entry.groupLabel    = MachineDisplayName (narrowMachine) + L" ROMs";
            entry.displayName   = AsciiToWide (spec->description);
            entry.kindLabel     = L"ROM";
            entry.selectable    = false;
            entry.selected      = true;

            SetCatalogDownload (*spec, baseDir / relPath, entry);

            set.entries.push_back (std::move (entry));
        }
    }

    BAIL_OUT_IF (set.entries.empty(), S_OK);

    prompt.title = title;
    prompt.intro = intro;
    prompt.theme = theme;

    result        = StartupDownloadDialog::Show (hInst, owner, "", L"", set, &prompt);
    outDownloaded = result == StartupDownloadResult::AllDone;

    if (result == StartupDownloadResult::PartialDone)
    {
        outError = "A download failed.";
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetCatalogRom
//
////////////////////////////////////////////////////////////////////////////////

bool AssetBootstrap::TryGetCatalogRom (string_view cassoName, size_t & outSize, bool & outHasSha256)
{
    const AssetSpec  * spec = AssetCatalog::FindRom ("", cassoName);



    outSize      = spec != nullptr ? spec->size : 0;
    outHasSha256 = spec != nullptr && !spec->sha256.empty();

    return spec != nullptr;
}





////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//
//  AddCardRomEntries
//
//  A row for each SmartPort or hard disk card ROM, drive ROM, and Super Serial
//  Card firmware that the machine's saved configuration requires and the asset
//  folders don't have.
//
////////////////////////////////////////////////////////////////////////////////

void AssetBootstrap::AddCardRomEntries (
    HINSTANCE                hInstance,
    const wstring          & machineName,
    const vector<fs::path> & searchPaths,
    const fs::path         & assetBaseDir,
    StartupDownloadSet     & set)
{
    HRESULT        hr     = S_OK;
    JsonValue      merged;
    MachineConfig  config;
    string         error;



    hr = LoadMergedConfig (hInstance, machineName, merged, error);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    hr = MachineConfigLoader::Load (JsonWriter::Write (merged), TextEncoding::WideToUtf8 (machineName), searchPaths,
                                    PathResolver::FindFile, config, error, MissingRomPolicy::Allow);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    AddCardRomEntries (config, searchPaths, assetBaseDir, set);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddCardRomEntries
//
//  Each row can be unchecked: the machine runs without the ROM, and a card
//  without one is passed over by the slot scan.
//
////////////////////////////////////////////////////////////////////////////////

void AssetBootstrap::AddCardRomEntries (
    const MachineConfig    & config,
    const vector<fs::path> & searchPaths,
    const fs::path         & assetBaseDir,
    StartupDownloadSet     & set)
{
    for (const string & rom : ListCardRoms (config))
    {
        const AssetSpec    * spec = AssetCatalog::FindRom ("", rom);
        StartupAssetEntry    entry;



        if (spec == nullptr || !PathResolver::FindFile (searchPaths, fs::path (spec->dir) / spec->file).empty())
        {
            continue;
        }

        entry.kind          = StartupAssetKind::Rom;
        entry.groupLabel    = L"Card ROMs";
        entry.displayName   = AsciiToWide (spec->description);
        entry.kindLabel     = L"ROM";
        entry.selectable    = true;
        entry.selected      = true;

        SetCatalogDownload (*spec, assetBaseDir / spec->dir / spec->file, entry);

        set.entries.push_back (std::move (entry));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::ListCardRoms
//
////////////////////////////////////////////////////////////////////////////////

vector<string> AssetBootstrap::ListCardRoms (const MachineConfig & config)
{
    vector<string>  roms;
    auto            add      = [&roms] (const string & rom)
    {
        if (!rom.empty() && std::ranges::find (roms, rom) == roms.end())
        {
            roms.push_back (rom);
        }
    };
    auto            addDrive = [&add] (const PortConfig & port)
    {
        const BlockDriveSpec  * drive = BlockDeviceCatalog::FindDrive (port.device);



        if (drive != nullptr && drive->firmware != nullptr)
        {
            add (drive->firmware);
        }
    };



    for (const SlotConfig & slot : config.slots)
    {
        const BlockCardSpec  * card = BlockDeviceCatalog::FindCard (slot.device);



        if (!slot.enabled)
        {
            continue;
        }

        if (slot.device == kpszSuperSerialCardDevice)
        {
            add (slot.firmware.empty() ? string (kpszSerialCardFirmware) : slot.firmware);
        }

        if (card == nullptr)
        {
            continue;
        }

        if (!slot.cassoFirmware && BlockDeviceCatalog::CanHost (*card, config.machineId))
        {
            add (slot.firmware.empty() ? string (card->defaultFirmware) : slot.firmware);
        }

        std::ranges::for_each (slot.ports, addDrive);
    }

    for (const PortConfig & port : config.ports)
    {
        addDrive (port);
        std::ranges::for_each (port.chain, addDrive);
    }

    return roms;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetBootstrap::DownloadCardRoms
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::DownloadCardRoms (
    HINSTANCE                hInstance,
    const MachineConfig    & config,
    const vector<fs::path> & searchPaths,
    const string           & themeName,
    bool                   & outUserExited,
    string                 & outError)
{
    HRESULT                hr     = S_OK;
    StartupDownloadSet     set;
    StartupDownloadResult  result = StartupDownloadResult::NothingToDo;



    outUserExited = false;
    outError.clear();

    AddCardRomEntries (config, searchPaths, GetAssetBaseDirectory(), set);
    BAIL_OUT_IF (set.entries.empty(), S_OK);

    result        = StartupDownloadDialog::Show (hInstance, nullptr, themeName,
                                                 MachineDisplayName (config.machineId), set);
    outUserExited = result == StartupDownloadResult::Exit;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStartupDownloader
//
//  Unified entry point: scans for every missing ROM and every missing
//  Disk II drive-audio WAV, then presents a single themed dialog that
//  downloads them on a worker thread with live per-asset progress.
//  Replaces the legacy PromptUser (ROMs) + PromptDiskAudioConsent
//  (audio) flows with one transparent experience.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetBootstrap::RunStartupDownloader (
    HINSTANCE                hInstance,
    const wstring          & machineName,
    HWND                     hwndParent,
    const vector<fs::path> & searchPaths,
    const fs::path         & assetBaseDir,
    bool                     considerDiskAudio,
    GlobalUserPrefs        & prefs,
    bool                   & outUserExited,
    string                 & outError,
    bool                   * outOffered)
{
    HRESULT                hr              = S_OK;
    StartupDownloadSet     set;
    StartupDownloadResult  result          = StartupDownloadResult::NothingToDo;
    vector<string>         romFiles;
    string                 narrowMachine;
    bool                   audioIncluded   = false;
    bool                   refreshIncluded = false;
    error_code             ec;
    fs::path               devicesDir      = assetBaseDir / "Devices" / "DiskII";



    UNREFERENCED_PARAMETER (hInstance);

    outUserExited = false;

    narrowMachine = TextEncoding::WideToUtf8 (machineName);

    hr = GetRequiredRoms (hInstance, machineName, romFiles, outError);
    CHR (hr);

    for (const string & romFile : romFiles)
    {
        const AssetSpec  * spec      = AssetCatalog::FindRom (narrowMachine, romFile);
        fs::path           relPath;
        fs::path           found;
        StartupAssetEntry  entry;
        bool               isRefresh = false;

        CBRF (spec != nullptr,
              outError = format ("ROM '{}' is missing and Casso has no download "
                                 "URL for it. Place the file under {} and try again.",
                                 romFile, assetBaseDir.string()));

        relPath = fs::path (spec->dir) / spec->file;
        found   = PathResolver::FindFile (searchPaths, relPath);

        // A ROM already on disk is satisfied -- unless it is a file Casso
        // itself installed here and has since updated, in which case a
        // replacement is offered. The machine boots on the old file, so
        // the offer can be skipped, and once skipped it is not repeated.
        if (!found.empty())
        {
            if (!FileMatchesSha256 (found, spec->supersededSha256) ||
                prefs.romRefreshConsent == "decline")
            {
                continue;
            }

            isRefresh       = true;
            refreshIncluded = true;
        }

        entry.kind          = StartupAssetKind::Rom;
        entry.groupLabel    = MachineDisplayName (narrowMachine) + L" ROMs";
        entry.displayName   = AsciiToWide (spec->description);
        entry.kindLabel     = L"ROM";
        entry.selectable    = isRefresh;
        entry.selected      = true;

        SetCatalogDownload (*spec, assetBaseDir / spec->dir / spec->file, entry);

        set.entries.push_back (std::move (entry));
    }

    AddCardRomEntries (hInstance, machineName, searchPaths, assetBaseDir, set);

    if (considerDiskAudio && prefs.audioDownloadConsent != "decline")
    {
        for (string_view mechanism : s_kDiskAudioMechanisms)
        {
            StartupAssetEntry  entry;
            size_t             missingCount = 0;
            string             mechStr   (mechanism);
            wstring            mechW     = TextEncoding::NarrowToWide (mechStr);

            for (const DiskAudioSpec & spec : s_kDiskAudioCatalog)
            {
                fs::path  mechDir = devicesDir / string (spec.mechanism);
                fs::path  wavPath = mechDir / string (spec.wavBasename);

                if (spec.mechanism != mechanism)
                {
                    continue;
                }

                if (fs::exists (wavPath, ec))
                {
                    continue;
                }

                entry.destPaths.push_back (wavPath);
                missingCount++;
            }

            if (missingCount == 0)
            {
                continue;
            }

            entry.kind          = StartupAssetKind::DriveAudio;
            entry.groupLabel    = L"Disk ][ audio";
            entry.kindLabel     = L"Drive audio";
            entry.source        = L"OpenEmulator (GitHub)";
            entry.expectedBytes = 0;
            entry.selectable    = true;
            entry.selected      = true;
            entry.displayName   = mechW + L" mechanism";
            entry.downloadFn    = [devicesDir, mechStr] (
                std::atomic<std::uint64_t> & bytesDone,
                std::atomic<bool>          & cancel,
                std::string                & err) -> HRESULT
            {
                HRESULT     hr            = S_OK;
                HINTERNET   hSes          = nullptr;
                error_code  ecLocal;
                uint64_t    cumulative    = 0;

                hSes = WinHttpOpen (s_kpszUserAgent,
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS,
                                    0);
                CBRF (hSes != nullptr, err = "Cannot initialize WinHTTP session");

                for (const DiskAudioSpec & spec : s_kDiskAudioCatalog)
                {
                    fs::path                    mechDir      = devicesDir / string (spec.mechanism);
                    fs::path                    wavPath      = mechDir / string (spec.wavBasename);
                    vector<float>               pcm;
                    wstring                     urlPath;
                    bool                        fAborted     = false;
                    std::atomic<std::uint64_t>  perFileBytes {0};

                    if (spec.mechanism != mechStr)
                    {
                        continue;
                    }

                    if (fs::exists (wavPath, ecLocal))
                    {
                        continue;
                    }

                    BAIL_OUT_IF (cancel.load (std::memory_order_relaxed), E_ABORT);

                    urlPath  = s_kpszOpenEmulatorPathFmt;
                    urlPath += TextEncoding::NarrowToWide (string (spec.mechanism));
                    urlPath += L"/";

                    for (char ch : spec.oggBasename)
                    {
                        if (ch == ' ')
                        {
                            urlPath += L"%20";
                        }
                        else
                        {
                            urlPath += static_cast<wchar_t> (static_cast<unsigned char> (ch));
                        }
                    }

                    hr = AssetBootstrap::FetchAndDecodeOgg (hSes,
                                                            urlPath.c_str(),
                                                            44100,
                                                            pcm,
                                                            err,
                                                            &perFileBytes,
                                                            &cancel);

                    // Either the fetch reported an abort or the dialog's
                    // cancel flag went up mid-download; both end this entry.
                    fAborted = (hr == E_ABORT) ||
                               cancel.load (std::memory_order_relaxed);
                    BAIL_OUT_IF (fAborted, E_ABORT);

                    if (FAILED (hr))
                    {
                        DEBUGMSG (L"Drive audio: skipping %S (%s)\n",
                                  spec.oggBasename.data(),
                                  TextEncoding::NarrowToWide (err).c_str());
                        err.clear();
                        hr = S_OK;
                        continue;
                    }

                    fs::create_directories (mechDir, ecLocal);

                    hr = AssetBootstrap::WritePcmAsWav (wavPath, pcm, 44100, err);

                    if (FAILED (hr))
                    {
                        DEBUGMSG (L"Drive audio: write failed for %S (%s)\n",
                                  spec.wavBasename.data(),
                                  TextEncoding::NarrowToWide (err).c_str());
                        err.clear();
                        hr = S_OK;
                        continue;
                    }

                    cumulative += perFileBytes.load (std::memory_order_relaxed);
                    bytesDone.store (cumulative, std::memory_order_relaxed);
                }

            Error:
                if (hSes != nullptr)
                {
                    WinHttpCloseHandle (hSes);
                }

                return hr;
            };

            set.entries.push_back (std::move (entry));
            audioIncluded = true;
        }
    }

    BAIL_OUT_IF (set.entries.empty(), S_OK);

    if (outOffered != nullptr)
    {
        *outOffered = true;
    }

    result = StartupDownloadDialog::Show (hInstance, hwndParent, prefs.activeTheme,
                                          MachineDisplayName (narrowMachine), set);

    switch (result)
    {
    case StartupDownloadResult::NothingToDo:
    case StartupDownloadResult::AllDone:
    case StartupDownloadResult::PartialDone:
        if (audioIncluded)
        {
            prefs.audioDownloadConsent = "allow";
        }

        hr = S_OK;
        break;

    case StartupDownloadResult::Skipped:
        if (audioIncluded)
        {
            prefs.audioDownloadConsent = "decline";
        }

        if (refreshIncluded)
        {
            prefs.romRefreshConsent = "decline";
        }

        hr = S_OK;
        break;

    case StartupDownloadResult::Exit:
        // The user asked to quit rather than download. Nothing failed,
        // so the caller shuts down without an error box.
        outUserExited = true;
        hr            = S_OK;
        break;
    }

Error:
    return hr;
}
