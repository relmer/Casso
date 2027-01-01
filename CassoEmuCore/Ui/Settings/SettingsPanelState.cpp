#include "Pch.h"

#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "SettingsPanelState.h"
#include "Ui/Settings/SettingsJson.h"


#include "Config/MonitorCatalog.h"
#include "Controllers/ControllerTokens.h"

#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "Core/JsonWriter.h"
#include "Config/UserConfigStore.h"
#include "Machines/MachineDefinitions.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDeviceTypes.h"
#include "Shell/TextInterlaceSwitch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState
//
////////////////////////////////////////////////////////////////////////////////

SettingsPanelState::SettingsPanelState()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExportStage
//
////////////////////////////////////////////////////////////////////////////////

SettingsPanelState::Stage SettingsPanelState::ExportStage() const
{
    Stage  stage;



    stage.machineName = m_machineName;
    stage.machineInfo = m_machineInfo;
    stage.defaultJson = m_defaultJson;
    stage.mergedJson  = m_mergedJson;
    stage.original    = m_original;
    stage.current     = m_current;

    return stage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImportStage
//
//  Replace the state's contents with a stage. m_connectors reads through
//  the state, so it is left as it is.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::ImportStage (const Stage & stage)
{
    m_machineName = stage.machineName;
    m_machineInfo = stage.machineInfo;
    m_defaultJson = stage.defaultJson;
    m_mergedJson  = stage.mergedJson;
    m_original    = stage.original;
    m_current     = stage.current;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadFromMachine
//
//  Reload the snapshot from a freshly-merged machine config.
//  `mergedJson` is the result of `UserConfigStore::Load` (or
//  equivalently `MergeJson (defaultJson, userJson)`). `defaultJson`
//  is the unmerged embedded default for the machine; it is kept so
//  `Apply` can diff against it for `SaveDelta`. Both must be JSON
//  objects -- anything else returns E_INVALIDARG.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::LoadFromMachine (
    const std::string  & machineName,
    const JsonValue    & defaultJson,
    const JsonValue    & mergedJson)
{
    HRESULT   hr              = S_OK;
    JsonType  defaultRootType = JsonType::Null;
    JsonType  mergedRootType  = JsonType::Null;



    defaultRootType = defaultJson.GetType();
    mergedRootType  = mergedJson.GetType();

    CBR (defaultRootType == JsonType::Object);
    CBR (mergedRootType  == JsonType::Object);

    m_machineName = machineName;
    m_defaultJson = SettingsJson::CloneJson (defaultJson);
    m_mergedJson  = SettingsJson::CloneJson (mergedJson);

    //
    //  A shipped machine's document no longer lists its internal devices --
    //  the machine states those in code. The hardware tree still has to show
    //  them, so the definition's list is put into the working copy here, once,
    //  rather than every reader learning where a device list comes from.
    //
    //  A machine with no definition is left alone: its document IS the only
    //  description of it.
    //
    SettingsJson::AddDefinedDevices (m_machineName, m_mergedJson);
    SettingsJson::AddDefinedDevices (m_machineName, m_defaultJson);

    m_original = Snapshot {};

    //  Read from the augmented copy, not the caller's: the device list the
    //  hardware tree needs was just put there.
    hr = SettingsJson::ExtractUiPrefs (m_mergedJson, m_original.prefs);
    CHR (hr);

    // A machine with the switch always has a value, off when none is saved,
    // and no other machine has one.
    if (TextInterlaceSwitch::IsPresent (m_machineName))
    {
        m_original.prefs.textInterlace = m_original.prefs.textInterlace.value_or (false);
    }
    else
    {
        m_original.prefs.textInterlace.reset();
    }

    //  Only a //c has the sockets for a Z-RAM, and one with a Z-RAM has no
    //  room for the memory expansion.
    if (!IsZRamAvailable())
    {
        m_original.prefs.zramModel = 0;
        m_original.prefs.zramKB    = 0;
    }
    else if (m_original.prefs.zramModel != 0)
    {
        m_original.prefs.memoryExpansionKB = 0;
    }

    if (!IsAuxSlotAvailable())
    {
        m_original.prefs.auxCard.clear();
        m_original.prefs.auxMemoryKB = 0;
    }

    hr = SettingsJson::ExtractMachineInfo (machineName, m_mergedJson, m_machineInfo);
    CHR (hr);

    hr = SettingsJson::ExtractHardware (m_mergedJson, m_original.hardware);
    CHR (hr);

    hr = SettingsJson::ExtractMachinePorts (mergedJson, m_original.machinePorts);
    CHR (hr);

    // The back-panel disk port outranks the legacy externalDriveConnected
    // boolean ExtractUiPrefs just read. Both can be on disk at once -- the
    // fold that retires the boolean only runs on a version bump -- and the
    // port is the one Settings writes from here on.
    //
    // A MACHINE WITH A DISK ][ CARD KEEPS ITS SECOND DRIVE ON THE CARD, and
    // the flag has to be read from there too. Left at the legacy boolean, it
    // is false for every carded machine that never had one -- and Apply
    // pushes the flag to the shell on every OK, which detached the card's
    // second drive and ejected its disk whatever tab the user had been on.
    // SecondDriveAttached reads whichever store the machine keeps, so it
    // answers both cases; a machine with neither keeps the boolean.
    m_current = m_original;

    if (HasSecondDriveStore())
    {
        m_original.prefs.externalDriveConnected = SecondDriveAttached();
    }

    // A network card turned on in the machine's file with no MAC address
    // gets one, as it does when it is turned on here.
    AssignMissingMacs (m_original.hardware);

    m_current = m_original;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cancel
//
//  Reset `current` to match `original` (used by the Cancel button
//  and implicitly by `LoadFromMachine`).
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::Cancel()
{
    m_current = m_original;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState::BuildCurrentJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue SettingsPanelState::BuildCurrentJson() const
{
    return SettingsJson::BuildJson (m_mergedJson, m_current.hardware, m_current.prefs, m_current.machinePorts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsDirty
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::IsDirty() const
{
    return !SettingsJson::ArePrefsEqual    (m_original.prefs,    m_current.prefs)
        || !SettingsJson::AreHardwareEqual (m_original.hardware, m_current.hardware)
        || AreSerialPortsChanged()
        || m_connectors.AreJoystickPortsChanged()
        || AreSerialPortPathsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AreSerialPortPathsChanged
//
//  A built-in serial port's file is a staged edit too.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::AreSerialPortPathsChanged() const
{
    bool  changed = false;



    for (int port = 1; port <= (int) std::size (kpszSerialPortNames); port++)
    {
        const char                 * name   = GetSerialPortName (m_original.machinePorts, port);
        const SettingsMachinePort  * before = FindMachinePort (m_original.machinePorts, name);
        const SettingsMachinePort  * after  = FindMachinePort (m_current.machinePorts,  name);

        changed = changed || (before != nullptr && after != nullptr && before->path != after->path);
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsLanguageCardRemovable
//
//  A machine whose definition has no Language Card, the ][ and ][+, takes one
//  in slot 0 or runs without it. The //e's is on its main board.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::IsLanguageCardRemovable() const
{
    const MachineDefinition  * definition = MachineDefinitions::Find (m_machineName);
    bool                       isBuiltIn  = false;



    if (definition == nullptr)
    {
        return false;
    }

    for (const InternalDevice & device : definition->internalDevices)
    {
        isBuiltIn = isBuiltIn || device.type == kpszLanguageCardDevice;
    }

    return !isBuiltIn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMemory
//
//  Fails with E_INVALIDARG for a size the machine doesn't take.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetMemory (const std::string & memory)
{
    HRESULT                           hr      = S_OK;
    const std::vector<std::string>  & options = m_machineInfo.memoryOptions;
    bool                              isKnown = std::find (options.begin(), options.end(), memory) != options.end();



    CBREx (isKnown, E_INVALIDARG);

    m_current.prefs.memory = memory;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetExternalDrives
//
//  Fails with E_INVALIDARG for a count past what the drive port takes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetExternalDrives (int count)
{
    HRESULT  hr      = S_OK;
    bool     inRange = HasMemoryChoice() && count >= 0 && count <= m_machineInfo.maxExternalDrives;



    CBREx (inRange, E_INVALIDARG);

    m_current.prefs.externalDrives = count;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasProFileCard
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::HasProFileCard() const
{
    return std::any_of (m_current.hardware.begin(), m_current.hardware.end(), [] (const HardwareEntry & entry)
    {
        return entry.kind == HardwareEntryKind::Slot && entry.enabled && entry.type == kpszApple3ProFileCardDevice;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSerialPortName
//
////////////////////////////////////////////////////////////////////////////////

const char * SettingsPanelState::GetSerialPortName (const std::vector<SettingsMachinePort> & ports, int port)
{
    bool  isApple3 = std::any_of (ports.begin(), ports.end(), [] (const SettingsMachinePort & entry) { return entry.name == kpszSerialPortName; });



    if (isApple3 && port == 1)
    {
        return kpszSerialPortName;
    }

    return (port >= 1 && port <= (int) std::size (kpszSerialPortNames)) ? kpszSerialPortNames[port - 1] : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasCassettePort
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::HasCassettePort() const
{
    constexpr const char *  kpszCassetteDevice = "apple2-family-cassette";
    bool                    hasPort            = false;



    for (const HardwareEntry & entry : m_current.hardware)
    {
        hasPort = hasPort || (entry.type == kpszCassetteDevice && entry.enabled);
    }

    return hasPort;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsNoSlotClockAvailable
//
//  The machines with the //e family's MMU, the //e, enhanced //e, //c and //c
//  Plus, have the clock under their internal ROM. A ][, ][+ or ///, which has
//  no MMU device, has nowhere to put one.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::IsNoSlotClockAvailable() const
{
    const MachineDefinition  * definition = MachineDefinitions::Find (m_machineName);
    bool                       hasMmu     = false;



    if (definition == nullptr)
    {
        return false;
    }

    for (const InternalDevice & device : definition->internalDevices)
    {
        hasMmu = hasMmu || device.type == MachineDeviceTypes::kMmu;
    }

    return hasMmu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAuxCard
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetAuxCard (const std::string & device)
{
    m_current.prefs.auxCard     = device;
    m_current.prefs.auxMemoryKB = (device == kpszRamWorksDevice) ? RamWorksCard::kDefaultMemoryKB : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAuxMemoryKB
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetAuxMemoryKB (int memoryKB)
{
    if (m_current.prefs.auxCard == kpszRamWorksDevice)
    {
        m_current.prefs.auxMemoryKB = RamWorksCard::GetNearestSizeKB (memoryKB);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRamSummary
//
//  The RAM total of the machine. With a RamWorks card, the auxiliary memory
//  is part of the card, so the size of the card follows the main memory.
//  A Z-RAM's memory is added to the machine's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SettingsPanelState::GetRamSummary() const
{
    std::wstring  summary = TextEncoding::NarrowToWide (m_machineInfo.ramSummary);
    std::wstring  total   = std::to_wstring (m_machineInfo.mainRamKB + m_current.prefs.auxMemoryKB);
    int           zramKB  = IsZRamAvailable() ? m_current.prefs.zramKB : 0;



    if (!summary.empty() && m_current.prefs.auxCard == kpszRamWorksDevice)
    {
        // The comma is inserted here: the "L" format flag requires a locale.
        if (total.size() > 3)
        {
            total.insert (total.size() - 3, L",");
        }

        summary = std::format (L"{} + {} RamWorks card in the auxiliary slot ({}K total)", TextEncoding::NarrowToWide (m_machineInfo.mainRamSummary), RamWorksCard::GetSizeText (m_current.prefs.auxMemoryKB), total);
    }
    else if (!summary.empty() && zramKB != 0)
    {
        summary = std::format (L"{}K RAM", m_machineInfo.ramKB + zramKB);
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetZRam
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetZRam (int model, int memoryKB)
{
    ZRam::Model  board = ZRam::GetModelFromNumber (model);



    m_current.prefs.zramModel = (int) board;
    m_current.prefs.zramKB    = 0;

    if (board != ZRam::Model::kNone)
    {
        m_current.prefs.zramKB            = ZRam::GetNearestSizeKB (board, memoryKB);
        m_current.prefs.memoryExpansionKB = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequiresReset
//
//  A reset is required iff the hardware-enable bits changed, a storage card
//  was put in, replaced, taken out, or its drives or images changed, or the
//  Language Card was put in or taken out, or the no-slot clock or the
//  accelerator was turned on or off, or a memory expansion's size changed.
//  Speed / color / sound / mechanism / write-protect, every serial
//  connector's attachment, the ImageWriter II's connector and the Uthernet
//  II's settings are all live-applicable.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::RequiresReset() const
{
    size_t  i       = 0;
    bool    changed = m_original.hardware.size() != m_current.hardware.size();



    for (i = 0; !changed && i < m_current.hardware.size(); ++i)
    {
        const HardwareEntry  & before    = m_original.hardware[i];
        const HardwareEntry  & after     = m_current.hardware[i];
        bool                   isStorage = BlockDeviceCatalog::FindPortCard (after.type) != nullptr;



        changed = before.enabled != after.enabled
               || before.type    != after.type
               || before.memoryKB != after.memoryKB
               || (isStorage && (before.ports          != after.ports
                              || before.portImages     != after.portImages
                              || before.portRealTiming != after.portRealTiming));
    }

    changed = changed || m_original.prefs.languageCard != m_current.prefs.languageCard;
    changed = changed || m_original.prefs.noSlotClock   != m_current.prefs.noSlotClock;
    changed = changed || m_original.prefs.accelerator   != m_current.prefs.accelerator;
    changed = changed || m_original.prefs.memoryExpansionKB != m_current.prefs.memoryExpansionKB;
    changed = changed || m_original.prefs.zramModel         != m_current.prefs.zramModel;
    changed = changed || m_original.prefs.zramKB            != m_current.prefs.zramKB;
    changed = changed || m_original.prefs.auxCard           != m_current.prefs.auxCard;
    changed = changed || m_original.prefs.auxMemoryKB       != m_current.prefs.auxMemoryKB;

    // The Apple ///'s memory size and external drives.
    changed = changed || m_original.prefs.memory         != m_current.prefs.memory;
    changed = changed || m_original.prefs.externalDrives != m_current.prefs.externalDrives;
    changed = changed || m_original.prefs.apple2Emulation != m_current.prefs.apple2Emulation;

    // The joystick plugged into each of the Apple ///'s joystick ports.
    changed = changed || m_connectors.AreJoystickPortsChanged();

    // Drives plugged into or unplugged from the disk port's chain.
    changed = changed || ReadDiskPortChain (m_original.machinePorts) != ReadDiskPortChain (m_current.machinePorts);

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mutators
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetSpeedMode (SettingsSpeedMode mode)
{
    m_current.prefs.speedMode = mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetColorMode
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetColorMode (SettingsColorMode mode)
{
    m_current.prefs.colorMode = mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWriteMode
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetWriteMode (SettingsWriteMode mode)
{
    m_current.prefs.writeMode = mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFloppySound
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetFloppySound (bool enabled)
{
    m_current.prefs.floppySoundEnabled = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFastTapeLoading
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetFastTapeLoading (bool enabled)
{
    m_current.prefs.fastTapeLoading = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFastFloppyLoading
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetFastFloppyLoading (bool enabled)
{
    m_current.prefs.fastFloppyLoading = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTapeVolume
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetTapeVolume (float gain)
{
    m_current.prefs.tapeVolume = gain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTapeAutoStop
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetTapeAutoStop (bool enabled)
{
    m_current.prefs.tapeAutoStop = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTapeIdleStop
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetTapeIdleStop (bool enabled)
{
    m_current.prefs.tapeIdleStop = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTapeEightBit
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetTapeEightBit (bool enabled)
{
    m_current.prefs.tapeEightBit = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMechanism
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetMechanism (const std::string & mechanism)
{
    m_current.prefs.floppyMechanism = mechanism;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveMotorVolume / SetDriveHeadVolume / SetDriveDoorVolume
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetDriveMotorVolume (float gain)
{
    m_current.prefs.driveMotorVolume = gain;
}





void SettingsPanelState::SetDriveHeadVolume (float gain)
{
    m_current.prefs.driveHeadVolume = gain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveDoorVolume
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetDriveDoorVolume (float gain)
{
    m_current.prefs.driveDoorVolume = gain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveOnePan / SetDriveTwoPan
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetDriveOnePan (float pan)
{
    m_current.prefs.driveOnePan = pan;
}





void SettingsPanelState::SetDriveTwoPan (float pan)
{
    m_current.prefs.driveTwoPan = pan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWriteProtect
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetWriteProtect (int drive, bool wp)
{
    if (drive < 0 || drive >= 2)
    {
        return;
    }

    m_current.prefs.writeProtect[drive] = wp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetExternalDriveConnected
//
//  //c external-drive port toggle. A live-effect setting -- it only
//  reveals/hides the second drive-mount widget, so unlike a hardware
//  enable it never sets RequiresReset.
//
//  The staged boolean drives the UI and the live apply; the staged PORT is
//  what gets written to disk. Both move together here so there is exactly one
//  place where "the external drive is attached" is decided, which is the
//  whole point of retiring the standalone boolean.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetExternalDriveConnected (bool connected)
{
    m_current.prefs.externalDriveConnected = connected;

    for (SettingsMachinePort & port : m_current.machinePorts)
    {
        if (port.name == kpszDiskPortName)
        {
            port.device = connected ? kpszDiskIicDrive : "";
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasSecondDriveStore
//
//  Whether the machine keeps a second drive anywhere Settings can read it:
//  a back-panel disk port, or an enabled Disk ][ card. SecondDriveAttached
//  below reads it.
//
//  The machine's second drive is read from whichever store that machine keeps
//  it in. A //c has a back-panel disk port; everything else has a Disk ][
//  card whose second connector is the drive in question.
//
//  A card that declares NO ports has not been described rather than emptied,
//  so it reads as attached -- the two drives it has always behaved as having.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::HasSecondDriveStore() const
{
    for (const SettingsMachinePort & port : m_current.machinePorts)
    {
        if (port.name == kpszDiskPortName)
        {
            return true;
        }
    }

    for (const HardwareEntry & entry : m_current.hardware)
    {
        if (entry.kind == HardwareEntryKind::Slot && entry.enabled && entry.type == kpszDiskIiDevice)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SecondDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::SecondDriveAttached() const
{
    for (const SettingsMachinePort & port : m_current.machinePorts)
    {
        if (port.name == kpszDiskPortName)
        {
            return !port.device.empty();
        }
    }

    for (const HardwareEntry & entry : m_current.hardware)
    {
        if (entry.kind != HardwareEntryKind::Slot ||
            !entry.enabled || entry.type != kpszDiskIiDevice)
        {
            continue;
        }

        if (entry.ports.size() < kSecondDrivePortIndex + 1)
        {
            return true;
        }

        return !entry.ports[kSecondDrivePortIndex].empty();
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSecondDriveAttached
//
//  The write side of SecondDriveAttached, routed to the same store it reads.
//
//  MATERIALIZES BOTH CONNECTORS on a card that declared none. A one-element
//  port list would take the FIRST drive away as a side effect of detaching
//  the second, which is the kind of bug that looks like the model is wrong
//  rather than the config.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetSecondDriveAttached (bool attached)
{
    for (SettingsMachinePort & port : m_current.machinePorts)
    {
        if (port.name == kpszDiskPortName)
        {
            SetExternalDriveConnected (attached);
            return;
        }
    }

    for (HardwareEntry & entry : m_current.hardware)
    {
        if (entry.kind != HardwareEntryKind::Slot ||
            !entry.enabled || entry.type != kpszDiskIiDevice)
        {
            continue;
        }

        while (entry.ports.size() < kSecondDrivePortIndex + 1)
        {
            entry.ports.push_back (kpszDiskIiDrive);
        }

        entry.ports[kSecondDrivePortIndex] = attached ? kpszDiskIiDrive : "";

        // Keep the live-apply path fed: the sink pushes this on Apply and the
        // shell turns it into the same chrome relayout either machine needs.
        m_current.prefs.externalDriveConnected = attached;
        return;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMouseConnected
//
//  //c mouse-port toggle. Live UI pref: never sets RequiresReset.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetMouseConnected (bool connected)
{
    m_current.prefs.mouseConnected = connected;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChainRank
//
//  The order of a chain's kinds of drive: Apple 3.5 Drives, then UniDisks,
//  then 5.25-inch drives.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsPanelState::GetChainRank (const std::string & device)
{
    int  rank = 1;



    if (device == kpszApple35DriveDevice)
    {
        rank = 0;
    }
    else if (device == kpszDiskIicDevice)
    {
        rank = 2;
    }

    return rank;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChainDevice
//
////////////////////////////////////////////////////////////////////////////////

std::string SettingsPanelState::GetChainDevice (const JsonValue & entry)
{
    std::string  device;
    HRESULT      hr     = S_OK;



    if (entry.GetType() == JsonType::Object)
    {
        hr = entry.GetString (kpszPortDeviceKey, device);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditDiskPortChain
//
//  Applies `edit` to a copy of the disk port's chain and writes the copy
//  back. An empty chain is removed from the port.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::EditDiskPortChain (const std::function<void (std::vector<JsonValue> &)> & edit)
{
    for (SettingsMachinePort & port : m_current.machinePorts)
    {
        std::vector<JsonValue>  chain;
        size_t                  key   = port.otherKeys.size();



        if (port.name != kpszDiskPortName)
        {
            continue;
        }

        for (size_t i = 0; i < port.otherKeys.size(); i++)
        {
            const JsonValue  & value = port.otherKeys[i].second;



            if (port.otherKeys[i].first == kpszChainKey && value.GetType() == JsonType::Array)
            {
                key = i;

                for (size_t j = 0; j < value.GetArraySize(); j++)
                {
                    chain.push_back (SettingsJson::CloneJson (value.GetArrayElement (j)));
                }
            }
        }

        edit (chain);

        if (key < port.otherKeys.size() && chain.empty())
        {
            port.otherKeys.erase (port.otherKeys.begin() + (ptrdiff_t) key);
        }
        else if (key < port.otherKeys.size())
        {
            port.otherKeys[key].second = JsonValue (std::move (chain));
        }
        else if (!chain.empty())
        {
            port.otherKeys.emplace_back (kpszChainKey, JsonValue (std::move (chain)));
        }

        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDiskPortChain
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> SettingsPanelState::GetDiskPortChain() const
{
    return ReadDiskPortChain (m_current.machinePorts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadDiskPortChain
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> SettingsPanelState::ReadDiskPortChain (const std::vector<SettingsMachinePort> & ports)
{
    std::vector<std::string>  devices;



    for (const SettingsMachinePort & port : ports)
    {
        for (const auto & [key, value] : port.otherKeys)
        {
            if (port.name != kpszDiskPortName || key != kpszChainKey || value.GetType() != JsonType::Array)
            {
                continue;
            }

            for (size_t i = 0; i < value.GetArraySize(); i++)
            {
                devices.push_back (GetChainDevice (value.GetArrayElement (i)));
            }
        }
    }

    return devices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChangedDiskPort
//
////////////////////////////////////////////////////////////////////////////////

std::optional<SettingsMachinePort> SettingsPanelState::GetChangedDiskPort() const
{
    std::optional<SettingsMachinePort>  changed;
    bool                                isChained = ReadDiskPortChain (m_original.machinePorts) != ReadDiskPortChain (m_current.machinePorts);



    for (const SettingsMachinePort & port : m_current.machinePorts)
    {
        bool  isDiskPort = port.name == kpszDiskPortName;

        if (isDiskPort && (isChained || port.device != SettingsJson::GetPortDevice (m_original.machinePorts, kpszDiskPortName)))
        {
            changed = port;
        }
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDiskPortDrives
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> SettingsPanelState::GetDiskPortDrives() const
{
    std::vector<std::string>  drives = GetDiskPortChain();



    if (drives.empty() && SecondDriveAttached())
    {
        drives.push_back (kpszDiskIicDevice);
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDiskPortDrives
//
//  A lone 5.25-inch drive is recorded as the port's device, as the second
//  drive switch records it, so the two agree. Any other set is the chain.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::SetDiskPortDrives (std::vector<std::string> drives)
{
    bool  isLoneFloppy = drives.size() == 1 && drives[0] == kpszDiskIicDevice;



    EditDiskPortChain ([] (std::vector<JsonValue> & chain) { chain.clear(); });
    SetExternalDriveConnected (isLoneFloppy);

    for (size_t i = 0; !isLoneFloppy && i < drives.size(); i++)
    {
        AddDiskPortDrive (drives[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddDiskPortDrive
//
//  The drive goes after the last drive of its kind or of a kind ahead of it.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::AddDiskPortDrive (const std::string & device)
{
    EditDiskPortChain ([&device] (std::vector<JsonValue> & chain)
    {
        std::vector<std::pair<std::string, JsonValue>>  entry;
        size_t                                          at    = 0;



        while (at < chain.size() && GetChainRank (GetChainDevice (chain[at])) <= GetChainRank (device))
        {
            at++;
        }

        entry.emplace_back (kpszPortDeviceKey, JsonValue (device));
        chain.insert (chain.begin() + (ptrdiff_t) at, JsonValue (std::move (entry)));
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveDiskPortDrive
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::RemoveDiskPortDrive (const std::string & device, size_t nth)
{
    EditDiskPortChain ([&device, nth] (std::vector<JsonValue> & chain)
    {
        size_t  seen = 0;



        for (size_t i = 0; i < chain.size(); i++)
        {
            if (GetChainDevice (chain[i]) != device)
            {
                continue;
            }

            if (seen == nth)
            {
                chain.erase (chain.begin() + (ptrdiff_t) i);
                break;
            }

            seen++;
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPortRealTiming
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetPortRealTiming (size_t index, size_t port, bool isOn)
{
    HRESULT                 hr            = S_OK;
    size_t                  hardwareCount = m_current.hardware.size();
    HardwareEntry         * entry         = nullptr;
    const BlockDriveSpec  * drive         = nullptr;
    bool                    hasPort       = false;



    CBR (index < hardwareCount);

    entry   = &m_current.hardware[index];
    hasPort = port < entry->ports.size();
    CBR (hasPort);

    drive = BlockDeviceCatalog::FindDrive (entry->ports[port]);
    CBR (drive != nullptr && drive->hasRealTiming);

    entry->portRealTiming.resize (entry->ports.size(), false);
    entry->portImages.resize     (entry->ports.size());
    entry->portRealTiming[port] = isOn;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCassoFirmware
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetCassoFirmware (size_t index, bool isOn)
{
    HRESULT                hr            = S_OK;
    size_t                 hardwareCount = m_current.hardware.size();
    const BlockCardSpec  * card          = nullptr;



    CBR (index < hardwareCount);

    card = BlockDeviceCatalog::FindCard (m_current.hardware[index].type);
    CBR (card != nullptr && card->hasCassoFirmware);

    m_current.hardware[index].cassoFirmware = isOn;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStockCards
//
//  The machine's slot cards as its stock config has them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<HardwareEntry> SettingsPanelState::GetStockCards() const
{
    std::vector<HardwareEntry>  stock;
    HRESULT                     hr = SettingsJson::ExtractHardware (m_defaultJson, stock);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return stock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlotAdvice
//
////////////////////////////////////////////////////////////////////////////////

SlotAdvice SettingsPanelState::GetSlotAdvice (int slot) const
{
    int  index = SlotCards::FindSlot (m_current.hardware, slot);



    return (index >= 0) ? SlotCards::GetSlotAdvice (m_machineName, m_current.hardware[(size_t) index]) : SlotAdvice();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState::SetSlotCard
//
//  Puts `device` in `slot`; a network card gets a MAC address.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetSlotCard (int slot, const std::string & device, std::wstring & outError)
{
    HRESULT  hr = S_OK;



    hr = SlotCards::SetCard (m_current.hardware, m_machineName, slot, device, GetStockCards(), outError);
    CHR (hr);

    // A network card picked for the slot gets a MAC address.
    AssignMissingMacs (m_current.hardware);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState::AssignMissingMacs
//
//  Gives each turned-on network card without a MAC address a random one.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::AssignMissingMacs (std::vector<HardwareEntry> & hardware)
{
    for (auto & entry : hardware)
    {
        if (entry.enabled && entry.type == kpszNetworkCardDevice && !entry.network.mac.IsSet())
        {
            entry.network.mac = m_connectors.MakeRandomMac();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState::SetSlotPortImage
//
//  The image on `port` of the card in `slot`.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetSlotPortImage (int slot, size_t port, const std::string & path)
{
    HRESULT  hr    = S_OK;
    int      index = SlotCards::FindSlot (m_current.hardware, slot);



    CBREx (index >= 0, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = SetPortImage ((size_t) index, port, path);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetHardwareEnabled
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetHardwareEnabled (size_t index, bool enabled)
{
    HRESULT  hr            = S_OK;
    size_t   hardwareCount = 0;



    hardwareCount = m_current.hardware.size();
    CBR (index < hardwareCount);

    if (! enabled)
    {
        // FR-007 / FR-008: required and platform-locked entries
        // cannot be turned off. User input -- non-asserting.
        CBR (m_current.hardware[index].capability == CapabilityFlag::Optional);
    }

    m_current.hardware[index].enabled = enabled;

    // A network card turned on with no MAC address gets one, as a card
    // comes with an address on its label.
    if (enabled
        && m_current.hardware[index].type == kpszNetworkCardDevice
        && !m_current.hardware[index].network.mac.IsSet())
    {
        m_current.hardware[index].network.mac = m_connectors.MakeRandomMac();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasBuiltInSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::HasBuiltInSerialPorts() const
{
    return GetSerialPortCount() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSerialAttachment
//
//  A connector the machine does not have reads as nothing attached. For a
//  Super Serial Card, `slot` is the card's slot.
//
////////////////////////////////////////////////////////////////////////////////

SerialAttachmentChoice SettingsPanelState::GetSerialAttachment (SerialPortId port, int slot) const
{
    SerialAttachmentChoice        choice;
    int                           index   = (port == SerialPortId::Card) ? FindSerialCard (slot) : -1;
    const SettingsMachinePort   * builtIn = nullptr;



    if (port == SerialPortId::Card && index >= 0)
    {
        const HardwareEntry &  entry = m_current.hardware[static_cast<size_t> (index)];

        choice.device = entry.ports.empty() ? std::string() : entry.ports.front();
        choice.path   = entry.portPath;
    }
    else if (port != SerialPortId::Card)
    {
        builtIn = FindMachinePort (m_current.machinePorts, GetSerialPortName (m_current.machinePorts, (port == SerialPortId::Port1) ? 1 : 2));

        if (builtIn != nullptr)
        {
            choice.device = builtIn->device;
            choice.path   = builtIn->path;
        }
    }

    return choice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialAttachment
//
//  The device goes through SettingsConnectors, which sets a Super Serial
//  Card's mode for the ImageWriter II; a built-in port's file is staged here.
//  For a card, `slot` is the card's slot.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetSerialAttachment (
    SerialPortId                    port,
    const SerialAttachmentChoice  & choice,
    int                             slot)
{
    HRESULT                hr      = S_OK;
    int                    number  = (port == SerialPortId::Port1) ? 1 : 2;
    SettingsMachinePort  * builtIn = nullptr;



    if (port == SerialPortId::Card)
    {
        hr = SetSerialCardAttachment (slot, choice.device, choice.path);
        CHR (hr);
    }
    else
    {
        for (SettingsMachinePort & each : m_current.machinePorts)
        {
            builtIn = (each.name == GetSerialPortName (m_current.machinePorts, number)) ? &each : builtIn;
        }

        CBR (builtIn != nullptr);

        SetSerialPortDevice (number, choice.device);

        builtIn->path = choice.path;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindMachinePort
//
////////////////////////////////////////////////////////////////////////////////

const SettingsMachinePort * SettingsPanelState::FindMachinePort (
    const std::vector<SettingsMachinePort>  & ports,
    const std::string                       & name)
{
    auto  found = std::find_if (ports.begin(), ports.end(), [&name] (const SettingsMachinePort & port) { return port.name == name; });



    return (found != ports.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshMergedJson
//
//  Replaces the document BuildJson roots the save on. The caller re-reads it
//  from the store just before applying, so a key written behind this modeless
//  sheet's back -- the per-machine input mapping, a //c case switch, a disk
//  mounted while it was open -- is carried forward as it stands on disk rather
//  than as it stood when the sheet opened.
//
//  The staged edits live in m_current and the baselines in m_original, so
//  re-pointing this changes what the save carries forward, not what the sheet
//  believes the user chose.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsPanelState::RefreshMergedJson (const JsonValue & mergedJson)
{
    std::vector<SettingsMachinePort>  ports;
    std::vector<HardwareEntry>        hardware;
    JsonValue                         augmented;
    HRESULT                           hr        = S_OK;



    m_mergedJson = SettingsJson::CloneJson (mergedJson);

    // The second drive is taken from disk too. No page edits it -- it is
    // connected from the Storage menu and the drives' right-click menus,
    // which save it the moment it changes -- so the copy read when the sheet
    // opened is the stale one, and BuildJson writes it out on OK. The serial
    // ports ARE edited here, on the Ports page, so a staged change to one
    // is put back on top of the list read from disk.
    hr = SettingsJson::ExtractMachinePorts (mergedJson, ports);

    if (SUCCEEDED (hr))
    {
        static constexpr SerialPortId                               kPorts[] = { SerialPortId::Port1, SerialPortId::Port2 };
        std::array<SerialAttachmentChoice, std::size (kPorts)>      staged;
        std::array<bool, std::size (kPorts)>                        changed  = {};
        std::array<std::string, std::size (kpszJoystickPortNames)>  joysticks;
        std::array<bool, std::size (kpszJoystickPortNames)>         isJoystickChanged = {};

        for (size_t i = 0; i < std::size (kpszJoystickPortNames); i++)
        {
            joysticks[i]         = GetJoystickPortDevice ((int) i);
            isJoystickChanged[i] = joysticks[i] != SettingsJson::GetPortDevice (m_original.machinePorts, kpszJoystickPortNames[i]);
        }

        for (size_t i = 0; i < std::size (kPorts); i++)
        {
            const SettingsMachinePort  * original = FindMachinePort (m_original.machinePorts, GetSerialPortName (m_original.machinePorts, (int) i + 1));

            staged[i]  = GetSerialAttachment (kPorts[i]);
            changed[i] = original != nullptr
                      && (staged[i].device != original->device
                       || staged[i].path   != original->path);
        }

        std::optional<SettingsMachinePort>  stagedDiskPort = GetChangedDiskPort();

        m_current.machinePorts  = ports;
        m_original.machinePorts = ports;

        for (size_t i = 0; i < std::size (kPorts); i++)
        {
            if (changed[i])
            {
                HRESULT  hrSet = SetSerialAttachment (kPorts[i], staged[i]);

                IGNORE_RETURN_VALUE (hrSet, S_OK);
            }
        }

        for (size_t i = 0; i < std::size (kpszJoystickPortNames); i++)
        {
            if (isJoystickChanged[i])
            {
                SetJoystickPortDevice ((int) i, joysticks[i]);
            }
        }

        // The Disk port page edits the disk port, so its staged drives are
        // put back too.
        for (SettingsMachinePort & port : m_current.machinePorts)
        {
            if (stagedDiskPort.has_value() && port.name == kpszDiskPortName)
            {
                port = *stagedDiskPort;
            }
        }
    }

    augmented = SettingsJson::CloneJson (mergedJson);
    SettingsJson::AddDefinedDevices (m_machineName, augmented);
    hr = SettingsJson::ExtractHardware (augmented, hardware);

    // A card's connectors are taken from disk too, unless a page in this sheet
    // changed them: the Super Serial Card's connector is chosen on its page,
    // and the copy on disk is the one the user just replaced.
    for (size_t i = 0; SUCCEEDED (hr) && i < hardware.size() && i < m_current.hardware.size(); i++)
    {
        HardwareEntry &  current   = m_current.hardware[i];
        HardwareEntry &  original  = m_original.hardware[i];
        bool             sameCard  = hardware[i].type == current.type && hardware[i].slot == current.slot;
        bool             unchanged = current.ports == original.ports && current.portPath == original.portPath;

        if (sameCard && unchanged)
        {
            current.ports     = hardware[i].ports;
            current.portPath  = hardware[i].portPath;
            original.ports    = hardware[i].ports;
            original.portPath = hardware[i].portPath;
        }
    }

    // The recorder likewise: connected from the Storage menu, never a page.
    {
        SettingsUiPrefs  fresh;

        hr = SettingsJson::ExtractUiPrefs (mergedJson, fresh);

        if (SUCCEEDED (hr))
        {
            m_current.prefs.tapeRecorderConnected  = fresh.tapeRecorderConnected;
            m_original.prefs.tapeRecorderConnected = fresh.tapeRecorderConnected;

            // The desk's interlace switch is saved as it is clicked.
            FollowTextInterlace (fresh.textInterlace.value_or (false));

            // The status bar saves this one as it is picked.
            FollowApple2Emulation (fresh.apple2Emulation);
        }
    }

    if (HasSecondDriveStore())
    {
        m_current.prefs.externalDriveConnected  = SecondDriveAttached();
        m_original.prefs.externalDriveConnected = m_current.prefs.externalDriveConnected;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState::FollowTextInterlace
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::FollowTextInterlace (bool isOn)
{
    bool  isChanged = IsTextInterlaceAvailable()
                   && m_current.prefs.textInterlace == m_original.prefs.textInterlace
                   && m_current.prefs.textInterlace != isOn;



    if (isChanged)
    {
        m_current.prefs.textInterlace  = isOn;
        m_original.prefs.textInterlace = isOn;
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState::FollowApple2Emulation
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsPanelState::FollowApple2Emulation (Apple2EmulationLanguage language)
{
    bool  isChanged = m_current.prefs.apple2Emulation == m_original.prefs.apple2Emulation
                   && m_current.prefs.apple2Emulation != language;



    if (isChanged)
    {
        m_current.prefs.apple2Emulation  = language;
        m_original.prefs.apple2Emulation = language;
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apply
//
//  Pushes the live-applicable diffs through `sink` and emits the
//  updated machine JSON ready for `UserConfigStore::SaveDelta`.
//  Always emits `outCurrentJson` (even when nothing changed) so
//  callers can drop the result straight into SaveDelta.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::Apply (
    ISettingsApplySink & sink,
    JsonValue          & outCurrentJson) const
{
    HRESULT  hr      = S_OK;
    int      i       = 0;
    int      network = -1;



    // Live-effect fields (FR-011 -- always pushed; cheap, idempotent).
    sink.ApplySpeedMode   (m_current.prefs.speedMode);
    sink.ApplyColorMode   (m_current.prefs.colorMode);
    sink.ApplyFloppySound (m_current.prefs.floppySoundEnabled);
    sink.ApplyMechanism   (m_current.prefs.floppyMechanism);
    sink.ApplyFastTapeLoading   (m_current.prefs.fastTapeLoading);
    sink.ApplyFastFloppyLoading (m_current.prefs.fastFloppyLoading);
    sink.ApplyTapeVolume        (m_current.prefs.tapeVolume);
    sink.ApplyTapeAutoStop      (m_current.prefs.tapeAutoStop);
    sink.ApplyTapeIdleStop      (m_current.prefs.tapeIdleStop);
    sink.ApplyTapeEightBit      (m_current.prefs.tapeEightBit);
    sink.ApplyDriveVolumes (m_current.prefs.driveMotorVolume,
                            m_current.prefs.driveHeadVolume,
                            m_current.prefs.driveDoorVolume);
    sink.ApplyDrivePan     (m_current.prefs.driveOnePan,
                            m_current.prefs.driveTwoPan);
    for (i = 0; i < 2; ++i)
    {
        sink.ApplyWriteProtect (i, m_current.prefs.writeProtect[i]);
    }

    sink.ApplyExternalDriveConnected (m_current.prefs.externalDriveConnected);
    sink.ApplyMouseConnected (m_current.prefs.mouseConnected);

    if (m_current.prefs.textInterlace.has_value())
    {
        sink.ApplyTextInterlace (*m_current.prefs.textInterlace);
    }

    sink.ApplyProFilePlacement (m_current.prefs.proFilePlacement);

    // A connector is reconnected only when its device changed, since
    // reconnecting drops whatever is connected to it. A reset rebuilds them
    // all from the saved configuration instead.
    if (!RequiresReset())
    {
        m_connectors.ApplyConnectors (sink);
    }

    // A Super Serial Card's switches take effect without a reset: they are
    // register reads. In the past a change to them discards history, so each
    // card's are applied only when one changed.
    for (size_t index = 0; index < m_current.hardware.size() && index < m_original.hardware.size(); index++)
    {
        const HardwareEntry &  card         = m_current.hardware[index];
        const HardwareEntry &  before       = m_original.hardware[index];
        bool                   isSerialCard = card.kind == HardwareEntryKind::Slot && card.enabled && card.type == kpszSuperSerialCardDevice;
        bool                   isChanged    = card.switchesSw1 != before.switchesSw1 || card.switchesSw2 != before.switchesSw2;

        if (isSerialCard && isChanged && !card.switchesSw1.empty())
        {
            sink.ApplySerialCardSwitches (card.slot, card.switchesSw1, card.switchesSw2);
        }
    }

    // The Uthernet II's LAN access and port forwards apply to the running
    // card. Turning the card on or off takes the reset below.
    network = m_connectors.FindNetworkCard();

    if (network >= 0 && !RequiresReset()
        && m_current.hardware[(size_t) network].enabled
        && !(m_original.hardware[(size_t) network].network == m_current.hardware[(size_t) network].network))
    {
        sink.ApplyNetworkCard (m_current.hardware[(size_t) network].network);
    }

    // FR-010: any hardware enable diff requires the caller to confirm
    // and the machine to be reset. Queue the reset request; the
    // production sink (EmulatorShell) gates it behind a modal confirm.
    if (RequiresReset())
    {
        sink.QueueMachineReset();
    }

    outCurrentJson = SettingsJson::BuildJson (m_mergedJson, m_current.hardware, m_current.prefs,
                                m_current.machinePorts);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMachinePortImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::SetMachinePortImage (const std::string & name, const std::string & path)
{
    HRESULT  hr = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);



    for (SettingsMachinePort & port : m_current.machinePorts)
    {
        if (port.name != name)
        {
            continue;
        }

        std::erase_if (port.otherKeys, [] (const std::pair<std::string, JsonValue> & key) { return key.first == kpszPortImageKey; });
        port.otherKeys.emplace_back (kpszPortImageKey, JsonValue (path));
        hr = S_OK;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditSaved
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsPanelState::EditSaved (UserConfigStore & store, IFileSystem & fs, const std::string & machineName, const JsonValue & defaultJson,
                                       const std::function<HRESULT (SettingsPanelState & state)> & edit)
{
    HRESULT             hr = S_OK;
    JsonValue           mergedJson;
    JsonValue           savedJson;
    SettingsPanelState  state;



    hr = store.Load (machineName, defaultJson, fs, mergedJson);
    CHR (hr);

    hr = state.LoadFromMachine (machineName, defaultJson, mergedJson);
    CHR (hr);

    hr = edit (state);
    CHR (hr);

    savedJson = state.BuildCurrentJson();

    hr = store.SaveDelta (machineName, savedJson, defaultJson, fs);
    CHR (hr);

Error:
    return hr;
}
