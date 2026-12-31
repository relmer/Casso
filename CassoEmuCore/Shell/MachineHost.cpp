#include "Pch.h"

#include "Shell/MachineHost.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Core/ICoprocessor.h"
#include "Core/IParallelProcessor.h"
#include "Core/PathResolver.h"
#include "Core/Prng.h"
#include "Debugger/Reverse/DiskFileChange.h"
#include "Debugger/Reverse/DiskLoad.h"
#include "Debugger/Reverse/HistoryRecorder.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/IAciaEndpoint.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/CharacterRomData.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::MachineHost
//
//  A disk leaving a bay is stamped with the position, and a disk change is
//  a boundary in reverse execution's history. The store frees an image on
//  an eject or a remount, so the controller is pointed again on every bay
//  change rather than by each caller. After a restored state, the bay has
//  the same image and the controller has its restored state.
//
////////////////////////////////////////////////////////////////////////////////

MachineHost::MachineHost() :
    m_diskStore      (std::make_unique<DiskImageStore>()),
    m_config         (std::make_unique<MachineConfig>()),
    m_printerRing    (std::make_unique<PrinterByteRing>()),
    m_connectors     (m_parts.refs, *m_printerRing, *m_config, m_serialLinkReports),
    m_stateStream    (*this, *m_diskStore, *m_config, m_currentMachineName),
    m_runner         (m_parts, m_connectors),
    m_hostInput      (m_parts, m_runner.GetPositionPtr()),
    m_storage        (m_parts, *m_config, *m_diskStore),
    m_outputMute     (m_parts, m_connectors),
    m_observerWiring (m_parts),
    m_tape           (m_parts),
    m_clockPanel     (m_parts, *m_config, m_connectors, m_tape)
{
    m_diskStore->SetPositionSource (m_runner.GetPositionPtr());
    m_diskStore->SetMediaChangeListener ([this] () { OnMediaChanged(); });
    m_connectors.SetChangeListener      ([this] () { OnMediaChanged(); });

    m_diskStore->SetBayChangeSink ([this] (int slot, int drive, BayChange change)
    {
        if (change != BayChange::Restored)
        {
            m_storage.ConnectDiskToController (slot, drive);
        }
    });

    //  The disk log has a row for each disk that goes in or comes out.
    m_diskStore->SetDiskLoadSink ([this] (int slot, int drive, bool isLoaded, const std::string & path)
    {
        RecordDiskLoad ({ DiskLoad::Drive::Floppy525, slot, drive, isLoaded, path });
    });

    m_storage.SetDiskLoadListener   ([this] (const DiskLoad & load)         { RecordDiskLoad (load); });
    m_storage.SetFileChangeListener ([this] (const DiskFileChange & change) { m_hostInput.RecordDiskFileChange (change); });

    m_diskStore->SetLostWriteSink ([this] (int slot, int drive, const std::string & path, const std::vector<Byte> & bytes, bool isWoz)
    {
        m_storage.ReportLostWrite (slot, drive, path, bytes, isWoz);
    });

    m_diskStore->SetDriveWriting ([this] (int slot, int drive)
    {
        const Disk2Controller  * controller = m_storage.FindDiskController (slot);



        return controller != nullptr && controller->IsWriting (drive);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::~MachineHost
//
//  Out of line, where the types of the parts are complete.
//
////////////////////////////////////////////////////////////////////////////////

MachineHost::~MachineHost()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::OnMediaChanged
//
//  A disk change, or a change to what is on a connector.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::OnMediaChanged()
{
    HistoryRecorder  * recorder = m_runner.GetHistoryRecorder();



    if (recorder != nullptr)
    {
        recorder->OnMediaChanged (*this);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::RecordDiskLoad
//
//  A path from the command line or the machine's settings can be relative.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::RecordDiskLoad (DiskLoad load)
{
    load.path = PathResolver::MakeAbsolutePath (load.path, m_storage.GetBlockMediaFileIo().GetWorkingDirectory());

    m_hostInput.RecordDiskLoad (load);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::NoteDebuggerEdit
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::NoteDebuggerEdit()
{
    HistoryRecorder  * recorder = m_runner.GetHistoryRecorder();



    if (recorder != nullptr)
    {
        recorder->OnMachineEdited (*this);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetCpu
//
//  The new CPU watches the opcodes the runner has.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetCpu (std::unique_ptr<EmuCpu> cpu)
{
    m_parts.cpu = std::move (cpu);
    m_runner.ApplyOpcodeWatch();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetPrng
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetPrng (std::unique_ptr<Prng> prng)
{
    m_parts.prng = std::move (prng);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetMmu
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetMmu (std::unique_ptr<Apple2eMmu> mmu)
{
    m_parts.mmu = std::move (mmu);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetApple2cRomBank
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetApple2cRomBank (std::unique_ptr<Apple2cRomBank> romBank)
{
    m_parts.apple2cRomBank = std::move (romBank);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetMouse
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetMouse (std::unique_ptr<AppleMouse> mouse)
{
    m_parts.mouse = std::move (mouse);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetAccelerator
//
//  The memory bus watches the soft switches for the accelerator, so the
//  bus is pointed at the new one before the old one is deleted.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetAccelerator (std::unique_ptr<ICpuClockScaler> accelerator)
{
    m_parts.memoryBus->SetIoObserver (accelerator.get());
    m_parts.accelerator = std::move (accelerator);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetZRam
//
//  The board watches $C073 through the memory bus. The //c Plus accelerator
//  uses the same observer, and no machine has both, so removing a board that
//  isn't there doesn't change the observer.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetZRam (std::unique_ptr<ZRam> zram)
{
    if (zram != nullptr || m_parts.zram != nullptr)
    {
        m_parts.memoryBus->SetIoObserver (zram.get());
    }

    m_parts.zram = std::move (zram);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetPremiumSoftCard
//
//  The card watches $C07E through the memory bus. No other device of a //e
//  uses the observer.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetPremiumSoftCard (std::unique_ptr<PremiumSoftCard> card)
{
    if (card != nullptr || m_parts.premiumSoftCard != nullptr)
    {
        m_parts.memoryBus->SetIoObserver (card.get());
    }

    m_parts.refs.parallelProcessor = card.get();
    m_parts.premiumSoftCard        = std::move (card);

    m_runner.UpdateInstrumented();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetJoyport
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetJoyport (std::unique_ptr<SiriusJoyport> joyport)
{
    m_parts.joyport = std::move (joyport);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetVideoTiming
//
//  Before the machine is built: the build points the video scanner, the
//  keyboard, the soft switches and the mouse at this timing. Replacing it after
//  the build would free the timing they read, so that is a bug in the caller,
//  and the timing in use stays.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetVideoTiming (std::unique_ptr<VideoTiming> videoTiming)
{
    HRESULT  hr      = S_OK;
    bool     isInUse = m_parts.cpu != nullptr && m_parts.videoTiming != nullptr;



    CBRA (!isInUse);

    m_parts.videoTiming = std::move (videoTiming);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ResetMemoryBus
//
//  An empty bus for a machine switch. The build that follows installs the
//  floating-bus source again: without it an unmapped I/O read returns the
//  last byte written, and ProDOS hangs on the //c Plus polling an empty slot
//  4 for a nonzero value.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ResetMemoryBus()
{
    *m_parts.memoryBus = MemoryBus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetPendingPrintDir
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path MachineHost::GetPendingPrintDir() const
{
    std::filesystem::path  dir = std::filesystem::path (m_assetBaseDir) / L"Machines" /
                                 std::filesystem::path (m_currentMachineName) / L"PendingPrint";



    return dir;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::AttachDevices
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::AttachDevices()
{
    m_hostInput.AttachJournal();
    m_observerWiring.AttachAgain();
    m_runner.UpdateInstrumented();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetHeldInputWatch
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetHeldInputWatch (HeldInputWatch * watch)
{
    m_hostInput.SetHeldInputWatch (watch);
    m_runner.SetHeldInputWatch (watch);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::DetachSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::DetachSerialPorts()
{
    m_connectors.DetachSerialPorts();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ClaimDiskOwnership
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ClaimDiskOwnership()
{
    m_diskStore->GetThreadOwnership().Claim();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ReleaseDiskOwnership
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ReleaseDiskOwnership()
{
    m_diskStore->GetThreadOwnership().Release();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SoftReset
//
//  Dirty disks are flushed through the store before the devices reset, so
//  the guest's writes survive a reset and every safeguard on a write
//  applies: not while reverse execution has the disks, nor during a replay
//  of a reset from history. The tape stops, and stays in.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SoftReset()
{
    m_diskStore->SoftReset();

    //  A reset replayed from history is not a reset of the recorder.
    if (!m_hostInput.GetGate().IsHeld())
    {
        m_tape.Stop();
    }

    m_parts.memoryBus->SoftResetAll();

    if (m_parts.refs.coprocessor != nullptr)
    {
        m_parts.refs.coprocessor->Reset();
    }

    if (m_parts.accelerator != nullptr)
    {
        m_parts.accelerator->Reset();
    }

    if (m_parts.mmu != nullptr)
    {
        m_parts.mmu->OnSoftReset();
    }

    m_parts.interruptController.SoftReset();

    // //c IOU mouse: /RESET clears the interrupt latches and enables and
    // shuts the IOU access gate, as at power-on.
    if (m_parts.mouse != nullptr)
    {
        m_parts.mouse->Reset();
    }

    if (m_parts.videoTiming != nullptr)
    {
        m_parts.videoTiming->SoftReset();
    }

    if (m_parts.cpu != nullptr)
    {
        m_parts.cpu->SoftReset();
    }

    // Last, so the window is stamped from the CPU's post-reset counter.
    if (m_parts.joyport != nullptr)
    {
        m_parts.joyport->OnMachineReset();
    }

    PressEscapeForReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::DoesResetNeedControl
//
//  On a ][ or ][ plus the Reset key is connected directly to the processor. The
//  //e, //c and //c Plus reset only with Control down.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHost::DoesResetNeedControl() const
{
    return m_parts.refs.iieKeyboard != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::PressResetKey
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::PressResetKey()
{
    if (!DoesResetNeedControl())
    {
        SoftReset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::PowerCycle
//
//  Refills every DRAM-owning device with the power-on pattern, then runs the
//  reset sequence. Dirty disks are flushed first, so the writes survive;
//  the mounts persist (see DiskImageStore::PowerCycle for the variant that
//  unmounts everything). Not while reverse execution has the disks, nor
//  during a replay of a power cycle from history.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::PowerCycle()
{
    if (m_parts.prng == nullptr)
    {
        return;
    }

    m_tape.Stop();

    // The saves are posted, and a failure is reported from its completion.
    m_diskStore->GetFlusher().SaveAllUnlessHeld();

    m_parts.memoryBus->PowerCycleAll (*m_parts.prng);

    // The Disk II's power cycle points each drive at its empty disk, but the
    // mounts persist: the drives go back to the disks in the bays, which a
    // replayed power cycle must do the same way.
    m_storage.BindDiskDrives();

    if (m_parts.refs.coprocessor != nullptr)
    {
        m_parts.refs.coprocessor->Reset();
    }

    if (m_parts.zram != nullptr)
    {
        m_parts.zram->PowerCycle();
    }

    if (m_parts.premiumSoftCard != nullptr)
    {
        m_parts.premiumSoftCard->PowerCycle (*m_parts.prng);
    }

    if (m_parts.accelerator != nullptr)
    {
        m_parts.accelerator->Reset();
    }

    if (m_parts.mmu != nullptr)
    {
        m_parts.mmu->OnPowerCycle (*m_parts.prng);
    }

    m_parts.interruptController.PowerCycle();

    // //c IOU mouse: latches clear, interrupts masked, IOU access gate shut.
    if (m_parts.mouse != nullptr)
    {
        m_parts.mouse->Reset();
    }

    if (m_parts.videoTiming != nullptr)
    {
        m_parts.videoTiming->PowerCycle (*m_parts.prng);
    }

    if (m_parts.cpu != nullptr)
    {
        m_parts.cpu->PowerCycle (*m_parts.prng);
    }

    m_runner.SetBootSlot (m_config != nullptr ? m_config->bootSlot : 0);

    // After the CPU's power cycle, which is what fills main RAM.
    ApplyPowerOnOverrides();

    // Last: the CPU's power cycle zeroes the cycle counter, and the window
    // is measured from that zero.
    if (m_parts.joyport != nullptr)
    {
        m_parts.joyport->OnMachineReset();
    }

    PressEscapeForReset();

    m_startMonitor.OnPowerCycle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::PressEscapeForReset
//
//  Esc is down when the user holds it through the reset, and whenever the
//  machine's accelerator is turned off in its settings.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::PressEscapeForReset()
{
    bool  isAcceleratorOff = m_parts.accelerator != nullptr && m_config != nullptr && !m_config->accelerator;



    if ((m_isEscapeHeld || isAcceleratorOff) && m_parts.refs.iieKeyboard != nullptr)
    {
        m_parts.refs.iieKeyboard->HoldEscapeThroughReset();
    }

    m_isEscapeHeld = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::Reboot
//
//  A cold start of the software without a power cycle: memory, cards and
//  disks stay. Each model's ROM goes through the same cold start a user
//  gets from the keyboard.
//
//  A //e or //c is reset with Open Apple down through the reset, as with
//  Ctrl+Open Apple+Reset.
//
//  On a ][+, the power-up byte at $03F4 is set to fail the Autostart ROM's
//  warm-start check before the ROM runs, so the ROM cold-starts and boots.
//
//  A ]['s monitor has no warm-start check and doesn't boot a disk. After its
//  reset, the CPU jumps to the startup disk controller's ROM at $Cn00 once
//  the monitor waits at its prompt, as if a user typed C600G. The reset
//  vector the CPU has just loaded is $FF59 only on that ROM. With no disk
//  controller the reset alone is the reboot.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::Reboot()
{
    constexpr Word  kOldMonitorReset = 0xFF59;
    constexpr Word  kSoftEntryHi     = 0x03F3;
    constexpr Word  kPowerUpByte     = 0x03F4;
    constexpr Byte  kPowerUpXor      = 0xA5;



    Apple2eKeyboard  * keyboard = m_parts.refs.iieKeyboard;
    bool               isOldRom = false;
    Byte               validTag = 0;



    if (keyboard != nullptr)
    {
        keyboard->HoldAppleKeysThroughReset (true, false);
    }

    SoftReset();

    isOldRom = keyboard == nullptr && m_parts.cpu != nullptr && m_parts.cpu->GetPC() == kOldMonitorReset;

    if (isOldRom)
    {
        m_runner.SetBootSlot (GetStartupDiskSlot());
    }
    else if (keyboard == nullptr)
    {
        validTag = static_cast<Byte> (m_parts.memoryBus->ReadByte (kSoftEntryHi) ^ kPowerUpXor);
        m_parts.memoryBus->WriteByte (kPowerUpByte, static_cast<Byte> (~validTag));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetStartupDiskSlot
//
//  The slot a temporary machine was set to start, or else the first enabled
//  Disk II controller's; 0 for none.
//
////////////////////////////////////////////////////////////////////////////////

int MachineHost::GetStartupDiskSlot() const
{
    int  slot = 0;



    if (m_config == nullptr)
    {
        return 0;
    }

    slot = m_config->bootSlot;

    for (const SlotConfig & entry : m_config->slots)
    {
        if (slot == 0 && entry.enabled && entry.device == kpszDiskIiDevice)
        {
            slot = entry.slot;
        }
    }

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetStateParts
//
//  The fixed save and load order. The CPU comes first, because devices
//  compare their saved cycle stamps against its counter. Mounted disks come
//  before the slot cards, so the Disk II controller loads against restored
//  media. The keyboard is one owned device, so it is saved once, through its
//  most derived type. Device wiring is not here: the machine builder made it.
//  Filled into the caller's list, whose capacity is reused from call to
//  call, so a save doesn't allocate for it.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::GetStateParts (std::vector<IMachineState *> & outParts)
{
    IMachineState  * optional[] =
    {
        m_parts.mmu.get(),
        m_parts.apple2cRomBank.get(),
        m_parts.videoTiming.get(),
        m_parts.mouse.get(),
        m_parts.joyport.get(),
        m_parts.accelerator.get(),
        m_parts.zram.get(),
        m_parts.premiumSoftCard.get(),
    };
    IMachineState  * device     = nullptr;
    DiskImage      * image      = nullptr;
    int              slot       = 0;
    int              drive      = 0;



    outParts.clear();

    if (m_parts.cpu != nullptr)
    {
        outParts.push_back (m_parts.cpu.get());
    }

    outParts.push_back (&m_parts.interruptController);
    outParts.push_back (m_parts.memoryBus.get());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            image = m_diskStore->IsMounted (slot, drive) ? m_diskStore->GetImage (slot, drive) : nullptr;

            if (image != nullptr)
            {
                outParts.push_back (image);
            }
        }
    }

    for (IMachineState * part : optional)
    {
        if (part != nullptr)
        {
            outParts.push_back (part);
        }
    }

    for (const std::unique_ptr<MemoryDevice> & owned : m_parts.ownedDevices)
    {
        device = dynamic_cast<IMachineState *> (owned.get());

        if (device != nullptr)
        {
            outParts.push_back (device);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetRomIdentity
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineHost::GetRomIdentity() const
{
    const CxxxRomRouter  * router = (m_parts.mmu != nullptr) ? m_parts.mmu->GetCxxxRouter() : nullptr;



    return m_romIdentity.Get (m_parts.ownedDevices, router, m_parts.apple2cRomBank.get(), m_storage.GetBootRoms());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::HasRomIdentity
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHost::HasRomIdentity (uint64_t identity) const
{
    const CxxxRomRouter  * router = (m_parts.mmu != nullptr) ? m_parts.mmu->GetCxxxRouter() : nullptr;



    return m_romIdentity.IsMatch (identity, m_parts.ownedDevices, router, m_parts.apple2cRomBank.get(), m_storage.GetBootRoms());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ApplyPowerOnOverrides
//
//  Bytes whose power-on contents software reads before writing, and which the
//  fill must not set.
//
//  $03F2-$03F4: the autostart ROM treats a reset as warm, and jumps through
//  the soft-entry vector at $03F2, when the power-up byte at $03F4 equals the
//  vector's high byte XOR $A5. Zeroing all three fails that check, so a power
//  cycle always cold-boots. Without it, a power-on fill that happened to pass
//  sent the ROM into garbage with the screen never cleared (GH #157).
//
//  $4E/$4F: the monitor's random seed, counted up while the ROM waits for a
//  key. A disk that autostarts never waits, so a program that seeds from it
//  reads the fill, and the pattern puts 00 00 here. Pooyan loops forever on a
//  zero seed, so each byte is forced nonzero, the rest of it from the Prng.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ApplyPowerOnOverrides()
{
    constexpr Word  kSoftEntryLo  = 0x03F2;
    constexpr Word  kPowerUpByte  = 0x03F4;
    constexpr Word  kRandomSeedLo = 0x004E;
    constexpr Word  kRandomSeedHi = 0x004F;
    constexpr Byte  kNonzeroBit   = 0x20;



    MemoryBus  & bus     = *m_parts.memoryBus;
    Prng       & prng    = *m_parts.prng;
    Word         address = 0;



    for (address = kSoftEntryLo; address <= kPowerUpByte; address++)
    {
        bus.WriteByte (address, 0);
    }

    bus.WriteByte (kRandomSeedLo, static_cast<Byte> (kNonzeroBit | prng.NextByte()));
    bus.WriteByte (kRandomSeedHi, static_cast<Byte> (kNonzeroBit | prng.NextByte()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::IsAnyDriveWriting
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHost::IsAnyDriveWriting() const
{
    bool  isWriting = false;



    for (const Disk2Controller * controller : m_parts.refs.diskControllers)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            isWriting = isWriting || controller->IsWriting (drive);
        }
    }

    for (const Sony35Drive * drive : m_parts.refs.floppy35Drives)
    {
        isWriting = isWriting || drive->IsWriting();
    }

    return isWriting;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::FinishDiskWrites
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHost::FinishDiskWrites()
{
    uint64_t  spent      = 0;
    bool      isRunnable = m_parts.cpu != nullptr && !m_diskStore->GetFlusher().IsBehindLive();



    while (isRunnable && spent < kMostWriteCycles && IsAnyDriveWriting())
    {
        spent += m_runner.StepOne();
    }

    return !IsAnyDriveWriting();
}
