#pragma once

#include "Pch.h"

#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"
#include "Core/ComponentRegistry.h"
#include "Core/EmuCpu.h"
#include "Core/InterruptController.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/IDiskImage.h"
#include "Devices/IAciaEndpoint.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Devices/Tape/TapeDeck.h"
#include "Machines/Apple2/Common/CharacterRomData.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Shell/FloppyMedium.h"
#include "Shell/MachineRefs.h"
#include "Video/VideoOutput.h"


class Acia6551;
class AciaBridgeEndpoint;
class AciaPrinterEndpoint;
class Apple2cRomBank;
class PremiumSoftCard;
class ZRam;
class IByteStream;
class Apple2eMmu;
class AppleMouse;
class SiriusJoyport;
class IBlockDeviceEventSink;
class IDisk2EventSink;
class IDiskFileIo;
class IFloppy35EventSink;
class IInputEventSink;
class Prng;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineObservers
//
//  Who is watching the machine run.
//
//  The debug panels implement these two interfaces, and the devices know
//  nothing about them beyond the interface -- so a test can watch a machine
//  with the same seam the panels use, and a machine switch can re-attach
//  whoever was watching without the machine knowing what a panel is.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineObservers
{
    IDisk2EventSink        *  disk        = nullptr;
    IInputEventSink        *  input       = nullptr;
    IBlockDeviceEventSink  *  blockDevice = nullptr;
    IFloppy35EventSink     *  floppy35    = nullptr;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SoftSwitchMirror
//
//  The video-relevant soft switches, latched once per frame.
//
//  The renderer reads these rather than the soft-switch bank itself so that
//  one frame is drawn from one consistent set of switches: the guest is free
//  to flip HIRES or PAGE2 partway through the frame the CPU thread is about
//  to hand over, and a renderer that re-read the live bank per scanline
//  would draw half of each. SelectVideoMode latches them between the CPU
//  slice and the render, which is the only point at which they are written.
//
////////////////////////////////////////////////////////////////////////////////

struct SoftSwitchMirror
{
    bool  graphicsMode = false;
    bool  mixedMode    = false;
    bool  page2        = false;
    bool  hiresMode    = false;
    bool  col80Mode    = false;
    bool  doubleHiRes  = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost
//
//  The emulated machine: the bus every device hangs off, the CPU driving it,
//  the devices themselves, the video modes that read their memory, and the
//  configuration and identity that say which machine this is.
//
//  It is a machine, not a window. Nothing here needs an HWND, a swap chain,
//  an audio endpoint or a message pump, and nothing here reads one -- which
//  is what lets a test build a machine, run it and assert on it. Everything
//  the emulator wraps AROUND a machine (the window, the chrome, the audio
//  device, the debug panels, the user's preferences) stays on EmulatorShell
//  and reaches the machine through this class.
//
//  The host owns state and hands it out; it does not build itself.
//  MachineBuilder constructs the devices and wires them, for the same
//  reason DiskManager is not the disk: the wiring is long, it is specific
//  to the Apple II, and it changes on its own schedule.
//
////////////////////////////////////////////////////////////////////////////////

class MachineHost
{
public:
    MachineHost  ();
    ~MachineHost ();

    MachineHost                (const MachineHost &) = delete;
    MachineHost & operator=    (const MachineHost &) = delete;

    //  The bus and the fixed plumbing every machine has. Always present: a
    //  machine without a bus is not a state this class can be in. (The bus
    //  sits on the heap for its size, not because it can be absent.)
    MemoryBus            &  GetMemoryBus           () noexcept { return *m_memoryBus; }
    ComponentRegistry    &  GetRegistry            () noexcept { return m_registry; }
    InterruptController  &  GetInterruptController () noexcept { return m_interruptController; }

    const MemoryBus            &  GetMemoryBus           () const noexcept { return *m_memoryBus; }
    const ComponentRegistry    &  GetRegistry            () const noexcept { return m_registry; }
    const InterruptController  &  GetInterruptController () const noexcept { return m_interruptController; }

    //  The parts a machine may or may not have, and that are rebuilt from
    //  scratch on every machine switch. Null is a real answer for all but
    //  the CPU and the Prng: a ][ has no MMU, only a //c has the firmware
    //  bank and the IOU mouse.
    EmuCpu                  * GetCpu             () noexcept { return m_cpu.get(); }
    Prng                    * GetPrng            () noexcept { return m_prng.get(); }
    Apple2eMmu              * GetMmu             () noexcept { return m_mmu.get(); }
    Apple2cRomBank          * GetApple2cRomBank  () noexcept { return m_apple2cRomBank.get(); }
    AppleMouse              * GetMouse           () noexcept { return m_mouse.get(); }
    Apple2cPlusAccelerator  * GetAccelerator     () noexcept { return m_accelerator.get(); }
    SiriusJoyport           * GetJoyport         () noexcept { return m_joyport.get(); }
    ZRam                    * GetZRam            () noexcept { return m_zram.get(); }
    PremiumSoftCard         * GetPremiumSoftCard () noexcept { return m_premiumSoftCard.get(); }
    VideoTiming             * GetVideoTiming     () noexcept { return m_videoTiming.get(); }

    const EmuCpu          *  GetCpu            () const noexcept { return m_cpu.get(); }
    const Prng            *  GetPrng           () const noexcept { return m_prng.get(); }
    const Apple2eMmu      *  GetMmu            () const noexcept { return m_mmu.get(); }
    const Apple2cRomBank  *  GetApple2cRomBank () const noexcept { return m_apple2cRomBank.get(); }
    const AppleMouse      *  GetMouse          () const noexcept { return m_mouse.get(); }
    const SiriusJoyport   *  GetJoyport        () const noexcept { return m_joyport.get(); }
    const VideoTiming     *  GetVideoTiming    () const noexcept { return m_videoTiming.get(); }

    void  SetCpu            (std::unique_ptr<EmuCpu>          cpu);
    void  SetPrng           (std::unique_ptr<Prng>            prng);
    void  SetMmu            (std::unique_ptr<Apple2eMmu>      mmu);
    void  SetApple2cRomBank (std::unique_ptr<Apple2cRomBank>  romBank);
    void  SetMouse          (std::unique_ptr<AppleMouse>      mouse);

    //  The //c Plus's accelerator, which scales each instruction's cycles
    //  and watches the soft switches; null on every other machine.
    void  SetAccelerator    (std::unique_ptr<Apple2cPlusAccelerator> accelerator);
    void  SetJoyport        (std::unique_ptr<SiriusJoyport>   joyport);

    //  The Applied Engineering board in a //c; null on every other machine.
    void  SetZRam           (std::unique_ptr<ZRam>            zram);

    //  The card in a //e's auxiliary slot; null for Apple's.
    void  SetPremiumSoftCard (std::unique_ptr<PremiumSoftCard> card);
    void  SetVideoTiming     (std::unique_ptr<VideoTiming>     videoTiming);

    //  Replaces the memory bus with an empty one for a machine switch.
    void  ResetMemoryBus    ();

    //  Everything the machine owns and destroys as a unit. The ACIA
    //  endpoints are held apart from the devices because an IAciaEndpoint
    //  is not a MemoryDevice.
    std::vector<std::unique_ptr<MemoryDevice>>   &  GetOwnedDevices       () noexcept { return m_ownedDevices; }
    std::vector<std::unique_ptr<IAciaEndpoint>>  &  GetOwnedAciaEndpoints () noexcept { return m_ownedAciaEndpoints; }
    std::vector<std::unique_ptr<VideoOutput>>    &  GetVideoModes         () noexcept { return m_videoModes; }

    const std::vector<std::unique_ptr<MemoryDevice>>   &  GetOwnedDevices       () const noexcept { return m_ownedDevices; }
    const std::vector<std::unique_ptr<IAciaEndpoint>>  &  GetOwnedAciaEndpoints () const noexcept { return m_ownedAciaEndpoints; }
    const std::vector<std::unique_ptr<VideoOutput>>    &  GetVideoModes         () const noexcept { return m_videoModes; }

    //  The serial ports, by number: a //c's built-in ports 1 and 2, or a
    //  Super Serial Card's slot. A stream attached to one replaces the port's
    //  endpoint with a bridge that runs at the line's speed, ticked after
    //  every instruction.
    //
    //  ConnectSerialPort plugs a port's device in while the machine runs, as
    //  a cable is: the old device's stream is closed first, so a TCP port can
    //  be opened again at once. A //c's port loops back when the new device
    //  is empty or cannot be opened; a card's connector is then empty. A
    //  card's connector also takes a loopback plug and the two file
    //  attachments, whose file is `path`.
    //  The ImageWriter II is attached to one connector at a time, so it
    //  fails with ERROR_BUSY on a port while another connector has it.
    //  Called on the CPU thread.
    void     SetSerialPort      (int port, Acia6551 * acia, bool onCard = false);
    HRESULT  ConnectSerialPort  (int port, const std::string & device, class IByteStreamFactory * factory, class SerialTrafficLog * log,
                                 const std::string & path = std::string());

    //  The text a card reports for a connector ConnectSerialPort could not
    //  attach `device` to.
    static std::string  DescribeAttachmentFailure (const std::string & device, const std::string & path);

    //  The serial port whose connector listens on `tcpPort`, 0 for none, and
    //  whether a port is a Super Serial Card's. Called on the CPU thread.
    int   GetSerialPortOnTcp (uint16_t tcpPort) const;
    bool  IsSerialPortOnCard (int port) const;

    //  The parallel card in each slot, and the ImageWriter II attached to the
    //  card in `slot` or taken off it while the machine runs. Attaching fails
    //  with ERROR_BUSY while another connector has the printer. Called on the
    //  CPU thread.
    void     SetParallelCard        (int slot, class PrinterCard * card);
    HRESULT  ConnectParallelPrinter (int slot, bool attached);
    HRESULT  AttachSerialStream     (int port, std::shared_ptr<IByteStream> stream, AciaBridgeEndpoint ** outBridge = nullptr);
    void     DetachSerialPorts      ();

    //  Where a file for each port connected to TCP is written for Casso Explorer:
    //  written when the port connects, deleted when it is connected
    //  elsewhere or detached. With null, no file is written.
    void  SetRunningRegistry  (class RunningCassoRegistry * registry) { m_runningRegistry = registry; }
    void  WithdrawSerialPorts ();

    CharacterRomData  &  GetCharacterRom () noexcept { return *m_charRom; }
    DiskImageStore    &  GetDiskStore    () noexcept { return *m_diskStore; }
    MachineConfig     &  GetConfig       () noexcept { return *m_config; }
    TapeDeck          &  GetTapeDeck     () noexcept { return *m_tapeDeck; }
    PrinterByteRing   &  GetPrinterRing  () noexcept { return *m_printerRing; }

    const CharacterRomData  &  GetCharacterRom () const noexcept { return *m_charRom; }
    const DiskImageStore    &  GetDiskStore    () const noexcept { return *m_diskStore; }
    const MachineConfig     &  GetConfig       () const noexcept { return *m_config; }
    const TapeDeck          &  GetTapeDeck     () const noexcept { return *m_tapeDeck; }

    //  A character ROM file that replaces the one a machine config specifies, for
    //  every machine this host builds. Empty means use the config's.
    void                 SetCharacterRomOverride (const std::string & path) { m_characterRomOverride = path; }
    const std::string  & GetCharacterRomOverride () const noexcept         { return m_characterRomOverride; }

    //  Raw pointers into the two collections above, reset whenever either is
    //  rebuilt. See MachineRefs.
    MachineRefs  &  GetRefs() noexcept { return m_refs; }

    const MachineRefs  &  GetRefs() const noexcept { return m_refs; }

    // The devices' lifetime, between the two threads that touch them. A
    // machine switch on the CPU thread destroys and rebuilds every device;
    // it holds this exclusively for the whole of that. The UI thread reads
    // devices through the references every frame, and holds it shared for
    // the frame, so a frame never sees the list half-built.
    std::shared_mutex  &  GetLifetimeLock() noexcept { return m_lifetimeLock; }

    SoftSwitchMirror  &  GetSoftSwitchMirror() noexcept { return m_softSwitches; }

    const SoftSwitchMirror  &  GetSoftSwitchMirror() const noexcept { return m_softSwitches; }

    //  Which machine this is: the directory name the config was loaded from
    //  ("apple2e", "apple2c"), and the directory its ROMs and other assets
    //  are read from. The name doubles as the per-machine suffix on user
    //  state, so one machine's last-mounted disks cannot clobber another's.
    const std::wstring  &  GetCurrentMachineName () const noexcept { return m_currentMachineName; }
    const std::wstring  &  GetAssetBaseDir       () const noexcept { return m_assetBaseDir; }

    //  Retire exactly one instruction -- or, when a line is asserted, the
    //  interrupt vector that takes an opcode fetch's place -- and advance
    //  every device that counts cycles with it. Returns what it cost.
    Byte  StepOne();

    //  Retire instructions until at least `cycleBudget` cycles are spent,
    //  and return what was actually spent. The overshoot is at most the
    //  length of the last instruction: the machine cannot stop mid-opcode,
    //  so a caller pacing against a budget carries the remainder forward
    //  rather than expecting an exact count.
    uint64_t  RunCycles (uint64_t cycleBudget);

    //  Point the machine's devices at whoever is watching, or at nobody.
    //  Every device is attached independently: the input panel is useful on
    //  its own, and it used to receive nothing unless the disk panel
    //  happened to be open as well.
    //
    //  A machine switch rebuilds every device, so this has to run again
    //  afterwards or an open panel goes quiet against the new machine.
    void  AttachObservers (const MachineObservers & observers);

    //  Ctrl+Reset. User RAM survives; every device takes its reset line.
    void  SoftReset();

    //  The Reset key without Control.
    void  PressResetKey        ();
    bool  DoesResetNeedControl () const;

    //  Power off and on. Dirty disks are flushed first -- the mounts
    //  themselves persist -- and then every DRAM-owning device is refilled
    //  with the power-on pattern, so the machine comes up with what a real
    //  one would hold rather than the contents it just had.
    void  PowerCycle();

    //  Points the drive's controller at the image the disk store has in that
    //  bay, or at the controller's empty disk when the bay is empty. The
    //  store's default bay-change sink; a shell that installs another sink
    //  calls this from it.
    void  ConnectDiskToController (int slot, int drive);

    //  The Disk II controller for bays (`slot`, 0) and (`slot`, 1): the main
    //  one for slot 6, whichever slot its card is in, and a second card's for
    //  its slot. Null for a slot without one.
    class Disk2Controller *  FindDiskController (int slot) const;

    //  Esc is down through the next reset or power cycle.
    void  HoldEscapeThroughReset() noexcept { m_isEscapeHeld = true; }

    //  A Disk II card's 16-sector and 13-sector boot ROMs, and the device on
    //  the bus with the card's ROM on a ][ or ][+, null where the //e's MMU
    //  has it. Either ROM is empty when its file isn't installed. Set by the
    //  machine build.
    void  AddDisk2Roms   (int cardSlot, std::vector<Byte> rom16, std::vector<Byte> rom13, class RomDevice * device);
    void  ClearDisk2Roms ();

    static constexpr const char *  s_kDisk2Rom16 = "Disk2.rom";
    static constexpr const char *  s_kDisk2Rom13 = "Disk2_13Sector.rom";

    //  Stops the recorder at the current cycle; the tape stays inserted. Reset,
    //  power cycle and a machine switch all do this.
    void  StopTape();

    // How many times a reset, power cycle or rebuild has stopped the tape, so
    // the UI can detect one and release the recorder's keys.
    uint32_t  GetTapeResetCount() const { return m_tapeResetCount.load (std::memory_order_acquire); }

    //  Where this machine's pending printer strip persists across a switch
    //  or a shutdown: <assetBase>/Machines/<machine>/PendingPrint.
    std::filesystem::path  GetPendingPrintDir() const;

    //  How the machine's hard disks and 3.5-inch drives reach their image
    //  files, and how a file's write protection is found. Both default to the
    //  host's file system; a test passes an in-memory one, whose probe
    //  reports every file writable unless the test supplies its own.
    using WriteProtectProbe = std::function<WriteProtectInfo (const std::string & path)>;

    void                SetBlockMediaFileIo (IDiskFileIo * fileIo, WriteProtectProbe probe = nullptr);
    IDiskFileIo       & GetBlockMediaFileIo ();
    WriteProtectInfo    ProbeBlockMedia     (const std::string & path) const;

    //  Why an image the machine file lists did not attach, one line each, for
    //  a notice; cleared at each build.
    std::vector<std::wstring> &  GetBlockMediaProblems () noexcept { return m_blockMediaProblems; }

    //  The 3.5-inch drive at `drive` of the UniDisk 3.5 or 3.5 controller
    //  card in `slot`, or for slot 0 the //c disk port's: the //c Plus's
    //  internal drive as drive 0, then the drives on the chain. Null for a
    //  slot or drive without one. Inserting or ejecting runs on the CPU thread.
    class Sony35Drive *  FindFloppy35           (int slot, int drive);
    HRESULT              EjectFloppy35          (int slot, int drive);
    void                 EjectFloppy35Elsewhere (int slot, int drive, const std::string & path);

    //  Every floppy insert goes through this, for either medium. A 5.25-inch
    //  failure sets outDiagnosis, a 3.5-inch one sets outError.
    HRESULT  InsertFloppy (FloppyMedium medium, int slot, int drive, const std::string & path,
                           MountDiagnosis & outDiagnosis, std::wstring & outError);

    //  The machine config's 3.5-inch disks, inserted at the end of the build.
    void  InsertStartupFloppies ();

    //  A hard disk's image, by its card's slot and the drive's SCSI ID (0 for
    //  a ProFile), with the machine build's checks. When an image fails them,
    //  the drive has its image from before. The machine's configuration
    //  takes the new image. Runs on the CPU thread.
    HRESULT              AttachHardDisk (int slot, int drive, const std::string & path, std::wstring & outError);

    //  Where the stock hard disk image is made and found; empty leaves an
    //  HD20SC that lists "stock" without an image.
    void                 SetStockImageFolder (const std::string & folder) { m_stockImageFolder = folder; }
    const std::string &  GetStockImageFolder () const noexcept            { return m_stockImageFolder; }

    void  SetCurrentMachineName (const std::wstring & name) { m_currentMachineName = name; }
    void  SetAssetBaseDir       (const std::wstring & dir)  { m_assetBaseDir = dir; }

    //  Starts from `slot` the next time the machine is at boot, once, as the
    //  config's boot slot does. A power cycle cancels it.
    void  StartFromSlotOnce (int slot) { m_onceBootSlot = slot; m_isBootPending = slot != 0; }

private:

    //  The memory bus's floating-bus source: the byte the video scanner is
    //  reading in the current cycle.
    Byte  ReadFloatingBus();

    //  Sets the PC to the config's boot slot when the PC is in slot 6's ROM
    //  or at the monitor's keyboard input routine, as PR#n or Cn00G does.
    void  StartBootSlot();

    //  Power-on bytes the fill must not decide: the power-up byte and the
    //  monitor's random seed.
    void  ApplyPowerOnOverrides();
    void  PressEscapeForReset  ();

    //  A card's boot ROMs. `slot` is its drives' bay in the disk store.
    struct Disk2Roms
    {
        int                 slot     = 0;
        int                 cardSlot = 0;
        std::vector<Byte>   rom16;
        std::vector<Byte>   rom13;
        class RomDevice   * device   = nullptr;
        bool                is13     = false;
    };

    //  The card's ROM to match the disk in drive 1: the 13-sector ROM for a
    //  13-sector disk, the 16-sector ROM for any other, when both are set.
    void  MatchDisk2Rom (int slot);

    //  Puts `endpoint` on the port in place of whatever was there, closing
    //  the old bridge's stream. `bridge` is the endpoint when it is one.
    void  InstallSerialEndpoint (int port, std::unique_ptr<IAciaEndpoint> endpoint, AciaBridgeEndpoint * bridge);

    //  The two kinds of device ConnectSerialPort opens: the ImageWriter II,
    //  and a stream to a TCP or COM port.
    HRESULT  AttachSerialPrinter (int port);
    HRESULT  AttachCardEndpoint  (int port, const std::string & device, const std::string & path);
    HRESULT  OpenSerialStream    (int port, const struct SerialPortDevice & device, class IByteStreamFactory * factory, class SerialTrafficLog * log);

    // 4K of page tables; on the heap, see m_diskStore.
    std::unique_ptr<MemoryBus>  m_memoryBus;

    ComponentRegistry    m_registry;
    InterruptController  m_interruptController;

    std::unique_ptr<EmuCpu>  m_cpu;
    std::unique_ptr<Prng>    m_prng;

    std::vector<std::unique_ptr<MemoryDevice>>   m_ownedDevices;
    std::vector<std::unique_ptr<IAciaEndpoint>>  m_ownedAciaEndpoints;
    std::vector<std::unique_ptr<VideoOutput>>    m_videoModes;

    static constexpr int                 s_kSerialPortCount = 7;
    std::array<Acia6551 *, s_kSerialPortCount + 1>                        m_serialPorts     = {};
    std::array<std::unique_ptr<IAciaEndpoint>, s_kSerialPortCount + 1>   m_serialEndpoints;
    std::array<AciaBridgeEndpoint *, s_kSerialPortCount + 1>              m_serialBridges   = {};
    std::array<bool, s_kSerialPortCount + 1>                              m_serialOnCard    = {};
    std::array<uint16_t, s_kSerialPortCount + 1>                          m_serialTcpPorts  = {};   // each connector's TCP port, 0 for none

    //  The serial port the ImageWriter II is attached to, or 0, and its
    //  endpoint, ticked with the bridges.
    int                                  m_printerPort     = 0;
    AciaPrinterEndpoint                * m_printerEndpoint = nullptr;

    //  The parallel cards by slot, and the slot whose card has the printer,
    //  or 0.
    std::array<class PrinterCard *, s_kSerialPortCount + 1>               m_parallelCards   = {};
    int                                  m_printerSlot     = 0;

    // 4K of glyphs; on the heap, see m_diskStore.
    std::unique_ptr<CharacterRomData>  m_charRom;
    std::string                        m_characterRomOverride;

    SoftSwitchMirror  m_softSwitches;

    MachineRefs  m_refs;

    std::shared_mutex  m_lifetimeLock;

    std::unique_ptr<Apple2eMmu>              m_mmu;
    std::unique_ptr<Apple2cRomBank>          m_apple2cRomBank;
    std::unique_ptr<AppleMouse>              m_mouse;
    std::unique_ptr<Apple2cPlusAccelerator>  m_accelerator;
    std::unique_ptr<SiriusJoyport>           m_joyport;
    std::unique_ptr<ZRam>                    m_zram;
    std::unique_ptr<PremiumSoftCard>         m_premiumSoftCard;
    std::unique_ptr<VideoTiming>             m_videoTiming;

    // On the heap: together they are most of the host's size, and a test
    // that builds two machines on the stack must stay under the analyzer's
    // frame budget.
    std::unique_ptr<DiskImageStore>  m_diskStore;
    std::unique_ptr<MachineConfig>   m_config;
    bool                             m_isEscapeHeld = false;

    // The recorder plugged into the cassette jacks. It is the owner's, not the
    // machine's, so it outlives every rebuild; each new cassette port is
    // connected to it.
    std::unique_ptr<TapeDeck>        m_tapeDeck;
    std::atomic<uint32_t>            m_tapeResetCount { 0 };

    // The ImageWriter II's input, fed by whichever connector it is attached
    // to. The host's, not a device's: the printer's drain thread reads it,
    // so it outlives every rebuild and every change of connector. 64 KB, so
    // on the heap.
    std::unique_ptr<PrinterByteRing>  m_printerRing;
    std::unique_ptr<IDiskFileIo>      m_hostBlockFileIo;
    IDiskFileIo                     * m_blockFileIo        = nullptr;
    WriteProtectProbe                 m_blockProbe;
    std::vector<std::wstring>         m_blockMediaProblems;

    std::vector<Disk2Roms>            m_disk2Roms;
    bool                              m_isBootPending = false;
    int                               m_onceBootSlot  = 0;
    std::string                       m_stockImageFolder;

    std::wstring  m_currentMachineName;
    std::wstring  m_assetBaseDir;

    class RunningCassoRegistry  * m_runningRegistry = nullptr;
};
