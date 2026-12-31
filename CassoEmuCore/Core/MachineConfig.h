#pragma once

#include "Pch.h"
#include "JsonParser.h"
#include "PathResolver.h"
#include "Config/NetworkCardSettings.h"
#include "Machines/Apple3/Apple2EmulationLanguage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RamRegion
//
////////////////////////////////////////////////////////////////////////////////

struct RamRegion
{
    Word    address = 0;
    Word    size    = 0;       // 1..0x10000 (full 64K)
    string  bank;              // Optional: "aux"
};





////////////////////////////////////////////////////////////////////////////////
//
//  RomReference
//
//  Describes a ROM chip mapped on the CPU bus (system ROM, slot ROM).
//  The end address is implicit from the file size.
//
////////////////////////////////////////////////////////////////////////////////

struct RomReference
{
    Word    address      = 0;
    string  file;
    string  resolvedPath;
    size_t  fileSize     = 0;  // Populated after resolution

    // Bank-switched system ROM (Apple //c): the file holds N banks of
    // romBankSize bytes, each mapped at `address`; a write to the
    // romBankSelect soft switch toggles the visible bank. Zero when the ROM
    // is a single flat image (the //e and earlier).
    Word    romBankSize   = 0;
    Word    romBankSelect = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterRomReference
//
//  Character generator ROM is not mapped on the CPU bus -- it's read by the
//  video circuitry. Only the file matters.
//
////////////////////////////////////////////////////////////////////////////////

struct CharacterRomReference
{
    string  file;
    string  resolvedPath;
    size_t  fileSize     = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CapabilityFlag
//
//  Per FR-015 (007-ui-overhaul): describes whether a given internal
//  device or slot card may be disabled by the user.
//
//    optional        — user may toggle on/off freely.
//    required        — present by default; UI disables the checkbox.
//    platform-locked — physically present on this hardware; UI shows
//                      a tooltip with lockReason explaining why.
//
//  Default per FR-015: internal devices → required, slot entries → optional.
//
////////////////////////////////////////////////////////////////////////////////

enum class CapabilityFlag
{
    Optional,
    Required,
    PlatformLocked
};





////////////////////////////////////////////////////////////////////////////////
//
//  InternalDevice
//
//  Motherboard device with hardcoded address mapping. Just a type name.
//
////////////////////////////////////////////////////////////////////////////////

struct InternalDevice
{
    string          type;
    CapabilityFlag  capabilityFlag = CapabilityFlag::Required;
    string          lockReason;            // Optional: shown as tooltip when PlatformLocked.
};





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceConfig
//
//  Lightweight container passed to ComponentRegistry factory functions.
//  Used to communicate per-instance configuration like slot number.
//
////////////////////////////////////////////////////////////////////////////////

struct DeviceConfig
{
    string  type;
    int     slot      = 0;
    bool    hasSlot   = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SlotConfig
//
//  A slot 1-7 with an optional device implementation and an optional slot ROM.
//  At least one of `device` or `rom` must be specified.
//
////////////////////////////////////////////////////////////////////////////////

//
//  One connector and whatever is plugged into it.
//
//  A PORT IS NOT A DRIVE, which is the whole reason this exists instead of a
//  drive count. The Disk II Interface has two ports taking one drive each; a
//  DuoDisk is ONE device on ONE port providing two drive units; a ProFile is a
//  different card in its own slot entirely. A count describes none of that.
//
//  `device` empty means the connector is present and nothing is on it -- which
//  is a real and different state from the connector not existing.
//
//  `name` identifies a connector that has an identity of its own: a //c's back
//  panel has a disk port, two serial ports and a joystick port, and they are
//  not interchangeable. A card's connectors are numbered rather than named, so
//  they leave it empty and are read positionally.
//
struct PortConfig
{
    string              name;                 // "disk", "serial1", "joystick"; empty for numbered ports
    string              device;               // what is attached; empty for an unoccupied port
    string              path;                 // a host file, for the serial file attachments
    string              image;                // a disk image for a block device or 3.5-inch drive; "stock" for the stock hard disk
    bool                realTiming = false;   // a hard disk's spin-up and seek delays
    string              firmwarePath;         // a drive's own controller ROM, resolved by the loader; empty when missing
    vector<PortConfig>  chain;                // a //c disk port's SmartPort chain, in order

