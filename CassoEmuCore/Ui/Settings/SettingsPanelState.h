#pragma once

#include "Pch.h"

#include "Ui/Settings/SlotCards.h"
#include "Config/NetworkCardSettings.h"
#include "Controllers/ControllerTypes.h"
#include "Core/DeviceDisplayNames.h"
#include "Core/JsonValue.h"
#include "Core/MachineConfig.h"
#include "Machines/Apple2/Common/SscSwitches.h"
#include "Ui/Settings/SettingsConnectors.h"
#include "Ui/Settings/SerialAttachmentChoice.h"

class IFileSystem;
class UserConfigStore;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState
//
//  / — pure-logic transient snapshot backing the
//  Machine configuration window. Holds two parallel copies of every
//  user-mutable setting:
//
//      * `original`  -- the values as merged from the embedded default
//        plus unified user preferences at the moment `LoadFromMachine`
//        was called. Never mutated by the panel.
//      * `current`   -- the values the user is editing live in the
//        panel. Mutated by every checkbox / dropdown / slider event.
//
//  Apply diffs `current` against the default to build a new
//  `currentJson` suitable for `UserConfigStore::SaveDelta`, then
//  pushes the live-applicable fields through `ISettingsApplySink`.
//
//  Per-machine UI preferences (speed mode, color mode, write mode,
//  floppy sound, mechanism, per-drive write protect) are persisted under the
//  reserved JSON key `$cassoUiPrefs` so they round-trip the same
//  upgrade/migration path as the rest of the machine config without
//  expanding the typed `MachineConfig` schema.
//
//  Hardware enable/disable is encoded as a per-entry boolean `enabled`
//  field on the matching `internalDevices[]` / `slots[]` object.
//  Capability-flag enforcement (FR-006/007/008) is performed inside
//  `SetHardwareEnabled` -- attempts to disable a `required` or
//  `platform-locked` entry return `E_INVALIDARG` and leave the
//  snapshot untouched.
//
//  No I/O. No Win32. This is the pure-logic seam exercised
//  by `SettingsPanelStateTests` and `HardwareTreeTests`.
//
////////////////////////////////////////////////////////////////////////////////

enum class SettingsSpeedMode
{
    Authentic = 0,
    Double    = 1,
    Maximum   = 2,
};


enum class SettingsColorMode
{
    Color     = 0,
    Green     = 1,
    Amber     = 2,
    White     = 3,
};


enum class SettingsWriteMode
{
    BufferAndFlush = 0,
    CopyOnWrite    = 1,
};


// Where the desk scene draws the Apple ///'s ProFile.
enum class SettingsProFilePlacement
{
    OnComputer = 0,
    Side       = 1,
    Hidden     = 2,
};


struct SettingsUiPrefs
{
    SettingsSpeedMode  speedMode             = SettingsSpeedMode::Authentic;
    SettingsColorMode  colorMode             = SettingsColorMode::Color;
    SettingsWriteMode  writeMode             = SettingsWriteMode::BufferAndFlush;
    bool               floppySoundEnabled    = true;
    std::string        floppyMechanism       = "shugart";   // "shugart" | "alps"
    bool               fastTapeLoading       = true;        // tape loads run at Maximum speed
    bool               fastFloppyLoading     = true;        // floppy loads run at Maximum speed
    float              tapeVolume            = kDefaultTapeVolume;   // the tape heard when loading at real speed
    bool               tapeAutoStop          = true;        // the deck stops at the end of the tape
    bool               tapeIdleStop          = true;        // playback stops once the computer stops reading
    bool               tapeEightBit          = false;       // new blank tapes are 8-bit WAVs rather than 16-bit
    bool               tapeRecorderConnected = false;       // the cassette recorder is plugged in (Storage menu)
    bool               writeProtect[2]       = { false, false };
    // //c only: whether the optional external 5.25" drive is plugged into
    // the disk port. Reveals/hides the second drive-mount widget. Defaults
    // to not-connected -- a bare //c ships with just its internal drive.
    bool               externalDriveConnected = false;
    // //c only: whether the mouse peripheral is plugged into the DB-9 port
    // Defaults to CONNECTED (confirmed 2026-07-09): a connected-
    // but-unused mouse has no UI footprint (firmware-live gate), so
    // MousePaint works zero-config.
    bool               mouseConnected         = true;
    // ][ and ][+ only: whether slot 0 has a Language Card, which takes the
    // machine from 48K to 64K. Saved as the machine document's top-level
    // "languageCard", which the machine config reads.
    bool               languageCard           = false;
    // A machine with banked memory only: its memory size ("128K", "256K")
    // and the external drives on its drive port, saved as the machine
    // document's top-level "memory" and "externalDrives". The memory is
    // empty on every other machine.
    std::string               memory;
    int                       externalDrives   = 0;
    // The language the machine starts in when it is turned on in Apple II
    // emulation, saved as the document's top-level "apple2Emulation".
    Apple2EmulationLanguage   apple2Emulation  = Apple2EmulationLanguage::None;
    SettingsProFilePlacement  proFilePlacement = SettingsProFilePlacement::OnComputer;
    // //e family only: whether the no-slot clock is under the internal ROM.
    // Saved as the machine document's top-level "noSlotClock".
    bool                      noSlotClock      = true;

