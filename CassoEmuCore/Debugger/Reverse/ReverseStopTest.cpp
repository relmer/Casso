#include "Pch.h"

#include "Debugger/Reverse/ReverseStopTest.h"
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
    m_session (session),
    m_contextZ80 (session, DebugProcessor::Z80),
    m_disk    (session.GetBreakpoints(), session.GetTarget()),
    m_basic   (session.GetBreakpoints())
{
    m_disk.SetReplay();
    m_basic.SetReplay();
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
    IDebugTarget      & target      = m_session.GetTarget();
    WatchpointTable   & watches     = m_session.GetWatchpoints();
    Word                length      = 0;
    Byte                opcode      = 0;
    bool                isPeeked    = false;
    AccessPrediction    prediction;
    HRESULT             hr          = S_OK;
    bool                isDiskStop  = false;
    bool                isBasicStop = false;
    std::string         mnemonic;



    (void) machine;

    NoteCycle();

    m_session.GetStops().GetCpuOwnReads (pc, length, m_storeTarget);
    m_fetchPc        = pc;
    m_fetchProcessor = DebugProcessor::M6502;
    m_fetchesLeft    = (Byte) ((1u << length) - 1);

    isPeeked   = target.TryPeek (pc, opcode);
    isDiskStop  = m_disk.Poll (m_session);
    isBasicStop = m_basic.Poll (pc, m_session);
    m_disk.ClearStop();

    if (m_session.GetBreakpoints().IsStopBefore (pc, isPeeked ? std::optional<Byte> (opcode) : std::nullopt, m_session, &m_routines))
    {
        return true;
    }

    if (isDiskStop || isBasicStop || m_session.GetStops().TryGetUnstableStop (pc, mnemonic))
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
//  ReverseStopTest::ShouldStopBeforeZ80
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::ShouldStopBeforeZ80 (
    MachineHost  & machine,
    Word           pc)
{
    WatchpointTable   & watches = m_session.GetWatchpoints();
    AccessPrediction    prediction;



    (void) machine;

    NoteCycle();

    m_fetchPc        = pc;
    m_fetchProcessor = DebugProcessor::Z80;
    m_fetchesLeft    = watches.HasEnabled() ? (Byte) ((1u << Z80AccessPredictor::GetLength (pc, m_contextZ80)) - 1) : (Byte) 0;
    m_storeTarget.reset();

    if (m_session.GetBreakpoints().IsStopBeforeZ80 (pc, m_session.GetTarget().GetZ80Registers().isHalted))
    {
        return true;
    }

    if (!watches.HasEnabledBefore())
    {
        return false;
    }

    Z80AccessPredictor::Predict (m_session.GetTarget().GetZ80Registers(), m_contextZ80, prediction);

    return watches.IsStopBefore (prediction, DebugProcessor::Z80);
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
    }

    m_lastCycle = cycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TakePendingStop
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStopTest::TakePendingStop()
{
    bool  isPending = m_isPending;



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

    TestAccess (m_session.GetWatchpoints().GetBothAddresses (address, access, m_fetchProcessor == DebugProcessor::Z80), value, access);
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
    (void) previous;

    TestAccess (ProcessorAddress (std::nullopt, address), value, access);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest::TestAccess
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStopTest::TestAccess (const ProcessorAddress & address, Byte value, BusAccess access)
{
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