    bool  operator== (const PortConfig &) const = default;
};


// The Disk ][ Interface, the drive that plugs into it, and the number of
// connectors the real card has. Shared rather than repeated because the
// loader, the migration and the drive-count query must agree on all three --
// a private copy in any one of them is a drift waiting to happen.
static constexpr const char *  kpszDiskIiDevice = "disk-ii";
static constexpr const char *  kpszDiskIiDrive  = "disk-ii-drive";
static constexpr int           kDiskIiPortCount = 2;

// The internal device whose bank-switched RAM sits over the ROM, 16K of it to
// each 64K bank. Counted by the RAM total below, which the config's regions
// alone would leave short.
static constexpr const char *  kpszLanguageCardDevice = "language-card";
static constexpr const char *  kpszLanguageCardKey    = "languageCard";   // top-level: slot 0 has a Language Card
static constexpr const char *  kpszFastFloppiesKey    = "fastFloppies";   // top-level: false loads every floppy at the user's speed
static constexpr uint32_t      kLanguageCardRamK      = 16;

// Top-level key: the no-slot clock under the //e family's internal ROM.
static constexpr const char *  kpszNoSlotClockKey    = "noSlotClock";
static constexpr const char *  kpszAcceleratorKey    = "accelerator";    // top-level: false starts the //c Plus at 1 MHz

// The memory expansion card and the slot key for its size, and the top-level
// key for the size of the memory expansion built into the //c.
static constexpr const char *  kpszMemoryExpansionDevice = "memory-expansion";
static constexpr const char *  kpszMemoryKBKey           = "memoryKB";
static constexpr const char *  kpszMemoryExpansionKBKey  = "memoryExpansionKB";

// The top-level keys for the //c's Applied Engineering Z-RAM: the model, by
// ZRam::Model's number, and the size.
static constexpr const char *  kpszZRamModelKey = "zramModel";
static constexpr const char *  kpszZRamKBKey    = "zramKB";

// The top-level keys for the card in a //e's auxiliary slot and a RamWorks's
// size, and the cards. No key is Apple's extended 80-column card.
static constexpr const char *  kpszAuxCardKey      = "auxCard";
static constexpr const char *  kpszAuxMemoryKBKey  = "auxMemoryKB";
static constexpr const char *  kpszPremiumSoftCard = "premium-softcard";
static constexpr const char *  kpszRamWorksDevice  = "ramworks";

// The Super Serial Card, where its firmware lives under the asset roots, and
// the firmware's size: Apple's 341-0065-A, 2 KB.
static constexpr const char *  kpszSuperSerialCardDevice   = "super-serial-card";
static constexpr const char *  kpszSuperSerialFirmwareDir  = "Devices/SuperSerialCard";
static constexpr size_t        kSuperSerialFirmwareSize    = 2048;
static constexpr const char *  kpszSerialCardFirmware      = "SSC.rom";

// Serial connector attachments a card's ports list can specify.
static constexpr const char *  kpszSerialLoopback = "serial-loopback";
static constexpr const char *  kpszSerialFileOut  = "serial-file-out";
static constexpr const char *  kpszSerialFileIn   = "serial-file-in";

// The //c's serial connectors, by their names in the machine's ports list.
static constexpr const char *  kpszSerialPort1Name = "serial1";
static constexpr const char *  kpszSerialPort2Name = "serial2";

// The Apple ///'s one serial connector, which is port 1.
static constexpr const char *  kpszApple3SerialPortName = "serial";

// The Apple ///'s joystick ports, and what a port's device specifies: the
// player whose joystick is plugged into it, or none. An empty device is
// Player 1 on port A and Player 2 on port B.
static constexpr const char *  kpszJoystickPortNames[] = { "joystickA", "joystickB" };
static constexpr const char *  kpszJoystickPlayer1     = "player1";
static constexpr const char *  kpszJoystickPlayer2     = "player2";
static constexpr const char *  kpszJoystickNone        = "none";

// The emulated ImageWriter II, as the device of a //c serial port, of a Super
// Serial Card's connector or of a parallel card's connector. A parallel card
// with no ports listed has it attached, as it did before a printer could be
// moved.
static constexpr const char *  kpszImageWriterDevice = "imagewriter";
static constexpr const char *  kpszParallelPrinterDevice = "parallel-printer";

// The clock card ProDOS reads the date and time from.
static constexpr const char *  kpszThunderClockDevice = "thunderclock";

// The Microsoft SoftCard, a Z80 that runs CP/M. It has no ROM.
static constexpr const char *  kpszSoftCardDevice = "softcard";


//
//  Where the machine's one ImageWriter II is connected: a parallel card's
//  slot, a Super Serial Card's slot, or a //c serial port. `number` is the
//  slot or the port; 0 with kind None.
//
struct PrinterConnection
{
    enum class Kind { None, ParallelCard, SerialCard, SerialPort };