    // //c and //c Plus only: the size of the built-in memory expansion, 0 for
    // none. Saved as the machine document's top-level "memoryExpansionKB".
    int                memoryExpansionKB      = 0;

    // //c only: the Z-RAM board, by ZRam::Model's number with 0 for none, and
    // its size. Saved as the machine document's top-level "zramModel" and
    // "zramKB".
    int                zramModel              = 0;
    int                zramKB                 = 0;

    // //e family only: the card in the auxiliary slot, empty for Apple's
    // extended 80-column card, and a RamWorks's size, 0 for any other card.
    // Saved as the machine document's top-level "auxCard" and "auxMemoryKB".
    std::string        auxCard;
    int                auxMemoryKB            = 0;

    // Saved as the machine document's top-level "accelerator".
    bool                      accelerator      = true;

    // Apple /// Plus only: the text interlace switch, the pref the switch
    // on the desk's machine sets. Empty on every other machine.
    std::optional<bool>       textInterlace;
    // Drive-audio component gains (0..1). Defaults mirror the
    // DriveAudioMixer / Disk2AudioSource sound-mix defaults.
    static constexpr float kDefaultDriveMotorVolume = 0.90f;
    static constexpr float kDefaultTapeVolume       = 1.0f;
    static constexpr float kDefaultDriveHeadVolume  = 1.00f;
    static constexpr float kDefaultDriveDoorVolume  = 1.00f;
    // Per-drive stereo pan in [-1, +1] (-1 = hard left, +1 = hard
    // right). Drive 1 sits left-of-center, Drive 2 right-of-center,
    // mirroring DriveAudioMixer::kDefaultDriveOnePan / ...TwoPan.
    static constexpr float  kDefaultDriveOnePan = -0.5f;
    static constexpr float  kDefaultDriveTwoPan = +0.5f;
    float                   driveMotorVolume    = kDefaultDriveMotorVolume;
    float                   driveHeadVolume     = kDefaultDriveHeadVolume;
    float                   driveDoorVolume     = kDefaultDriveDoorVolume;
    float                   driveOnePan         = kDefaultDriveOnePan;
    float                   driveTwoPan         = kDefaultDriveTwoPan;
    // Last-mounted disk paths per drive, stored as exe-relative when
    // possible (PathResolver::MakeExeRelativePath). Empty = no
    // remembered disk. Replaces the per-machine HKCU\...\Disk{1,2}
    // registry values that DiskSettings used to own.
    std::string        diskPath[2];
};


enum class HardwareEntryKind
{
    InternalDevice,
    Slot,
};


struct HardwareEntry
{
    HardwareEntryKind  kind         = HardwareEntryKind::InternalDevice;
    int                jsonIndex    = -1;             // index within internalDevices[] / slots[]
    int                slot         = 0;              // 0 for internal devices
    std::string        displayName;                   // e.g. "apple2e-family-keyboard" or "Slot 6: disk-ii"
    std::string        type;                          // raw "type" / "device" string
    CapabilityFlag     capability   = CapabilityFlag::Optional;
    std::string        lockReason;                    // only meaningful for PlatformLocked
    bool               enabled      = true;

    // What is attached to this CARD's connectors, in port order; empty for a
    // card that declares none. Empty means "not described", NOT "nothing
    // attached" -- BuildJson leaves the key alone in that case so a card that
    // never had ports does not acquire an empty list by being looked at.
    std::vector<std::string>  ports;

