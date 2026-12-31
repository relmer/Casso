#include "Pch.h"

#include "Debugger/MachineDebugTarget.h"

#include "Core/Cpu65C02.h"
#include "Core/DeviceDisplayNames.h"
#include "Core/ICoprocessor.h"
#include "Core/TextEncoding.h"
#include "Debugger/DebugZ80.h"
#include "Debugger/IRunDriver.h"
#include "Devices/RamDevice.h"
#include "IZ80DebugInfo.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/ExpansionRomBus.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Machines/Apple2/Common/Z80AddressMap.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::MachineDebugTarget
//
////////////////////////////////////////////////////////////////////////////////

MachineDebugTarget::MachineDebugTarget (MachineHost & host) :
    m_host    (host),
    m_view    (host),
    m_runHook (host, m_view),
    m_trace   (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::~MachineDebugTarget
//
//  The bus and the CPU hold the heat map while it is on, so it goes off with
//  this target.
//
////////////////////////////////////////////////////////////////////////////////

MachineDebugTarget::~MachineDebugTarget()
{
    SetHeatMapOn (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetHeatMapOn
//
//  On, the bus puts every page on its watched path, so every read the CPU
//  makes reaches it, and the CPU reports each fetch, read and write to the
//  map; the bus's own readers, such as the video modes, are not counted. Off
//  gives both back, so the CPU reads its pages inline again and reports to
//  nobody. A CPU not on the bus has nothing to report. The map counts from
//  the machine's position when it comes on, and its history hears of both.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetHeatMapOn (bool on)
{
    EmuCpu  * cpu         = m_host.GetCpu();
    bool      isConnected = false;



    if (on == m_heat.IsOn() || cpu == nullptr)
    {
        return;
    }

    if (on)
    {
        m_heat.SetPositionSource (m_host.GetRunner().GetPositionPtr());
        m_heat.Start (GetInstructionSet(), GetHistoryCycleCount());

        isConnected = TryConnectHeatMap (m_host, &m_heat);

        if (!isConnected)
        {
            m_heat.Stop();
            return;
        }

        m_heatHistory.OnMapStarted();
        return;
    }

    isConnected = TryConnectHeatMap (m_host, nullptr);
    IGNORE_RETURN_VALUE (isConnected, false);

    m_heatHistory.OnMapStopped();
    m_heat.Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryConnectHeatMap
//
//  A map puts every page of the machine's bus on its watched path and takes
//  the CPU's reports of each fetch, read and write; null gives both back.
//  False when the machine's CPU is not on its bus.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryConnectHeatMap (
    MachineHost    & host,
    AccessHeatMap  * map)
{
    EmuCpu           * cpu     = host.GetCpu();
    MemoryBusCpu     * busCpu  = (cpu != nullptr) ? dynamic_cast<MemoryBusCpu *> (cpu->GetCpu()) : nullptr;
    ICoprocessor     * z80     = host.GetRefs().coprocessor;
    PremiumSoftCard  * premium = host.GetPremiumSoftCard();



    if (busCpu == nullptr)
    {
        return false;
    }

    host.GetMemoryBus().SetAllPagesWatched (map != nullptr);
    busCpu->SetAccessSink (map);
    busCpu->GetFetchObservers().SetFetchSink (map);

    if (z80 != nullptr)
    {
        z80->GetZ80().SetAccessSink (map != nullptr ? map->GetZ80Sink (false) : nullptr);
    }

    if (premium != nullptr)
    {
        premium->GetZ80().SetAccessSink (map != nullptr ? map->GetZ80Sink (true) : nullptr);
    }

    if (map != nullptr)
    {
        map->SetCycleSource (cpu->GetCycleCounterPtr(), cpu->GetCycleBasePtr());
        ConfigureBankMap (host, map->GetBankMap());
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::ConfigureBankMap
//
//  The machine's RAM, each buffer where it stands in its bank's space: main
//  RAM, which is the CPU's own memory on a ][ or ][+ and a RAM device's on
//  the //e, aux RAM where the MMU has it, and the language card's banks.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::ConfigureBankMap (
    MachineHost   & host,
    HeatBankMap   & bankMap)
{
    constexpr Word        kLowRamSize = 0xC000;
    constexpr Word        kBank1Index = 0xC000;
    constexpr Word        kBank2Index = 0xD000;
    constexpr Word        kHighIndex  = 0xE000;
    constexpr size_t      kBankSize   = 0x1000;
    constexpr size_t      kHighSize   = 0x2000;
    EmuCpu              * cpu         = host.GetCpu();
    RamDevice           * mainRam     = host.GetRefs().mainRamDev;
    Apple2eMmu          * mmu         = host.GetMmu();
    const LanguageCard  * card        = host.GetRefs().languageCard;



    bankMap.Clear();
    bankMap.SetBus    (&host.GetMemoryBus());
    bankMap.SetHasZ80 (host.GetRefs().coprocessor != nullptr || host.GetPremiumSoftCard() != nullptr);

    if (cpu != nullptr && mmu == nullptr)
    {
        bankMap.AddRegion (cpu->GetMemory(), kLowRamSize, HeatSpace::Main, 0);
    }

    if (mainRam != nullptr)
    {
        bankMap.AddRegion (mainRam->GetData(), (size_t) (mainRam->GetEnd() - mainRam->GetStart()) + 1, HeatSpace::Main, mainRam->GetStart());
    }

    if (mmu != nullptr)
    {
        bankMap.AddRegion   (mmu->GetAuxBuffer(), kLowRamSize, HeatSpace::Aux, 0);
        bankMap.SetAuxBanks (mmu);
    }

    if (card == nullptr)
    {
        return;
    }

    bankMap.SetLanguageCard (card);

    for (bool isAux : { false, true })
    {
        HeatSpace  space = isAux ? HeatSpace::Aux : HeatSpace::Main;



        if (isAux && mmu == nullptr)
        {
            continue;
        }

        bankMap.AddRegion (card->GetBank1   (isAux), kBankSize, space, kBank1Index);
        bankMap.AddRegion (card->GetBank2   (isAux), kBankSize, space, kBank2Index);
        bankMap.AddRegion (card->GetHighRam (isAux), kHighSize, space, kHighIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::ClearHeatMap
//
//  After a machine switch the CPU that held the map is gone; the new bus is
//  given back its pages and the map is forgotten. A state loaded into the
//  same machine has the same CPU, so its sinks are taken off the map.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::ClearHeatMap()
{
    bool  isConnected = m_heat.IsOn() && TryConnectHeatMap (m_host, nullptr);



    IGNORE_RETURN_VALUE (isConnected, false);

    m_host.GetMemoryBus().SetAllPagesWatched (false);
    m_heatHistory.OnMapStopped();
    m_heat.Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::AttachHistory
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::AttachHistory (
    KeyframeStore   * keyframes,
    IHeatRebuilder  * rebuilder)
{
    m_heatHistory.Attach       (keyframes);
    m_heatHistory.SetRebuilder (rebuilder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::LookUpHeatMapAccess
//
//  History looks it up when the map follows history, and the map alone says
//  otherwise.
//
////////////////////////////////////////////////////////////////////////////////

HeatAccessState MachineDebugTarget::LookUpHeatMapAccess (
    HeatSpace          space,
    bool               isWrite,
    Word               address,
    HeatLastAccess   & outAccess)
{
    if (m_heatHistory.IsAttached())
    {
        return m_heatHistory.LookUpLastAccess (space, isWrite, address, outAccess);
    }

    return m_heat.GetLastAccess (space, isWrite, address, outAccess);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetUnwrittenBreak
//
//  Only the heat map knows which RAM has been written, so arming the break
//  turns it on; disarming leaves it as it is, for its pane to decide.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetUnwrittenBreak (bool isArmed)
{
    m_heat.SetUnwrittenBreak (isArmed);

    if (!isArmed)
    {
        m_heat.ClearUnwrittenStop();
        return;
    }

    SetHeatMapOn (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::FoldHeatMap
//
//  A rebuilt heat that has come in is merged first.
//
////////////////////////////////////////////////////////////////////////////////

const AccessHeatMap * MachineDebugTarget::FoldHeatMap()
{
    if (!m_heat.IsOn())
    {
        return nullptr;
    }

    m_heatHistory.Service();

    m_heat.Fold (GetHistoryCycleCount());
    return &m_heat;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetRunDriver
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetRunDriver (IRunDriver * driver)
{
    m_driver = driver;

    if (m_driver != nullptr)
    {
        m_driver->SetRunObserver (m_observer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetRegisters
//
////////////////////////////////////////////////////////////////////////////////

Cpu6502Registers MachineDebugTarget::GetRegisters() const
{
    return m_host.GetCpu()->GetCpu6502()->GetRegisters();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetRegisters
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetRegisters (const Cpu6502Registers & registers)
{
    m_host.GetCpu()->GetCpu6502()->SetRegisters (registers);
    m_host.NoteDebuggerEdit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::HasZ80
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::HasZ80() const
{
    return DebugZ80::Find (m_host).cpu != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::IsZ80Exclusive
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::IsZ80Exclusive() const
{
    return DebugZ80::Find (m_host).isExclusive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetNextProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor MachineDebugTarget::GetNextProcessor() const
{
    return DebugZ80::Find (m_host).isNext ? DebugProcessor::Z80 : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetActiveProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor MachineDebugTarget::GetActiveProcessor() const
{
    DebugZ80  z80      = DebugZ80::Find (m_host);
    bool      isActive = (z80.premiumCard != nullptr) ? z80.premiumCard->IsRunning() : z80.isNext;



    return isActive ? DebugProcessor::Z80 : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetZ80Registers
//
////////////////////////////////////////////////////////////////////////////////

Z80Registers MachineDebugTarget::GetZ80Registers() const
{
    const IZ80DebugInfo  * cpu = DebugZ80::Find (m_host).cpu;



    return (cpu != nullptr) ? cpu->GetRegisters() : Z80Registers();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetZ80Registers
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetZ80Registers (const Z80Registers & registers)
{
    IZ80DebugInfo  * cpu = DebugZ80::Find (m_host).cpu;



    if (cpu != nullptr)
    {
        cpu->SetRegisters (registers);
        m_host.NoteDebuggerEdit();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryPeek
//
//  Peek, poke and region go through the side-effect-free view.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryPeek (Word address, Byte & value) const
{
    return m_view.TryPeek (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryPeekIo (Word address, Byte & value) const
{
    return m_view.TryPeekIo (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryPeekRom
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryPeekRom (Word address, Byte & value) const
{
    return m_view.TryPeekRom (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryPoke
//
//  A byte the debugger writes counts as written for the heat map.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryPoke (Word address, Byte value)
{
    bool  isPoked = m_view.TryPoke (address, value);



    if (isPoked)
    {
        m_host.NoteDebuggerEdit();
        m_heat.NoteHostWrite (address);
    }

    return isPoked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::NoteHostFile
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::NoteHostFile (const std::wstring & path)
{
    m_host.GetStartMonitor().NoteHostFile (TextEncoding::WideToNarrow (path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryPatch
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryPatch (Word address, Byte value)
{
    bool  isPatched = m_view.TryPatch (address, value);



    if (isPatched)
    {
        m_host.NoteDebuggerEdit();
        m_heat.NoteHostWrite (address);
    }

    return isPatched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetRegion
//
////////////////////////////////////////////////////////////////////////////////

MemoryRegion MachineDebugTarget::GetRegion (Word address) const
{
    return m_view.GetRegion (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TakeMemoryImage
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::TakeMemoryImage (DebugMemoryImage & image) const
{
    m_view.CopyAll (image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::ReadIo
//
//  Real bus access, with its side effects, for IN. The access is the
//  debugger's, not the program's: the trace marks it as the host's, so it
//  does not attach to the last traced instruction, and the watch sink does
//  not see it, so it records no watchpoint hit.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineDebugTarget::ReadIo (Word address)
{
    MemoryBus   & bus   = m_host.GetMemoryBus();
    IWatchSink  * sink  = bus.GetWatchSink();
    Byte          value = 0;



    m_trace.SetHostAccess (true);
    bus.SetWatchSink (nullptr);
    value = bus.ReadByte (address);
    bus.SetWatchSink (sink);
    m_trace.SetHostAccess (false);

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::WriteIo
//
//  Real bus access, for OUT, kept out of the trace and the watchpoints as
//  IN is.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::WriteIo (Word address, Byte value)
{
    MemoryBus   & bus  = m_host.GetMemoryBus();
    IWatchSink  * sink = bus.GetWatchSink();



    m_trace.SetHostAccess (true);
    bus.SetWatchSink (nullptr);
    bus.WriteByte (address, value);
    bus.SetWatchSink (sink);
    m_trace.SetHostAccess (false);

    m_host.NoteDebuggerEdit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetSoftSwitches
//
//  The video switches every machine has, then the //e's, the MMU's banking
//  switches, and the language card's state, each only where the machine has
//  the part.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::GetSoftSwitches (std::vector<SoftSwitch> & switches) const
{
    const MachineRefs            & refs = m_host.GetRefs();
    const Apple2eMmu             * mmu  = m_host.GetMmu();
    const AppleSoftSwitchBank    * bank = refs.softSwitches;
    const Apple2eSoftSwitchBank  * iie  = refs.iieSoftSwitches;
    const LanguageCard           * lc   = refs.languageCard;



    switches.clear();

    if (bank != nullptr)
    {
        switches.push_back ({ "TEXT",  !bank->IsGraphicsMode() });
        switches.push_back ({ "MIXED", bank->IsMixedMode() });
        switches.push_back ({ "PAGE2", bank->IsPage2() });
        switches.push_back ({ "HIRES", bank->IsHiresMode() });
    }

    if (iie != nullptr)
    {
        switches.push_back ({ "80COL",      iie->Is80ColMode() });
        switches.push_back ({ "DHIRES",     iie->IsDoubleHiRes() });
        switches.push_back ({ "ALTCHARSET", iie->IsAltCharSet() });
    }

    if (mmu != nullptr)
    {
        switches.push_back ({ "RAMRD",     mmu->GetRamRd() });
        switches.push_back ({ "RAMWRT",    mmu->GetRamWrt() });
        switches.push_back ({ "ALTZP",     mmu->GetAltZp() });
        switches.push_back ({ "80STORE",   mmu->Get80Store() });
        switches.push_back ({ "INTCXROM",  mmu->GetIntCxRom() });
        switches.push_back ({ "SLOTC3ROM", mmu->GetSlotC3Rom() });
        switches.push_back ({ "INTC8ROM",  mmu->GetIntC8Rom() });
    }

    if (lc != nullptr)
    {
        switches.push_back ({ "LCREAD",  lc->IsReadRam() });
        switches.push_back ({ "LCWRITE", lc->IsWriteRam() });
        switches.push_back ({ "LCBANK2", lc->IsBank2() });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryGetExpansionRomSlot
//
//  From the cards' shared expansion space. On a machine with slots the slot
//  is 0 when no card's expansion ROM is selected, or no card has one. A
//  machine with no slots returns false.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryGetExpansionRomSlot (int & slot) const
{
    return m_view.TryGetExpansionRomSlot (slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetRunObserver
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetRunObserver (IRunObserver * observer)
{
    m_observer = observer;

    if (m_driver != nullptr)
    {
        m_driver->SetRunObserver (observer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::StartRun
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineDebugTarget::StartRun (const RunRequest & request)
{
    HRESULT  hr = S_OK;



    CBRAEx (m_driver, E_UNEXPECTED);

    hr = m_driver->Start (request);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::RequestPause
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::RequestPause()
{
    if (m_driver != nullptr)
    {
        m_driver->Pause();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::IsPausePending
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::IsPausePending() const
{
    return m_driver != nullptr && m_driver->IsPausePending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetHookInstalled
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetHookInstalled (bool installed)
{
    m_host.GetRunner().SetDebugHook (installed ? &m_runHook : nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetOpcodeWatch
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetOpcodeWatch (const bool * opcodes, IOpcodeWatcher * watcher)
{
    m_host.GetRunner().SetOpcodeWatch (opcodes, watcher);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetZ80Watcher
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetZ80Watcher (IZ80InstructionWatcher * watcher)
{
    m_host.GetRunner().SetZ80Watcher (watcher);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetStopConditions
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetStopConditions (DebugHook * conditions)
{
    m_runHook.SetConditions (conditions);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetWatchedPages
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetWatchedPages (const WatchedPages & pages)
{
    for (size_t page = 0; page < pages.size(); ++page)
    {
        m_host.GetMemoryBus().SetWatchedPage ((int) page, pages[page]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetWatchSink
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetWatchSink (IWatchSink * sink)
{
    PremiumSoftCard  * card = m_host.GetPremiumSoftCard();



    m_host.GetMemoryBus().SetWatchSink (sink);

    //  The next SetWatchedPages connects the card to a new sink.
    if (card != nullptr)
    {
        card->SetWatch (nullptr, {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetVideoPosition
//
////////////////////////////////////////////////////////////////////////////////

VideoPosition MachineDebugTarget::GetVideoPosition() const
{
    const VideoTiming  * timing   = m_host.GetVideoTiming();
    VideoPosition        position;



    if (timing != nullptr)
    {
        position.scanline    = timing->GetCurrentScanline();
        position.cycleInLine = timing->GetHorizontalPos();
    }

    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetTapeDeck
//
//  A machine with no cassette jacks, the //c, has no deck to drive.
//
////////////////////////////////////////////////////////////////////////////////

TapeDeck * MachineDebugTarget::GetTapeDeck()
{
    return (m_host.GetRefs().cassettePort != nullptr) ? &m_host.GetTape().GetDeck() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetDiskBays
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> MachineDebugTarget::GetDiskBays() const
{
    return m_host.GetStorage().GetDiskBays();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetDiskEventSink
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetDiskEventSink (int bay, IDisk2EventSink * sink)
{
    Disk2Controller  * controller = m_host.GetStorage().FindDiskController (bay);



    if (controller != nullptr)
    {
        controller->SetEventSink (ObserverSlot::Breakpoints, sink);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryGetDiskState
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryGetDiskState (int bay, DebugDiskState & state) const
{
    Disk2Controller  * controller = m_host.GetStorage().FindDiskController (bay);
    DiskImage        * disk       = nullptr;



    if (controller == nullptr)
    {
        return false;
    }

    state               = DebugDiskState();
    state.slot          = controller->GetSlot();
    state.selectedDrive = controller->GetLines().GetActiveDrive();
    state.isMotorOn     = controller->GetLines().IsMotorOn();
    state.isWriteMode   = controller->GetLines().IsQ7();
    state.phases        = controller->GetLines().GetPhases();

    for (int drive = 0; drive < Disk2Controller::kDriveCount; drive++)
    {
        disk                      = controller->GetDrive (drive).GetDisk();
        state.quarterTrack[drive] = controller->GetDrive (drive).GetQuarterTrack();
        state.isProtected[drive]  = disk != nullptr && disk->IsWriteProtected();
        state.hasDisk[drive]      = disk != nullptr && disk->IsLoaded();
        state.imageName[drive]    = (disk != nullptr && disk->IsLoaded()) ? disk->GetFilePath() : std::string();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetDiskRecord
//
////////////////////////////////////////////////////////////////////////////////

const Disk2NibbleRecord * MachineDebugTarget::GetDiskRecord (int bay) const
{
    Disk2Controller  * controller = m_host.GetStorage().FindDiskController (bay);



    return (controller != nullptr) ? &controller->GetRecorder().GetNibbleRecord() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::PeekDiskNibbles
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::PeekDiskNibbles (int bay, int drive, int count, std::vector<Byte> & nibbles, bool & isRandom) const
{
    Disk2Controller  * controller = m_host.GetStorage().FindDiskController (bay);



    if (controller == nullptr || drive < 0 || drive >= Disk2Controller::kDriveCount)
    {
        return false;
    }

    controller->GetDrive (drive).GetEngine().PeekNibbles (count, nibbles, isRandom);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetInstructionAddress
//
////////////////////////////////////////////////////////////////////////////////

Word MachineDebugTarget::GetInstructionAddress() const
{
    return (m_host.GetCpu() != nullptr) ? *m_host.GetCpu()->GetInstructionStartPtr() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetBusCycle
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineDebugTarget::GetBusCycle() const
{
    return *m_host.GetCpu()->GetBusCyclePtr();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetCycleCount
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineDebugTarget::GetCycleCount() const
{
    return m_host.GetCpu()->GetTotalCycles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetHistoryCycleCount
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineDebugTarget::GetHistoryCycleCount() const
{
    return m_host.GetCpu()->GetHistoryCycles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetLastPenalties
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineDebugTarget::GetLastPenalties() const
{
    return m_host.GetCpu()->GetLastPenalties();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryGetLastBranch
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryGetLastBranch (Word & from) const
{
    return m_host.GetCpu()->TryGetLastBranch (from);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryGetLastBranchTarget
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryGetLastBranchTarget (Word & to) const
{
    return m_host.GetCpu()->TryGetLastBranchTarget (to);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetCpuKind
//
////////////////////////////////////////////////////////////////////////////////

DebugCpuKind MachineDebugTarget::GetCpuKind() const
{
    const Cpu6502  * cpu = m_host.GetCpu()->GetCpu6502();



    return dynamic_cast<const Cpu65C02 *> (cpu) != nullptr ? DebugCpuKind::M65C02 : DebugCpuKind::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetInstructionSet
//
////////////////////////////////////////////////////////////////////////////////

const Microcode * MachineDebugTarget::GetInstructionSet() const
{
    return m_host.GetCpu()->GetCpu6502()->GetInstructionSet();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetMachineInfo
//
//  The machine's name, its devices' bus registers, the card and ROM file in
//  each slot that is turned on, the system ROM's file, and each Disk II
//  card's two drives, with an empty entry for an empty drive. A machine
//  with no Disk II controller has no drives.
//
////////////////////////////////////////////////////////////////////////////////

DebugMachineInfo MachineDebugTarget::GetMachineInfo() const
{
    static constexpr int    kDiskSlot = DebugMachineInfo::kMainDiskSlot;
    const std::wstring    & name      = m_host.GetCurrentMachineName();
    const DiskImageStore  & disks     = m_host.GetDiskStore();
    DebugMachineInfo        info;



    info.name = TextEncoding::WideToNarrow (name);

    for (const IDiagnosticsProvider * provider : GetDiagnosticsProviders())
    {
        provider->AddIoRegisters (info.ioRegisters);
    }

    info.machineId       = m_host.GetConfig().machineId;
    info.hasBankedMemory = m_host.GetMmu() != nullptr || m_host.GetRefs().languageCard != nullptr;

    for (const SlotConfig & slot : m_host.GetConfig().slots)
    {
        if (!slot.enabled || slot.slot < 0 || slot.slot >= (int) info.slotCards.size())
        {
            continue;
        }

        if (!slot.device.empty())
        {
            info.slotCards[(size_t) slot.slot] = DeviceDisplayNames::Get (slot.device);
        }
    }

    if (m_host.GetRefs().diskController == nullptr)
    {
        return info;
    }

    for (int drive = 0; drive < DiskBayTable::kDriveCount; ++drive)
    {
        info.disks.push_back (disks.IsMounted (kDiskSlot, drive) ? disks.GetSourcePath (kDiskSlot, drive) : std::string());
    }

    for (int bay : GetDiskBays())
    {
        for (int drive = 0; bay != kDiskSlot && drive < DiskBayTable::kDriveCount; ++drive)
        {
            info.secondCardDisks.push_back ({ bay, drive, disks.IsMounted (bay, drive) ? disks.GetSourcePath (bay, drive) : std::string() });
        }
    }

    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::InjectKey
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::InjectKey (Byte key)
{
    if (m_host.GetRefs().keyboard != nullptr)
    {
        m_host.GetRefs().keyboard->PressKey (key);
        m_host.NoteDebuggerEdit();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::IsKeyPending
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::IsKeyPending() const
{
    const AppleKeyboard  * keyboard = m_host.GetRefs().keyboard;



    return keyboard != nullptr && !keyboard->IsStrobeClear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetTraceOn
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetTraceOn (bool on)
{
    if (on)
    {
        m_trace.On();
    }
    else
    {
        m_trace.Off();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetTraceWindow
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::GetTraceWindow (size_t first, size_t count, std::vector<TraceRecord> & entries) const
{
    m_trace.GetWindow (first, count, entries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::StartTraceSearch
//
//  Each entry is matched as a record, the way the trace's windows return it.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::StartTraceSearch (size_t first, bool isForward, const TraceMatchFn & matches)
{
    m_trace.StartSearch (first, isForward, [matches] (const CpuTrace::Entry & entry) { return matches (TraceController::MakeRecord (entry)); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetDiagnosticsProviders
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const IDiagnosticsProvider *> MachineDebugTarget::GetDiagnosticsProviders() const
{
    return m_host.GetClockPanel().GetProviders();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::GetMockingboardBases
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> MachineDebugTarget::GetMockingboardBases() const
{
    std::vector<Word>  bases;



    for (const MockingboardCard * card : m_host.GetRefs().mockingboards)
    {
        bases.push_back (card->GetStart());
    }

    return bases;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryGetZ80Address
//
//  A Premium SoftCard IIe's memory is at a 6502 address only while the soft
//  switches select it.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryGetZ80Address (Word address, BusAccess access, Word & z80Address) const
{
    MemoryBus  & bus  = m_host.GetMemoryBus();
    DebugZ80     z80  = DebugZ80::Find (m_host);
    Byte       * page = (access == BusAccess::Read) ? bus.GetShadowReadPage (address) : bus.GetShadowWritePage (address);



    if (z80.isExclusive)
    {
        z80Address = Z80AddressMap::ToZ80 (address);
        return true;
    }

    z80Address = 0;
    return z80.premiumCard != nullptr && page != nullptr && z80.premiumCard->TryGetZ80Address (page + (address & 0xFF), z80Address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::TryGet6502Address
//
//  A Premium SoftCard IIe's Z80 has no address for the 6502's memory.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineDebugTarget::TryGet6502Address (Word z80Address, Word & address) const
{
    bool  isExclusive = DebugZ80::Find (m_host).isExclusive;



    address = isExclusive ? Z80AddressMap::ToApple (z80Address) : (Word) 0;
    return isExclusive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget::SetWatchedZ80Pages
//
//  A Premium SoftCard IIe's Z80 accesses its memory without the bus, so the
//  card reports those. The 6502 accesses the same memory at the same address,
//  or with address bit 15 inverted.
//
////////////////////////////////////////////////////////////////////////////////

void MachineDebugTarget::SetWatchedZ80Pages (const WatchedPages & z80Pages, WatchedPages & pages)
{
    static constexpr size_t  kInvertedPage = 0x80;
    DebugZ80                 z80           = DebugZ80::Find (m_host);
    PremiumSoftCard        * card          = m_host.GetPremiumSoftCard();
    bool                     isCardWatched = z80.premiumCard != nullptr && std::ranges::contains (z80Pages, true);



    for (size_t page = 0; page < z80Pages.size(); page++)
    {
        if (!z80Pages[page])
        {
            continue;
        }

        if (z80.isExclusive)
        {
            pages[Z80AddressMap::ToApple ((Word) (page << 8)) >> 8] = true;
        }
        else if (z80.premiumCard != nullptr)
        {
            pages[page]                 = true;
            pages[page ^ kInvertedPage] = true;
        }
    }

    if (card != nullptr)
    {
        card->SetWatch (isCardWatched ? m_host.GetMemoryBus().GetWatchSink() : nullptr, z80Pages);
    }
}