    Kind  kind   = Kind::None;
    int   number = 0;

    bool  operator== (const PrinterConnection &) const = default;
};


//
//  The state of a slot's optional firmware file. None means the slot entry
//  has no `firmware` key.
//
enum class SlotFirmwareStatus
{
    None,
    Present,
    Missing,
    WrongSize,
};


struct SlotConfig
{
    int             slot            = 0;     // 1..7
    string          device;                  // Optional: registered device type
    string          rom;                     // Optional: slot ROM filename
    string          resolvedRomPath;
    size_t          romSize         = 0;
    CapabilityFlag  capabilityFlag  = CapabilityFlag::Optional;
    string          lockReason;              // Optional: shown as tooltip when PlatformLocked.
    bool            enabled         = true;   // false => user disabled this slot (Machine configuration); skip install.

    // What is plugged into the CARD's connectors, in port order. Absent (an
    // empty vector) means this machine's own default, which is what every
    // config written before the key existed relies on.
    vector<PortConfig>  ports;

    // Firmware too large for the $Cn00 page (the Super Serial Card's 2 KB
    // ROM). Unlike `rom`, a missing or wrong-size file does not fail the
    // load: the card runs without it, and the status indicates why. The path
    // is the file found, or the relative path searched for when missing.
    string              firmware;
    string              firmwarePath;
    SlotFirmwareStatus  firmwareStatus = SlotFirmwareStatus::None;

    // A hard disk card runs Casso's block firmware in place of Apple's ROM,
    // which copies each block straight to memory. Without the ROM the card
    // runs it whatever this is.
    bool                cassoFirmware  = false;

    // DIP switch positions as "on off ..." text, SW-1 first; empty means the
    // card's default.
    string              switchesSw1;
    string              switchesSw2;
    // The Uthernet II's settings, from the slot entry's `network` object;
    // defaults for any other device.
    NetworkCardSettings  network;
    // The memory expansion card's size; 0 is the card's default size.
    int                 memoryKB       = 0;
    // Why a card or a drive the entry lists was not installed; empty when
    // everything was.
    string              deviceProblem;