    // A hard disk's or 3.5-inch drive's image and real timing switch, by
    // port, beside `ports`; written as the port's object form when either is
    // set, so saving the tab keeps a card's images.
    std::vector<std::string>  portImages;
    std::vector<bool>         portRealTiming;

    // The card's slot ROM and firmware files, as the slot's `rom` and
    // `firmware` keys give them. They are written for a card put in a slot.
    std::string  rom;
    std::string  firmware;

    // A hard disk card runs Casso's block firmware in place of Apple's ROM.
    bool  cassoFirmware = false;

    // A Super Serial Card's DIP switches as "on off ..." text, and the host
    // file its first connector's attachment uses. Empty for every other card,
    // and BuildJson does not write the slot's keys while they are empty.
    std::string  switchesSw1;
    std::string  switchesSw2;
    std::string  portPath;

    // A Super Serial Card's SW1 bank as it was before the ImageWriter II's
    // connection set the card to printer mode; empty when the mode was not
    // changed for the printer.
    std::string  switchesSw1BeforePrinter;

    // The network card's settings; defaults for every other device.
    NetworkCardSettings  network;

    // A memory expansion card's size; 0 for every other device.
    int  memoryKB = 0;
};


//
//  One of the MACHINE's own connectors -- the //c's back panel, as opposed to
//  a card's connectors, which ride along on their slot's HardwareEntry.
//
//  The whole list is staged even though only the disk port is editable today,
//  because a user array replaces the default's wholesale: writing back only
//  the port that was touched would leave the //c with a disk port and no
//  serial or joystick ports at all.
//
struct SettingsMachinePort
{
    std::string  name;      // "disk", "serial1", "joystick"
    std::string  device;    // what is attached; empty for an unoccupied port
    std::string  path;      // a serial port's host file

    // The port object's other keys, such as a disk port's `chain`, written
    // back as they were read.
    std::vector<std::pair<std::string, JsonValue>>  otherKeys;
};


struct SettingsMemoryRegion
{
    std::string  name;          // "Main RAM", "Aux RAM", "System ROM" ...
    std::string  size;           // "48K" / "16K"
    std::string  addressRange;   // "$0000-$BFFF"
};


struct SettingsMachineInfo
{
    std::string                          name;
    std::string                          cpu;
    std::string                          cpuManufacturer;
    uint32_t                             clockSpeed    = 0;
    uint32_t                             cpuClockSpeed = 0;   // the CPU's clock when an accelerator runs it faster than the machine; 0 when it doesn't
    std::string                          ramSummary;    // "128K RAM" total, ROM excluded
    int                                  ramKB         = 0;   // the same total
    std::string                          mainRamSummary;   // "64K RAM", the total without auxiliary memory
    int                                  mainRamKB     = 0;
    std::vector<SettingsMemoryRegion>    memoryRegions;
    size_t                               devices       = 0;
    // True for machines whose second drive is an optional add-on rather than
    // fixed hardware (the //c external disk port). Drives the Hardware tab's
    // "External drive" Connected/Not-connected toggle. Detected from a banked
    // system ROM (romBankSize != 0), the //c's defining trait.
    bool                                 supportsExternalDrive = false;
    // Annunciator outputs on the game socket, so the Controllers page offers
    // the Joyport. False on the //c.
    bool                                 supportsGamePortAdapter = false;
    // The most Apple 3.5 Drives and 5.25-inch drives the disk port takes.
    int                                  diskPortApple35         = 0;
    int                                  diskPortFloppies        = 0;
    // A machine with banked memory: the memory sizes it takes and the most
    // external drives on its drive port. Empty and 0 on every other machine.
    std::vector<std::string>             memoryOptions;
    int                                  maxExternalDrives       = 0;
    // The slots the Slots tab lists: 0 to 7, or 1 to 4 on the Apple ///.
    int                                  firstSlot               = 0;
    int                                  lastSlot                = 7;


