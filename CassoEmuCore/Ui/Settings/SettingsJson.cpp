#include "Pch.h"

#include "Ui/Settings/SettingsJson.h"
#include "Core/DeviceDisplayNames.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsJson.h"
#include "Config/MonitorCatalog.h"
#include "Controllers/ControllerTokens.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/MachineDefinitions.h"
#include "Machines/MachineDefinition.h"
#include "Shell/TextInterlaceSwitch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Anonymous helpers
//
////////////////////////////////////////////////////////////////////////////////

int  SettingsJson::FindKey (
    const std::vector<std::pair<std::string, JsonValue>> & entries,
    const std::string                                    & key)
{
    int  i     = 0;
    int  found = -1;



    for (i = 0; i < (int) entries.size() && found < 0; ++i)
    {
        if (entries[(size_t) i].first == key)
        {
            found = i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::TryGetBoolOpt
//
//  The four Get*Opt helpers share one contract: a failed read restores the
//  fallback, because the getter may have written to `out` before failing.
//
////////////////////////////////////////////////////////////////////////////////

bool  SettingsJson::TryGetBoolOpt (
    const JsonValue   & obj,
    const std::string & key,
    bool                fallback)
{
    bool      out = fallback;
    HRESULT   hr  = obj.GetBool (key, out);



    if (FAILED (hr))
    {
        out = fallback;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::GetStringOpt
//
////////////////////////////////////////////////////////////////////////////////

std::string  SettingsJson::GetStringOpt (
    const JsonValue   & obj,
    const std::string & key,
    const std::string & fallback)
{
    std::string  out = fallback;
    HRESULT      hr  = obj.GetString (key, out);



    if (FAILED (hr))
    {
        out = fallback;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::GetIntOpt
//
////////////////////////////////////////////////////////////////////////////////

int  SettingsJson::GetIntOpt (
    const JsonValue   & obj,
    const std::string & key,
    int                 fallback)
{
    int      out = fallback;
    HRESULT  hr  = obj.GetInt (key, out);



    if (FAILED (hr))
    {
        out = fallback;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::GetNumberOpt
//
////////////////////////////////////////////////////////////////////////////////

double  SettingsJson::GetNumberOpt (
    const JsonValue   & obj,
    const std::string & key,
    double              fallback)
{
    double   out = fallback;
    HRESULT  hr  = obj.GetNumber (key, out);



    if (FAILED (hr))
    {
        out = fallback;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::ParseCapability
//
////////////////////////////////////////////////////////////////////////////////

CapabilityFlag  SettingsJson::ParseCapability (
    const std::string & str,
    CapabilityFlag      fallback)
{
    CapabilityFlag  flag = fallback;



    if      (str == "optional")        { flag = CapabilityFlag::Optional;       }
    else if (str == "required")        { flag = CapabilityFlag::Required;       }
    else if (str == "platform-locked") { flag = CapabilityFlag::PlatformLocked; }

    return flag;
}


[[maybe_unused]] const char *  CapabilityToString (CapabilityFlag c)
{
    // Also the answer for a value outside the enum.
    const char *  text = "optional";


    switch (c)
    {
        case CapabilityFlag::Optional:       text = "optional";        break;
        case CapabilityFlag::Required:       text = "required";        break;
        case CapabilityFlag::PlatformLocked: text = "platform-locked"; break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedToString
//
////////////////////////////////////////////////////////////////////////////////

const char *  SettingsJson::SpeedToString (SettingsSpeedMode s)
{
    // Also the answer for a value outside the enum.
    const char *  text = "authentic";



    switch (s)
    {
        case SettingsSpeedMode::Authentic: text = "authentic"; break;
        case SettingsSpeedMode::Double:    text = "double";    break;
        case SettingsSpeedMode::Maximum:   text = "maximum";   break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::SpeedFromString
//
////////////////////////////////////////////////////////////////////////////////

SettingsSpeedMode  SettingsJson::SpeedFromString (
    const std::string & s,
    SettingsSpeedMode   fallback)
{
    SettingsSpeedMode  mode = fallback;



    if      (s == "authentic") { mode = SettingsSpeedMode::Authentic; }
    else if (s == "double")    { mode = SettingsSpeedMode::Double;    }
    else if (s == "maximum")   { mode = SettingsSpeedMode::Maximum;   }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorToString
//
////////////////////////////////////////////////////////////////////////////////

const char *  SettingsJson::ColorToString (SettingsColorMode c)
{
    // Also the answer for a value outside the enum.
    const char *  text = "color";



    switch (c)
    {
        case SettingsColorMode::Color: text = "color"; break;
        case SettingsColorMode::Green: text = "green"; break;
        case SettingsColorMode::Amber: text = "amber"; break;
        case SettingsColorMode::White: text = "white"; break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::ColorFromString
//
////////////////////////////////////////////////////////////////////////////////

SettingsColorMode  SettingsJson::ColorFromString (
    const std::string & s,
    SettingsColorMode   fallback)
{
    SettingsColorMode  mode = fallback;



    if      (s == "color") { mode = SettingsColorMode::Color; }
    else if (s == "green") { mode = SettingsColorMode::Green; }
    else if (s == "amber") { mode = SettingsColorMode::Amber; }
    else if (s == "white") { mode = SettingsColorMode::White; }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteModeToString
//
////////////////////////////////////////////////////////////////////////////////

const char *  SettingsJson::WriteModeToString (SettingsWriteMode mode)
{
    // Also the answer for a value outside the enum.
    const char *  text = "buffer-and-flush";



    switch (mode)
    {
        case SettingsWriteMode::BufferAndFlush: text = "buffer-and-flush"; break;
        case SettingsWriteMode::CopyOnWrite:    text = "copy-on-write";    break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::WriteModeFromString
//
////////////////////////////////////////////////////////////////////////////////

SettingsWriteMode  SettingsJson::WriteModeFromString (
    const std::string & s,
    SettingsWriteMode  fallback)
{
    SettingsWriteMode  mode = fallback;



    if      (s == "buffer-and-flush") { mode = SettingsWriteMode::BufferAndFlush; }
    else if (s == "copy-on-write")    { mode = SettingsWriteMode::CopyOnWrite;    }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProFilePlacementToString
//
////////////////////////////////////////////////////////////////////////////////

const char * SettingsJson::ProFilePlacementToString (SettingsProFilePlacement placement)
{
    // Also the answer for a value outside the enum.
    const char *  text = "computer";



    switch (placement)
    {
        case SettingsProFilePlacement::OnComputer: text = "computer"; break;
        case SettingsProFilePlacement::Side:       text = "side";     break;
        case SettingsProFilePlacement::Hidden:     text = "hidden";   break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProFilePlacementFromString
//
////////////////////////////////////////////////////////////////////////////////

SettingsProFilePlacement SettingsJson::ProFilePlacementFromString (
    const std::string         & s,
    SettingsProFilePlacement    fallback)
{
    SettingsProFilePlacement  placement = fallback;



    if      (s == "computer") { placement = SettingsProFilePlacement::OnComputer; }
    else if (s == "side")     { placement = SettingsProFilePlacement::Side;       }
    else if (s == "hidden")   { placement = SettingsProFilePlacement::Hidden;     }

    return placement;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CloneJson
//
//  Deep-copy a JsonValue by writing+re-parsing. Cheap enough for the
//  settings panel snapshot (one-time at Show()) and avoids needing
//  a public clone API on JsonValue.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue  SettingsJson::CloneJson (const JsonValue & v)
{
    std::string          text;
    JsonWriter::Options  opts;
    JsonParseError       err;
    JsonValue            out;
    HRESULT              hrWrite = S_OK;
    HRESULT              hrParse = S_OK;



    opts.fPretty = false;

    hrWrite = JsonWriter::Write (v, opts, text);
    hrParse = SUCCEEDED (hrWrite) ? JsonParser::Parse (text, out, err) : hrWrite;

    // A round trip that fails anywhere yields an empty value, never a
    // half-populated one.
    if (FAILED (hrParse))
    {
        out = JsonValue();
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsJson::AddDefinedDevices
//
//  Puts a shipped machine's internal device list into a working copy of its
//  document.
//
//  The document no longer carries one. What devices a machine has is stated in
//  code, so the file describes only what an owner configures -- what is in each
//  slot, what is on each port, which ROM to load. The hardware tree still has
//  to show the devices, and this is where they arrive, once, rather than every
//  reader learning where a device list comes from.
//
//  A machine with no definition is left untouched. Its document is the only
//  description of it there is, and overwriting that would be the same mistake
//  in the other direction.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsJson::AddDefinedDevices (const std::string & machineName, JsonValue & doc)
{
    const MachineDefinition *                       definition = MachineDefinitions::Find (machineName);
    std::vector<JsonValue>                          devices;
    std::vector<std::pair<std::string, JsonValue>>  entries;



    if (definition == nullptr || doc.GetType() != JsonType::Object)
    {
        return;
    }

    for (const InternalDevice & device : definition->internalDevices)
    {
        std::vector<std::pair<std::string, JsonValue>>  fields;

        fields.emplace_back ("type", JsonValue (device.type));
        devices.emplace_back (std::move (fields));
    }

    //  Rebuilt rather than appended to: a stale internalDevices in a user's
    //  own copy of a shipped document must not survive alongside the real one.
    for (const auto & entry : doc.GetObjectEntries())
    {
        if (entry.first != "internalDevices")
        {
            entries.emplace_back (entry.first, CloneJson (entry.second));
        }
    }

    entries.emplace_back ("internalDevices", JsonValue (std::move (devices)));

    doc = JsonValue (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPortDevice
//
////////////////////////////////////////////////////////////////////////////////

std::string SettingsJson::GetPortDevice (const std::vector<SettingsMachinePort> & ports, const char * name)
{
    for (const SettingsMachinePort & entry : ports)
    {
        if (entry.name == name)
        {
            return entry.device;
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractUiPrefs
//
//  Reads the $cassoUiPrefs block into the settings panel's own state struct.
//
//  The struct is RESET to defaults before anything is read, so a file that
//  omits a key -- or omits the block entirely -- yields the defaults rather
//  than whatever the previous machine's settings left behind. That matters
//  because this runs again on every machine switch.
//
//  Every field is read optionally with its default supplied inline, which
//  keeps the default and the key adjacent instead of split between here and a
//  constructor where they could drift apart.
//
//  Enum-valued fields go through their FromString helpers with a fallback, so
//  an unrecognized value -- from a newer build or a hand edit -- lands on a
//  valid setting instead of an out-of-range enumerator.
//
//  Kept as a static function over a JsonValue so the projection is testable
//  without a settings sheet or a window.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsJson::ExtractUiPrefs (
    const JsonValue   & mergedJson,
    SettingsUiPrefs   & outPrefs)
{
    HRESULT             hr             = S_OK;
    const JsonValue *   uiObj          = nullptr;
    const JsonValue *   wpArr          = nullptr;
    size_t              i              = 0;
    JsonType            mergedRootType = JsonType::Null;
    bool                hasUiPrefs     = false;
    bool                isInterlaced   = false;
    int                 memoryKB       = 0;
    ZRam::Model         zramModel      = ZRam::Model::kNone;



    mergedRootType = mergedJson.GetType();
    CBR (mergedRootType == JsonType::Object);

    outPrefs   = SettingsUiPrefs {};
    hasUiPrefs = mergedJson.HasObject (SettingsPanelState::kpszUiPrefsKey, uiObj);

    outPrefs.languageCard   = TryGetBoolOpt (mergedJson, kpszLanguageCardKey, false);
    outPrefs.memory         = GetStringOpt  (mergedJson, kpszMemoryKey, "");
    outPrefs.externalDrives = GetIntOpt     (mergedJson, kpszExternalDrivesKey, 0);

    // An unrecognized word loads with emulation off.
    (void) Apple2EmulationLanguages::TryParse (GetStringOpt (mergedJson, kpszApple2EmulationKey, ""), outPrefs.apple2Emulation);

    outPrefs.noSlotClock    = TryGetBoolOpt (mergedJson, kpszNoSlotClockKey, true);
    outPrefs.accelerator    = TryGetBoolOpt (mergedJson, kpszAcceleratorKey, true);

    memoryKB = GetIntOpt (mergedJson, kpszMemoryExpansionKBKey, 0);

    if (memoryKB > 0)
    {
        outPrefs.memoryExpansionKB = MemoryExpansionCard::GetNearestSizeKB (MemoryExpansionCard::Form::BuiltIn, memoryKB);
    }

    outPrefs.auxCard = GetStringOpt (mergedJson, kpszAuxCardKey, "");

    if (outPrefs.auxCard == kpszRamWorksDevice)
    {
        outPrefs.auxMemoryKB = RamWorksCard::GetNearestSizeKB (GetIntOpt (mergedJson, kpszAuxMemoryKBKey, 0));
    }

    zramModel = ZRam::GetModelFromNumber (GetIntOpt (mergedJson, kpszZRamModelKey, 0));

    if (zramModel != ZRam::Model::kNone)
    {
        outPrefs.zramModel = (int) zramModel;
        outPrefs.zramKB    = ZRam::GetNearestSizeKB (zramModel, GetIntOpt (mergedJson, kpszZRamKBKey, 0));
    }

    // No $cassoUiPrefs in the file -- struct defaults stand.
    BAIL_OUT_IF (!hasUiPrefs, S_OK);

    outPrefs.speedMode = SpeedFromString (
        GetStringOpt (*uiObj, "speedMode", "authentic"),
        SettingsSpeedMode::Authentic);

    outPrefs.colorMode = ColorFromString (
        GetStringOpt (*uiObj, "colorMode", "color"),
        SettingsColorMode::Color);

    outPrefs.writeMode = WriteModeFromString (
        GetStringOpt (*uiObj, "writeMode", "buffer-and-flush"),
        SettingsWriteMode::BufferAndFlush);

    outPrefs.floppySoundEnabled = TryGetBoolOpt   (*uiObj, "floppySoundEnabled",  true);
    outPrefs.floppyMechanism    = GetStringOpt (*uiObj, "floppyMechanism",     "shugart");
    outPrefs.fastTapeLoading    = TryGetBoolOpt   (*uiObj, "fastTapeLoading",     true);
    outPrefs.fastFloppyLoading  = TryGetBoolOpt   (*uiObj, "fastFloppyLoading",   true);
    outPrefs.tapeAutoStop       = TryGetBoolOpt   (*uiObj, "tapeAutoStop",        true);
    outPrefs.tapeIdleStop       = TryGetBoolOpt   (*uiObj, "tapeIdleStop",        true);
    outPrefs.tapeEightBit       = TryGetBoolOpt   (*uiObj, "tapeEightBit",        false);
    outPrefs.tapeRecorderConnected = TryGetBoolOpt (*uiObj, "tapeRecorderConnected", false);
    outPrefs.tapeVolume         = (float) GetNumberOpt (*uiObj, "tapeVolume",   SettingsUiPrefs::kDefaultTapeVolume);

    outPrefs.externalDriveConnected = TryGetBoolOpt (*uiObj, "externalDriveConnected", false);
    outPrefs.mouseConnected         = TryGetBoolOpt (*uiObj, "mouseConnected", true);
    outPrefs.proFilePlacement       = ProFilePlacementFromString (GetStringOpt (*uiObj, kpszProFilePlacementKey, ""),
                                                                  SettingsProFilePlacement::OnComputer);

    if (uiObj->HasBool (TextInterlaceSwitch::kPrefKey, isInterlaced))
    {
        outPrefs.textInterlace = isInterlaced;
    }

    outPrefs.driveMotorVolume = (float) GetNumberOpt (*uiObj, "driveMotorVolume", SettingsUiPrefs::kDefaultDriveMotorVolume);
    outPrefs.driveHeadVolume  = (float) GetNumberOpt (*uiObj, "driveHeadVolume",  SettingsUiPrefs::kDefaultDriveHeadVolume);
    outPrefs.driveDoorVolume  = (float) GetNumberOpt (*uiObj, "driveDoorVolume",  SettingsUiPrefs::kDefaultDriveDoorVolume);
    outPrefs.driveOnePan      = (float) GetNumberOpt (*uiObj, "driveOnePan",      SettingsUiPrefs::kDefaultDriveOnePan);
    outPrefs.driveTwoPan      = (float) GetNumberOpt (*uiObj, "driveTwoPan",      SettingsUiPrefs::kDefaultDriveTwoPan);

    outPrefs.diskPath[0] = GetStringOpt (*uiObj, "disk1Path", "");
    outPrefs.diskPath[1] = GetStringOpt (*uiObj, "disk2Path", "");

    if (uiObj->HasArray ("writeProtect", wpArr))
    {
        for (i = 0; i < wpArr->GetArraySize() && i < 2; ++i)
        {
            const JsonValue & entry = wpArr->GetArrayElement (i);
            if (entry.GetType() == JsonType::Bool)
            {
                outPrefs.writeProtect[i] = entry.GetBool();
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractMachineInfo
//
//  Builds the read-only hardware summary the Hardware page displays: CPU,
//  clock, memory regions, ROM, and the device inventory.
//
//  It reads the MERGED JSON rather than the built MachineConfig, so the page
//  can describe a machine that is not currently running -- which is what lets
//  the machine dropdown preview a different machine's specs before switching
//  to it.
//
//  That is also why the parsing is local rather than reusing
//  MachineConfigLoader: this needs a tolerant projection for DISPLAY, where a
//  malformed field should render as a blank line, while the loader needs a
//  strict validation that refuses to build a broken machine. Same input, two
//  legitimately different failure policies.
//
//  Hence the local ParseHex returning 0 on failure and FormatSize collapsing
//  to a readable "128K" only when the value divides evenly -- both chosen so
//  odd data degrades into a harmless row instead of an error.
//
//  Regions are summarized rather than listed verbatim: the total is
//  accumulated for the header, and aux memory is detected so the breakdown can
//  say which bank a region belongs to.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsJson::ExtractMachineInfo (
    const std::string   & machineId,
    const JsonValue     & mergedJson,
    SettingsMachineInfo & outInfo)
{
    HRESULT            hr              = S_OK;
    HRESULT            hrRead          = S_OK;
    const JsonValue  * timingObj       = nullptr;
    const JsonValue  * ramArray        = nullptr;
    const JsonValue  * romObj          = nullptr;
    const JsonValue  * internalDevices = nullptr;
    const JsonValue  * slots           = nullptr;
    bool               hasAux          = false;
    bool               hasLanguageCard = false;
    uint32_t           totalRamBytes   = 0;
    uint32_t           auxRamBytes     = 0;
    JsonType           mergedRootType  = JsonType::Null;



    auto ParseHex = [] (const std::string & str) -> uint32_t
    {
        // Accept "0x" / "0X" / no prefix. Returns 0 on parse failure
        // (which renders harmlessly as an empty/zero region line below).
        size_t        i   = 0;
        uint32_t      out = 0;
        if (str.size() >= 2 && str[0] == '0' && (str[1] == 'x' || str[1] == 'X'))
        {
            i = 2;
        }

        for (; i < str.size(); ++i)
        {
            char c = str[i];
            int  d = -1;
            if      (c >= '0' && c <= '9') { d = c - '0';      }
            else if (c >= 'a' && c <= 'f') { d = c - 'a' + 10; }
            else if (c >= 'A' && c <= 'F') { d = c - 'A' + 10; }
            else                            { return 0; }
            out = (out << 4) | (uint32_t) d;
        }

        return out;
    };

    auto FormatSize = [] (uint32_t bytes) -> std::string
    {
        if (bytes == 0)
        {
            return "0";
        }

        if (bytes >= 1024 && (bytes % 1024) == 0)
        {
            return std::format ("{}K", bytes / 1024);
        }

        return std::format ("{}B", bytes);
    };

    auto FormatRegion = [&] (const std::string & label,
                              const std::string & addrStr,
                              const std::string & sizeStr)
    {
        uint32_t              addr   = ParseHex (addrStr);
        uint32_t              size   = ParseHex (sizeStr);
        uint32_t              end    = 0;
        SettingsMemoryRegion  region;
        if (size == 0)
        {
            return;
        }

        end = addr + size - 1;
        region.name         = label;
        region.size         = FormatSize (size);
        region.addressRange = std::format ("${:04X}-${:04X}", addr, end);
        outInfo.memoryRegions.push_back (std::move (region));
    };



    mergedRootType = mergedJson.GetType();
    CBR (mergedRootType == JsonType::Object);

    outInfo = SettingsMachineInfo {};

    hrRead = mergedJson.GetString ("name", outInfo.name);
    if (FAILED (hrRead))
    {
        outInfo.name.clear();
    }

    hrRead = mergedJson.GetString ("cpu", outInfo.cpu);
    if (FAILED (hrRead))
    {
        outInfo.cpu.clear();
    }

    hrRead = mergedJson.GetString ("cpuManufacturer", outInfo.cpuManufacturer);
    if (FAILED (hrRead))
    {
        outInfo.cpuManufacturer.clear();
    }

    hrRead = mergedJson.GetObject ("timing", timingObj);
    if (SUCCEEDED (hrRead) && timingObj != nullptr)
    {
        hrRead = timingObj->GetUint32 ("clockSpeed", outInfo.clockSpeed);
        if (FAILED (hrRead))
        {
            outInfo.clockSpeed = 0;
        }

        hrRead = timingObj->GetUint32 ("cpuClockSpeed", outInfo.cpuClockSpeed);
        if (FAILED (hrRead))
        {
            outInfo.cpuClockSpeed = 0;
        }
    }

    hrRead = mergedJson.GetArray ("ram", ramArray);
    if (SUCCEEDED (hrRead) && ramArray != nullptr)
    {
        size_t  i = 0;
        for (i = 0; i < ramArray->GetArraySize(); ++i)
        {
            const JsonValue &  entry  = ramArray->GetArrayElement (i);
            std::string        addr;
            std::string        size;
            std::string        bank;
            std::string        label;

            if (entry.GetType() != JsonType::Object)
            {
                continue;
            }

            hrRead = entry.GetString ("address", addr);
            IGNORE_RETURN_VALUE (hrRead, S_OK);
            hrRead = entry.GetString ("size", size);
            IGNORE_RETURN_VALUE (hrRead, S_OK);
            hrRead = entry.GetString ("bank", bank);
            IGNORE_RETURN_VALUE (hrRead, S_OK);

            if (bank.empty() || bank == "main")
            {
                label = "RAM (main)";
            }
            else
            {
                label   = std::format ("RAM ({})", bank);
                hasAux  = true;
                auxRamBytes += ParseHex (size);
            }

            FormatRegion (label, addr, size);
            totalRamBytes += ParseHex (size);
        }
    }
    else if (MachineDefinitions::Find (machineId) != nullptr)
    {
        // The RAM a machine is born with is declared by the machine, not the
        // JSON: the JSON keeps what a person can change about their machine,
        // and how much RAM a //e has is not one of those things. A "ram"
        // array, when one is present, still wins above, which is how a
        // hand-written test document describes a machine that never shipped.
        for (const RamRegion & region : MachineDefinitions::Find (machineId)->ram)
        {
            std::string  label = "RAM (main)";

            if (!region.bank.empty() && region.bank != "main")
            {
                label  = std::format ("RAM ({})", region.bank);
                hasAux = true;
                auxRamBytes += region.size;
            }

            FormatRegion (label, std::format ("0x{:X}", region.address), std::format ("0x{:X}", region.size));
            totalRamBytes += region.size;
        }
    }

    hrRead = mergedJson.GetObject ("systemRom", romObj);
    if (SUCCEEDED (hrRead) && romObj != nullptr)
    {
        std::string  addr;
        std::string  size;
        std::string  bankSizeStr;
        uint32_t     bankSize    = 0;

        hrRead = romObj->GetString ("address", addr);
        IGNORE_RETURN_VALUE (hrRead, S_OK);
        hrRead = romObj->GetString ("size", size);
        IGNORE_RETURN_VALUE (hrRead, S_OK);
        hrRead = romObj->GetString ("romBankSize", bankSizeStr);
        IGNORE_RETURN_VALUE (hrRead, S_OK);

        bankSize = ParseHex (bankSizeStr);

        if (bankSize != 0 && ! addr.empty())
        {
            // Banked system ROM (//c): two `romBankSize` banks share one
            // address window, toggled by $C028 -- only one is visible at a
            // time. So the *mapped range* is a single bank span while the
            // *installed* ROM is twice that (32K in a 16K window on the //c).
            // Report the true installed size + the window, and name the row
            // so the size/range mismatch reads as intentional banking.
            uint32_t              startAddr = ParseHex (addr);
            uint32_t              windowEnd = startAddr + bankSize - 1;
            SettingsMemoryRegion  region;
            region.name         = "System ROM (2 banks)";
            region.size         = FormatSize (bankSize * 2);
            region.addressRange = std::format ("${:04X}-${:04X}", startAddr, windowEnd);
            outInfo.memoryRegions.push_back (std::move (region));

            // A banked system ROM is the //c's defining trait; it is also the
            // one machine with an optional external drive (its second drive is
            // an add-on, not fixed hardware). Surface that so the Hardware tab
            // can offer the External-drive Connected/Not-connected toggle.
            outInfo.supportsExternalDrive = true;
        }
        else
        {
            // Flat system ROM (][ / ][+ / //e). Size defaults to fill-to-
            // $FFFF when omitted in the schema; compute end from address.
            if (size.empty() && ! addr.empty())
            {
                uint32_t  startAddr = ParseHex (addr);
                if (startAddr < 0x10000u)
                {
                    size = std::format ("0x{:X}", 0x10000u - startAddr);
                }
            }

            FormatRegion ("System ROM", addr, size);
        }
    }

    // A game-port adapter needs the annunciator outputs on the game socket,
    // which is a fact about the machine rather than anything in its document.
    outInfo.supportsGamePortAdapter = MachineDefinitions::Find (machineId) != nullptr &&
                                      MachineDefinitions::Find (machineId)->hasAnnunciators;

    // How many drives of each limited kind the disk port takes.
    if (MachineDefinitions::Find (machineId) != nullptr)
    {
        outInfo.diskPortApple35  = MachineDefinitions::Find (machineId)->diskPortApple35Count;
        outInfo.diskPortFloppies = MachineDefinitions::Find (machineId)->diskPortFloppyCount;
    }

    // A machine with banked memory, the Apple ///: its memory sizes, its
    // drive port, and its slots, which start at 1.
    if (MachineDefinitions::Find (machineId) != nullptr && MachineDefinitions::Find (machineId)->hasBankedMemory)
    {
        outInfo.memoryOptions     = MachineDefinitions::Find (machineId)->memoryOptions;
        outInfo.maxExternalDrives = MachineDefinitions::Find (machineId)->maxExternalDrives;
        outInfo.firstSlot         = 1;
        outInfo.lastSlot          = MachineDefinitions::Find (machineId)->slotCount;
    }

    hrRead = mergedJson.GetArray ("internalDevices", internalDevices);
    if (SUCCEEDED (hrRead) && internalDevices != nullptr)
    {
        outInfo.devices += internalDevices->GetArraySize();

        for (size_t d = 0; d < internalDevices->GetArraySize(); ++d)
        {
            const JsonValue &  dev = internalDevices->GetArrayElement (d);
            std::string        type;

            if (dev.GetType() == JsonType::Object &&
                dev.HasString ("type", type) &&
                type == "language-card")
            {
                hasLanguageCard = true;
                break;
            }
        }
    }
    else if (MachineDefinitions::Find (machineId) != nullptr)
    {
        // Declared by the machine, as its RAM is.
        for (const InternalDevice & dev : MachineDefinitions::Find (machineId)->internalDevices)
        {
            outInfo.devices++;
            hasLanguageCard = hasLanguageCard || dev.type == "language-card";
        }
    }

    // A language card adds 16K of bank-switched RAM at $D000-$FFFF per 64K
    // bank ($D000-$DFFF is double-banked, so 16K in a 12K window). The base
    // "ram" entries above only cover $0000-$BFFF, so surface the LC RAM here
        // -- otherwise a 128K //e/​//c reads as only 96K. One region per bank
    // (main, plus aux when the machine has an aux bank).
    if (hasLanguageCard)
    {
        auto addLcRam = [&] (const std::string & label)
        {
            SettingsMemoryRegion  region;

            region.name         = label;
            region.size         = FormatSize (0x4000);   // 16K ($D000 double-banked)
            region.addressRange = "$D000-$FFFF";
            outInfo.memoryRegions.push_back (std::move (region));
            totalRamBytes += 0x4000;
        };

        addLcRam ("RAM (main, bank-switched)");

        if (hasAux)
        {
            addLcRam ("RAM (aux, bank-switched)");
            auxRamBytes += 0x4000;
        }
    }

    hrRead = mergedJson.GetArray ("slots", slots);
    if (SUCCEEDED (hrRead) && slots != nullptr)
    {
        outInfo.devices += slots->GetArraySize();
    }

    // Headline total: sum every RAM region (main + aux + language-card banks;
    // ROM is excluded) so a 128K //e/​//c reads its full 128K at a glance above
    // the per-region breakdown.
    if (totalRamBytes != 0)
    {
        outInfo.ramSummary     = FormatSize (totalRamBytes) + " RAM";
        outInfo.ramKB          = (int) (totalRamBytes / 1024);
        outInfo.mainRamSummary = FormatSize (totalRamBytes - auxRamBytes) + " RAM";
        outInfo.mainRamKB      = (int) ((totalRamBytes - auxRamBytes) / 1024);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractHardware
//
//  Walks a merged machine JSON object and pulls out the typed
//  hardware-tree representation. Slot/internal-device order is
//  preserved. Default capability per FR-015: internal devices ->
//  Required, slot entries -> Optional. JSON-level overrides
//  (`capabilityFlag` + `lockReason`) win where present.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsJson::ExtractMachinePorts (
    const JsonValue                  & mergedJson,
    std::vector<SettingsMachinePort> & outPorts)
{
    const JsonValue *  portsArr = nullptr;
    size_t             i        = 0;



    outPorts.clear();

    // No root ports is not an error and not an empty back panel -- it is a
    // machine whose hardware is carded, so there is nothing here to write
    // back and BuildJson must leave the key alone entirely.
    if (mergedJson.GetType() != JsonType::Object ||
        !mergedJson.HasArray (SettingsPanelState::kpszPortsKey, portsArr))
    {
        return S_OK;
    }

    // The x86-hosted code analysis the build server runs loses track of the
    // pointer across the || above and reports C6011 without this test.
    if (portsArr == nullptr)
    {
        return S_OK;
    }

    for (i = 0; i < portsArr->GetArraySize(); ++i)
    {
        const JsonValue      & entry = portsArr->GetArrayElement (i);
        SettingsMachinePort    port;

        if (entry.GetType() == JsonType::String)
        {
            port.device = entry.GetString();
        }
        else if (entry.GetType() == JsonType::Object)
        {
            port.name   = GetStringOpt (entry, SettingsPanelState::kpszPortNameKey,   "");
            port.device = GetStringOpt (entry, SettingsPanelState::kpszPortDeviceKey, "");
            port.path   = GetStringOpt (entry, SettingsPanelState::kpszPortPathKey,   "");
            port.device = MachineConfigLoader::ReadSerialDevice (entry, port.device);

            for (const auto & [key, value] : entry.GetObjectEntries())
            {
                if (key != SettingsPanelState::kpszPortNameKey && key != SettingsPanelState::kpszPortDeviceKey && !IsSerialPortKey (key))
                {
                    port.otherKeys.emplace_back (key, CloneJson (value));
                }
            }
        }

        outPorts.push_back (std::move (port));
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractHardware
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsJson::ExtractHardware (
    const JsonValue              & mergedJson,
    std::vector<HardwareEntry>   & outEntries)
{
    HRESULT            hr             = S_OK;
    const JsonValue  * devArr         = nullptr;
    const JsonValue  * slotArr        = nullptr;
    size_t             i              = 0;
    size_t             j              = 0;
    JsonType           mergedRootType = {};



    mergedRootType = JsonType::Null;


    mergedRootType = mergedJson.GetType();
    CBR (mergedRootType == JsonType::Object);

    outEntries.clear();

    if (mergedJson.HasArray ("internalDevices", devArr))
    {
        for (i = 0; i < devArr->GetArraySize(); ++i)
        {
            const JsonValue  & entry    = devArr->GetArrayElement (i);
            HardwareEntry      hw;
            std::string        friendly;
            if (entry.GetType() != JsonType::Object)
            {
                continue;
            }

            std::string    devType = GetStringOpt (entry, "type", "");
            friendly = DeviceDisplayNames::Get (devType);

            hw.kind        = HardwareEntryKind::InternalDevice;
            hw.jsonIndex   = (int) i;
            hw.slot        = 0;
            hw.type        = devType;
            hw.displayName = friendly;
            hw.capability  = ParseCapability (
                GetStringOpt (entry, "capabilityFlag", ""),
                CapabilityFlag::Required);   // FR-015 default for internal
            hw.lockReason  = GetStringOpt (entry, "lockReason", "");
            hw.enabled     = TryGetBoolOpt   (entry, "enabled",    true);

            outEntries.push_back (std::move (hw));
        }
    }

    if (mergedJson.HasArray ("slots", slotArr))
    {
        for (i = 0; i < slotArr->GetArraySize(); ++i)
        {
            const JsonValue  & entry   = slotArr->GetArrayElement (i);
            HardwareEntry      hw;
            std::string        devNice;
            if (entry.GetType() != JsonType::Object)
            {
                continue;
            }

            int            slotNum  = GetIntOpt (entry, "slot", 0);
            std::string    dev      = GetStringOpt (entry, "device", "");
            devNice = DeviceDisplayNames::Get (dev);

            if (const BlockCardSpec * card = BlockDeviceCatalog::FindCard (dev); card != nullptr)
            {
                devNice = card->label;
            }

            hw.kind        = HardwareEntryKind::Slot;
            hw.jsonIndex   = (int) i;
            hw.slot        = slotNum;
            hw.type        = dev;
            hw.displayName = std::string ("Slot ") + std::to_string (slotNum)
                           + ": " + (dev.empty() ? std::string ("(ROM only)") : devNice);
            hw.capability  = ParseCapability (
                GetStringOpt (entry, "capabilityFlag", ""),
                CapabilityFlag::Optional);   // FR-015 default for slots
            hw.lockReason  = GetStringOpt (entry, "lockReason", "");
            hw.enabled     = TryGetBoolOpt   (entry, "enabled",    true);
            hw.cassoFirmware = TryGetBoolOpt (entry, SettingsPanelState::kpszCassoFirmwareKey, false);
            hw.rom           = GetStringOpt  (entry, "rom",      "");
            hw.firmware      = GetStringOpt  (entry, "firmware", "");

            {
                const JsonValue *  portsArr = nullptr;

                if (entry.HasArray (SettingsPanelState::kpszPortsKey, portsArr))
                {
                    for (j = 0; j < portsArr->GetArraySize(); ++j)
                    {
                        const JsonValue &  port = portsArr->GetArrayElement (j);

                        // A card's connectors are numbered, so they are bare
                        // strings read positionally; the object form is
                        // tolerated for symmetry with the machine's own ports.
                        hw.ports.push_back (port.GetType() == JsonType::String
                                            ? port.GetString()
                                            : GetStringOpt (port, SettingsPanelState::kpszPortDeviceKey, ""));

                        hw.portImages.push_back     (port.GetType() == JsonType::Object ? GetStringOpt  (port, SettingsPanelState::kpszPortImageKey,  "")    : std::string());
                        hw.portRealTiming.push_back (port.GetType() == JsonType::Object ? TryGetBoolOpt (port, SettingsPanelState::kpszPortTimingKey, false) : false);

                        if (j == 0 && port.GetType() == JsonType::Object)
                        {
                            hw.portPath     = GetStringOpt (port, SettingsPanelState::kpszPortPathKey, "");
                            hw.ports.back() = MachineConfigLoader::ReadSerialDevice (port, hw.ports.back());
                        }
                    }
                }
            }

            {
                const JsonValue *  switches = nullptr;
                HRESULT            hrObj    = entry.GetObject (SettingsPanelState::kpszSwitchesKey, switches);

                IGNORE_RETURN_VALUE (hrObj, S_OK);

                if (switches != nullptr)
                {
                    hw.switchesSw1 = GetStringOpt (*switches, SettingsPanelState::kpszSw1Key, "");
                    hw.switchesSw2 = GetStringOpt (*switches, SettingsPanelState::kpszSw2Key, "");
                    hw.switchesSw1BeforePrinter = GetStringOpt (*switches, SettingsPanelState::kpszSw1BeforeKey, "");
                }
            }

            if (dev == SettingsPanelState::kpszNetworkCardDevice)
            {
                const JsonValue           * network = nullptr;
                std::vector<std::string>    ignored;

                if (entry.HasObject (NetworkCardSettings::kpszJsonKey, network))
                {
                    HRESULT  hrNetwork = NetworkCardSettings::FromJson (*network, hw.network, ignored);
                    IGNORE_RETURN_VALUE (hrNetwork, S_OK);
                }
            }

            if (dev == kpszMemoryExpansionDevice)
            {
                hw.memoryKB = MemoryExpansionCard::GetNearestSizeKB (
                    MemoryExpansionCard::Form::SlotCard, GetIntOpt (entry, kpszMemoryKBKey, MemoryExpansionCard::kDefaultMemoryKB));
            }

            outEntries.push_back (std::move (hw));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakePortArray
//
//  A card's staged connectors: a bare device string for each, or the object
//  form with its image, real timing switch, or the file a printer
//  attachment uses.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue SettingsJson::MakePortArray (const HardwareEntry & staged)
{
    std::vector<JsonValue>  portArr;



    for (const std::string & device : staged.ports)
    {
        size_t        portIndex = portArr.size();
        std::string   image     = portIndex < staged.portImages.size()     ? staged.portImages[portIndex]     : std::string();
        bool          isTimed   = portIndex < staged.portRealTiming.size() ? staged.portRealTiming[portIndex] : false;



        // The first connector of a card with a file
        // attachment is written as an object, to include the
        // file's path.
        if (portArr.empty() && !staged.portPath.empty())
        {
            std::vector<std::pair<std::string, JsonValue>>  port;

            port.emplace_back (SettingsPanelState::kpszPortDeviceKey, JsonValue (device));
            port.emplace_back (SettingsPanelState::kpszPortPathKey,   JsonValue (staged.portPath));

            portArr.emplace_back (JsonValue (std::move (port)));
        }
        else if (!image.empty() || isTimed)
        {
            std::vector<std::pair<std::string, JsonValue>>  port;

            port.emplace_back (SettingsPanelState::kpszPortDeviceKey, JsonValue (device));

            if (!image.empty())
            {
                port.emplace_back (SettingsPanelState::kpszPortImageKey, JsonValue (image));
            }

            if (isTimed)
            {
                port.emplace_back (SettingsPanelState::kpszPortTimingKey, JsonValue (true));
            }

            portArr.emplace_back (JsonValue (std::move (port)));
        }
        else
        {
            portArr.emplace_back (JsonValue (device));
        }
    }

    return JsonValue (std::move (portArr));
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsCardSpecificKey
//
//  A slot key that belongs to the card in it, dropped when the card is
//  replaced: its device, firmware, connectors and settings.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsJson::IsCardSpecificKey (const std::string & key)
{
    return key == "device" || key == "rom" || key == "firmware" || key == "capabilityFlag" || key == "lockReason"
        || key == SettingsPanelState::kpszPortsKey || key == SettingsPanelState::kpszSwitchesKey
        || key == NetworkCardSettings::kpszJsonKey || key == SettingsPanelState::kpszCassoFirmwareKey
        || key == kpszMemoryKBKey;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddCardFiles
//
////////////////////////////////////////////////////////////////////////////////

void SettingsJson::AddCardFiles (const HardwareEntry & entry, std::vector<std::pair<std::string, JsonValue>> & out)
{
    if (!entry.rom.empty())
    {
        out.emplace_back ("rom", JsonValue (entry.rom));
    }

    if (!entry.firmware.empty())
    {
        out.emplace_back ("firmware", JsonValue (entry.firmware));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddCardSettings
//
//  The card's memory size, network settings, connectors and switches. Default network
//  settings are not written unless the source had some, so looking at the
//  card does not put a `network` object into the user's file.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsJson::AddCardSettings (const HardwareEntry & entry, bool hadNetwork, std::vector<std::pair<std::string, JsonValue>> & out)
{
    if (entry.type == kpszMemoryExpansionDevice)
    {
        out.emplace_back (kpszMemoryKBKey, JsonValue ((double) entry.memoryKB));
    }

    if (entry.type == SettingsPanelState::kpszNetworkCardDevice
        && (hadNetwork || !(entry.network == NetworkCardSettings {})))
    {
        out.emplace_back (NetworkCardSettings::kpszJsonKey, entry.network.ToJson());
    }

    if (!entry.ports.empty())
    {
        out.emplace_back (SettingsPanelState::kpszPortsKey, MakePortArray (entry));
    }

    if (!entry.switchesSw1.empty())
    {
        std::vector<std::pair<std::string, JsonValue>>  switches;

        switches.emplace_back (SettingsPanelState::kpszSw1Key, JsonValue (entry.switchesSw1));
        switches.emplace_back (SettingsPanelState::kpszSw2Key, JsonValue (entry.switchesSw2));

        if (!entry.switchesSw1BeforePrinter.empty())
        {
            switches.emplace_back (SettingsPanelState::kpszSw1BeforeKey, JsonValue (entry.switchesSw1BeforePrinter));
        }

        out.emplace_back (SettingsPanelState::kpszSwitchesKey, JsonValue (std::move (switches)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildJson
//
//  Returns a brand-new object with:
//
//      * every key from `mergedJson` preserved verbatim
//        EXCEPT internalDevices / slots / $cassoUiPrefs
//      * internalDevices / slots rebuilt from the matching entries of
//        `mergedJson` with the `enabled` bit overlaid from `hw`
//      * $cassoUiPrefs emitted from `prefs`
//
////////////////////////////////////////////////////////////////////////////////

JsonValue SettingsJson::BuildJson (
    const JsonValue                        & mergedJson,
    const std::vector<HardwareEntry>       & hw,
    const SettingsUiPrefs                  & prefs,
    const std::vector<SettingsMachinePort> & machinePorts)
{
    std::vector<std::pair<std::string, JsonValue>>          root;
    std::vector<std::pair<std::string, JsonValue>>          uiObj;
    std::vector<JsonValue>                                  wpArr;
    std::vector<JsonValue>                                  devArr;
    std::vector<JsonValue>                                  slotArr;
    const std::vector<std::pair<std::string, JsonValue>>  * entries         = nullptr;
    HRESULT                                                 hr              = S_OK;
    size_t                                                  i               = 0;
    bool                                                    hadSlots        = false;
    bool                                                    hadLanguageCard = false;
    // Default-constructed, so a non-object input yields a NULL value -- not an
    // empty object, which is what returning JsonValue (std::move (root)) early
    // would have produced.
    JsonValue                                       result;
    JsonType                                        rootType = JsonType::Null;



    rootType = mergedJson.GetType();

    BAIL_OUT_IF (rootType != JsonType::Object, S_OK);

    entries = &mergedJson.GetObjectEntries();

    for (i = 0; i < entries->size(); ++i)
    {
        const std::string & key = (*entries)[i].first;
        const JsonValue   & val = (*entries)[i].second;

        if (key == "internalDevices" || key == "slots" || key == SettingsPanelState::kpszUiPrefsKey || key == kpszLanguageCardKey || key == kpszNoSlotClockKey || key == kpszAcceleratorKey || key == kpszMemoryExpansionKBKey || key == kpszZRamModelKey || key == kpszZRamKBKey || key == kpszAuxCardKey || key == kpszAuxMemoryKBKey)
        {
            continue;
        }

        // A banked machine's memory and drives are written from the prefs.
        if (!prefs.memory.empty() && (key == kpszMemoryKey || key == kpszExternalDrivesKey || key == kpszApple2EmulationKey))
        {
            continue;
        }

        // Root `ports` is rebuilt from the staged list below when there is
        // one; cloning it here would write the machine's back panel back
        // exactly as loaded and silently discard the toggle.
        if (key == SettingsPanelState::kpszPortsKey && !machinePorts.empty())
        {
            continue;
        }

        root.emplace_back (key, CloneJson (val));
    }

    // Rebuild internalDevices preserving original per-entry JSON
    // (so unrelated fields like "type" / "lockReason" round-trip).
    if (mergedJson.GetType() == JsonType::Object)
    {
        const JsonValue *  devSrc  = nullptr;
        const JsonValue *  slotSrc = nullptr;

        if (mergedJson.HasArray ("internalDevices", devSrc))
        {
            for (i = 0; i < devSrc->GetArraySize(); ++i)
            {
                // GetObjectEntries is a plain accessor (empty for
                // non-objects), so the binding is safe before the type test.
                const JsonValue                                 & src         = devSrc->GetArrayElement (i);
                const auto                                      & srcEntries  = src.GetObjectEntries();
                bool                                              found       = false;
                bool                                              enabledFlag = false;
                std::vector<std::pair<std::string, JsonValue>>    rebuilt;
                size_t                                            j           = 0;
                if (src.GetType() != JsonType::Object)
                {
                    devArr.push_back (CloneJson (src));
                    continue;
                }

                // Find matching hw entry by (kind, jsonIndex).
                enabledFlag = true;

                for (const HardwareEntry & hwEntry : hw)
                {
                    if (hwEntry.kind == HardwareEntryKind::InternalDevice &&
                        hwEntry.jsonIndex == (int) i)
                    {
                        enabledFlag = hwEntry.enabled;
                        found       = true;
                        break;
                    }
                }

                (void) found;

                for (auto & srcEntry : srcEntries)
                {
                    if (srcEntry.first == "enabled")
                    {
                        continue;
                    }

                    rebuilt.emplace_back (srcEntry.first, CloneJson (srcEntry.second));
                }

                rebuilt.emplace_back ("enabled", JsonValue (enabledFlag));
                devArr.emplace_back (JsonValue (std::move (rebuilt)));
            }
        }

        if (mergedJson.HasArray ("slots", slotSrc))
        {
            hadSlots = slotSrc->GetArraySize() > 0;

            for (i = 0; i < slotSrc->GetArraySize(); ++i)
            {
                // Same accessor-before-type-test shape as the
                // internalDevices loop above.
                const JsonValue                                 & src         = slotSrc->GetArrayElement (i);
                const auto                                      & srcEntries  = src.GetObjectEntries();
                bool                                              enabledFlag = false;
                bool                                              hadNetwork  = false;
                bool                                              replaced    = false;
                const JsonValue                                 * network     = nullptr;
                std::vector<std::pair<std::string, JsonValue>>    rebuilt;
                size_t                                            j           = 0;
                if (src.GetType() != JsonType::Object)
                {
                    slotArr.push_back (CloneJson (src));
                    continue;
                }

                enabledFlag = true;
                hadNetwork  = src.HasObject (NetworkCardSettings::kpszJsonKey, network);

                {
                    const HardwareEntry *  staged = nullptr;

                    for (const HardwareEntry & hwEntry : hw)
                    {
                        if (hwEntry.kind == HardwareEntryKind::Slot &&
                            hwEntry.jsonIndex == (int) i)
                        {
                            enabledFlag = hwEntry.enabled;
                            staged      = &hwEntry;
                            break;
                        }
                    }

                    // A card taken out of its slot leaves the slot out; a
                    // replaced card's device is the staged one, without the
                    // old card's firmware and settings.
                    if (staged != nullptr && staged->type.empty() && staged->displayName.empty())
                    {
                        continue;
                    }

                    replaced = staged != nullptr && !staged->type.empty() && staged->type != GetStringOpt (src, "device", "");

                    for (auto & srcEntry : srcEntries)
                    {
                        if (srcEntry.first == "enabled")
                        {
                            continue;
                        }

                        if (replaced && IsCardSpecificKey (srcEntry.first))
                        {
                            continue;
                        }


                        if (srcEntry.first == NetworkCardSettings::kpszJsonKey && staged != nullptr)
                        {
                            continue;
                        }

                        if (srcEntry.first == SettingsPanelState::kpszCassoFirmwareKey && staged != nullptr)
                        {
                            continue;
                        }

                        if (srcEntry.first == kpszMemoryKBKey && staged != nullptr)
                        {
                            continue;
                        }

                        // A staged port list replaces the source's. An EMPTY
                        // staged list means the card never declared ports, so
                        // the source key (if any) passes through untouched --
                        // a card must not acquire an empty connector list just
                        // by having been looked at.
                        if (srcEntry.first == SettingsPanelState::kpszPortsKey &&
                            staged != nullptr && !staged->ports.empty())
                        {
                            continue;
                        }

                        // Staged switches replace the source's the same way.
                        if (srcEntry.first == SettingsPanelState::kpszSwitchesKey &&
                            staged != nullptr && !staged->switchesSw1.empty())
                        {
                            continue;
                        }

                        rebuilt.emplace_back (srcEntry.first, CloneJson (srcEntry.second));
                    }

                    if (replaced)
                    {
                        rebuilt.emplace_back ("device", JsonValue (staged->type));
                        AddCardFiles (*staged, rebuilt);
                    }

                    rebuilt.emplace_back ("enabled", JsonValue (enabledFlag));

                    if (staged != nullptr && staged->cassoFirmware)
                    {
                        rebuilt.emplace_back (SettingsPanelState::kpszCassoFirmwareKey, JsonValue (true));
                    }

                    if (staged != nullptr)
                    {
                        AddCardSettings (*staged, hadNetwork, rebuilt);
                    }
                }

                slotArr.emplace_back (JsonValue (std::move (rebuilt)));
            }

        }

        // A card put in a slot the document didn't list.
        for (const HardwareEntry & hwEntry : hw)
        {
            std::vector<std::pair<std::string, JsonValue>>  added;



            if (hwEntry.kind != HardwareEntryKind::Slot || hwEntry.jsonIndex >= 0 || hwEntry.type.empty())
            {
                continue;
            }

            added.emplace_back ("slot",    JsonValue ((double) hwEntry.slot));
            added.emplace_back ("device",  JsonValue (hwEntry.type));
            added.emplace_back ("enabled", JsonValue (hwEntry.enabled));
            AddCardFiles (hwEntry, added);

            if (hwEntry.cassoFirmware)
            {
                added.emplace_back (SettingsPanelState::kpszCassoFirmwareKey, JsonValue (true));
            }

            AddCardSettings (hwEntry, false, added);

            slotArr.emplace_back (JsonValue (std::move (added)));
        }
    }

    if (! devArr.empty())
    {
        root.emplace_back ("internalDevices", JsonValue (std::move (devArr)));
    }

    // With every card taken out, the list is written empty. Without the list,
    // the shipped cards would load again.
    if (hadSlots || !slotArr.empty())
    {
        root.emplace_back ("slots", JsonValue (std::move (slotArr)));
    }

    // The machine's own connectors, written back in full. A user array
    // replaces the default's wholesale, so emitting only the port that
    // changed would leave the //c with a disk port and nothing else.
    if (! machinePorts.empty())
    {
        std::vector<JsonValue>  portArr;

        for (const SettingsMachinePort & port : machinePorts)
        {
            std::vector<std::pair<std::string, JsonValue>>  entry;

            entry.emplace_back (SettingsPanelState::kpszPortNameKey,   JsonValue (port.name));
            entry.emplace_back (SettingsPanelState::kpszPortDeviceKey, JsonValue (port.device));

            if (!port.path.empty())
            {
                entry.emplace_back (SettingsPanelState::kpszPortPathKey, JsonValue (port.path));
            }

            for (const auto & [key, value] : port.otherKeys)
            {
                entry.emplace_back (key, CloneJson (value));
            }

            portArr.emplace_back (JsonValue (std::move (entry)));
        }

        root.emplace_back (SettingsPanelState::kpszPortsKey, JsonValue (std::move (portArr)));
    }

    // $cassoUiPrefs block
    uiObj.emplace_back ("speedMode",          JsonValue (std::string (SpeedToString (prefs.speedMode))));
    uiObj.emplace_back ("colorMode",          JsonValue (std::string (ColorToString (prefs.colorMode))));
    uiObj.emplace_back ("writeMode",          JsonValue (std::string (WriteModeToString (prefs.writeMode))));
    uiObj.emplace_back ("floppySoundEnabled", JsonValue (prefs.floppySoundEnabled));
    uiObj.emplace_back ("floppyMechanism",    JsonValue (prefs.floppyMechanism));
    uiObj.emplace_back ("fastTapeLoading",    JsonValue (prefs.fastTapeLoading));
    uiObj.emplace_back ("fastFloppyLoading",  JsonValue (prefs.fastFloppyLoading));
    uiObj.emplace_back ("tapeVolume",         JsonValue ((double) prefs.tapeVolume));
    uiObj.emplace_back ("tapeAutoStop",       JsonValue (prefs.tapeAutoStop));
    uiObj.emplace_back ("tapeIdleStop",       JsonValue (prefs.tapeIdleStop));
    uiObj.emplace_back ("tapeEightBit",       JsonValue (prefs.tapeEightBit));
    uiObj.emplace_back ("tapeRecorderConnected", JsonValue (prefs.tapeRecorderConnected));
    // The legacy boolean is written ONLY when the machine has no disk port to
    // hold the answer. Where a port exists it is authoritative, and writing
    // both would put two answers to one question back on disk -- exactly what
    // folding it into the port was for.
    {
        bool  fHasDiskPort = false;

        for (const SettingsMachinePort & port : machinePorts)
        {
            if (port.name == SettingsPanelState::kpszDiskPortName)
            {
                fHasDiskPort = true;
                break;
            }
        }

        if (!fHasDiskPort)
        {
            uiObj.emplace_back ("externalDriveConnected",
                                JsonValue (prefs.externalDriveConnected));
        }
    }

    uiObj.emplace_back ("mouseConnected",         JsonValue (prefs.mouseConnected));

    if (!prefs.memory.empty())
    {
        uiObj.emplace_back (kpszProFilePlacementKey, JsonValue (std::string (ProFilePlacementToString (prefs.proFilePlacement))));
    }

    if (prefs.textInterlace.has_value())
    {
        uiObj.emplace_back (TextInterlaceSwitch::kPrefKey, JsonValue (*prefs.textInterlace));
    }

    uiObj.emplace_back ("driveMotorVolume",   JsonValue ((double) prefs.driveMotorVolume));
    uiObj.emplace_back ("driveHeadVolume",    JsonValue ((double) prefs.driveHeadVolume));
    uiObj.emplace_back ("driveDoorVolume",    JsonValue ((double) prefs.driveDoorVolume));
    uiObj.emplace_back ("driveOnePan",        JsonValue ((double) prefs.driveOnePan));
    uiObj.emplace_back ("driveTwoPan",        JsonValue ((double) prefs.driveTwoPan));
    uiObj.emplace_back ("disk1Path",          JsonValue (prefs.diskPath[0]));
    uiObj.emplace_back ("disk2Path",          JsonValue (prefs.diskPath[1]));

    wpArr.emplace_back (JsonValue (prefs.writeProtect[0]));
    wpArr.emplace_back (JsonValue (prefs.writeProtect[1]));
    uiObj.emplace_back ("writeProtect", JsonValue (std::move (wpArr)));

    CarryUnmanagedUiPrefs (uiObj, mergedJson);

    // A machine that ships with the card has the key, so turning the card off
    // is saved as false. An absent key would load as the shipped true.
    if (prefs.languageCard || mergedJson.HasBool (kpszLanguageCardKey, hadLanguageCard))
    {
        root.emplace_back (kpszLanguageCardKey, JsonValue (prefs.languageCard));
    }

    if (!prefs.memory.empty())
    {
        root.emplace_back (kpszMemoryKey,         JsonValue (prefs.memory));
        root.emplace_back (kpszExternalDrivesKey, JsonValue ((double) prefs.externalDrives));
    }

    if (!prefs.memory.empty() && prefs.apple2Emulation != Apple2EmulationLanguage::None)
    {
        root.emplace_back (kpszApple2EmulationKey, JsonValue (std::string (Apple2EmulationLanguages::GetWord (prefs.apple2Emulation))));
    }

    if (!prefs.noSlotClock)
    {
        root.emplace_back (kpszNoSlotClockKey, JsonValue (false));
    }

    if (prefs.memoryExpansionKB > 0)
    {
        root.emplace_back (kpszMemoryExpansionKBKey, JsonValue ((double) prefs.memoryExpansionKB));
    }

    if (prefs.zramModel > 0)
    {
        root.emplace_back (kpszZRamModelKey, JsonValue ((double) prefs.zramModel));
        root.emplace_back (kpszZRamKBKey,    JsonValue ((double) prefs.zramKB));
    }

    if (!prefs.auxCard.empty())
    {
        root.emplace_back (kpszAuxCardKey, JsonValue (prefs.auxCard));
    }

    if (prefs.auxMemoryKB > 0)
    {
        root.emplace_back (kpszAuxMemoryKBKey, JsonValue ((double) prefs.auxMemoryKB));
    }

    if (!prefs.accelerator)
    {
        root.emplace_back (kpszAcceleratorKey, JsonValue (false));
    }

    root.emplace_back (SettingsPanelState::kpszUiPrefsKey, JsonValue (std::move (uiObj)));

    result = JsonValue (std::move (root));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CarryUnmanagedUiPrefs
//
//  Copies forward every $cassoUiPrefs entry the emitter above did not write.
//
//  BuildJson REPLACES the block rather than editing it, so any key it does not
//  know about is dropped -- and the block holds more than this dialog manages:
//  the //c case-switch latches, and the per-machine input mapping. Pressing OK
//  in Settings reset those, from pages that never mentioned them.
//
//  Emitted keys win, so a preference the dialog does own is not resurrected
//  from the stale copy.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsJson::CarryUnmanagedUiPrefs (
    std::vector<std::pair<std::string, JsonValue>> & uiObj,
    const JsonValue                                & mergedJson)
{
    const JsonValue *  uiPrefs  = nullptr;
    bool               hasBlock = mergedJson.HasObject (SettingsPanelState::kpszUiPrefsKey, uiPrefs);
    size_t             emitted  = uiObj.size();
    size_t             i        = 0;
    size_t             j        = 0;
    bool               managed  = false;



    if (!hasBlock || uiPrefs == nullptr)
    {
        return;
    }

    for (i = 0; i < uiPrefs->GetObjectEntries().size(); ++i)
    {
        const std::pair<std::string, JsonValue> &  entry = uiPrefs->GetObjectEntries()[i];

        managed = false;

        for (j = 0; j < emitted && !managed; ++j)
        {
            managed = uiObj[j].first == entry.first;
        }

        if (!managed)
        {
            uiObj.emplace_back (entry);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ArePrefsEqual
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsJson::ArePrefsEqual (
    const SettingsUiPrefs & a,
    const SettingsUiPrefs & b)
{
    return a.speedMode              == b.speedMode
        && a.colorMode              == b.colorMode
        && a.writeMode              == b.writeMode
        && a.floppySoundEnabled     == b.floppySoundEnabled
        && a.floppyMechanism        == b.floppyMechanism
        && a.fastTapeLoading        == b.fastTapeLoading
        && a.fastFloppyLoading      == b.fastFloppyLoading
        && a.tapeVolume             == b.tapeVolume
        && a.tapeAutoStop           == b.tapeAutoStop
        && a.tapeIdleStop           == b.tapeIdleStop
        && a.tapeEightBit           == b.tapeEightBit
        && a.tapeRecorderConnected  == b.tapeRecorderConnected
        && a.externalDriveConnected == b.externalDriveConnected
        && a.mouseConnected         == b.mouseConnected
        && a.languageCard           == b.languageCard
        && a.memory                 == b.memory
        && a.externalDrives         == b.externalDrives
        && a.apple2Emulation        == b.apple2Emulation
        && a.proFilePlacement       == b.proFilePlacement
        && a.noSlotClock            == b.noSlotClock
        && a.accelerator            == b.accelerator
        && a.textInterlace          == b.textInterlace
        && a.memoryExpansionKB      == b.memoryExpansionKB
        && a.zramModel              == b.zramModel
        && a.zramKB                 == b.zramKB
        && a.auxCard                == b.auxCard
        && a.auxMemoryKB            == b.auxMemoryKB
        && a.driveMotorVolume       == b.driveMotorVolume
        && a.driveHeadVolume        == b.driveHeadVolume
        && a.driveDoorVolume        == b.driveDoorVolume
        && a.driveOnePan            == b.driveOnePan
        && a.driveTwoPan            == b.driveTwoPan
        && a.diskPath[0]            == b.diskPath[0]
        && a.diskPath[1]            == b.diskPath[1]
        && a.writeProtect[0]        == b.writeProtect[0]
        && a.writeProtect[1]        == b.writeProtect[1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSerialPortKey
//
//  A //c serial port's path key, or a key the loader converts into the
//  device string, so it is not also copied to otherKeys.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsJson::IsSerialPortKey (const std::string & key)
{
    static constexpr const char *  kpszKeys[] =
    {
        SettingsPanelState::kpszPortPathKey,
        SettingsPanelState::kpszComPortKey,
        SettingsPanelState::kpszHostKey,
        SettingsPanelState::kpszTcpPortKey,
        SettingsPanelState::kpszListenKey,
        SettingsPanelState::kpszTelnetKey,
        SettingsPanelState::kpszListenPortKey,
    };



    return std::ranges::any_of (kpszKeys, [&key] (const char * each) { return key == each; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  AreHardwareEqual
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsJson::AreHardwareEqual (
    const std::vector<HardwareEntry> & a,
    const std::vector<HardwareEntry> & b)
{
    size_t  i     = 0;
    bool    equal = a.size() == b.size();



    for (i = 0; equal && i < a.size(); ++i)
    {
        // `ports` counts: attaching or detaching a drive is a staged edit
        // like any other, and leaving it out here would make the panel report
        // itself clean and never save the change.
        equal = a[i].kind        == b[i].kind
             && a[i].jsonIndex   == b[i].jsonIndex
             && a[i].slot        == b[i].slot
             && a[i].type        == b[i].type
             && a[i].capability  == b[i].capability
             && a[i].enabled     == b[i].enabled
             && a[i].ports       == b[i].ports
             && a[i].portImages     == b[i].portImages
             && a[i].portRealTiming == b[i].portRealTiming
             && a[i].cassoFirmware  == b[i].cassoFirmware
             && a[i].rom            == b[i].rom
             && a[i].firmware       == b[i].firmware
             && a[i].portPath    == b[i].portPath
             && a[i].switchesSw1 == b[i].switchesSw1
             && a[i].switchesSw2 == b[i].switchesSw2
             && a[i].switchesSw1BeforePrinter == b[i].switchesSw1BeforePrinter
             && a[i].network     == b[i].network
             && a[i].memoryKB    == b[i].memoryKB;
    }

    return equal;
}
