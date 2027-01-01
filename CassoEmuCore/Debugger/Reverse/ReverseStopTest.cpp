#include "Pch.h"

#include "Debugger/Reverse/ReverseStopTest.h"
#include "Shell/MachineHost.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DiskCallVector.h"
#include "Debugger/EffectiveAddress.h"
#include "Debugger/Z80AccessPredictor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::ReverseStopTest
//
////////////////////////////////////////////////////////////////////////////////

ReverseStopTest::ReverseStopTest (DebugSession & session) :
    m_session      (session),
    m_contextZ80   (session, DebugProcessor::Z80),
    m_disk         (session.GetBreakpoints(), session.GetTarget()),
    m_basic        (session.GetBreakpoints()),
    m_pascalMemory (session.GetTarget()),
    m_pascal       (session.GetBreakpoints(), m_pascalMemory)
{
    m_disk.SetReplay();
    m_basic.SetReplay();
    m_pascal.SetReplay();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::GetDiskSink
//
//  The stop test's listener for the card in a bay, while a disk breakpoint other than a call
//  is enabled.
//
////////////////////////////////////////////////////////////////////////////////

IDisk2EventSink * ReverseStopTest::GetDiskSink (int bay)
{
    m_disk.Refresh();

    return m_disk.IsArmed() ? m_disk.GetSink (bay) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::CanStopIn
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::CanStopIn (const StretchSummary & summary)
{
    DebugHookFilter::Table  fetchPages    = {};
    bool                    isPascalFetch = false;



    //  This is before the first replay, which is where the step is taken
    //  otherwise.
    BeginPascal();
    m_pascal.MarkPages (fetchPages);

    for (int page = 0; page < (int) fetchPages.size(); page++)
    {
        isPascalFetch = isPascalFetch || (fetchPages[page] && summary.IsAnyPageRun ((Word) (page << 8), (Word) ((page << 8) | 0xFF)));
    }

    if (m_session.GetPascal().GetBackStep().has_value())
    {
        return isPascalFetch;
    }

    if (m_session.GetStops().HasUnstableBreak())
    {
        return true;
    }

    for (const Watchpoint & entry : m_session.GetWatchpoints().GetAll())
    {
        if (entry.enabled && entry.stops)
        {
            return true;
        }
    }

    for (const Breakpoint & entry : m_session.GetBreakpoints().GetAll())
    {
        bool  isAddress = entry.kind == BreakpointKind::Address;
        bool  isDisk    = entry.kind == BreakpointKind::Disk && !entry.IsDiskCall();



        if (!entry.enabled || !entry.stops)
        {
            continue;
        }

        if (isAddress && !summary.IsAnyPageRun (entry.first, entry.last))
        {
            continue;
        }

        if (entry.IsPascal() && !isPascalFetch)
        {
            continue;
        }

        if (isDisk && summary.isDiskQuiet)
        {
            continue;
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::ShouldStopBefore
//
//  Breakpoints first, then the disk events the last instruction made, then
//  Applesoft's entries, then the unstable opcodes, then before-mode
//  watchpoints against what the instruction would touch. The CPU's reads for
//  the instruction are noted first, so the accesses it makes when it runs are
//  tested as they are in a forward run.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::ShouldStopBefore (
    MachineHost  & machine,
    Word           pc)
{
    IDebugTarget           & target         = m_session.GetTarget();
    WatchpointTable        & watches        = m_session.GetWatchpoints();
    Word                     length         = 0;
    Byte                     opcode         = 0;
    bool                     isPeeked       = false;
    AccessPrediction         prediction;
    HRESULT                  hr             = S_OK;
    bool                     isDiskStop     = false;
    bool                     isBasicStop    = false;
    bool                     isPascalStop   = false;
    int                      id             = 0;
    std::string              mnemonic;
    std::optional<int32_t>   conditionValue;
    WatchHit                 hit;



    m_machine = &machine;

    NoteCycle();

    m_session.GetStops().GetCpuOwnReads (pc, length, m_storeTarget);
    m_fetchPc        = pc;
    m_fetchProcessor = DebugProcessor::M6502;
    m_fetchesLeft    = (Byte) ((1u << length) - 1);

    isPeeked     = target.TryPeek (pc, opcode);
    isDiskStop   = m_disk.Poll (m_session);
    isBasicStop  = m_basic.Poll (pc, m_session);
    isPascalStop = m_pascal.Poll (pc, m_session);
    m_disk.ClearStop();

    if (m_pascal.HasStep())
    {
        return isPascalStop;
    }

    if (m_session.GetBreakpoints().TryFindStopBefore (pc, isPeeked ? std::optional<Byte> (opcode) : std::nullopt, m_session, &m_routines, id, conditionValue))
    {
        StopEvent  stop;



        stop.reason         = StopReason::Breakpoint;
        stop.breakpointId   = id;
        stop.conditionValue = conditionValue;
        NoteStop (stop);
        return true;
    }

    //  A disk, Applesoft, or Pascal stop in a replay doesn't have a report.
    if (isDiskStop || isBasicStop || isPascalStop)
    {
        StopEvent  stop;



        stop.reason = isDiskStop ? StopReason::Disk : StopReason::Breakpoint;
        NoteStop (stop);
        return true;
    }

    if (m_session.GetStops().TryGetUnstableStop (pc, mnemonic))
    {
        StopEvent  stop;



        stop.reason   = StopReason::UnstableOpcode;
        stop.mnemonic = mnemonic;
        NoteStop (stop);
        return true;
    }

    if (!watches.HasEnabledBefore())
    {
        return false;
    }

    hr = EffectiveAddress::Predict (target.GetInstructionSet(), pc, target.GetRegisters(), m_session, prediction);

    if (SUCCEEDED (hr) && watches.TryFindStopBefore (prediction, DebugProcessor::M6502, hit))
    {
        StopEvent  stop;



        hit.accessPc = pc;
        stop.reason  = StopReason::Watchpoint;
        stop.watch   = hit;
        NoteStop (stop);
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::ShouldStopBeforeZ80
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::ShouldStopBeforeZ80 (
    MachineHost  & machine,
    Word           pc)
{
    WatchpointTable         & watches        = m_session.GetWatchpoints();
    AccessPrediction          prediction;
    int                       id             = 0;
    std::optional<int32_t>    conditionValue;
    WatchHit                  hit;



    m_machine = &machine;

    NoteCycle();

    m_fetchPc        = pc;
    m_fetchProcessor = DebugProcessor::Z80;
    m_fetchesLeft    = watches.HasEnabled() ? (Byte) ((1u << Z80AccessPredictor::GetLength (pc, m_contextZ80)) - 1) : (Byte) 0;
    m_storeTarget.reset();

    if (m_pascal.HasStep())
    {
        return false;
    }

    if (m_session.GetBreakpoints().TryFindStopBeforeZ80 (pc, m_session.GetTarget().GetZ80Registers().isHalted, id, conditionValue))
    {
        StopEvent  stop;



        stop.reason         = StopReason::Breakpoint;
        stop.breakpointId   = id;
        stop.conditionValue = conditionValue;
        NoteStop (stop);
        return true;
    }

    if (!watches.HasEnabledBefore())
    {
        return false;
    }

    Z80AccessPredictor::Predict (m_session.GetTarget().GetZ80Registers(), m_contextZ80, prediction);

    if (watches.TryFindStopBefore (prediction, DebugProcessor::Z80, hit))
    {
        StopEvent  stop;



        hit.accessPc = pc;
        stop.reason  = StopReason::Watchpoint;
        stop.watch   = hit;
        NoteStop (stop);
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::NoteCycle
//
//  A jump in the cycle count is the start of a replay.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::NoteCycle()
{
    uint64_t  cycle  = m_session.GetTarget().GetCycleCount();
    bool      isJump = !m_lastCycle.has_value() || cycle < *m_lastCycle || cycle - *m_lastCycle > DiskBreakpointMonitor::kMaxStepCycles;



    if (isJump)
    {
        ResolveRoutines();
        m_basic.TakeValues (m_session);
        BeginPascal();
    }

    m_lastCycle = cycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::BeginPascal
//
//  A replay starts from a snapshot, whose memory can have another interpreter
//  and other segments.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::BeginPascal()
{
    const std::optional<PascalDebugger::BackStep> & step = m_session.GetPascal().GetBackStep();



    m_pascal.Rebase();
    m_pascal.SetSources (m_session.GetPascal().GetSources().GetAll());

    if (step.has_value())
    {
        m_pascal.SetReplayStep (step->kind, step->mp, step->line);
    }
    else
    {
        m_pascal.SetReplayStep (std::nullopt, 0, std::nullopt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TakePendingStop
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::TakePendingStop()
{
    bool  isPending = m_pendingHit.has_value() && !m_pascal.HasStep();



    if (isPending)
    {
        StopEvent  stop;



        stop.reason = StopReason::Watchpoint;
        stop.watch  = m_pendingHit;
        NoteStop (stop);
    }

    m_pendingHit.reset();
    return isPending;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::OnWatchedAccess
//
//  An access to a watched page during the replay. One that an after-mode
//  watchpoint or a value breakpoint would stop on raises the pending stop
//  for the next instruction boundary. As in a forward run, the instruction's
//  first hit is the one reported, and a write replaces one at its address.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::OnWatchedAccess (
    Word                 address,
    Byte                 value,
    BusAccess            access,
    std::optional<Byte>  previous)
{
    if (access == BusAccess::Write && std::ranges::find (m_vectorBytes, address) != m_vectorBytes.end())
    {
        ResolveRoutines();
    }

    TestAccess (m_session.GetWatchpoints().GetBothAddresses (address, access, m_fetchProcessor == DebugProcessor::Z80), value, access, previous);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::OnZ80Access
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::OnZ80Access (
    Word                 address,
    Byte                 value,
    BusAccess            access,
    std::optional<Byte>  previous)
{
    TestAccess (ProcessorAddress (std::nullopt, address), value, access, previous);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TestAccess
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::TestAccess (
    const ProcessorAddress  & address,
    Byte                      value,
    BusAccess                 access,
    std::optional<Byte>       previous)
{
    WatchHit  hit;
    bool      isFirst = !m_pendingHit.has_value();



    if (access == BusAccess::Read && TryConsumeCpuOwnRead (address))
    {
        return;
    }

    if (!m_session.GetWatchpoints().TryFindStopOnAccess (address, value, access, previous, hit))
    {
        return;
    }

    if (isFirst || (access == BusAccess::Write && m_pendingHit->address == hit.address && m_pendingHit->space == hit.space))
    {
        hit.accessPc  = m_fetchPc;
        hit.processor = m_fetchProcessor;
        m_pendingHit  = hit;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::NoteStop
//
//  At the machine's position. An instruction's data breakpoint and a
//  breakpoint before the next instruction are at the same position, and only
//  the first is noted.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::NoteStop (StopEvent stop)
{
    uint64_t  position = 0;



    if (m_machine == nullptr)
    {
        return;
    }

    position = m_machine->GetRunner().GetPosition();

    if (!m_stops.empty() && m_stops.back().position == position)
    {
        return;
    }

    if (m_stops.size() == kStopsKept)
    {
        m_stops.erase (m_stops.begin());
    }

    m_stops.push_back ({ position, std::move (stop) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TryTakeStop
//
//  Only the reason and what raised the stop are set. The PC, the registers
//  and the rest of ioStop are the caller's.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::TryTakeStop (
    uint64_t     position,
    StopEvent  & ioStop)
{
    auto  found   = std::ranges::find (m_stops, position, &NotedStop::position);
    bool  isFound = found != m_stops.end();



    if (isFound)
    {
        ioStop.reason         = found->stop.reason;
        ioStop.breakpointId   = found->stop.breakpointId;
        ioStop.watch          = found->stop.watch;
        ioStop.mnemonic       = found->stop.mnemonic;
        ioStop.conditionValue = found->stop.conditionValue;
    }

    m_stops.clear();

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TryConsumeCpuOwnRead
//
//  Each of the instruction's own bytes is passed over once, and the store
//  target's read once.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::TryConsumeCpuOwnRead (const ProcessorAddress & address)
{
    static constexpr Word  kMaxLength = 8;
    std::optional<Word>    read       = address.Get (m_fetchProcessor);
    Word                   offset     = read.has_value() ? (Word) (*read - m_fetchPc) : kMaxLength;
    Byte                   bit        = 0;



    if (offset < kMaxLength)
    {
        bit = (Byte) (1u << offset);
    }

    if ((m_fetchesLeft & bit) != 0)
    {
        m_fetchesLeft = (Byte) (m_fetchesLeft & ~bit);
        return true;
    }

    if (m_storeTarget.has_value() && m_storeTarget == read)
    {
        m_storeTarget.reset();
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::ResolveRoutines
//
//  Each RWTS and driver breakpoint's routine as its vector has it now, read
//  by peeks; none while the vector has no target. A machine with no Disk II
//  resolves a driver breakpoint as slot 6's, as the session does.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::ResolveRoutines()
{
    static constexpr int   kDefaultSlot = 6;
    IDebugTarget         & target       = m_session.GetTarget();
    DebugDiskState         state;
    int                    slot         = target.TryGetDiskState (IDebugTarget::kMainDiskBay, state) ? state.slot : kDefaultSlot;



    m_routines.clear();
    m_vectorBytes.clear();

    for (const Breakpoint & entry : m_session.GetBreakpoints().GetAll())
    {
        std::optional<Word>  routine = m_session.TryResolveDiskCall (entry, slot);



        if (entry.IsDiskCall())
        {
            DiskCallVector::AddVectorBytes (*entry.disk, slot, m_vectorBytes);
        }

        if (routine.has_value())
        {
            m_routines[entry.id] = *routine;
        }
    }
}