    uint32_t  GetCpuClockHz () const { return (cpuClockSpeed != 0) ? cpuClockSpeed : clockSpeed; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ISettingsApplySink
//
//  Plumbing seam for `SettingsPanelState::Apply`. Production wires
//  this to `EmulatorShell` (live-effect mutators + reset queue);
//  tests supply a recording mock.
//
////////////////////////////////////////////////////////////////////////////////

class ISettingsApplySink
{
public:
    virtual ~ISettingsApplySink() = default;

    virtual void  ApplySpeedMode              (SettingsSpeedMode mode)        = 0;
    virtual void  ApplyColorMode              (SettingsColorMode mode)        = 0;
    virtual void  ApplyFloppySound            (bool enabled)                  = 0;
    virtual void  ApplyMechanism              (const std::string & mechanism) = 0;
    virtual void  ApplyFastTapeLoading        (bool enabled)                 = 0;
    virtual void  ApplyFastFloppyLoading      (bool enabled)                 = 0;
    virtual void  ApplyTapeVolume             (float gain)                    = 0;
    virtual void  ApplyTapeAutoStop           (bool enabled)                  = 0;
    virtual void  ApplyTapeIdleStop           (bool enabled)                  = 0;
    virtual void  ApplyTapeEightBit           (bool enabled)                  = 0;
    virtual void  ApplyDriveVolumes           (float motor, float head, float door) = 0;
    virtual void  ApplyDrivePan               (float driveOnePan, float driveTwoPan) = 0;
    virtual void  ApplyWriteProtect           (int drive, bool wp)            = 0;
    virtual void  ApplyExternalDriveConnected (bool connected)        = 0;
    virtual void  ApplyMouseConnected         (bool connected)        = 0;
    virtual void  ApplyTextInterlace          (bool isOn)             = 0;
    virtual void  ApplyProFilePlacement       (SettingsProFilePlacement placement) = 0;
    virtual void  ApplySerialPortDevice       (int port, const std::string & device, const std::string & path) = 0;
    virtual void  ApplyParallelPrinter        (int slot, bool attached)       = 0;
    virtual void  ApplySerialCardSwitches     (int slot, const std::string & sw1, const std::string & sw2) = 0;
    virtual void  ApplyNetworkCard            (const NetworkCardSettings & settings) = 0;
    virtual void  QueueMachineReset           ()                              = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelState
//
//  Machine configuration's model: the machine's settings as loaded, as currently
//  staged, and the questions the pages ask about the difference.
//
//  Two copies are held -- baseline and current -- which is what makes Cancel
//  possible at all. Edits apply live to the running emulator, so reverting
//  means restoring the baseline rather than simply discarding a pending edit;
//  without a saved copy there would be nothing to restore.
//
//  IsDirty and RequiresReset are separate questions. Dirty indicates whether
//  anything needs saving; RequiresReset is narrower -- only a hardware ENABLE
//  change requires a machine rebuild -- and it relabels OK to warn about the
//  power cycle.
//
//  HasStorageSettings drives the sheet's dynamic Storage tab (#84): the tab
//  has the disk drive settings and the cassette tape settings, so either a
//  Disk ][ controller or a cassette port is enough. HasDiskIIController's
//  banked-ROM special case is easy to mistake for a hack. The //c's drive is a
//  built-in IWM rather than a config slot, so it never appears in the hardware
//  list; a banked system ROM is the //c's defining trait and the same signal
//  that creates that IWM, so it counts as a controller here. Without it the
//  //c would wrongly lose its Disk tab.
//
//  It answers from the STAGED hardware, not the running machine, so the tab
//  appears and disappears as the user toggles a controller rather than after a
//  power cycle.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsPanelState
{
public:

    struct Snapshot
    {
        SettingsUiPrefs                   prefs;
        std::vector<HardwareEntry>        hardware;
        std::vector<SettingsMachinePort>  machinePorts;
    };

    // One machine's settings as loaded and as edited, so the sheet can set a
    // machine aside and bring it back with its edits.
    struct Stage
    {
        std::string          machineName;
        SettingsMachineInfo  machineInfo;
        JsonValue            defaultJson;
        JsonValue            mergedJson;
        Snapshot             original;
        Snapshot             current;
    };

    SettingsPanelState ();

    Stage   ExportStage     () const;
    void    ImportStage     (const Stage & stage);

    HRESULT LoadFromMachine (const std::string & machineName,
                             const JsonValue   & defaultJson,
                             const JsonValue   & mergedJson);
    void    Cancel          ();

    // Re-points the document the save is rooted on. The sheet is modeless, so
    // the machine's prefs can change on disk while it is open -- the input
    // mapping and the //c case switches are written the moment the user touches
    // them -- and BuildJson carries forward every $cassoUiPrefs key its pages do
    // not write. Carried from the snapshot taken when the sheet opened, those
    // changes are reverted on OK.
    void    RefreshMergedJson (const JsonValue & mergedJson);

    // Loads the machine's saved settings over its default document, applies
    // `edit` and saves them, through the same document Settings writes.
    static HRESULT  EditSaved (UserConfigStore & store, IFileSystem & fs, const std::string & machineName, const JsonValue & defaultJson,
                               const std::function<HRESULT (SettingsPanelState & state)> & edit);

    // The machine document as it would be saved now, for a caller that
    // changes a setting without a sheet -- the Storage menu's second drive.
    void       SetTapeRecorderConnected (bool connected) { m_current.prefs.tapeRecorderConnected = connected; }

    // Slot 0's Language Card, on a machine that can be without one.
    void       SetLanguageCard          (bool present) { m_current.prefs.languageCard = present; }
    bool       IsLanguageCardRemovable  () const;

    // The no-slot clock, on a machine that has the //e family's MMU. A change
    // takes effect after a restart.
    void       SetNoSlotClock           (bool present) { m_current.prefs.noSlotClock = present; }
    bool       IsNoSlotClockAvailable   () const;
    // The //c's built-in memory expansion. A change takes effect after a
    // restart.
    void       SetMemoryExpansionKB     (int memoryKB) { m_current.prefs.memoryExpansionKB = memoryKB; }
    bool       IsMemoryExpansionAvailable () const { return m_machineName == "Apple2c" || m_machineName == "Apple2cPlus"; }
    // The Applied Engineering Z-RAM, which only a //c has the sockets for. A
    // board uses the memory expansion's space, so selecting one sets the
    // expansion to none. memoryKB is changed to a size the board was sold in.
    void       SetZRam                  (int model, int memoryKB);
    bool       IsZRamAvailable          () const { return m_machineName == "Apple2c"; }
    // The //e's auxiliary slot: a card's device type, or empty for Apple's
    // extended 80-column card. A RamWorks starts at its default size. A change
    // takes effect after a restart.
    void       SetAuxCard               (const std::string & device);
    void       SetAuxMemoryKB           (int memoryKB);
    // "128K RAM", "640K RAM" with a Z-RAM, or "64K RAM + 3 MB RamWorks card in the auxiliary slot
    // (3,136K total)". The first 64K of a RamWorks is the auxiliary memory.
    std::wstring  GetRamSummary         () const;
    bool       IsAuxSlotAvailable       () const { return m_machineName == "Apple2e" || m_machineName == "Apple2eEnhanced"; }
    void       SetAccelerator           (bool isOn) { m_current.prefs.accelerator = isOn; }
    bool       IsAcceleratorAvailable   () const { return m_machineName == "Apple2cPlus"; }

    // The Apple /// Plus's text interlace switch. A change takes effect on OK,
    // with no reset. FollowTextInterlace takes a position the desk's switch set,
    // unless the checkbox was changed, and returns whether the value is new.
    void       SetTextInterlace         (bool isOn) { m_current.prefs.textInterlace = isOn; }
    bool       IsTextInterlaceAvailable () const { return m_current.prefs.textInterlace.has_value(); }
    bool       FollowTextInterlace      (bool isOn);
    JsonValue  BuildCurrentJson         () const;

    // A machine with banked memory, the Apple ///: its memory size, its
    // external drives and where its ProFile is drawn. The memory and drives
    // take a machine reset to apply.
    bool       HasMemoryChoice          () const { return !m_machineInfo.memoryOptions.empty(); }
    HRESULT    SetMemory                (const std::string & memory);
    HRESULT    SetExternalDrives        (int count);
    void       SetApple2Emulation       (Apple2EmulationLanguage language) { m_current.prefs.apple2Emulation = language; }

    // Takes the setting the status bar saved while the sheet is open, unless
    // the sheet has an unsaved change to it. True when the value changed.
    bool       FollowApple2Emulation    (Apple2EmulationLanguage language);
    void       SetProFilePlacement      (SettingsProFilePlacement placement) { m_current.prefs.proFilePlacement = placement; }
    bool       HasProFileCard           () const;

    bool IsDirty       () const;
    bool RequiresReset () const;          // a hardware enable or a serial attachment changed

    // Live (current) accessors / mutators

    const std::string                 & GetMachineName () const { return m_machineName; }
    const SettingsMachineInfo         & GetMachineInfo () const { return m_machineInfo; }
    const SettingsUiPrefs             & GetPrefs       () const { return m_current.prefs; }
    const std::vector<HardwareEntry>  & GetHardware    () const { return m_current.hardware; }
    const JsonValue                   & GetDefaultJson () const { return m_defaultJson; }

    // True when the (staged) hardware config includes an enabled Disk ][
    // controller (a slot whose device is "disk-ii"). Drives the Storage
    // tab's disk drive settings (#84): no enabled controller -> no settings.
    // The //c's drive is a BUILT-IN IWM, not a config slot, so it never
    // appears in the hardware list — a banked system ROM (the //c's
    // defining trait, the same signal that creates the IWM) counts as a
    // controller here, or the //c would wrongly lose its disk settings.
    bool HasDiskIIController () const
    {
        if (m_machineInfo.supportsExternalDrive)   // banked ROM -> built-in IWM
        {
            return true;
        }

        for (const HardwareEntry & e : m_current.hardware)
        {
            if (e.type == "disk-ii" && e.enabled) { return true; }
        }

        return false;
    }

    // The //c has built-in ports in place of slots, so a banked system ROM
    // means there are none.
    bool HasSlots           () const { return !m_machineInfo.supportsExternalDrive; }

    // The cassette port is an internal device, and the //c doesn't have one.
    bool HasCassettePort    () const;
    bool HasStorageSettings () const { return HasDiskIIController() || HasCassettePort(); }

    void  SetSpeedMode              (SettingsSpeedMode mode);
    void  SetColorMode              (SettingsColorMode mode);
    void  SetWriteMode              (SettingsWriteMode mode);
    void  SetFloppySound            (bool enabled);
    void  SetMechanism              (const std::string & mechanism);
    void  SetFastTapeLoading        (bool enabled);
    void  SetFastFloppyLoading      (bool enabled);
    void  SetTapeVolume             (float gain);
    void  SetTapeAutoStop           (bool enabled);
    void  SetTapeIdleStop           (bool enabled);
    void  SetTapeEightBit           (bool enabled);
    void  SetDriveMotorVolume       (float gain);
    void  SetDriveHeadVolume        (float gain);
    void  SetDriveDoorVolume        (float gain);
    void  SetDriveOnePan            (float pan);
    void  SetDriveTwoPan            (float pan);
    void  SetWriteProtect           (int drive, bool wp);
    void  SetExternalDriveConnected (bool connected);

    // The machine's SECOND DRIVE, wherever that machine keeps it: the //c's
    // back-panel disk port, or the Disk ][ card's second connector. One
    // question, two stores, because the hardware really is different -- the
    // //c's is an external unit on a cable and the //e's is a drive on the
    // card's other plug.
    bool  HasSecondDriveStore    () const;
    bool  SecondDriveAttached    () const;
    void  SetSecondDriveAttached (bool attached);
    void  SetMouseConnected      (bool connected);

    // The drives on the back-panel disk port's chain, each one's device in
    // chain order. A drive added goes where the firmware looks for its kind:
    // Apple 3.5 Drives first, UniDisks next, 5.25-inch drives last. `nth`
    // counts the drives of that device, from 0.
    std::vector<std::string>  GetDiskPortChain    () const;
    void                      AddDiskPortDrive    (const std::string & device);
    void                      RemoveDiskPortDrive (const std::string & device, size_t nth);

    // Every drive plugged into the disk port, in chain order, whichever way
    // the machine's document records it: a lone 5.25-inch drive is the
    // port's device, and any other set is the port's chain. Setting the
    // drives sorts them into chain order and records them the same way.
    std::vector<std::string>  GetDiskPortDrives   () const;
    void                      SetDiskPortDrives   (std::vector<std::string> drives);

    // What a //c serial port, 1 or 2, connects to, where the ImageWriter II is
    // attached, the Super Serial Card and the Uthernet II: see
    // SettingsConnectors.
    bool                            HasSerialPorts          () const { return m_connectors.HasSerialPorts(); }
    int                             GetSerialPortCount      () const { return m_connectors.GetSerialPortCount(); }
    std::string                     GetSerialPortDevice     (int port) const { return m_connectors.GetSerialPortDevice (port); }
    void                            SetSerialPortDevice     (int port, const std::string & device) { m_connectors.SetSerialPortDevice (port, device); }
    bool                            HasJoystickPorts        () const { return m_connectors.HasJoystickPorts(); }
    std::string                     GetJoystickPortDevice   (int port) const { return m_connectors.GetJoystickPortDevice (port); }
    void                            SetJoystickPortDevice   (int port, const std::string & device) { m_connectors.SetJoystickPortDevice (port, device); }
    std::vector<PrinterConnection>  GetPrinterConnections   () const { return m_connectors.GetPrinterConnections(); }
    bool                            HasParallelPrinter      (int slot) const { return m_connectors.HasParallelPrinter (slot); }
    HRESULT                         SetParallelPrinter      (int slot, bool attached) { return m_connectors.SetParallelPrinter (slot, attached); }
    int                             FindSerialCard          () const { return m_connectors.FindSerialCard(); }
    int                             FindSerialCard          (int slot) const { return m_connectors.FindSerialCard (slot); }
    bool                            HasEnabledSerialCard    () const { return m_connectors.HasEnabledSerialCard(); }
    HRESULT                         SetSerialCardSwitches   (int slot, const std::string & sw1, const std::string & sw2) { return m_connectors.SetSerialCardSwitches (slot, sw1, sw2); }
    HRESULT                         SetSerialCardAttachment (int slot, const std::string & device, const std::string & path) { return m_connectors.SetSerialCardAttachment (slot, device, path); }
    const HardwareEntry *           GetNetworkCard          () const { return m_connectors.GetNetworkCard(); }
    bool                            HasEnabledNetworkCard   () const { return m_connectors.HasEnabledNetworkCard(); }
    HRESULT                         SetNetworkCardMac       (const std::string & text, std::string & outError) { return m_connectors.SetNetworkCardMac (text, outError); }
    void                            SetNetworkLanAccess     (bool lanAccess) { m_connectors.SetNetworkLanAccess (lanAccess); }
    HRESULT                         AddPortForward          (const PortForward & forward, std::string & outError) { return m_connectors.AddPortForward (forward, outError); }
    HRESULT                         RemovePortForward       (size_t index) { return m_connectors.RemovePortForward (index); }
    bool                            AreSerialPortsChanged   () const { return m_connectors.AreSerialPortsChanged(); }

    // Every serial connector's attachment and file: the card's, and the
    // //c's two, whose presence HasBuiltInSerialPorts reports. Setting one the
    // staged machine does not have fails.
    bool                    HasBuiltInSerialPorts () const;
    SerialAttachmentChoice  GetSerialAttachment   (SerialPortId port, int slot = 0) const;
    HRESULT                 SetSerialAttachment   (SerialPortId port, const SerialAttachmentChoice & choice, int slot = 0);

    HRESULT SetHardwareEnabled (size_t index, bool enabled);

    // A hard disk's real timing switch, by hardware entry and port. Fails on
    // a port without a drive that has the switch.
    HRESULT SetPortRealTiming (size_t index, size_t port, bool isOn);
    HRESULT SetCassoFirmware  (size_t index, bool isOn);

    // The Machine tab's storage card edits; see SlotCards. Each takes a
    // machine reset to apply.
    std::vector<SlotCardChoice>  GetCardChoices   () const { return SlotCards::GetChoices (m_machineName, GetStockCards()); }
    SlotAdvice                   GetSlotAdvice    (int slot) const;
    bool                         IsSlotFilled     (int slot) const { return SlotCards::FindSlot (m_current.hardware, slot) >= 0; }
    HRESULT                      SetSlotCard      (int slot, const std::string & device, std::wstring & outError);
    std::vector<HardwareEntry>   GetStockCards    () const;
    HRESULT                      SetPortImage     (size_t index, size_t port, const std::string & path) { return SlotCards::SetPortImage (m_current.hardware, index, port, path); }
    HRESULT                      SetSlotPortImage (int slot, size_t port, const std::string & path);
    HRESULT                      AddChainDrive    (size_t index, std::wstring & outError) { return SlotCards::AddChainDrive (m_current.hardware, index, outError); }
    HRESULT                      RemoveChainDrive (size_t index, size_t port) { return SlotCards::RemoveChainDrive (m_current.hardware, index, port); }
    HRESULT                      SetPortDrive     (size_t index, size_t port, const std::string & device) { return SlotCards::SetPortDrive (m_current.hardware, index, port, device); }
    HRESULT                      SetCardMemoryKB  (size_t index, int memoryKB) { return SlotCards::SetMemoryKB (m_current.hardware, index, memoryKB); }
    HRESULT                      SetChainCount    (size_t index, size_t count) { return SlotCards::SetChainCount (m_current.hardware, index, count); }

    // An image on a port of the machine rather than of a card, such as the
    // //c Plus's internal 3.5-inch drive. Not found when the machine has no
    // such port.
    HRESULT  SetMachinePortImage (const std::string & name, const std::string & path);

    // The Uthernet II. The machine's slot list places it and the Machine tab
    // turns it on; turned on with no MAC address, it gets a random locally
    // administered one.
    static constexpr const char *  kpszNetworkCardDevice = DeviceDisplayNames::kpszNetworkCardDevice;
    static constexpr const char *  kpszNetworkCardName   = DeviceDisplayNames::kpszNetworkCardName;

    // Apply

    HRESULT Apply (ISettingsApplySink & sink,
                   JsonValue          & outCurrentJson) const;


private:

    void  AssignMissingMacs (std::vector<HardwareEntry> & hardware);

    // JSON accessors and enum<->string mapping for the settings document.
    // Every reader is a SettingsPanelState method, so the block belongs to
    // the class. FindKey in particular collided by name with
    // MachineConfigUpgrade's, which is what the anonymous namespaces were
    // hiding.
    static constexpr const char *  kpszUiPrefsKey   = "$cassoUiPrefs";
    static constexpr const char *  kpszPortsKey     = "ports";
    static constexpr const char *  kpszPortNameKey  = "name";
    static constexpr const char *  kpszPortDeviceKey = "device";
    static constexpr const char *  kpszPortPathKey   = "path";
    static constexpr const char *  kpszPortImageKey  = "image";
    static constexpr const char *  kpszPortTimingKey = "realTiming";
    static constexpr const char *  kpszCassoFirmwareKey = "cassoFirmware";
    static constexpr const char *  kpszComPortKey    = "comPort";
    static constexpr const char *  kpszHostKey       = "host";
    static constexpr const char *  kpszTcpPortKey    = "port";
    static constexpr const char *  kpszListenKey     = "listen";
    static constexpr const char *  kpszTelnetKey     = "telnet";
    static constexpr const char *  kpszListenPortKey = "listenPort";
    static constexpr const char *  kpszSwitchesKey   = "switches";
    static constexpr const char *  kpszSw1Key        = "sw1";
    static constexpr const char *  kpszSw2Key        = "sw2";
    static constexpr const char *  kpszSw1BeforeKey  = "sw1BeforePrinter";
    static constexpr const char *  kpszDiskPortName = "disk";
    static constexpr const char *  kpszChainKey     = "chain";
    static constexpr const char *  kpszSerialPortNames[] = { "serial1", "serial2" };
    static constexpr const char *  kpszSerialPortName = kpszApple3SerialPortName;   // the Apple ///'s one serial port
    static constexpr const char *  kpszDiskIicDrive = "disk-iic-drive";
    static constexpr const char *  kpszDiskIiDevice = "disk-ii";
    static constexpr const char *  kpszDiskIiDrive  = "disk-ii-drive";
    static constexpr size_t        kSecondDrivePortIndex = 1;
    static constexpr const char *  kpszVersionKey = "$cassoMachineVersion";

    friend class SettingsJson;
    friend class SettingsConnectors;

    static int          GetChainRank   (const std::string & device);
    static std::string  GetChainDevice (const JsonValue & entry);

    static const SettingsMachinePort *  FindMachinePort (const std::vector<SettingsMachinePort> & ports, const std::string & name);

    bool  AreSerialPortPathsChanged () const;

    static std::vector<std::string>  ReadDiskPortChain (const std::vector<SettingsMachinePort> & ports);

    // The document's name of serial port `port`, from 1: the Apple ///'s
    // "serial", or the //c's "serial1" and "serial2".
    static const char *  GetSerialPortName (const std::vector<SettingsMachinePort> & ports, int port);

    // The staged disk port, when this sheet changed its drives.
    std::optional<SettingsMachinePort>  GetChangedDiskPort () const;

    void  EditDiskPortChain (const std::function<void (std::vector<JsonValue> &)> & edit);

    std::string          m_machineName;
    SettingsMachineInfo  m_machineInfo;
    JsonValue            m_defaultJson;
    JsonValue            m_mergedJson;

    Snapshot     m_original;
    Snapshot     m_current;

    SettingsConnectors  m_connectors { *this };
};
