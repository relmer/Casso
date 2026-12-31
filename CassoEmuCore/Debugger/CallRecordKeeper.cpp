#include "Pch.h"

#include "Debugger/CallRecordKeeper.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/DebugSessionView.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/WatchpointTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::CallRecordKeeper
//
////////////////////////////////////////////////////////////////////////////////

CallRecordKeeper::CallRecordKeeper (IDebugTarget & target, WatchpointTable & watchpoints) :
    m_target      (target),
    m_watchpoints (watchpoints)
{
    m_recorder.SetPeek             ([this] (Word address) { return PeekByte (address); });
    m_recorder.SetWriterLocator    ([this] { return FindStoreInProgress(); });
    m_recorder.SetSourceLocator    ([this] (Word address) { return GetSourceKey (m_target, address); });
    m_recorder.SetSpaceLocator     ([this] (Word address) { return m_target.ResolveCurrentView (address); });
    m_recorder.SetClock            ([this] { return m_target.GetHistoryCycleCount(); });
    m_recorder.SetStackLocator     ([this] { return m_target.ResolveCurrentView (CallStackFrame::kStackPage); });
    m_recorder.SetRegisterReader   ([this] { return m_target.GetRegisters(); });
    CallStackRecorder::MarkOpcodes (m_opcodes.data());

    m_z80Recorder.SetPeek  ([this] (Word address) { return PeekZ80 (address); });
    m_z80Recorder.SetClock ([this] { return m_target.GetHistoryCycleCount(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::OnWatchedFetch
//
//  The CPU reports only the opcodes that can change the call record, the
//  instruction after each and every interrupt; any other instruction leaves
//  the record as it was, so the record is what it would be shown them all.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::OnWatchedFetch (Word pc, Byte sp, Byte opcode)
{
    m_recorder.OnInstruction (pc, sp, opcode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::SetRecording
//
//  Turning recording off during a step out that ends on the record waits for
//  that step to stop: the step would otherwise end at once, on a record
//  that no longer has its frame.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::SetRecording (bool isOn)
{
    Word  pc = m_target.GetRegisters().pc;



    m_isRecordingEndDeferred = !isOn && m_isStepOutOnRecord && m_recorder.IsActive();

    if (isOn == m_recorder.IsActive() || m_isRecordingEndDeferred)
    {
        return;
    }

    m_generation++;

    if (isOn)
    {
        m_recorder.Begin (pc, PeekByte (pc), m_target.GetCycleCount() == 0);
        BeginZ80 ((m_target.GetCycleCount() == 0) ? CallBreakKind::PowerOn : CallBreakKind::TrackingBegan);
        m_stopPc = pc;
        m_target.SetOpcodeWatch (m_opcodes.data(), this);
        m_watchpoints.SetStackWriteSink ([this] (Word address, Byte value, std::optional<Byte> previous)
        {
            m_recorder.OnStackWrite (address, value, previous);
        });
    }
    else
    {
        m_target.SetOpcodeWatch (nullptr, nullptr);
        m_target.SetZ80Watcher  (nullptr);
        m_watchpoints.SetStackWriteSink (nullptr);
        m_recorder.End();
        m_z80Recorder.End();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::Restart
//
//  For a machine that moved through history, so the bottom is not where the
//  debugger attached: the calls before here are in history, and until a
//  rebuild from it replaces this record, none of them is in it.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::Restart()
{
    Word  pc = m_target.GetRegisters().pc;



    if (!m_recorder.IsActive())
    {
        return;
    }

    m_generation++;
    m_recorder.Begin (pc, PeekByte (pc), (m_target.GetCycleCount() == 0) ? CallBreakKind::PowerOn : CallBreakKind::HistoryBegan);
    BeginZ80 ((m_target.GetCycleCount() == 0) ? CallBreakKind::PowerOn : CallBreakKind::HistoryBegan);
    m_stopPc = pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::MarkUnrebuilt
//
//  History was turned off, could not reach where the machine stands, or the
//  rebuild failed or was not taken: the record keeps its calls, and its
//  bottom marks only that the calls before it are not available, not where
//  history starts. Any other bottom is left as it is.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::MarkUnrebuilt()
{
    m_recorder.RelabelBottom    (CallBreakKind::HistoryBegan, CallBreakKind::TrackingRestarted);
    m_z80Recorder.RelabelBottom (CallBreakKind::HistoryBegan, CallBreakKind::TrackingRestarted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::GetRecord
//
////////////////////////////////////////////////////////////////////////////////

CallRecord CallRecordKeeper::GetRecord()
{
    CallRecord  record;



    Settle();

    record     = m_recorder.GetRecord();
    record.z80 = m_z80Recorder.GetRecord();
    return record;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::Adopt
//
//  The record replaces the one kept since recording began, and the next
//  instruction the CPU reports goes on from it. A record that is off takes
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::Adopt (const CallRecord & record)
{
    if (!m_recorder.IsActive() || !record.isActive)
    {
        return;
    }

    m_recorder.SetRecord (record);

    if (record.z80.isActive && m_z80Recorder.IsActive())
    {
        m_z80Recorder.SetRecord (record.z80);
    }

    m_stopPc = m_target.GetRegisters().pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::GetCallStack
//
////////////////////////////////////////////////////////////////////////////////

CallStackData CallRecordKeeper::GetCallStack (DebugProcessor processor, const Names & names)
{
    CallStackData  data;



    Settle();

    if (processor == DebugProcessor::Z80)
    {
        data = BuildZ80();
    }
    else
    {
        data = CallStack::Build (m_mechanism, m_recorder, m_target.GetRegisters().sp,
                                 [this] (Word address) { return PeekByte (address); },
                                 names.entries);
        AddZ80Turn (data);
    }

    for (CallStackRow & row : data.rows)
    {
        if (row.frame.has_value())
        {
            Complete (*row.frame, names);
        }
    }

    if (data.lastReturn.has_value())
    {
        data.lastReturn->siteSpace = DebugMemoryView::GetSourceSpace (data.lastReturn->source);
        ((data.processor == DebugProcessor::Z80) ? names.symbolsZ80 : names.symbols).TryFindRoutineAccessName (data.lastReturn->target, DebugAddress::MakeInSpace (data.lastReturn->targetSpace, data.lastReturn->target), data.lastReturn->symbol);
    }

    if (m_recorder.IsActive())
    {
        data.rebuildProgress = m_rebuildProgress;
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::BuildZ80
//
////////////////////////////////////////////////////////////////////////////////

CallStackData CallRecordKeeper::BuildZ80() const
{
    CallStackData  data = CallStack::BuildZ80 (m_mechanism, m_z80Recorder.GetRecord(), m_target.GetZ80Registers().sp,
                                               [this] (Word address) { return PeekZ80 (address); });



    AddZ80Start (data);
    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::AddZ80Start
//
//  The store of the 6502 that started the Z80, below every call the Z80 made.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::AddZ80Start (CallStackData & data) const
{
    const Z80CallRecord  & record = m_z80Recorder.GetRecord();
    CallStackFrame         frame;



    if (!record.start.has_value() || m_mechanism == CallStackMechanism::Walk)
    {
        return;
    }

    frame.kind     = CallFrameKind::Switch;
    frame.callSite = record.start->store;
    frame.target   = record.start->pc;

    //  The reset or power-on is before it.
    data.rows.insert (data.rows.end() - (data.rows.empty() ? 0 : 1), { frame, std::nullopt });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::AddZ80Turn
//
//  While the 6502 runs for a program on the Z80, the instruction of the Z80 that
//  passed control to it: after the 6502's calls made since, and before the ones
//  from its last turns.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::AddZ80Turn (CallStackData & data) const
{
    const Z80CallRecord  & record = m_z80Recorder.GetRecord();
    CallStackFrame         frame;



    if (!record.hasRun || !m_target.IsZ80Exclusive() || m_target.GetNextProcessor() == DebugProcessor::Z80 || m_mechanism == CallStackMechanism::Walk)
    {
        return;
    }

    auto  at = std::ranges::find_if (data.rows, [&record] (const CallStackRow & row)
    {
        return row.chainBreak.has_value() ? CallStackRecorder::IsBottom (row.chainBreak->kind)
                                          : row.frame->provenance == CallProvenance::Guessed || row.frame->cycle < record.lastCycle;
    });

    frame.processor = DebugProcessor::Z80;
    frame.kind      = CallFrameKind::Switch;
    frame.callSite  = record.lastPc;
    frame.target    = record.hostPc;
    frame.cycle     = record.lastCycle;

    data.rows.insert (at, { frame, std::nullopt });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::Complete
//
//  The parts of a frame that come from the symbols and from memory now.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::Complete (CallStackFrame & frame, const Names & names) const
{
    static constexpr Word  kStackPage = 0x0100;
    bool                   isZ80      = frame.processor == DebugProcessor::Z80;
    bool                   isToZ80    = CallStack::GetTargetProcessor (frame) == DebugProcessor::Z80;
    Word                   memory     = 0;



    frame.siteSpace = DebugMemoryView::GetSourceSpace (frame.source);

    (isToZ80 ? names.symbolsZ80 : names.symbols).TryFindRoutineAccessName        (frame.target, DebugAddress::MakeInSpace (frame.targetSpace, frame.target), frame.symbol);
    (isZ80   ? names.symbolsZ80 : names.symbols).TryFindNearestRoutineAccessName (frame.callSite, DebugAddress::MakeInSpace (frame.siteSpace, frame.callSite), kSiteSymbolReach, frame.siteSymbol);

    if (frame.kind == CallFrameKind::Switch)
    {
        return;
    }

    frame.site = isZ80 ? GetZ80SiteState (m_target, frame) : GetSiteState (m_target, frame);

    //  The return address is in the two bytes below the stack pointer. The
    //  6502's points at the next free byte, and the Z80's at the last one used.
    if (!isZ80)
    {
        frame.returnMemory = (Word) (kStackPage + (Byte) (frame.stackLevel - 1));
    }
    else if (m_target.TryGet6502Address ((Word) (frame.stackLevel - 2), memory))
    {
        frame.returnMemory = memory;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::HasNoCallSince
//
////////////////////////////////////////////////////////////////////////////////

bool CallRecordKeeper::HasNoCallSince (uint64_t cycle)
{
    Settle();

    return m_recorder.HasNoCallSince (cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::GetCallerLinks
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::GetCallerLinks (std::vector<CallerLink> & outLinks)
{
    Settle();

    m_recorder.GetCallerLinks (outLinks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::Settle
//
//  The record takes in the last instruction executed, from the registers
//  after it; called only between instructions.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::Settle()
{
    Cpu6502Registers  registers;
    Z80Registers      z80;



    if (!m_recorder.IsActive())
    {
        return;
    }

    registers = m_target.GetRegisters();
    m_recorder.Settle (registers.pc, registers.sp);

    if (m_z80Recorder.IsActive())
    {
        z80 = m_target.GetZ80Registers();
        m_z80Recorder.Settle (z80.pc, z80.sp);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::SetStepOutFrame
//
//  A step out leaves the innermost recorded frame: a call by its return, an
//  interrupt by the RTI that goes back to the instruction it stopped. The
//  stack pointer alone cannot tell that when code between the handler and
//  the interrupted instruction keeps a return frame of its own, as the
//  enhanced //e's ROM does around an interrupt, or pulls bytes and jumps.
//
//  The record takes in each instruction at the next one's fetch, which is
//  after the stop hook asks about it, so it is settled first, from the
//  registers the next instruction will run with.
//
//  With no frame on record, or with the PC moved since the stop so that the
//  innermost frame is the stopped code's, the step out ends at the first RTS
//  or RTI that takes the stack above where it began. That frame may never
//  end, and a step out waiting for it would run on with no indication. The
//  console and the status bar have a line about it.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::SetStepOutFrame (RunRequest & request, std::string & outNotice)
{
    Word            pc      = m_target.GetRegisters().pc;
    bool            isMoved = m_stopPc.has_value() && *m_stopPc != pc;
    CallStackFrame  frame;



    Settle();

    if (!m_recorder.IsActive())
    {
        return;
    }

    if (m_recorder.GetFrames().empty() || isMoved)
    {
        outNotice = std::format ("No call on record was made by the code at ${:04X}, so the step out ends at the first RTS or RTI that raises the stack.", pc);
        return;
    }

    frame = m_recorder.GetFrames().back();
    m_isStepOutOnRecord = true;

    request.hasLeftFrame = [this, frame] (Word pc, Byte sp)
    {
        const std::vector<CallStackFrame> & frames = m_recorder.GetFrames();



        m_recorder.Settle (pc, sp);

        return std::none_of (frames.begin(), frames.end(), [&frame] (const CallStackFrame & each)
        {
            return each.callSite == frame.callSite && each.target == frame.target &&
                   each.kind == frame.kind && each.stackLevel == frame.stackLevel && each.stack == frame.stack;
        });
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::OnMachineChanged
//
//  The record starts over at the new machine's PC, which is not where the
//  debugger opened.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::OnMachineChanged()
{
    m_isStepOutOnRecord = false;

    if (m_isRecordingEndDeferred)
    {
        SetRecording (false);
    }

    if (m_recorder.IsActive())
    {
        m_recorder.End();
        m_z80Recorder.End();
        SetRecording (true);
        m_recorder.RelabelBottom    (CallBreakKind::TrackingBegan, CallBreakKind::TrackingRestarted);
        m_z80Recorder.RelabelBottom (CallBreakKind::TrackingBegan, CallBreakKind::TrackingRestarted);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::OnReset
//
//  The record starts over from the reset, so a rebuild of the old one from
//  history is no longer of use.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::OnReset (bool isPowerCycle)
{
    Word  pc = m_target.GetRegisters().pc;



    if (m_recorder.IsActive())
    {
        m_generation++;
    }

    m_recorder.OnReset    (pc, PeekByte (pc), isPowerCycle);
    m_z80Recorder.OnReset (m_target.GetZ80Registers().pc, isPowerCycle);
    m_stopPc = pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::OnStopped
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::OnStopped()
{
    Settle();
    m_isStepOutOnRecord = false;

    if (m_isRecordingEndDeferred)
    {
        SetRecording (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::TakeView
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::TakeView (DebugSessionView & out) const
{
    out.callMechanism = m_mechanism;
    out.callRecord     = m_recorder.GetRecord();
    out.callRecord.z80 = m_z80Recorder.GetRecord();
    out.callRebuild   = m_rebuildProgress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::InstallView
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::InstallView (const DebugSessionView & view)
{
    m_mechanism = view.callMechanism;
    m_recorder.SetRecord    (view.callRecord);
    m_z80Recorder.SetRecord (view.callRecord.z80);
    m_rebuildProgress = view.callRebuild;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::PeekByte
//
//  A byte as the CPU sees it, or zero where the debugger cannot read one
//  without disturbing the machine.
//
////////////////////////////////////////////////////////////////////////////////

Byte CallRecordKeeper::PeekByte (Word address) const
{
    Byte  value = 0;



    m_target.TryPeek (address, value);
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::PeekZ80
//
////////////////////////////////////////////////////////////////////////////////

Byte CallRecordKeeper::PeekZ80 (Word address) const
{
    Byte  value = 0;



    m_target.TryPeekZ80 (address, value);
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::BeginZ80
//
//  A machine with no Z80 has no record of one.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordKeeper::BeginZ80 (CallBreakKind bottom)
{
    m_z80Recorder.End();

    if (!m_target.HasZ80())
    {
        m_target.SetZ80Watcher (nullptr);
        return;
    }

    if (m_target.IsZ80Exclusive())
    {
        m_z80Recorder.SetHostLocator ([this] { return m_target.GetRegisters().pc; }, [this] { return FindStoreInProgress(); });
    }
    else
    {
        m_z80Recorder.SetHostLocator (nullptr, nullptr);
    }

    m_z80Recorder.Begin (m_target.GetZ80Registers().pc, bottom);
    m_target.SetZ80Watcher (&m_z80Recorder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::FindStoreInProgress
//
//  Called from inside a bus write; see CallStackRecorder::FindStoreInProgress.
//
////////////////////////////////////////////////////////////////////////////////

Word CallRecordKeeper::FindStoreInProgress() const
{
    return CallStackRecorder::FindStoreInProgress (m_target.GetInstructionSet(), m_target.GetRegisters().pc,
                                                   [this] (Word address) { return PeekByte (address); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::GetSourceKey
//
//  The region mapped at the address, and for slot ROM in $C800-$CFFF the
//  slot whose expansion ROM is selected, so the internal firmware, each
//  card's ROM and none have different keys. Never 0, which is unknown.
//
////////////////////////////////////////////////////////////////////////////////

uint16_t CallRecordKeeper::GetSourceKey (const IDebugTarget & target, Word address)
{
    MemoryRegion  region = target.GetRegion (address);
    int           slot   = 0;



    if (region == MemoryRegion::SlotRom && address >= kExpansionRomFirst && !target.TryGetExpansionRomSlot (slot))
    {
        slot = 0;
    }

    return DebugMemoryView::MakeSourceKey (region, address, slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::GetSiteState
//
//  A recorded frame has the key for what was mapped at its call site; where
//  that differs now, the call was switched out. Otherwise a JSR's frame is in
//  memory only with the JSR to its target at the call site, and anything else
//  there was written over. An interrupt's frame has no instruction to check.
//
////////////////////////////////////////////////////////////////////////////////

CallSiteState CallRecordKeeper::GetSiteState (const IDebugTarget & target, const CallStackFrame & frame)
{
    static constexpr Byte  kJsr     = 0x20;
    Byte                   bytes[3] = {};
    bool                   isRead   = true;



    if (frame.source != 0 && GetSourceKey (target, frame.callSite) != frame.source)
    {
        return CallSiteState::SwitchedOut;
    }

    if (frame.kind != CallFrameKind::Call)
    {
        return CallSiteState::Present;
    }

    for (Word i = 0; i < 3; i++)
    {
        isRead = target.TryPeek ((Word) (frame.callSite + i), bytes[i]) && isRead;
    }

    if (isRead && (bytes[0] != kJsr || bytes[1] != (Byte) frame.target || bytes[2] != (Byte) (frame.target >> 8)))
    {
        return CallSiteState::Overwritten;
    }

    return CallSiteState::Present;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper::GetZ80SiteState
//
//  Whether a CALL or RST to the frame's target is at its call site now. The
//  memory a Z80 address is in doesn't have a key, so a call that is not there
//  counts as written over.
//
////////////////////////////////////////////////////////////////////////////////

CallSiteState CallRecordKeeper::GetZ80SiteState (const IDebugTarget & target, const CallStackFrame & frame)
{
    static constexpr Byte  kRstMask = 0x38;
    Byte                   bytes[3] = {};
    bool                   isRead   = true;
    bool                   isThere  = true;



    for (Word i = 0; i < 3; i++)
    {
        isRead = target.TryPeekZ80 ((Word) (frame.callSite + i), bytes[i]) && isRead;
    }

    if (frame.kind == CallFrameKind::Call)
    {
        isThere = (bytes[0] == 0xCD || (bytes[0] & 0xC7) == 0xC4) && bytes[1] == (Byte) frame.target && bytes[2] == (Byte) (frame.target >> 8);
    }
    else if (frame.kind == CallFrameKind::Rst)
    {
        isThere = (bytes[0] & ~kRstMask) == 0xC7 && (bytes[0] & kRstMask) == frame.target;
    }

    return (isRead && !isThere) ? CallSiteState::Overwritten : CallSiteState::Present;
}
