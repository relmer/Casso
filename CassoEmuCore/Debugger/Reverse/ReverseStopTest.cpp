#include "Pch.h"

#include "Debugger/Reverse/ReverseStopTest.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DiskCallVector.h"
#include "Debugger/EffectiveAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::ReverseStopTest
//
////////////////////////////////////////////////////////////////////////////////

ReverseStopTest::ReverseStopTest (DebugSession & session) :
    m_session      (session),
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
    IDebugTarget      & target       = m_session.GetTarget();
    WatchpointTable   & watches      = m_session.GetWatchpoints();
    Word                length       = 0;
    Byte                opcode       = 0;
    bool                isPeeked     = false;
    AccessPrediction    prediction;
    HRESULT             hr           = S_OK;
    uint64_t            cycle        = target.GetCycleCount();
    bool                isJump       = !m_lastCycle.has_value() || cycle < *m_lastCycle || cycle - *m_lastCycle > DiskBreakpointMonitor::kMaxStepCycles;
    bool                isDiskStop   = false;
    bool                isBasicStop  = false;
    bool                isPascalStop = false;
    std::string         mnemonic;



    (void) machine;

    if (isJump)
    {
        ResolveRoutines();
        m_basic.TakeValues (m_session);
        BeginPascal();
    }

    m_lastCycle = cycle;

    m_session.GetStops().GetCpuOwnReads (pc, length, m_storeTarget);
    m_fetchPc     = pc;
    m_fetchesLeft = (Byte) ((1u << length) - 1);

    isPeeked     = target.TryPeek (pc, opcode);
    isDiskStop   = m_disk.Poll (m_session);
    isBasicStop  = m_basic.Poll (pc, m_session);
    isPascalStop = m_pascal.Poll (pc, m_session);
    m_disk.ClearStop();

    if (m_pascal.HasStep())
    {
        return isPascalStop;
    }

    if (m_session.GetBreakpoints().IsStopBefore (pc, isPeeked ? std::optional<Byte> (opcode) : std::nullopt, m_session, &m_routines))
    {
        return true;
    }

    if (isDiskStop || isBasicStop || isPascalStop || m_session.GetStops().TryGetUnstableStop (pc, mnemonic))
    {
        return true;
    }

    if (!watches.HasEnabledBefore())
    {
        return false;
    }

    hr = EffectiveAddress::Predict (target.GetInstructionSet(), pc, target.GetRegisters(), m_session, prediction);
    return SUCCEEDED (hr) && watches.IsStopBefore (prediction);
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
    bool  isPending = m_isPending && !m_pascal.HasStep();



    m_isPending = false;
    return isPending;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::OnWatchedAccess
//
//  An access to a watched page during the replay. One that an after-mode
//  watchpoint or a value breakpoint would stop on raises the pending stop
//  for the next instruction boundary.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::OnWatchedAccess (
    Word                 address,
    Byte                 value,
    BusAccess            access,
    std::optional<Byte>  previous)
{
    (void) previous;

    if (access == BusAccess::Write && std::ranges::find (m_vectorBytes, address) != m_vectorBytes.end())
    {
        ResolveRoutines();
    }

    if (access == BusAccess::Read && TryConsumeCpuOwnRead (address))
    {
        return;
    }

    if (m_session.GetWatchpoints().IsStopOnAccess (address, value, access))
    {
        m_isPending = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TryConsumeCpuOwnRead
//
//  Each of the instruction's own bytes is passed over once, and the store
//  target's read once.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::TryConsumeCpuOwnRead (Word address)
{
    static constexpr Word  kMaxLength = 8;
    Word                   offset     = (Word) (address - m_fetchPc);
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

    if (m_storeTarget == address)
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
        std::optional<Word>  routine = entry.IsDiskCall() ? DiskCallVector::TryResolve (*entry.disk, slot, m_session) : std::nullopt;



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
