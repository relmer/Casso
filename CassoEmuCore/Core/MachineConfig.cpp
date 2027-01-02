#include "Pch.h"

#include "MachineConfig.h"
#include "JsonParser.h"
#include "PathResolver.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/MachineDefinitions.h"
#include "Core/DeviceDisplayNames.h"
#include "Core/JsonValue.h"
#include "Machines/MachineDefinition.h"


static constexpr int    kMinSlot       = 1;
static constexpr int    kMaxSlot       = 7;
static constexpr Word   kRamMaxAddress = 0xFFFF;
static constexpr size_t kRamMaxSize    = 0x10000;

// The //c disk port's device while its external drive is connected, as
// Settings and MachineConfigUpgrade write it.
static constexpr const char *  s_kpszDiskIicDrive = "disk-iic-drive";





////////////////////////////////////////////////////////////////////////////////
//
//  ParseHexAddress
//
//  Parses a 6502 address from machine JSON, accepting both `0xNNNN` and the
//  period `$NNNN` spelling.
//
//  Both forms are supported because these files are read and written by people
//  who think in Apple II documentation, where addresses are always `$C000`,
//  and by tooling that emits C-style hex. Rejecting either would make one
//  audience's natural spelling an error.
//
//  A BARE number is deliberately not accepted. Without a prefix there is no
//  way to tell an intended hex value from a decimal one, and silently guessing
//  wrong relocates a device by 0x9000 addresses.
//
//  Every failure sets a message naming the offending text and what was
//  expected, since the reader is editing a config file by hand and the only
//  useful diagnostic says which value is wrong.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::ParseHexAddress (const string & str, Word & outAddr, string & outError)
{
    HRESULT       hr     = S_OK;
    LPCSTR        pszHex = str.c_str();
    char        * pEnd   = nullptr;
    unsigned long val    = 0;



    if (str.size() >= 2 && str[0] == '0' && (str[1] == 'x' || str[1] == 'X'))
    {
        pszHex += 2;
    }
    else if (str.size() >= 1 && str[0] == '$')
    {
        pszHex++;
    }
    else
    {
        CBRF (false, outError = format ("Invalid address format: '{}' (expected 0xNNNN or $NNNN)", str));
    }

    val = strtoul (pszHex, &pEnd, 16);

    CBRF (pEnd != pszHex && *pEnd == '\0', outError = format ("Invalid hex digits in address: '{}'",    str));
    CBRF (val <= kRamMaxAddress,           outError = format ("Address out of range: '{}' (max $FFFF)", str));

    outAddr = static_cast<Word> (val);


Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseHexSize
//
//  Sizes can be 1..0x10000 (full 64K).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::ParseHexSize (const string & str, uint32_t & outSize, string & outError)
{
    HRESULT       hr     = S_OK;
    LPCSTR        pszHex = str.c_str();
    char        * pEnd   = nullptr;
    unsigned long val    = 0;



    if (str.size() >= 2 && str[0] == '0' && (str[1] == 'x' || str[1] == 'X'))
    {
        pszHex += 2;
    }
    else if (str.size() >= 1 && str[0] == '$')
    {
        pszHex++;
    }
    else
    {
        CBRF (false, outError = format ("Invalid size format: '{}' (expected 0xNNNN or $NNNN)", str));
    }

    val = strtoul (pszHex, &pEnd, 16);

    CBRF (pEnd != pszHex && *pEnd == '\0', outError = format ("Invalid hex digits in size: '{}'", str));
    CBRF (val > 0 && val <= kRamMaxSize,   outError = format ("Size out of range: '{}' (1..0x10000)", str));

    outSize = static_cast<uint32_t> (val);


Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseCapabilityFlag
//
//  Reads a device's capability flag, which says whether the user may remove it.
//
//  The three values encode a real distinction in the hardware:
//
//    optional         a card the user can add or remove (a Disk ][ controller)
//    required         the machine needs it to boot, but it is still a device
//    platform-locked  soldered in -- the //c's internal drive and mouse are
//                     not cards, and no UI may offer to unplug them
//
//  An ABSENT value takes the caller's default rather than a fixed one, because
//  the sensible default differs by call site: a slot device is optional unless
//  stated, an internal device is not.
//
//  An unrecognized value is an error rather than a fallback. Misspelling
//  "platform-locked" would otherwise silently produce a //c whose internal
//  drive can be removed, which is a broken machine that looks like a working
//  one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::ParseCapabilityFlag (
    const string  & str,
    CapabilityFlag  defaultFlag,
    CapabilityFlag & outFlag,
    string         & outError)
{
    HRESULT hr = S_OK;



    if (str.empty())
    {
        outFlag = defaultFlag;
    }
    else if (str == "optional")
    {
        outFlag = CapabilityFlag::Optional;
    }
    else if (str == "required")
    {
        outFlag = CapabilityFlag::Required;
    }
    else if (str == "platform-locked")
    {
        outFlag = CapabilityFlag::PlatformLocked;
    }
    else
    {
        CBRF (false, outError = format (
            "Invalid capabilityFlag: '{}' (expected 'optional', 'required', or 'platform-locked')",
            str));
    }


Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadTiming
//
//  Reads the timing block: video standard, clock speed, and cycles per
//  scanline.
//
//  Only the scanline COUNT is implied by the video standard -- NTSC and PAL
//  differ in how many lines a frame has. Clock speed and cycles per scanline
//  stay explicit, because they are properties of the machine rather than of
//  the broadcast standard, and a European Apple II is not simply a 60 Hz one
//  with more lines.
//
//  Cycles per frame is DERIVED here rather than read, so a config cannot
//  declare a frame length that disagrees with its own scanline count and
//  per-scanline cycles. That product is what the VBL model counts against, and
//  an inconsistent value would put $C019 out of phase with the video.
//
//  Every field is required. A missing timing value has no defensible default:
//  guessing a clock speed silently mis-times every program the machine runs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadTiming (
    const JsonValue & timing,
    MachineConfig   & outConfig,
    string          & outError)
{
    HRESULT  hr            = S_OK;
    string   videoStandard;



    hr = timing.GetString ("videoStandard", videoStandard);
    CHRF (hr, outError = "Missing or invalid field: 'timing.videoStandard'");

    if (videoStandard == "ntsc")
    {
        outConfig.videoStandard     = VideoStandard::NTSC;
        outConfig.scanlinesPerFrame = kNtscScanlines;
    }
    else if (videoStandard == "pal")
    {
        outConfig.videoStandard     = VideoStandard::PAL;
        outConfig.scanlinesPerFrame = kPalScanlines;
    }
    else
    {
        CBRF (false, outError = format ("Invalid videoStandard: '{}' (expected 'ntsc' or 'pal')", videoStandard));
    }

    hr = timing.GetUint32 ("clockSpeed", outConfig.clockSpeed);
    CHRF (hr, outError = "Missing or invalid field: 'timing.clockSpeed'");

    if (!timing.HasUint32 ("cpuClockSpeed", outConfig.cpuClockSpeed))
    {
        outConfig.cpuClockSpeed = 0;
    }

    hr = timing.GetUint32 ("cyclesPerScanline", outConfig.cyclesPerScanline);
    CHRF (hr, outError = "Missing or invalid field: 'timing.cyclesPerScanline'");

    outConfig.cyclesPerFrame = outConfig.cyclesPerScanline * outConfig.scanlinesPerFrame;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveRomFile
//
//  Helper: resolve a relative ROM path through the search paths. The
//  caller supplies the relative directory prefix (e.g.,
//  "Machines/Apple2e" or "Devices/DiskII") so per-machine and per-
//  device ROM layouts can coexist under the same set of search bases.
//  Under MissingRomPolicy::Allow a ROM that isn't found succeeds with an
//  empty path and a size of 0.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT ResolveRomFile (
    const string                                                                        & file,
    const fs::path                                                                      & relDirPrefix,
    const vector<fs::path>                                                              & searchPaths,
    const MachineConfigLoader::FileResolver                                             & resolver,
    MissingRomPolicy                                                                      missingRoms,
    string                                                                              & outResolvedPath,
    size_t                                                                              & outFileSize,
    string                                                                              & outError)
{
    HRESULT     hr         = S_OK;
    fs::path    romRelPath = relDirPrefix / file;
    fs::path    found      = resolver (searchPaths, romRelPath);
    auto        sz         = std::uintmax_t {0};
    bool        wasFound   = false;
    error_code  sizeError;



    wasFound = !found.empty();
    BAIL_OUT_IF (!wasFound && missingRoms == MissingRomPolicy::Allow, S_OK);

    CBRF (wasFound,
          outError = format ("ROM file not found: {}. "
                             "Place the file under the appropriate per-machine or per-device folder.",
                             romRelPath.string()));

    //  The non-throwing form: a file that vanishes or cannot be read between
    //  being found and being measured is an error, not an exception that
    //  ends the program.
    sz = fs::file_size (found, sizeError);
    CBRF (!sizeError,
          outError = format ("ROM file could not be read: {} ({})", romRelPath.string(), sizeError.message()));

    CBRF (sz > 0,
          outError = format ("ROM file is empty: {}", romRelPath.string()));

    outResolvedPath = found.string();
    outFileSize     = static_cast<size_t> (sz);


Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadRam
//
//  Reads the RAM region array -- an address, a size, and an optional bank name
//  per entry.
//
//  Regions are described rather than assumed because the machines differ:
//  a ][+ has one flat span, while a //e adds an auxiliary bank that overlays
//  the same addresses. The optional `bank` name is what distinguishes an aux
//  region from a main one at the same address; its absence means main, so the
//  older configs need no bank field at all.
//
//  A full 64 KB size is stored as 0. The size field is a Word, so 0x10000 does
//  not fit -- and since a zero-length region is meaningless, zero is free to
//  mean the whole address space. The bounds check runs on the 32-bit value
//  BEFORE that narrowing, so an oversized region is rejected rather than
//  silently wrapping into a valid-looking small one.
//
//  Each error names the array index, because these arrays run to several
//  entries and "missing 'size' field" without one sends the reader hunting
//  through the file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadRam (
    const JsonValue & ramArray,
    MachineConfig   & outConfig,
    string          & outError)
{
    HRESULT   hr     = S_OK;
    size_t    idx    = 0;
    string    addrStr;
    string    sizeStr;
    uint32_t  size32 = 0;



    for (idx = 0; idx < ramArray.GetArraySize(); idx++)
    {
        const JsonValue & entry = ramArray.GetArrayElement (idx);
        RamRegion         region;



        hr = entry.GetString ("address", addrStr);
        CHRF (hr, outError = format ("ram[{}]: missing or invalid 'address' field", idx));

        hr = ParseHexAddress (addrStr, region.address, outError);
        CHR (hr);

        hr = entry.GetString ("size", sizeStr);
        CHRF (hr, outError = format ("ram[{}]: missing or invalid 'size' field", idx));

        hr = ParseHexSize (sizeStr, size32, outError);
        CHR (hr);

        CBRF (static_cast<uint32_t> (region.address) + size32 <= kRamMaxSize,
              outError = format ("ram[{}]: address ${:04X} + size ${:X} exceeds 64K",
                                 idx, region.address, size32));

        region.size = static_cast<Word> (size32 == kRamMaxSize ? 0 : size32);

        // Optional bank field (don't pollute hr with the lookup result)
        HRESULT hrBank = entry.GetString ("bank", region.bank);
        IGNORE_RETURN_VALUE (hrBank, S_OK);

        outConfig.ram.push_back (region);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadSystemRom
//
//  Reads the system ROM: address, file, and the optional bank-switching pair
//  that the //c needs and earlier machines do not.
//
//  romBankSize and romBankSelect travel together -- one without the other is
//  rejected -- because a bank size with no select register describes banking
//  nobody can perform. Their ABSENCE is meaningful and is the //e and earlier
//  case: a flat single-image ROM.
//
//  The two size checks are genuinely different, not a refactoring oversight.
//  A flat ROM must fit in 64 KB as a whole. A banked ROM maps every bank at
//  the SAME address, so it is each bank that must fit, and the file is
//  expected to be several banks long -- checking the whole file against 64 KB
//  would reject every valid //c ROM. The banked path adds the divisibility
//  test, since a file that is not a whole number of banks has a partial bank
//  at the end that would map as garbage.
//
//  The ROM path is resolved through the search paths under a per-machine
//  prefix, so two machines can ship files of the same name.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadSystemRom (
    const JsonValue        & sysRomObj,
    const string           & machineName,
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    MachineConfig          & outConfig,
    string                 & outError,
    MissingRomPolicy         missingRoms)
{
    HRESULT  hr      = S_OK;
    string   addrStr;
    fs::path relDir  = fs::path ("Machines") / machineName;



    hr = sysRomObj.GetString ("address", addrStr);
    CHRF (hr, outError = "Missing or invalid field: 'systemRom.address'");

    hr = ParseHexAddress (addrStr, outConfig.systemRom.address, outError);
    CHR (hr);

    hr = sysRomObj.GetString ("file", outConfig.systemRom.file);
    CHRF (hr, outError = "Missing or invalid field: 'systemRom.file'");

    hr = ResolveRomFile (outConfig.systemRom.file,
                         relDir,
                         searchPaths,
                         resolver,
                         missingRoms,
                         outConfig.systemRom.resolvedPath,
                         outConfig.systemRom.fileSize,
                         outError);
    CHR (hr);

    // Optional bank-switched ROM (Apple //c): romBankSize + romBankSelect.
    // Absent -> flat single-image ROM (the //e and earlier).
    {
        string  bankSizeStr;
        string  bankSelectStr;

        if (sysRomObj.HasString ("romBankSize", bankSizeStr))
        {
            hr = ParseHexAddress (bankSizeStr, outConfig.systemRom.romBankSize, outError);
            CHR (hr);

            hr = sysRomObj.GetString ("romBankSelect", bankSelectStr);
            CHRF (hr, outError = "systemRom.romBankSize requires 'romBankSelect'");

            hr = ParseHexAddress (bankSelectStr, outConfig.systemRom.romBankSelect, outError);
            CHR (hr);
        }
    }

    //  A missing ROM has no size to check.
    BAIL_OUT_IF (outConfig.systemRom.resolvedPath.empty(), S_OK);

    if (outConfig.systemRom.romBankSize != 0)
    {
        // Banked: every bank is mapped at `address`, so each bank (not the
        // whole file) must fit in 64K, and the file must be a whole number
        // of banks.
        CBRF (static_cast<uint32_t> (outConfig.systemRom.address) + outConfig.systemRom.romBankSize <= kRamMaxSize,
              outError = format ("systemRom: address ${:04X} + bank size ${:X} exceeds 64K",
                                 outConfig.systemRom.address, outConfig.systemRom.romBankSize));

        CBRF (outConfig.systemRom.fileSize != 0 &&
              (outConfig.systemRom.fileSize % outConfig.systemRom.romBankSize) == 0,
              outError = format ("systemRom: file size ${:X} is not a whole number of ${:X}-byte banks",
                                 outConfig.systemRom.fileSize, outConfig.systemRom.romBankSize));

        outConfig.builtInDisk2Rom13Path = resolver (searchPaths, fs::path ("Devices") / "DiskII" / "Disk2_13Sector.rom").string();
    }
    else
    {
        // Validate flat ROM fits in 64K starting at address
        CBRF (static_cast<uint32_t> (outConfig.systemRom.address) + outConfig.systemRom.fileSize <= kRamMaxSize,
              outError = format ("systemRom: address ${:04X} + size ${:X} exceeds 64K",
                                 outConfig.systemRom.address, outConfig.systemRom.fileSize));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadCharacterRom
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadCharacterRom (
    const JsonValue        & charRomObj,
    const string           & machineName,
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    MachineConfig          & outConfig,
    string                 & outError,
    MissingRomPolicy         missingRoms)
{
    HRESULT  hr     = S_OK;
    fs::path relDir = fs::path ("Machines") / machineName;



    hr = charRomObj.GetString ("file", outConfig.characterRom.file);
    CHRF (hr, outError = "Missing or invalid field: 'characterRom.file'");

    hr = ResolveRomFile (outConfig.characterRom.file,
                         relDir,
                         searchPaths,
                         resolver,
                         missingRoms,
                         outConfig.characterRom.resolvedPath,
                         outConfig.characterRom.fileSize,
                         outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadInternalDevices
//
//  Reads the built-in (non-slot) devices: the //c's internal drive, mouse, and
//  serial ports, which are soldered to the board rather than plugged into a
//  slot.
//
//  Only `type` is required. Everything else describes how the UI may treat the
//  device, and the defaults are chosen so an older config that predates those
//  fields still loads and still means what it meant.
//
//  The capability default here is REQUIRED, the opposite of the slot default
//  (FR-015). An internal device is part of the machine: a //c without its
//  keyboard is not a configuration anyone asked for, whereas an empty slot is
//  ordinary. Both defaults are supplied by their caller rather than baked into
//  ParseCapabilityFlag for exactly this reason.
//
//  lockReason carries the user-facing explanation for why a locked device
//  cannot be removed, so the UI can say something better than "disabled".
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadInternalDevices (
    const JsonValue & devArray,
    MachineConfig   & outConfig,
    string          & outError)
{
    HRESULT  hr  = S_OK;
    size_t   idx = 0;



    for (idx = 0; idx < devArray.GetArraySize(); idx++)
    {
        const JsonValue  & entry   = devArray.GetArrayElement (idx);
        InternalDevice     dev;
        string             flagStr;
        HRESULT            hrFlag  = S_OK;
        HRESULT            hrLock  = S_OK;



        hr = entry.GetString ("type", dev.type);
        CHRF (hr, outError = format ("internalDevices[{}]: missing or invalid 'type' field", idx));

        // Optional: capabilityFlag (default = Required per FR-015).
        hrFlag = entry.GetString ("capabilityFlag", flagStr);

        if (SUCCEEDED (hrFlag))
        {
            hr = ParseCapabilityFlag (flagStr,
                                      CapabilityFlag::Required,
                                      dev.capabilityFlag,
                                      outError);
            CHRF (hr, outError = format ("internalDevices[{}]: {}", idx, outError));
        }

        // Optional: lockReason
        hrLock = entry.GetString ("lockReason", dev.lockReason);
        IGNORE_RETURN_VALUE (hrLock, S_OK);

        outConfig.internalDevices.push_back (dev);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParsePorts
//
//  Reads a `ports` array, which describes what the owner's CONNECTORS have
//  attached to them. The owner is a slot entry for a card's ports, or the
//  machine root for a machine whose hardware is built in -- a //c has no
//  slots, it has a back panel, and both are the same idea.
//
//  A port entry takes either form:
//
//      "ports": [ "disk-ii-drive", "" ]                             numbered
//      "ports": [ { "name": "disk", "device": "disk-ii-drive" } ]   named
//
//  The short form is for connectors told apart only by their order, like the
//  Disk II Interface's two drive ports. The object form is for connectors with
//  an identity of their own, like a //c's disk/serial/joystick ports, which
//  are emphatically not interchangeable.
//
//  NOTHING HERE IS AN ERROR. An empty or absent `device` is an unoccupied
//  connector, which is a real hardware state and the most common one; a
//  malformed entry becomes an unoccupied connector too, because refusing to
//  load a machine over a junk port would cost the user their whole config to
//  punish a field that has a harmless reading.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ParsePorts (
    const JsonValue    & owner,
    vector<PortConfig> & outPorts)
{
    const JsonValue * portsArray = nullptr;
    HRESULT           hrPorts    = owner.GetArray ("ports", portsArray);



    IGNORE_RETURN_VALUE (hrPorts, S_OK);

    if (portsArray == nullptr)
    {
        // No key at all. Leave the vector empty, which every caller reads as
        // "this machine's default" -- NOT as a machine with no connectors.
        return;
    }

    ParsePortArray (*portsArray, outPorts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParsePortArray
//
//  The entries of a `ports` or `chain` array, each in the short or object
//  form.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ParsePortArray (
    const JsonValue    & portsArray,
    vector<PortConfig> & outPorts)
{
    for (size_t idx = 0; idx < portsArray.GetArraySize(); idx++)
    {
        const JsonValue & entry = portsArray.GetArrayElement (idx);
        PortConfig        port;

        if (entry.GetType() == JsonType::String)
        {
            port.device = entry.GetString();
        }
        else if (entry.GetType() == JsonType::Object)
        {
            ParsePort (entry, port);
        }

        // Anything else (null, a number, a nested array) leaves both fields
        // empty and lands here as an unoccupied connector, on purpose.
        outPorts.push_back (port);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSerialDevice
//
//  A key that is absent or of the wrong type keeps its default: TCP port
//  1977, connecting out, Telnet off for TCP and on for the modem, and no
//  modem listen port. A port number out of range, TCP connecting out with
//  no host, or a COM attachment with no port is written as read, so the
//  device fails to parse and the port reports it.
//
////////////////////////////////////////////////////////////////////////////////

string MachineConfigLoader::ReadSerialDevice (const JsonValue & entry, const string & device)
{
    static constexpr const char  * kpszComPort     = "serial-com-port";
    static constexpr const char  * kpszTcp         = "serial-tcp";
    static constexpr const char  * kpszModem       = "serial-modem";
    static constexpr int           kDefaultTcpPort = 1977;
    string                         comPort;
    string                         host;
    int                            tcpPort         = kDefaultTcpPort;
    bool                           listen          = false;
    bool                           telnet          = false;
    bool                           hasTelnet       = false;
    int                            listenPort      = 0;
    string                         text            = device;



    (void) entry.HasString ("comPort",    comPort);
    (void) entry.HasString ("host",       host);
    (void) entry.HasInt    ("port",       tcpPort);
    (void) entry.HasBool   ("listen",     listen);
    (void) entry.HasInt    ("listenPort", listenPort);

    hasTelnet = entry.HasBool ("telnet", telnet);

    if (device == kpszTcp)
    {
        text = "tcp:" + (listen ? std::string() : host + ":") + std::to_string (tcpPort);

        if (hasTelnet && telnet)
        {
            text += "?telnet";
        }
    }
    else if (device == kpszModem)
    {
        text = (listenPort != 0) ? "modem:" + std::to_string (listenPort) : std::string ("modem");

        if (hasTelnet && !telnet)
        {
            text += "?telnet=0";
        }
    }
    else if (device == kpszComPort)
    {
        text = "com:" + comPort;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParsePort
//
//  One port in the object form: its name, device, host file, serial
//  attachment options, disk image, real timing switch, and, for a //c disk
//  port, the chain of drives on it in the same forms as a `ports` array.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ParsePort (const JsonValue & entry, PortConfig & outPort)
{
    const JsonValue  * chain    = nullptr;
    HRESULT            hrName   = entry.GetString ("name",       outPort.name);
    HRESULT            hrDev    = entry.GetString ("device",     outPort.device);
    HRESULT            hrPath   = entry.GetString ("path",       outPort.path);
    HRESULT            hrImage  = entry.GetString ("image",      outPort.image);
    HRESULT            hrTiming = entry.GetBool   ("realTiming", outPort.realTiming);
    bool               hasChain = entry.HasArray  ("chain", chain);



    IGNORE_RETURN_VALUE (hrName,   S_OK);
    IGNORE_RETURN_VALUE (hrDev,    S_OK);
    IGNORE_RETURN_VALUE (hrPath,   S_OK);
    IGNORE_RETURN_VALUE (hrImage,  S_OK);
    IGNORE_RETURN_VALUE (hrTiming, S_OK);

    outPort.device = ReadSerialDevice (entry, outPort.device);

    if (hasChain)
    {
        ParsePortArray (*chain, outPort.chain);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveSlotFirmware
//
//  A slot's optional firmware file, resolved under the card family's device
//  folder like `rom`. Missing and wrong-size are stored in the slot rather
//  than failing the load: the card works without firmware, and the shell
//  reports the problem to the user.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ResolveSlotFirmware (
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    SlotConfig             & slot)
{
    HRESULT          hr          = S_OK;
    fs::path         relPath;
    fs::path         found;
    std::error_code  ec;
    uintmax_t        size        = 0;
    bool             hasFirmware = !slot.firmware.empty();
    bool             wasFound    = false;



    slot.firmwareStatus = SlotFirmwareStatus::None;
    BAIL_OUT_IF (!hasFirmware, S_OK);

    relPath  = (fs::path (kpszSuperSerialFirmwareDir) / slot.firmware).make_preferred();
    found    = resolver (searchPaths, relPath);
    wasFound = !found.empty();

    slot.firmwarePath   = relPath.string();
    slot.firmwareStatus = SlotFirmwareStatus::Missing;
    BAIL_OUT_IF (!wasFound, S_OK);

    size = fs::file_size (found, ec);

    slot.firmwarePath   = found.string();
    slot.firmwareStatus = (!ec && size == kSuperSerialFirmwareSize) ? SlotFirmwareStatus::Present
                                                                    : SlotFirmwareStatus::WrongSize;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::CountDiskPortFloppies
//
//  A port with no chain and a 5.25-inch drive as its device has that one
//  drive: `disk-iic-drive`, as the //c's disk port lists its external
//  drive, or the chain's `disk-iic`.
//
////////////////////////////////////////////////////////////////////////////////

int MachineConfig::CountDiskPortFloppies() const
{
    int  floppies = 0;



    for (const PortConfig & port : ports)
    {
        if (port.chain.empty())
        {
            floppies += (port.device == s_kpszDiskIicDrive || port.device == kpszDiskIicDevice) ? 1 : 0;
        }

        for (const PortConfig & entry : port.chain)
        {
            floppies += (entry.device == kpszDiskIicDevice) ? 1 : 0;
        }
    }

    return floppies;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::IsDiskDriveAttached
//
//  A Disk ][ card with no declared ports has both drives. The store has the
//  drives in bay 6 whichever slot the card is in. The //c family has
//  a banked system ROM and its drives at slot 6: the //c's internal drive is
//  drive 1, and the //c Plus, whose internal drive is a 3.5-inch one, has
//  only the disk port's 5.25-inch drives.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfig::IsDiskDriveAttached (int slot, int drive) const
{
    constexpr int  kDiskPortSlot = 6;
    int            cardSlot      = (slot == kDiskPortSlot) ? GetDiskIiSlot() : slot;
    bool           attached      = true;



    // The Apple ///'s built-in drive and its external drives.
    if (memoryK != 0)
    {
        return slot != kDiskPortSlot || drive < 1 + externalDrives;
    }

    if (systemRom.romBankSize != 0)
    {
        if (slot == kDiskPortSlot)
        {
            int  floppies = CountDiskPortFloppies();

            attached = (FindPort ("internal") != nullptr) ? drive < floppies : (drive == 0 || floppies > 0);
        }

        return attached;
    }

    for (const SlotConfig & entry : slots)
    {
        if (entry.enabled && entry.slot == cardSlot && entry.device == kpszDiskIiDevice && !entry.ports.empty())
        {
            attached = drive < (int) entry.ports.size() && !entry.ports[(size_t) drive].device.empty();
        }
    }

    return attached;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::GetJoystickPortPlayer
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> MachineConfig::GetJoystickPortPlayer (const string & device, size_t port)
{
    std::optional<size_t>  player = port;



    if (device == kpszJoystickPlayer1)
    {
        player = 0;
    }
    else if (device == kpszJoystickPlayer2)
    {
        player = 1;
    }
    else if (device == kpszJoystickNone)
    {
        player = std::nullopt;
    }

    return player;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::GetDiskIiSlot
//
////////////////////////////////////////////////////////////////////////////////

int MachineConfig::GetDiskIiSlot() const
{
    constexpr int  kStandardSlot = 6;
    int            found         = 0;



    for (const SlotConfig & entry : slots)
    {
        if (entry.enabled && entry.device == kpszDiskIiDevice && (found == 0 || entry.slot == kStandardSlot))
        {
            found = entry.slot;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::RemoveDiskImages
//
//  The drives in a //c disk port's chain are entries under the port.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfig::RemoveDiskImages()
{
    auto  clearPort = [] (PortConfig & port)
    {
        port.image.clear();

        for (PortConfig & entry : port.chain)
        {
            entry.image.clear();
        }
    };



    for (SlotConfig & slot : slots)
    {
        std::for_each (slot.ports.begin(), slot.ports.end(), clearPort);
    }

    std::for_each (ports.begin(), ports.end(), clearPort);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::SetDiskPortAttached
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfig::SetDiskPortAttached (bool attached)
{
    bool  found = false;



    if (FindPort ("internal") == nullptr)
    {
        for (PortConfig & port : ports)
        {
            if (!found && port.name == "disk" && port.chain.empty())
            {
                port.device = attached ? s_kpszDiskIicDrive : string();
                found       = true;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::FindEnabledCard
//
////////////////////////////////////////////////////////////////////////////////

SlotConfig * MachineConfig::FindEnabledCard (int slot, const string & device)
{
    SlotConfig  * found = nullptr;



    for (SlotConfig & entry : slots)
    {
        if (found == nullptr && entry.enabled && entry.slot == slot && entry.device == device)
        {
            found = &entry;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::SetSerialDevice
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfig::SetSerialDevice (int port, const string & device, const string & path)
{
    SlotConfig  * card  = FindEnabledCard (port, kpszSuperSerialCardDevice);
    string        name  = std::format ("serial{}", port);
    bool          found = card != nullptr;



    if (card != nullptr)
    {
        card->ports = { PortConfig { string(), device, path } };
    }

    for (PortConfig & entry : ports)
    {
        if (!found && (entry.name == name || (port == 1 && entry.name == kpszApple3SerialPortName)))
        {
            entry.device = device;
            entry.path   = path;
            found        = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::SetParallelPrinter
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfig::SetParallelPrinter (int slot, bool attached)
{
    SlotConfig  * card = FindEnabledCard (slot, kpszParallelPrinterDevice);



    if (card != nullptr)
    {
        card->ports = { PortConfig { string(), attached ? kpszImageWriterDevice : string() } };
    }

    return card != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::SetSerialCardSwitches
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfig::SetSerialCardSwitches (int slot, const string & sw1, const string & sw2)
{
    SlotConfig  * card = FindEnabledCard (slot, kpszSuperSerialCardDevice);



    if (card != nullptr)
    {
        card->switchesSw1 = sw1;
        card->switchesSw2 = sw2;
    }

    return card != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::SetNetworkCard
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfig::SetNetworkCard (int slot, const NetworkCardSettings & settings)
{
    SlotConfig  * card = FindEnabledCard (slot, DeviceDisplayNames::kpszNetworkCardDevice);



    if (card != nullptr)
    {
        card->network = settings;
    }

    return card != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveDiskPortChains
//
//  A machine port's SmartPort chain: at most `maxApple35` Apple 3.5 Drives,
//  first, then UniDisk 3.5 drives, then at most `maxFloppies` 5.25-inch
//  drives, last, and at most kMaxChainDrives drives in all. Each UniDisk
//  3.5's ROM is resolved into its entry. A chain out of that order or over
//  a limit fails the load.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::ResolveDiskPortChains (
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    vector<PortConfig>     & ports,
    string                 & outError,
    size_t                   maxFloppies,
    size_t                   maxApple35)
{
    static constexpr const char *  kCounts[] = { "no", "one", "two", "three" };
    HRESULT                        hr        = S_OK;



    for (PortConfig & port : ports)
    {
        size_t  apple35   = 0;
        size_t  smartPort = 0;
        size_t  floppies  = 0;
        string  problem;



        for (PortConfig & entry : port.chain)
        {
            bool  isApple35   = entry.device == kpszApple35DriveDevice && maxApple35 > 0;
            bool  isSmartPort = entry.device == kpszUniDisk35Device;
            bool  isFloppy    = entry.device == kpszDiskIicDevice;



            if (!isApple35 && !isSmartPort && !isFloppy)
            {
                outError = format ("The {} port's chain doesn't take '{}'.", port.name, entry.device);
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            }

            if (isApple35 && (smartPort > 0 || floppies > 0))
            {
                outError = format ("The Apple 3.5 Drives are the first drives on the {} port's chain.", port.name);
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            }

            if (isSmartPort && floppies > 0)
            {
                outError = format ("The 5.25-inch drives are the last drives on the {} port's chain.", port.name);
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            }

            apple35   += isApple35 ? 1 : 0;
            floppies  += isFloppy ? 1 : 0;
            smartPort += isSmartPort ? 1 : 0;

            if (apple35 > maxApple35)
            {
                outError = format ("The {} port's chain takes at most {} Apple 3.5 Drive{}.", port.name,
                                   kCounts[std::min (maxApple35, std::size (kCounts) - 1)], maxApple35 == 1 ? "" : "s");
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            }

            if (floppies > maxFloppies)
            {
                outError = format ("The {} port's chain takes at most {} 5.25-inch drive{}.", port.name,
                                   kCounts[std::min (maxFloppies, std::size (kCounts) - 1)], maxFloppies == 1 ? "" : "s");
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            }

            if (apple35 + smartPort + floppies > kMaxChainDrives)
            {
                outError = format ("The {} port's chain takes at most {} drives.", port.name, kCounts[kMaxChainDrives]);
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            }

            ResolveDriveFirmware (searchPaths, resolver, entry, problem);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveDriveFirmware
//
//  The ROM of a drive with a separate controller, under its folder in
//  `Devices/`. For a missing or wrong-size ROM the path is empty, and the
//  reason is added to the problem text.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ResolveDriveFirmware (
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    PortConfig             & port,
    string                 & problem)
{
    const BlockDriveSpec  * drive   = BlockDeviceCatalog::FindDrive (port.device);
    fs::path                relPath;
    fs::path                found;
    std::error_code         ec;
    uintmax_t               size    = 0;
    bool                    isFit   = false;



    port.firmwarePath.clear();

    if (drive == nullptr || drive->firmware == nullptr)
    {
        return;
    }

    relPath = (fs::path (drive->firmwareDir) / drive->firmware).make_preferred();
    found   = resolver (searchPaths, relPath);

    if (!found.empty())
    {
        size  = fs::file_size (found, ec);
        isFit = !ec && size == drive->firmwareSize;
    }

    if (isFit)
    {
        port.firmwarePath = found.string();
        return;
    }

    problem += format ("{}The {}'s ROM, {}, is missing.", problem.empty() ? "" : " ", drive->label, relPath.generic_string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveBlockCard
//
//  A SmartPort or hard disk card's firmware, resolved under its folder in
//  `Devices/` and checked for its size. A machine that cannot host the card
//  has the card removed from the slot, and a port whose drive the card does
//  not accept is emptied. Each reason is added to the slot's problem text.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ResolveBlockCard (
    const string           & machineId,
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    SlotConfig             & slot)
{
    const BlockCardSpec  * card     = BlockDeviceCatalog::FindCard (slot.device);
    fs::path               relPath;
    fs::path               found;
    std::error_code        ec;
    uintmax_t              size     = 0;
    bool                   canHost  = false;
    bool                   wasFound = false;



    if (card == nullptr)
    {
        return;
    }

    canHost = BlockDeviceCatalog::CanHost (*card, machineId);

    if (!canHost)
    {
        slot.deviceProblem = format ("The {} works in the {}.", card->label, BlockDeviceCatalog::GetHostList (*card));
        slot.device.clear();
        slot.firmware.clear();
        slot.ports.clear();
        return;
    }

    for (PortConfig & port : slot.ports)
    {
        bool  accepted = port.device.empty() || BlockDeviceCatalog::AcceptsDrive (*card, port.device);



        if (!accepted)
        {
            slot.deviceProblem += format ("{}The {} doesn't accept '{}'.",
                                          slot.deviceProblem.empty() ? "" : " ",
                                          card->label,
                                          port.device);
            port = PortConfig {};
        }
    }

    if (slot.ports.size() > (size_t) card->portCount)
    {
        slot.ports.resize ((size_t) card->portCount);
    }

    for (PortConfig & port : slot.ports)
    {
        ResolveDriveFirmware (searchPaths, resolver, port, slot.deviceProblem);
    }

    relPath  = (fs::path (card->firmwareDir) / slot.firmware).make_preferred();
    found    = resolver (searchPaths, relPath);
    wasFound = !found.empty();

    slot.firmwarePath   = relPath.string();
    slot.firmwareStatus = SlotFirmwareStatus::Missing;

    if (!wasFound)
    {
        return;
    }

    size = fs::file_size (found, ec);

    slot.firmwarePath   = found.string();
    slot.firmwareStatus = (!ec && size == card->firmwareSize) ? SlotFirmwareStatus::Present
                                                              : SlotFirmwareStatus::WrongSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseSwitches
//
//  `"switches": { "sw1": "off off off on on on on", "sw2": "..." }`. The text
//  is stored as written; the card parses it and falls back to its default for
//  a bank it cannot read.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ParseSwitches (const JsonValue & owner, SlotConfig & slot)
{
    const JsonValue  * switches = nullptr;
    HRESULT            hrObj    = owner.GetObject ("switches", switches);



    IGNORE_RETURN_VALUE (hrObj, S_OK);

    if (switches != nullptr)
    {
        HRESULT hrSw1 = switches->GetString ("sw1", slot.switchesSw1);
        HRESULT hrSw2 = switches->GetString ("sw2", slot.switchesSw2);

        IGNORE_RETURN_VALUE (hrSw1, S_OK);
        IGNORE_RETURN_VALUE (hrSw2, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadSlots
//
//  Reads the peripheral slot array: which slot, what device, and the optional
//  256-byte boot ROM that lives at $Cn00.
//
//  A slot must declare a device, a ROM, or both, but never neither. All three
//  combinations are real hardware: a card with firmware, a card with none, and
//  a bare ROM in a slot with no emulated device behind it.
//
//  Slot ROMs are required to be exactly 256 bytes because that is the size of
//  the $Cn00 window the hardware maps them into. A larger file is not a ROM
//  that gets truncated -- it is a different kind of image (an expansion ROM,
//  or a whole card dump) that would map as garbage, so it is rejected with its
//  actual size named.
//
//  ROM search is routed by DEVICE FAMILY, not by machine: a `disk-ii` ROM
//  resolves under Devices/DiskII so every machine that has one shares the same
//  file, while an unrecognized device falls back to the per-machine folder.
//  That is what lets future families (Mockingboard, SSC) collocate their boot
//  ROMs with their other resources.
//
//  The capability default is OPTIONAL here -- a card is something the user may
//  unplug -- which is the reverse of LoadInternalDevices.
//
//  `enabled` defaults to true and is written as false by Machine configuration;
//  the machine builder then skips installing this slot's device and ROM
//  entirely, which is how a slot is emptied without editing the config's
//  contents.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadSlots (
    const JsonValue        & slotsArray,
    const string           & machineName,
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    MachineConfig          & outConfig,
    string                 & outError,
    MissingRomPolicy         missingRoms)
{
    HRESULT  hr           = S_OK;
    size_t   idx          = 0;
    bool     hasDev       = false;
    bool     hasRom       = false;
    bool     isRomAbsent  = false;
    fs::path machineRel   = fs::path ("Machines") / machineName;
    fs::path disk2Rel     = fs::path ("Devices") / "DiskII";



    for (idx = 0; idx < slotsArray.GetArraySize(); idx++)
    {
        const JsonValue      & entry     = slotsArray.GetArrayElement (idx);
        SlotConfig             slot;
        fs::path               slotRomRel;
        const BlockCardSpec  * blockCard = nullptr;



        hr = entry.GetInt ("slot", slot.slot);
        CHRF (hr, outError = format ("slots[{}]: missing or invalid 'slot' field", idx));

        CBRF (slot.slot >= kMinSlot && slot.slot <= kMaxSlot,
              outError = format ("slots[{}]: slot must be {}-{}, got {}",
                                 idx, kMinSlot, kMaxSlot, slot.slot));

        // Optional: device (don't pollute hr with the lookup result)
        HRESULT hrDev = entry.GetString ("device", slot.device);
        IGNORE_RETURN_VALUE (hrDev, S_OK);
        hasDev = !slot.device.empty();

        // Optional: rom (don't pollute hr with the lookup result)
        HRESULT hrRom = entry.GetString ("rom", slot.rom);
        IGNORE_RETURN_VALUE (hrRom, S_OK);
        hasRom = !slot.rom.empty();

        // A SmartPort or hard disk card's `rom` is its whole firmware, not a
        // 256-byte slot page, and a missing one leaves the card out rather
        // than failing the load.
        blockCard = BlockDeviceCatalog::FindCard (slot.device);

        if (blockCard != nullptr)
        {
            slot.firmware = hasRom ? slot.rom : string (blockCard->defaultFirmware);
            slot.rom.clear();
            hasRom = false;
        }

        CBRF (hasDev || hasRom,
              outError = format ("slots[{}]: must specify 'device' and/or 'rom'", idx));

        ParsePorts (entry, slot.ports);

        if (hasRom)
        {
            // Slot ROMs whose device is a known per-device family live
            // under the matching `Devices/<Family>/` folder so future
            // device families (Mockingboard, SSC, ...) can collocate
            // their resources alongside their boot ROMs. Anything we
            // don't recognise falls back to the per-machine folder.
            slotRomRel = (slot.device == "disk-ii") ? disk2Rel : machineRel;

            hr = ResolveRomFile (slot.rom,
                                 slotRomRel,
                                 searchPaths,
                                 resolver,
                                 missingRoms,
                                 slot.resolvedRomPath,
                                 slot.romSize,
                                 outError);
            CHR (hr);

            isRomAbsent = slot.resolvedRomPath.empty();
            CBRF (slot.romSize == 0x100 || isRomAbsent,
                  outError = format ("slots[{}]: slot ROM '{}' must be 256 bytes, got {}",
                                     idx, slot.rom, slot.romSize));
        }

        // Optional: capabilityFlag (default = Optional per FR-015).
        {
            string   flagStr;
            HRESULT  hrFlag = entry.GetString ("capabilityFlag", flagStr);

            if (SUCCEEDED (hrFlag))
            {
                hr = ParseCapabilityFlag (flagStr,
                                          CapabilityFlag::Optional,
                                          slot.capabilityFlag,
                                          outError);
                CHRF (hr, outError = format ("slots[{}]: {}", idx, outError));
            }
        }

        // Optional: lockReason
        {
            HRESULT hrLock = entry.GetString ("lockReason", slot.lockReason);
            IGNORE_RETURN_VALUE (hrLock, S_OK);
        }

        // Optional: enabled (default true). A user disabling the slot in
        // Machine configuration writes "enabled": false; the machine builder
        // then skips installing this slot's device + ROM.
        {
            HRESULT hrEnabled = entry.GetBool ("enabled", slot.enabled);
            IGNORE_RETURN_VALUE (hrEnabled, S_OK);
        }

        // Optional: cassoFirmware (default false), for a hard disk card.
        {
            HRESULT hrCasso = entry.GetBool ("cassoFirmware", slot.cassoFirmware);
            IGNORE_RETURN_VALUE (hrCasso, S_OK);
        }

        // Optional: memoryKB, for the memory expansion card.
        {
            HRESULT hrMemory = entry.GetInt (kpszMemoryKBKey, slot.memoryKB);
            IGNORE_RETURN_VALUE (hrMemory, S_OK);
        }

        // Optional: firmware and switches, which a card with a large ROM and
        // DIP switches (the Super Serial Card) lists. Neither fails the load.
        {
            HRESULT hrFirmware = entry.GetString ("firmware", slot.firmware);
            IGNORE_RETURN_VALUE (hrFirmware, S_OK);
        }

        if (blockCard != nullptr)
        {
            ResolveBlockCard (machineName, searchPaths, resolver, slot);
        }
        else
        {
            ResolveSlotFirmware (searchPaths, resolver, slot);
        }

        ParseSwitches (entry, slot);

        // Optional: the network card's settings. A bad value takes its
        // default instead of failing the load.
        {
            const JsonValue  * network = nullptr;
            vector<string>     ignored;

            if (entry.HasObject (NetworkCardSettings::kpszJsonKey, network))
            {
                HRESULT hrNetwork = NetworkCardSettings::FromJson (*network, slot.network, ignored);
                IGNORE_RETURN_VALUE (hrNetwork, S_OK);
            }
        }

        outConfig.slots.push_back (slot);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CollectRomFiles
//
//  Light-weight pass that returns the relative ROM filenames
//  referenced by a machine config (systemRom.file, characterRom.file,
//  and any slots[].rom). Filenames are returned without "ROMs/"
//  prefix and without resolution. Used for pre-flight existence
//  checks (e.g. to offer the user a download).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::CollectRomFiles (
    const string   & jsonText,
    vector<string> & outFiles,
    string         & outError)
{
    HRESULT             hr             = S_OK;
    JsonValue           root;
    JsonParseError      parseError;
    const JsonValue   * pSystemRom     = nullptr;
    const JsonValue   * pCharRom       = nullptr;
    const JsonValue   * pSlots         = nullptr;
    string              file;
    HRESULT             hrOpt          = S_OK;
    size_t              idx            = 0;



    outFiles.clear();

    hr = JsonParser::Parse (jsonText, root, parseError);

    if (FAILED (hr))
    {
        outError = format ("JSON parse error at line {}, column {}: {}",
                           parseError.line, parseError.column, parseError.message);
    }

    CHR (hr);

    hrOpt = root.GetObject ("systemRom", pSystemRom);

    if (SUCCEEDED (hrOpt))
    {
        HRESULT hrFile = pSystemRom->GetString ("file", file);

        if (SUCCEEDED (hrFile) && !file.empty())
        {
            outFiles.push_back (file);
        }
    }

    hrOpt = root.GetObject ("characterRom", pCharRom);

    if (SUCCEEDED (hrOpt))
    {
        HRESULT hrFile = pCharRom->GetString ("file", file);

        if (SUCCEEDED (hrFile) && !file.empty())
        {
            outFiles.push_back (file);
        }
    }

    hrOpt = root.GetArray ("slots", pSlots);

    if (SUCCEEDED (hrOpt))
    {
        for (idx = 0; idx < pSlots->GetArraySize(); idx++)
        {
            const JsonValue & entry  = pSlots->GetArrayElement (idx);
            HRESULT           hrFile = entry.GetString ("rom", file);
            string            device;
            HRESULT           hrDev  = entry.GetString ("device", device);

            // A SmartPort or hard disk card's ROM is optional firmware, which
            // a missing file leaves out rather than stopping the machine.
            IGNORE_RETURN_VALUE (hrDev, S_OK);

            if (BlockDeviceCatalog::FindCard (device) != nullptr)
            {
                continue;
            }

            if (SUCCEEDED (hrFile) && !file.empty())
            {
                outFiles.push_back (file);
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::Load (
    const string           & jsonText,
    const string           & machineName,
    const vector<fs::path> & searchPaths,
    MachineConfig          & outConfig,
    string                 & outError)
{
    return Load (jsonText, machineName, searchPaths, PathResolver::FindFile,
                 outConfig, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Load
//
//  Parses a machine JSON document into a MachineConfig, resolving every ROM
//  reference through the caller's search paths.
//
//  ROM resolution is injected as a FileResolver rather than performed here,
//  which is what makes this whole loader testable: a test supplies a resolver
//  backed by a table instead of the disk, so config parsing is covered without
//  shipping ROM files into the test tree.
//
//  Required and optional fields are a deliberate split, not an accident of
//  what happened to be written first:
//
//    required  name, cpu, timing, ram, systemRom, internalDevices, video,
//              keyboard -- a machine missing any of these cannot be built,
//              and defaulting one would fabricate a machine nobody described
//    optional  characterRom (a ][+ has no separate character generator to
//              load), slots (a //c has none)
//
//  internalDevices is required but may be EMPTY. Present-and-empty says "this
//  machine has no built-in devices"; absent says the config was written
//  against an older schema, and the two deserve different treatment.
//
//  Validation happens during the load, not after: the CPU string is checked
//  against the two supported cores here, and each sub-loader validates its own
//  section. So the first error the reader sees names the actual offending
//  field rather than a downstream symptom.
//
//  Every failure sets outError to a message naming the field, since the reader
//  is hand-editing JSON and a bare failure code tells them nothing about which
//  line to fix.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::Load (
    const string           & jsonText,
    const string           & machineName,
    const vector<fs::path> & searchPaths,
    const FileResolver     & resolver,
    MachineConfig          & outConfig,
    string                 & outError,
    MissingRomPolicy         missingRoms)
{
    HRESULT              hr             = S_OK;
    JsonValue            root;
    JsonParseError       parseError;
    const JsonValue    * pTiming        = nullptr;
    const JsonValue    * pRamArray      = nullptr;
    const JsonValue    * pSystemRom     = nullptr;
    const JsonValue    * pInternalDevs  = nullptr;
    const JsonValue    * pKeyboard      = nullptr;
    bool                 fDefined       = false;
    HRESULT              hrLanguageCard = S_OK;
    HRESULT              hrNoSlotClock  = S_OK;
    HRESULT              hrAccelerator  = S_OK;
    HRESULT              hrFastFloppies = S_OK;
    HRESULT              hrMemory       = S_OK;
    HRESULT              hrAuxCard      = S_OK;



    //  Start from an empty config. The startup picker loads a second machine
    //  into the config it loaded the first one into, where the ports are appended.
    outConfig = MachineConfig();

    // Parse JSON
    hr = JsonParser::Parse (jsonText, root, parseError);

    if (FAILED (hr))
    {
        outError = format ("JSON parse error at line {}, column {}: {}",
                           parseError.line, parseError.column, parseError.message);
    }

    CHR (hr);

    //
    //  A shipped machine states its own CPU, RAM, devices, video modes and
    //  keyboard layout in code, so its document does not carry them and is not
    //  asked for them. A machine with no definition -- someone's own, copied
    //  from a shipped one and renamed -- still declares everything, because
    //  nothing else knows what it is.
    //
    fDefined = (MachineDefinitions::Find (machineName) != nullptr);

    outConfig.machineId = machineName;

    // Required: name
    hr = root.GetString ("name", outConfig.name);
    CHRF (hr, outError = "Missing or invalid field: 'name'");

    if (!fDefined)
    {
        hr = root.GetString ("cpu", outConfig.cpu);
        CHRF (hr, outError = "Missing or invalid field: 'cpu'");

        CBRF (outConfig.cpu == "6502" || outConfig.cpu == "65C02",
              outError = format ("Invalid CPU type: '{}' (expected '6502' or '65C02')", outConfig.cpu));
    }

    // Required: timing
    hr = root.GetObject ("timing", pTiming);
    CHRF (hr, outError = "Missing required field: 'timing'");

    hr = LoadTiming (*pTiming, outConfig, outError);
    CHR (hr);

    // Required unless the machine's definition supplies it: ram (array)
    if (!fDefined)
    {
        hr = root.GetArray ("ram", pRamArray);
        CHRF (hr, outError = "Missing required field: 'ram'");

        hr = LoadRam (*pRamArray, outConfig, outError);
        CHR (hr);
    }

    // Required: systemRom (object)
    hr = root.GetObject ("systemRom", pSystemRom);
    CHRF (hr, outError = "Missing required field: 'systemRom'");

    hr = LoadSystemRom (*pSystemRom, machineName, searchPaths, resolver,
                        outConfig, outError, missingRoms);
    CHR (hr);

    // Optional: characterRom (object). A machine with banked memory has its
    // character set in RAM, and LoadBankedMachine reports the key.
    {
        const JsonValue *          pOpt       = nullptr;
        HRESULT                    hrOpt      = root.GetObject ("characterRom", pOpt);
        const MachineDefinition *  definition = MachineDefinitions::Find (machineName);
        bool                       isBanked   = definition != nullptr && definition->hasBankedMemory;

        if (SUCCEEDED (hrOpt) && !isBanked)
        {
            hr = LoadCharacterRom (*pOpt, machineName, searchPaths, resolver,
                                   outConfig, outError, missingRoms);
            CHR (hr);
        }
    }

    // Required unless the machine's definition supplies it: internalDevices
    if (!fDefined)
    {
        hr = root.GetArray ("internalDevices", pInternalDevs);
        CHRF (hr, outError = "Missing required field: 'internalDevices'");

        hr = LoadInternalDevices (*pInternalDevs, outConfig, outError);
        CHR (hr);
    }

    // Optional: slots (array)
    {
        const JsonValue * pOpt = nullptr;
        HRESULT           hrOpt = root.GetArray ("slots", pOpt);

        if (SUCCEEDED (hrOpt))
        {
            hr = LoadSlots (*pOpt, machineName, searchPaths, resolver,
                            outConfig, outError, missingRoms);
            CHR (hr);
        }
    }

    // Optional: ports (array) -- the MACHINE's own connectors, for hardware
    // that is built in rather than carded. A //e's drive ports belong to the
    // card in slot 6 and are read above; a //c's belong to the machine, so a
    // slotless machine still gets to say what it has and what is on it.
    ParsePorts (root, outConfig.ports);

    {
        const MachineDefinition *  definition = MachineDefinitions::Find (machineName);



        hr = ResolveDiskPortChains (searchPaths, resolver, outConfig.ports, outError,
                                    definition != nullptr ? (size_t) definition->diskPortFloppyCount : 1,
                                    definition != nullptr ? (size_t) definition->diskPortApple35Count : 0);
        CHR (hr);
    }

    // Required unless the machine's definition supplies them: video, keyboard
    if (!fDefined)
    {
        hr = root.GetObject ("keyboard", pKeyboard);
        CHRF (hr, outError = "Missing required field: 'keyboard'");
        LoadKeyboardConfig (*pKeyboard, outConfig);
    }

    {
        const MachineDefinition *  definition = MachineDefinitions::Find (machineName);



        if (definition != nullptr && definition->hasBankedMemory)
        {
            hr = LoadBankedMachine (root, *definition, outConfig, outError);
            CHR (hr);
        }
    }

    outConfig.languageCard = false;
    hrLanguageCard         = root.GetBool (kpszLanguageCardKey, outConfig.languageCard);
    IGNORE_RETURN_VALUE (hrLanguageCard, S_OK);

    outConfig.noSlotClock = true;
    hrNoSlotClock         = root.GetBool (kpszNoSlotClockKey, outConfig.noSlotClock);
    IGNORE_RETURN_VALUE (hrNoSlotClock, S_OK);

    outConfig.memoryExpansionKB = 0;
    hrMemory                    = root.GetInt (kpszMemoryExpansionKBKey, outConfig.memoryExpansionKB);
    IGNORE_RETURN_VALUE (hrMemory, S_OK);

    outConfig.zramModel = 0;
    hrMemory            = root.GetInt (kpszZRamModelKey, outConfig.zramModel);
    IGNORE_RETURN_VALUE (hrMemory, S_OK);

    outConfig.zramKB = 0;
    hrMemory         = root.GetInt (kpszZRamKBKey, outConfig.zramKB);
    IGNORE_RETURN_VALUE (hrMemory, S_OK);

    outConfig.auxCard.clear();
    hrAuxCard = root.GetString (kpszAuxCardKey, outConfig.auxCard);
    IGNORE_RETURN_VALUE (hrAuxCard, S_OK);

    outConfig.auxMemoryKB = 0;
    hrMemory              = root.GetInt (kpszAuxMemoryKBKey, outConfig.auxMemoryKB);
    IGNORE_RETURN_VALUE (hrMemory, S_OK);

    outConfig.accelerator = true;
    hrAccelerator         = root.GetBool (kpszAcceleratorKey, outConfig.accelerator);
    IGNORE_RETURN_VALUE (hrAccelerator, S_OK);

    outConfig.fastFloppies = true;
    hrFastFloppies         = root.GetBool (kpszFastFloppiesKey, outConfig.fastFloppies);
    IGNORE_RETURN_VALUE (hrFastFloppies, S_OK);

    //
    // Last, and deliberately last: a shipped machine's invariant hardware comes
    // from its definition in code, whatever the document just said.
    //
    ApplyMachineDefinition (machineName, outConfig);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigLoader::LoadBankedMachine
//
//  `memory` must be one of the machine's options and `externalDrives` within
//  what its drive port takes (zero when absent). `apple2Emulation`, when
//  present, must be a language. A `characterRom` key is an
//  error rather than ignored, since the file then lists hardware the
//  machine doesn't have. A slot, 1 to the machine's slot count, is empty or
//  has the ProFile interface card.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigLoader::LoadBankedMachine (
    const JsonValue          & root,
    const MachineDefinition  & definition,
    MachineConfig            & outConfig,
    string                   & outError)
{
    HRESULT             hr             = S_OK;
    const JsonValue   * pCharRom       = nullptr;
    HRESULT             hrCharRom      = root.GetObject ("characterRom", pCharRom);
    bool                isKnown        = false;
    string              memory;
    string              options;
    int                 externalDrives = 0;
    uint32_t            memoryK        = 0;
    HRESULT             hrDrives       = S_OK;
    bool                hasCharRom     = false;
    string              emulation;
    HRESULT             hrEmulation    = S_OK;
    bool                isLanguage     = false;



    hasCharRom = SUCCEEDED (hrCharRom);

    CBRF (!hasCharRom, outError = format ("Invalid field: 'characterRom' (the {} has its character set in RAM)", outConfig.name));

    hr = root.GetString ("memory", memory);
    CHRF (hr, outError = "Missing or invalid field: 'memory'");

    for (const string & option : definition.memoryOptions)
    {
        options += (options.empty() ? "" : " or ") + option;
        isKnown  = isKnown || option == memory;
    }

    CBRF (isKnown, outError = format ("Invalid memory: '{}' ({} {})", memory, definition.memoryOptions.size() == 1 ? "the option is" : "the options are", options));

    std::from_chars (memory.data(), memory.data() + memory.size(), memoryK);
    outConfig.memoryK = memoryK;

    hrDrives = root.GetInt ("externalDrives", externalDrives);

    if (SUCCEEDED (hrDrives))
    {
        CBRF (externalDrives >= 0 && externalDrives <= definition.maxExternalDrives,
              outError = format ("Invalid externalDrives: {} (the range is 0 to {})", externalDrives, definition.maxExternalDrives));
    }

    outConfig.externalDrives = externalDrives;

    hrEmulation = root.GetString ("apple2Emulation", emulation);

    if (SUCCEEDED (hrEmulation))
    {
        isLanguage = Apple2EmulationLanguages::TryParse (emulation, outConfig.apple2Emulation);

        CBRF (isLanguage, outError = format ("Invalid apple2Emulation: '{}' (the options are {} or {})", emulation,
                                             Apple2EmulationLanguages::kpszApplesoft, Apple2EmulationLanguages::kpszIntegerBasic));
    }

    for (const SlotConfig & slot : outConfig.slots)
    {
        bool  isEmpty   = slot.device.empty();
        bool  isProFile = slot.device == kpszApple3ProFileCardDevice;
        bool  isInRange = slot.slot >= 1 && slot.slot <= definition.slotCount;



        CBRF (isInRange,
              outError = format ("Invalid slot: {} (the range is 1 to {})", slot.slot, definition.slotCount));

        CBRF (isEmpty || isProFile,
              outError = format ("Unsupported device in slot {}: '{}' (the slot can be empty or have '{}')", slot.slot, slot.device, kpszApple3ProFileCardDevice));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigLoader::ApplyMachineDefinition
//
//  Replaces the parsed values for a shipped machine's invariant hardware with
//  the ones its definition declares.
//
//  This runs after every other field is parsed rather than instead of parsing
//  them, so a malformed document is still reported as malformed. A file that
//  says a //c has an apple2-keyboard is not an error to the parser -- it is
//  well-formed and wrong -- and this is where being wrong stops mattering.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::ApplyMachineDefinition (
    const string  & machineName,
    MachineConfig & outConfig)
{
    const MachineDefinition *  definition = MachineDefinitions::Find (machineName);
    bool                       hasCard    = false;



    if (definition == nullptr)
    {
        return;
    }

    outConfig.cpu                = definition->cpu;
    outConfig.ram                = definition->ram;
    outConfig.internalDevices    = definition->internalDevices;
    outConfig.keyboardType       = definition->keyboardType;

    // Slot 0's Language Card, on a machine that has none built in.
    for (const InternalDevice & device : outConfig.internalDevices)
    {
        hasCard = hasCard || device.type == kpszLanguageCardDevice;
    }

    if (outConfig.languageCard && !hasCard)
    {
        outConfig.internalDevices.push_back (InternalDevice { .type = kpszLanguageCardDevice });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetValue
//
//  Reads one declaratively-described field out of a JSON object and stores it
//  through a member pointer.
//
//  The Field descriptor carries a key plus exactly one non-null member
//  pointer, and that pointer's TYPE selects how the value is read: a string
//  member reads a string, a Word member reads a string and parses it as a hex
//  address, an int member reads a number. That is what keeps the descriptor
//  tables driving this purely declarative -- a field is a key and a
//  destination, with no parse function to choose and no way to pair a key with
//  the wrong reader.
//
//  A descriptor with every pointer null is a silent no-op rather than an
//  error, so a table can carry a conditionally-unused entry without a guard at
//  each call site.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
HRESULT MachineConfigLoader::GetValue (
    const JsonValue  & entry,
    const Field<T>   & f,
    T                & dest,
    string           & outError)
{
    HRESULT hr = S_OK;



    if (f.strDest != nullptr)
    {
        hr = entry.GetString (f.key, dest.*(f.strDest));
        CHR (hr);
    }
    else if (f.wDest != nullptr)
    {
        string addrStr;



        hr = entry.GetString (f.key, addrStr);
        CHR (hr);

        hr = ParseHexAddress (addrStr, dest.*(f.wDest), outError);
        CHR (hr);
    }
    else if (f.intDest != nullptr)
    {
        hr = entry.GetInt (f.key, dest.*(f.intDest));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadKeyboardConfig
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigLoader::LoadKeyboardConfig (const JsonValue & keyboard, MachineConfig & outConfig)
{
    keyboard.GetString ("type", outConfig.keyboardType);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig::GetPrinterConnections
//
////////////////////////////////////////////////////////////////////////////////

vector<PrinterConnection> MachineConfig::GetPrinterConnections() const
{
    vector<PrinterConnection>  found;
    const PortConfig         * port = nullptr;



    for (const SlotConfig & entry : slots)
    {
        bool  parallel = entry.device == kpszParallelPrinterDevice
                      && (entry.ports.empty() || entry.ports.front().device == kpszImageWriterDevice);
        bool  serial   = entry.device == kpszSuperSerialCardDevice
                      && !entry.ports.empty() && entry.ports.front().device == kpszImageWriterDevice;

        if (entry.enabled && (parallel || serial))
        {
            found.push_back ({ parallel ? PrinterConnection::Kind::ParallelCard : PrinterConnection::Kind::SerialCard, entry.slot });
        }
    }

    stable_sort (found.begin(), found.end(), [] (const PrinterConnection & a, const PrinterConnection & b) { return a.number < b.number; });

    for (int number = 1; number <= 2; number++)
    {
        port = FindPort (std::format ("serial{}", number));

        if (port != nullptr && port->device == kpszImageWriterDevice)
        {
            found.push_back ({ PrinterConnection::Kind::SerialPort, number });
        }
    }

    //  The Apple ///'s one port, "serial", is port 1.
    port = FindPort (kpszApple3SerialPortName);

    if (port != nullptr && port->device == kpszImageWriterDevice)
    {
        found.push_back ({ PrinterConnection::Kind::SerialPort, 1 });
    }

    return found;
}