    bool  operator== (const SlotConfig &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VideoStandard
//
////////////////////////////////////////////////////////////////////////////////

enum class VideoStandard
{
    NTSC,
    PAL
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfig
//
//  The parsed description of one machine: timing, memory map, ROMs, devices,
//  and slots.
//
//  Every timing constant here is DERIVED from the 14.31818 MHz crystal rather
//  than written as a rounded figure, because that one oscillator is where all
//  Apple II timing comes from. An ordinary CPU cycle is 14 crystal periods (7
//  pixels per character times 2 phases), but the last cycle of each 65-cycle
//  scanline is stretched to 16, so a scanline is 912 periods and the CPU's
//  average rate is 14,318,180 * 65 / 912 = 1,020,484 Hz. That average is the
//  clock: the crystal divided by 14 (1,022,727 Hz) runs every timed thing
//  0.22% fast, and the frame rate comes out 60.05 Hz instead of the real
//  59.92. Cycles per frame is the product of the scanline and frame counts.
//
//  Fields default to the NTSC Apple II values, so a config that omits a timing
//  key yields a working machine rather than a zeroed one.
//
//  HasEnabledSlotDevice is the question the UI actually asks -- "can this
//  machine print?" -- and it deliberately ignores a slot the user disabled in
//  Machine configuration, since a disabled card is not present as far as the
//  guest or the UI is concerned.
//
////////////////////////////////////////////////////////////////////////////////

// Apple II NTSC timing — all values derived from the 14.31818 MHz crystal
static constexpr uint32_t kNtscCrystalHz       = 14318180;  // 4x NTSC color burst (3,579,545 Hz)
static constexpr uint32_t kCrystalDivisor      = 14;        // 7 pixels/char * 2 phases
static constexpr uint32_t kLongCycleExtra      = 2;         // the stretched cycle is 16 periods
static constexpr uint32_t kCyclesPerScanline   = 65;        // 40 visible + 25 blanking
static constexpr uint32_t kScanlinesPerFrame   = 262;       // 192 visible + 70 blanking

static constexpr uint32_t kNtscScanlines       = 262;
static constexpr uint32_t kPalScanlines        = 312;

static constexpr uint32_t kAppleCpuClock       = static_cast<uint32_t> (uint64_t (kNtscCrystalHz) * kCyclesPerScanline /
                                                                     (kCyclesPerScanline * kCrystalDivisor + kLongCycleExtra));

static_assert (kAppleCpuClock == 1020484);
static constexpr uint32_t kAppleCyclesPerFrame = kCyclesPerScanline * kScanlinesPerFrame;





struct MachineConfig
{
    string                      name;

    //  The model's directory name under Resources/Machines, e.g. "Apple2e".
    //  This is what selects the machine; `name` above is what a person reads.
    string                      machineId;
    string                      cpu;

    // Timing (parsed from "timing" section)
    VideoStandard               videoStandard     = VideoStandard::NTSC;
    uint32_t                    clockSpeed        = kAppleCpuClock;
    uint32_t                    cpuClockSpeed     = 0;                // when an accelerator runs the CPU faster than the machine; else 0
    uint32_t                    cyclesPerScanline = kCyclesPerScanline;
    uint32_t                    scanlinesPerFrame = kNtscScanlines;
    uint32_t                    cyclesPerFrame    = kAppleCyclesPerFrame;

    vector<RamRegion>           ram;
    RomReference                systemRom;

    //  The 13-sector Disk II ROM for a banked-ROM machine's built-in drive,
    //  which swaps it in over the $C600 page for a 13-sector disk. Empty
    //  when the file isn't installed.
    string                      builtInDisk2Rom13Path;
    CharacterRomReference       characterRom;
    vector<InternalDevice>      internalDevices;
    vector<SlotConfig>          slots;

    // The machine's OWN connectors, for machines whose hardware is built in
    // rather than carded. A //c has no slots at all -- it has a back panel:
    // a disk port, two serial ports, a joystick port. Those are as real as a
    // card's connectors and belong in the config for the same reason, which
    // is that what is plugged into them is the owner's choice and not ours.
    //
    // The built-in hardware BEHIND a port is not described here and does not
    // need to be: a //c's internal drive is soldered in, not attached, so it
    // is not a port and never appears in this list.
    vector<PortConfig>          ports;
    string                      keyboardType;

    // A machine with banked memory (MachineDefinition::hasBankedMemory): its
    // RAM in K from `memory`, and the external drives on its drive port from
    // `externalDrives`. Zero on every other machine.
    uint32_t                    memoryK        = 0;
    int                         externalDrives = 0;
    // An Apple /// that is turned on in Apple II emulation, from the
    // document's top-level "apple2Emulation": the language it starts in.
    Apple2EmulationLanguage     apple2Emulation = Apple2EmulationLanguage::None;
    // A ][ or ][+ with a Language Card in slot 0, from the document's
    // top-level "languageCard". A machine whose definition has one ignores it.
    bool                        languageCard = false;

    // A machine with the //e family's MMU has a no-slot clock under its internal
    // ROM, from the document's top-level "noSlotClock". Other machines ignore it.
    bool                        noSlotClock  = true;

    // The size of the memory expansion built into the //c and //c Plus, from the
    // document's top-level "memoryExpansionKB"; 0 for none. Other machines
    // ignore it.
    int                         memoryExpansionKB = 0;

    // The //c's Z-RAM board, from the document's top-level "zramModel" and
    // "zramKB"; model 0 is no board, and a missing size is the smallest one. Other
    // machines ignore them. The board and the memory expansion need the same
    // space in a //c, so with a Z-RAM the memory expansion isn't installed.
    int                         zramModel         = 0;
    int                         zramKB            = 0;

    // The card in a //e's auxiliary slot and a RamWorks's size, from the
    // document's top-level "auxCard" and "auxMemoryKB". Empty for Apple's
    // extended 80-column card, and 0 for the default size. Other machines
    // ignore them.
    std::string                 auxCard;
    int                         auxMemoryKB       = 0;

    // Whether the //c Plus starts with its accelerator on, from the document's
    // top-level "accelerator". Other machines ignore it.
    bool                        accelerator  = true;

    // False when this machine loads every floppy at the user's speed, from
    // the document's top-level "fastFloppies". Absent means true.
    bool                        fastFloppies = true;

    // Set on the copy `--launch` boots. UserConfigStore doesn't write
    // UserPrefs.json while the running machine's config has it. JSON never
    // sets it.
    bool                        isTemporary       = false;

    // The slot a temporary ][ or ][+ starts after power on, since its ROM
    // boots only a Disk II card; 0 for none. JSON never sets it.
    int                         bootSlot          = 0;

    // The cards of the machine a temporary one is a copy of, as
    // MachineCards::Write has them. JSON never sets it.
    string                      savedCards;

    // The clock the CPU runs at, which an accelerator raises above the
    // machine's.
    uint32_t  GetCpuClockHz () const { return (cpuClockSpeed != 0) ? cpuClockSpeed : clockSpeed; }

    // True when an enabled slot hosts the given device type -- e.g. a query for
    // "parallel-printer" tells the UI whether this machine can print. A slot the
    // user disabled in Machine configuration does not count.
    bool  HasEnabledSlotDevice (const string & device) const
    {
        for (const SlotConfig & entry : slots)
        {
            if (entry.enabled && entry.device == device)
            {
                return true;
            }
        }

        return false;
    }


    // The connectors the ImageWriter II is attached to: the enabled cards
    // that have it, by slot from lowest to highest, then the //c's ports 1
    // and 2.
    vector<PrinterConnection>  GetPrinterConnections () const;


    // The player, from 0, whose joystick is plugged into joystick port `port`
    // (0 for A, 1 for B) with `device` as its setting, or nullopt for none.
    // A device that is empty or not one of the choices is the port's default.
    static std::optional<size_t>  GetJoystickPortPlayer (const string & device, size_t port);


    // The machine's own named connector, or nullptr when it has none by that
    // name. This is the back panel of a machine whose hardware is built in --
    // a card's connectors are numbered and live on the slot instead.
    const PortConfig *  FindPort (const string & portName) const
    {
        for (const PortConfig & port : ports)
        {
            if (port.name == portName)
            {
                return &port;
            }
        }

        return nullptr;
    }


    // Empties every hard disk and 3.5-inch drive the config lists. A second
    // machine built from the running machine's config calls this, because only
    // one drive in the process can have an image attached.
    void  RemoveDiskImages ();


    // How many drive units are attached to the machine's main Disk ][ card
    // (GetDiskIiSlot), and 0 when no enabled slot has one.
    //
    // A card that declares NO ports has not been DESCRIBED yet -- it is not a
    // card with nothing plugged in -- so it reports the two connectors the
    // real Disk ][ Interface has, which is the hardware every config written
    // before `ports` existed has been behaving as though it had. Reading an
    // absent list as zero would take everyone's drives away.
    int  AttachedDiskIiDriveCount () const
    {
        int  attached = 0;

        for (const SlotConfig & entry : slots)
        {
            if (!entry.enabled || entry.device != kpszDiskIiDevice || entry.slot != GetDiskIiSlot())
            {
                continue;
            }

            if (entry.ports.empty())
            {
                return kDiskIiPortCount;
            }

            for (const PortConfig & port : entry.ports)
            {
                if (!port.device.empty())
                {
                    attached++;
                }
            }
        }

        return attached;
    }


    // The 5.25-inch drives at the end of the machine's disk port chains.
    int  CountDiskPortFloppies () const;


    // Whether a 5.25-inch drive is attached as `drive` (0 or 1) of `slot`: a
    // Disk ][ card's connector with a drive on it; on a //c, the internal
    // drive, and drive 2 only with a Disk IIc on the disk port; on a //c
    // Plus, the disk port's 5.25-inch drives.
    bool  IsDiskDriveAttached (int slot, int drive) const;

    // The slot of the Disk ][ card the disk store's drives are connected to:
    // slot 6's, else the first turned-on one, or 0 without one.
    int   GetDiskIiSlot () const;


    // Every byte of RAM the machine has, in K: its regions, plus a language
    // card's 16K for each bank -- main, and aux on a machine that has one.
    // An Apple ///'s is its banked memory. ROM is not counted.
    uint32_t  GetTotalRamK () const
    {
        constexpr uint32_t  kBytesPerK    = 1024;
        constexpr uint32_t  kBanksWithAux = 2;

        uint32_t  bytes           = 0;
        uint32_t  banks           = 1;
        bool      hasLanguageCard = false;

        for (const RamRegion & region : ram)
        {
            bytes += region.size;

            if (region.bank == "aux")
            {
                banks = kBanksWithAux;
            }
        }

        for (const InternalDevice & device : internalDevices)
        {
            hasLanguageCard = hasLanguageCard || device.type == kpszLanguageCardDevice;
        }

        return memoryK + bytes / kBytesPerK + (hasLanguageCard ? banks * kLanguageCardRamK : 0);
    }


    // Attach or detach the drive on the main Disk ][ card's `portIndex`
    // connector.
    // Returns false when the machine has no enabled Disk ][ card, or when it
    // has no such connector.
    //
    // A card with NO declared ports gets its full connector list materialized
    // first, both occupied. An undeclared card means the real card's two
    // drives, so detaching one has to write both entries -- writing only the
    // detached one would leave a single-element list and take the other drive
    // away as a side effect of removing its neighbor.
    bool  SetDiskIiPortAttached (size_t portIndex, bool attached)
    {
        for (SlotConfig & entry : slots)
        {
            if (!entry.enabled || entry.device != kpszDiskIiDevice || entry.slot != GetDiskIiSlot())
            {
                continue;
            }

            if (entry.ports.empty())
            {
                for (int i = 0; i < kDiskIiPortCount; i++)
                {
                    entry.ports.push_back (PortConfig { string(), kpszDiskIiDrive });
                }
            }

            if (portIndex >= entry.ports.size())
            {
                return false;
            }

            entry.ports[portIndex].device = attached ? kpszDiskIiDrive : string();

            return true;
        }

        return false;
    }


    // Attach or detach a Disk IIc on a //c's disk port. Returns false when
    // the machine has no disk port, when the port has a chain of drives, or
    // when the machine has an internal-drive port, as the //c Plus does.
    bool  SetDiskPortAttached (bool attached);


    // Changes made to the running machine from Settings with no power cycle:
    // the device on a serial port, the ImageWriter II on a parallel card, a
    // Super Serial Card's switches, and the Uthernet II's settings. A serial
    // port is a Super Serial Card's slot or a //c's port 1 or 2. Each returns
    // false when the machine has no such card or port.
    bool  SetSerialDevice       (int port, const string & device, const string & path);
    bool  SetParallelPrinter    (int slot, bool attached);
    bool  SetSerialCardSwitches (int slot, const string & sw1, const string & sw2);
    bool  SetNetworkCard        (int slot, const NetworkCardSettings & settings);

private:
    SlotConfig *  FindEnabledCard (int slot, const string & device);
};





////////////////////////////////////////////////////////////////////////////////
//
//  MissingRomPolicy
//
//  Fail     A missing system, character or slot ROM fails the load.
//  Allow    The load succeeds, and the missing ROM's resolved path is empty.
//           For inspecting a machine whose ROMs aren't downloaded yet.
//
////////////////////////////////////////////////////////////////////////////////

enum class MissingRomPolicy
{
    Fail,
    Allow,
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigLoader
//
//  Parses machine JSON into a MachineConfig, resolving ROM references through
//  a caller-supplied resolver.
//
//  The FileResolver seam is what makes this whole loader testable: a test
//  supplies a resolver backed by a table instead of the disk, so config
//  parsing and validation are covered without shipping ROM files into the test
//  tree. Production passes one that walks the real search paths.
//
//  Every entry point takes the machine name separately from the JSON, because
//  it selects the per-machine ROM subdirectory -- two machines may reference
//  files of the same name.
//
//  Errors come back as a message string alongside the HRESULT, since the
//  reader is hand-editing JSON and a result code alone cannot say which field
//  is wrong.
//
////////////////////////////////////////////////////////////////////////////////

class MachineConfigLoader
{
public:

    // Overwrites the fields a shipped machine does not get to have an opinion
    // about with the values from its definition in code: CPU, RAM layout,
    // internal devices, video modes and keyboard layout. Whatever the JSON
    // said about those is discarded, which is the point -- a preferences delta
    // used to be able to give a //c an original keyboard and nothing refused
    // it.
    //
    // A machine name with no definition behind it is left exactly as parsed.
    // That is the documented way to add a machine: copy a definition, give it
    // a new name, edit it. Such a machine is the author's to compose; a
    // shipped one is not.
    static void ApplyMachineDefinition (const string  & machineName,
                                        MachineConfig & outConfig);

    // Callable that resolves a relative path given search directories.
    // Returns the resolved path, or empty path if not found.
    using FileResolver = function<fs::path (const vector<fs::path> &,
                                            const fs::path &)>;

    // A SmartPort or hard disk card's ROM, its host machine and its drives.
    // A card the machine cannot host is removed from the slot, and a drive
    // the card does not accept from its port, with the reason in the slot's
    // `deviceProblem`. Never fails the load.
    static void    ResolveBlockCard (const string           & machineId,
                                     const vector<fs::path> & searchPaths,
                                     const FileResolver     & resolver,
                                     SlotConfig             & slot);

    // The ROM of a drive with a separate controller, such as the UniDisk
    // 3.5, into the port's `firmwarePath`, or the reason it is missing into
    // `problem`.
    static void    ResolveDriveFirmware (const vector<fs::path> & searchPaths,
                                         const FileResolver     & resolver,
                                         PortConfig             & port,
                                         string                 & problem);

    // The external drives a //c or //c Plus disk port takes in all, as the
    // //c Technical Reference lists: the power supply runs four drives,
    // counting the built-in one.
    static constexpr size_t  kMaxChainDrives = 3;

    // Each machine port's chain: its order and length checked, and its
    // drives' ROMs resolved. ERROR_INVALID_DATA, with `outError`, for a chain
    // the port can't take. `maxFloppies` is the machine's
    // MachineDefinition::diskPortFloppyCount, and `maxApple35` its
    // MachineDefinition::diskPortApple35Count.
    static HRESULT  ResolveDiskPortChains (const vector<fs::path> & searchPaths,
                                           const FileResolver     & resolver,
                                           vector<PortConfig>     & ports,
                                           string                 & outError,
                                           size_t                   maxFloppies = 1,
                                           size_t                   maxApple35  = 0);

    // `machineName` selects the per-machine ROM subdir
    // (Machines/<machineName>/<file>) used to resolve systemRom and
    // characterRom files. Slot ROMs whose device is "disk-ii" resolve
    // under Devices/DiskII/<file>. Pass the bare machine identifier
    // (e.g., "Apple2e"), not a localized display name.
    static HRESULT Load            (const string           & jsonText,
                                    const string           & machineName,
                                    const vector<fs::path> & searchPaths,
                                    MachineConfig          & outConfig,
                                    string                 & outError);

    static HRESULT Load            (const string           & jsonText,
                                    const string           & machineName,
                                    const vector<fs::path> & searchPaths,
                                    const FileResolver     & resolver,
                                    MachineConfig          & outConfig,
                                    string                 & outError,
                                    MissingRomPolicy         missingRoms = MissingRomPolicy::Fail);

    static HRESULT CollectRomFiles (const string           & jsonText,
                                    vector<string>         & outFiles,
                                    string                 & outError);

    // A serial port entry's device. A serial-tcp, serial-modem or
    // serial-com-port device and its host, port, listen, telnet, listenPort
    // and comPort keys are converted to the SerialPortDevice string. The
    // settings read entries the same way.
    static string  ReadSerialDevice (const JsonValue & entry, const string & device);

private:
    template <typename T>
    struct Field
    {
        const char  * key;
        bool          fRequired;
        string T::  * strDest;
        Word   T::  * wDest;
        int    T::  * intDest;
    };



    template <typename T>
    static HRESULT GetValue (
        const JsonValue  & entry,
        const Field<T>   & f,
        T                & dest,
        string           & outError);



    static HRESULT ParseHexAddress    (const string & str, Word & outAddr, string & outError);
    static HRESULT ParseHexSize       (const string & str, uint32_t & outSize, string & outError);

    // Maps the JSON string ("optional"|"required"|"platform-locked") to
    // the CapabilityFlag enum. If the input is empty the supplied
    // `defaultFlag` is returned. Unknown strings produce E_INVALIDARG.
    static HRESULT ParseCapabilityFlag (const string  & str,
                                        CapabilityFlag  defaultFlag,
                                        CapabilityFlag & outFlag,
                                        string         & outError);

    // Reads an optional `ports` array off `owner` -- a slot entry or the
    // machine root -- into `outPorts`. An entry may be a bare string naming
    // the attached device, or an object with `name` and/or `device`, so a
    // named connector and a numbered one use the same key. Anything else
    // becomes an empty port rather than an error: an unoccupied connector is
    // a legitimate state, so there is nothing here worth failing a load over.
    //
    // A MISSING `ports` KEY LEAVES `outPorts` EMPTY, and empty means "this
    // machine's default" -- never "no connectors". Every config written
    // before the key existed depends on that reading.
    static void    ParsePorts         (const JsonValue    & owner,
                                       vector<PortConfig> & outPorts);

    static HRESULT LoadTiming         (const JsonValue & timing,
                                       MachineConfig   & outConfig,
                                       string          & outError);

    static HRESULT LoadRam            (const JsonValue & ramArray,
                                       MachineConfig   & outConfig,
                                       string          & outError);

    static HRESULT LoadSystemRom      (const JsonValue        & sysRomObj,
                                       const string           & machineName,
                                       const vector<fs::path> & searchPaths,
                                       const FileResolver     & resolver,
                                       MachineConfig          & outConfig,
                                       string                 & outError,
                                       MissingRomPolicy         missingRoms);

    static HRESULT LoadCharacterRom   (const JsonValue        & charRomObj,
                                       const string           & machineName,
                                       const vector<fs::path> & searchPaths,
                                       const FileResolver     & resolver,
                                       MachineConfig          & outConfig,
                                       string                 & outError,
                                       MissingRomPolicy         missingRoms);

    static HRESULT LoadInternalDevices (const JsonValue & devArray,
                                        MachineConfig   & outConfig,
                                        string          & outError);


    static HRESULT LoadSlots          (const JsonValue        & slotsArray,
                                       const string           & machineName,
                                       const vector<fs::path> & searchPaths,
                                       const FileResolver     & resolver,
                                       MachineConfig          & outConfig,
                                       string                 & outError,
                                       MissingRomPolicy         missingRoms);

    static void    LoadKeyboardConfig (const JsonValue & keyboard, MachineConfig & outConfig);

    // A machine with banked memory: `memory` and `externalDrives` checked
    // against the definition, no `characterRom`, and only the slot devices
    // the machine hosts.
    static HRESULT LoadBankedMachine  (const JsonValue                & root,
                                       const struct MachineDefinition & definition,
                                       MachineConfig                  & outConfig,
                                       string                         & outError);

    // Resolves a slot's optional `firmware` file into the slot's path and
    // status. Never fails the load.
    static void    ResolveSlotFirmware (const vector<fs::path> & searchPaths,
                                        const FileResolver     & resolver,
                                        SlotConfig             & slot);


    static void    ParsePort           (const JsonValue & entry, PortConfig & outPort);
    static void    ParsePortArray      (const JsonValue & portsArray, vector<PortConfig> & outPorts);

    // Reads a slot's optional `switches` object into its text fields.
    static void    ParseSwitches      (const JsonValue & owner, SlotConfig & slot);
};
