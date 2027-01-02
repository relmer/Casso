#include "Pch.h"

#include "Debugger/RunStopHook.h"

#include "Debugger/DebugMemoryView.h"
#include "Debugger/DebugZ80.h"
#include "Debugger/StepFilter.h"
#include "Disassembler.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/SosCallNames.h"
#include "IZ80DebugInfo.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::RunStopHook
//
////////////////////////////////////////////////////////////////////////////////

RunStopHook::RunStopHook (MachineHost & host, const DebugMemoryView & view) :
    m_host     (host),
    m_view     (view),
    m_z80Steps (view)
{
    UseIdleFilter();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::SetConditions
//
////////////////////////////////////////////////////////////////////////////////

void RunStopHook::SetConditions (DebugHook * conditions)
{
    m_conditions = conditions;

    if (!m_active || (IsOpenRun() && m_instructions > 0))
    {
        UseIdleFilter();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::UseIdleFilter
//
////////////////////////////////////////////////////////////////////////////////

void RunStopHook::UseIdleFilter()
{
    SetFilter ((m_conditions != nullptr) ? &m_conditions->GetFilter() : &s_kNoInstruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::Begin
//
//  A step over a JSR, or over an inline call, is over when the stack pointer
//  is back at its level before the call; a step over anything else is a
//  single step.
//
////////////////////////////////////////////////////////////////////////////////

void RunStopHook::Begin (const RunRequest & request)
{
    Word            pc  = m_host.GetCpu()->GetPC();
    const DebugZ80  z80 = DebugZ80::Find (m_host);



    m_request      = request;
    m_active       = true;
    m_stopped      = false;
    m_reason       = StopReason::Pause;
    m_instructions = 0;
    m_startSp      = m_host.GetCpu()->GetSP();
    m_startStack   = GetStack();
    m_lastOpcode   = 0;
    m_inlineCallPc = (request.kind == RunKind::StepOver && IsInlineCall (pc)) ? std::optional<Word> (pc) : std::nullopt;
    m_overCall     = request.kind == RunKind::StepOver && (PeekOpcode (pc) == kJsr || m_inlineCallPc.has_value());
    m_callSp.reset();
    m_nestedCalls  = 0;
    m_lastPc       = pc;
    m_interruptSp.reset();
    m_resumePc.reset();
    m_startLine    = GetStepLine (pc);
    m_startDepth   = (GetStepPosition (pc) != nullptr) ? GetStepPosition (pc)->inlineDepth : 0;
    m_isInlineOut  = IsInlineStepOut (request, pc);
    m_isFromC      = GetStepPosition (pc) != nullptr && GetStepPosition (pc)->type == DebugLineType::External;

    m_isInterruptTaken = false;
    m_stopProcessor    = DebugProcessor::M6502;
    m_isZ80First       = z80.isNext;
    m_isExclusive      = z80.isExclusive;
    m_z80Resume.reset();
    m_z80Steps.Begin (request, z80.isExclusive && !z80.isNext);

    if (m_isZ80First && m_z80Unasked != m_host.GetRunner().GetPosition())
    {
        m_z80Resume = m_host.GetRunner().GetPosition();
    }

    SetFilter (&s_kBothProcessors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::End
//
////////////////////////////////////////////////////////////////////////////////

void RunStopHook::End()
{
    Word  pc         = m_host.GetCpu()->GetPC();
    bool  isWatchHit = !m_stopped && m_conditions != nullptr && m_conditions->HasPendingStop();
    bool  isZ80Next  = DebugZ80::Find (m_host).isNext;



    m_active  = false;
    m_stopped = false;

    m_resumePc.reset();
    m_unaskedPc.reset();
    m_z80Resume.reset();
    m_z80Unasked.reset();

    if (isZ80Next)
    {
        (isWatchHit ? m_z80Unasked : m_z80Resume) = m_host.GetRunner().GetPosition();
    }
    else if (isWatchHit)
    {
        m_unaskedPc = pc;
    }
    else
    {
        m_resumePc     = pc;
        m_resumeCycles = m_host.GetCpu()->GetTotalCycles();
    }

    UseIdleFilter();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::ShouldStopBefore
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::ShouldStopBefore (Word pc)
{
    Byte  sp            = m_host.GetCpu()->GetSP();
    bool  isFirst       = m_active && m_instructions == 0;
    bool  isInInterrupt = false;
    bool  isResumed     = false;
    bool  isInterrupted = m_isInterruptTaken;
    bool  isUnasked     = false;



    if (m_stopped)
    {
        return true;
    }

    m_isInterruptTaken = false;

    //  A run that begins where a watchpoint hit ended the last one asks the
    //  breakpoints about its first instruction, which nothing has asked about.
    //  So does one that began with a Z80 instruction.
    isUnasked = isFirst && (m_unaskedPc == pc || (m_active && m_isZ80First));
    m_unaskedPc.reset();

    //  The instruction a stop left the PC on runs when the machine resumes,
    //  though no run begins: a resume from the main window would otherwise
    //  stop on the same breakpoint again before anything ran. Only while
    //  nothing has run since: with the hook uninstalled the machine can run
    //  on and come back to that instruction, which is then not the first.
    if (!m_active && m_resumePc.has_value())
    {
        isFirst = *m_resumePc == pc && m_host.GetCpu()->GetTotalCycles() == m_resumeCycles;
        m_resumePc.reset();
    }

    //  An interrupt the run goes through is invisible to it: nothing in the
    //  handler ends the run but a breakpoint, and the instruction the
    //  interrupt was taken in place of, already asked about, runs on return.
    if (m_active && m_interruptSp.has_value())
    {
        isInInterrupt = !HasLeftInterrupt (sp);
        isResumed     = !isInInterrupt && pc == m_interruptPc;

        if (!isInInterrupt)
        {
            m_interruptSp.reset();
        }
    }

    if (m_active && !isFirst && !isInInterrupt && !isResumed)
    {
        TrackCall (pc, sp);
    }

    //  A run that ends on an instruction with a breakpoint stops for the
    //  breakpoint: its hit is counted, its condition tested, and a temporary
    //  one cleared, as if the run had gone on to reach it.
    if (m_active && !isFirst && !isInInterrupt && !isResumed && IsRunComplete (pc, sp))
    {
        m_stopped = true;
        m_reason  = GetCompleteReason();

        if (IsBreakpointHit (pc, isInterrupted))
        {
            m_reason = StopReason::Breakpoint;
        }
    }
    else if ((!isFirst || isUnasked) && !isResumed && IsBreakpointHit (pc, isInterrupted))
    {
        m_stopped = true;
        m_reason  = StopReason::Breakpoint;
    }
    else if (isFirst && !isUnasked && m_conditions != nullptr && m_conditions->ShouldStopAtRunStart (pc))
    {
        //  The instruction a run begins on is asked only whether a before-mode
        //  watchpoint stops it, which a breakpoint there must not do again.
        m_stopped = true;
        m_reason  = StopReason::Breakpoint;
    }

    if (!m_stopped)
    {
        //  An interrupt taken in place of the instruction at the PC is not
        //  that instruction: its push is not a JSR's, and whatever runs next
        //  is the handler.
        m_isInterruptTaken = IsInterruptDue();

        if (m_active)
        {
            if (m_isInterruptTaken && !m_interruptSp.has_value() && IsRunThroughInterrupts())
            {
                m_interruptSp    = sp;
                m_interruptStack = GetStack();
                m_interruptPc    = pc;
            }

            m_lastOpcode = m_isInterruptTaken ? kNoOpcode : PeekOpcode (pc);
            m_lastPc     = pc;

            //  A call the step runs over is one instruction, its JSR: what
            //  runs inside it does not count toward a step's count.
            if (!m_callSp.has_value())
            {
                ++m_instructions;
            }

            //  Past the first instruction, only a condition can end the run.
            if (IsOpenRun())
            {
                UseIdleFilter();
            }
        }

        if (m_conditions != nullptr && m_isInterruptTaken)
        {
            m_conditions->OnInterrupt (pc);
        }
        else if (m_conditions != nullptr)
        {
            m_conditions->OnInstruction (pc);
        }
    }

    m_stopProcessor = DebugProcessor::M6502;
    return m_stopped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::ShouldStopBeforeZ80
//
//  A run or a resume that begins on this instruction doesn't stop at a
//  breakpoint on it again. Only a before-mode watchpoint stops it, once. A run
//  that ends at an instruction with a breakpoint stops for the breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::ShouldStopBeforeZ80 (Word pc)
{
    bool  isFirst    = m_z80Resume == m_host.GetRunner().GetPosition();
    bool  isHit      = false;
    bool  isComplete = false;
    Word  sp         = 0;



    if (m_stopped)
    {
        return true;
    }

    m_z80Resume.reset();
    m_z80Unasked.reset();

    if (m_active)
    {
        sp         = DebugZ80::Find (m_host).cpu->GetRegisters().sp;
        isComplete = IsZ80RunComplete (pc, sp);
    }

    if (m_conditions != nullptr)
    {
        isHit = isFirst ? m_conditions->ShouldStopAtZ80RunStart (pc) : m_conditions->ShouldStopBeforeZ80 (pc);
    }

    if (isHit || isComplete)
    {
        m_stopped       = true;
        m_reason        = isHit ? StopReason::Breakpoint : GetCompleteReason();
        m_stopProcessor = DebugProcessor::Z80;
        return true;
    }

    if (m_active)
    {
        m_z80Steps.OnInstruction (pc, sp);

        if (m_isExclusive && !m_callSp.has_value())
        {
            ++m_instructions;
        }
    }

    if (m_conditions != nullptr)
    {
        m_conditions->OnZ80Instruction (pc);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsBreakpointHit
//
//  The conditions hook's stop before the instruction at pc: the interrupt
//  breakpoint first, when pc begins the handler of an interrupt just taken,
//  then the breakpoints and watchpoints.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsBreakpointHit (Word pc, bool isInterrupted)
{
    if (m_conditions == nullptr)
    {
        return false;
    }

    if (isInterrupted && m_conditions->ShouldStopAfterInterrupt (pc))
    {
        return true;
    }

    return m_conditions->ShouldStopBefore (pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::HasPendingStop
//
//  A watchpoint hit raised by the conditions hook during the last instruction.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::HasPendingStop() const
{
    return m_stopped || (m_conditions != nullptr && m_conditions->HasPendingStop());
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::HasStopped
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::HasStopped() const
{
    return HasPendingStop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::GetBudgetReason
//
////////////////////////////////////////////////////////////////////////////////

StopReason RunStopHook::GetBudgetReason()
{
    Word            pc         = m_host.GetCpu()->GetPC();
    Byte            sp         = m_host.GetCpu()->GetSP();
    const DebugZ80  z80        = DebugZ80::Find (m_host);
    bool            isComplete = false;



    if (m_active && z80.isNext)
    {
        isComplete = IsZ80RunComplete (z80.cpu->GetRegisters().pc, z80.cpu->GetRegisters().sp);
    }
    else
    {
        isComplete = m_active && m_instructions != 0 && IsRunComplete (pc, sp);
    }

    if (!isComplete)
    {
        return StopReason::Budget;
    }

    m_stopProcessor = z80.isNext ? DebugProcessor::Z80 : DebugProcessor::M6502;
    return GetCompleteReason();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::GetReason
//
////////////////////////////////////////////////////////////////////////////////

StopReason RunStopHook::GetReason() const
{
    if (m_stopped)
    {
        return m_reason;
    }

    return (m_conditions != nullptr && m_conditions->HasPendingStop()) ? StopReason::Watchpoint : StopReason::Pause;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsRunComplete
//
//  Called before every instruction after the first.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsRunComplete (Word pc, Byte sp) const
{
    bool  isComplete  = false;
    bool  hasLeftSkip = m_request.hasSkip && (pc < m_request.skipFirst || pc > m_request.skipLast);
    bool  isSource    = m_request.lineTable != nullptr && (m_request.kind != RunKind::StepOut || m_isInlineOut);



    if (m_request.processor == DebugProcessor::Z80)
    {
        return HasZ80StepEnded();
    }

    if (isSource)
    {
        return IsSourceStepComplete (pc, sp);
    }

    switch (m_request.kind)
    {
    case RunKind::RunTo:
        isComplete = (m_request.hasUntilPc && pc == m_request.untilPc) || hasLeftSkip;
        break;

    case RunKind::StepInto:
    case RunKind::Trace:
        isComplete = m_instructions >= m_request.count && !m_callSp.has_value();
        break;

    case RunKind::StepOver:
        isComplete = !m_overCall || !m_callSp.has_value();
        break;

    case RunKind::StepOut:
        //  With no frame on record: the first RTS or RTI that raises the
        //  stack. A jump after a pull is a tail call, a level deeper than
        //  the caller.
        isComplete = m_request.hasLeftFrame ? m_request.hasLeftFrame (pc, sp)
                                            : GetStack() == m_startStack && sp > m_startSp && IsReturn (m_lastOpcode);
        break;

    case RunKind::Go:
        isComplete = hasLeftSkip;
        break;

    default:
        break;
    }

    return isComplete;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::HasZ80StepEnded
//
//  Whether a step of the Z80 ends before the 6502 instruction that is next.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::HasZ80StepEnded() const
{
    bool                     isStep = m_request.kind != RunKind::Go && m_request.kind != RunKind::RunTo;
    const PremiumSoftCard  * card   = m_isExclusive ? nullptr : m_host.GetPremiumSoftCard();



    if (m_isExclusive)
    {
        return IsStepInto() && m_instructions >= m_request.count;
    }

    return isStep && card != nullptr && !card->IsRunning();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsZ80RunComplete
//
//  Called before every Z80 instruction. A step by source line ends here only
//  where the instruction that passed control is on a source line. Z80 code run
//  by a routine without source runs through, as the routine does.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsZ80RunComplete (Word pc, Word sp) const
{
    bool  isFromSource = m_request.lineTable == nullptr || GetStepLine (m_lastPc).has_value();



    if (m_isExclusive && IsStepInto())
    {
        return m_instructions >= m_request.count && !m_callSp.has_value() && isFromSource;
    }

    return m_request.processor == DebugProcessor::Z80 && m_z80Steps.IsComplete (pc, sp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsSourceStepComplete
//
//  Into: the first statement of a line other than the one the step began on,
//  or of an inlined call the step entered. Over: the first statement of
//  another line outside any call or inlined call the step made, or the first
//  outside the inlined call it began in, or any instruction once the routine
//  the step began in has returned. Out of an inlined call: the first
//  statement outside it, or a return from the routine. A pull within the
//  line raises the stack as well, and does not end the step, nor does a
//  jump after it: the loop of a function that pulled a saved byte.
//
//  Every assembler line is a statement at inline depth 0, so only C lines
//  differ from stepping by line alone. A step from a C line passes the
//  assembly of a library or a compiler, and stops at the next C line or in
//  the program's hand-written assembly.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsSourceStepComplete (Word pc, Byte sp) const
{
    const SourcePosition                * position    = GetStepPosition (pc);
    std::optional<std::pair<int, int>>    line        = GetStepLine (pc);
    bool                                  isNewLine   = line.has_value() && line != m_startLine;
    bool                                  isPassed    = m_isFromC && position != nullptr && position->isSupport;
    bool                                  isStatement = position != nullptr && position->isStatement && !isPassed;
    int                                   depth       = (position != nullptr) ? position->inlineDepth : 0;
    bool                                  hasReturned = GetStack() == m_startStack && sp > m_startSp && IsReturn (m_lastOpcode);
    bool                                  isComplete  = false;



    switch (m_request.kind)
    {
    case RunKind::StepInto:
    case RunKind::Trace:
        isComplete = isStatement && !m_callSp.has_value() && (isNewLine || depth > m_startDepth);
        break;

    case RunKind::StepOver:
        isComplete = !m_callSp.has_value() &&
                     ((isStatement && depth <= m_startDepth && (isNewLine || depth < m_startDepth)) || hasReturned);
        break;

    case RunKind::StepOut:
        isComplete = !m_callSp.has_value() && ((isStatement && depth < m_startDepth) || hasReturned);
        break;

    default:
        break;
    }

    return isComplete;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::TrackCall
//
//  After a JSR the stack pointer is two below its level before it. The call
//  is over once it is back there and control has left by a return or a jump.
//  The level alone is not enough: a routine that reads inline parameters or
//  discards its return address pulls that address itself, which brings the
//  stack back to the caller's level while it runs on. Such a
//  routine goes on to call and jump, as a routine that prints the text
//  after its JSR does, and as the ProDOS MLI does. So a return from a call
//  made inside the routine is not the routine's return, and a jump at the
//  caller's level ends the call only when it lands just past the JSR. A
//  jump with the stack above the caller's level ends it wherever it lands:
//  the routine threw the call away.
//
//  An inline call a step over began on is a call too. Its BRK pushes the
//  flags after the return address, and the handler returns past the call's
//  bytes.
//
//  A step over follows every call. A step into follows a call only when the
//  routine it reached, at pc, is in the step filter (FR-070): the step then
//  ends as a step over would, and a filtered routine that never returns
//  leaves the run going.
//
////////////////////////////////////////////////////////////////////////////////

void RunStopHook::TrackCall (Word pc, Byte sp)
{
    static constexpr Byte  kReturnAddressBytes = 2;
    static constexpr Byte  kInterruptBytes     = 3;
    static constexpr Word  kJsrBytes           = 3;
    bool                   isFiltered          = IsStepInto() && m_request.stepFilter != nullptr && m_request.stepFilter->Contains (pc);
    bool                   isCallStack         = m_callSp.has_value() && GetStack() == m_callStack;



    if (m_request.processor == DebugProcessor::Z80)
    {
        return;
    }

    if (m_callSp.has_value() && m_lastOpcode == kJsr)
    {
        ++m_nestedCalls;
    }
    else if (m_callSp.has_value() && IsReturn (m_lastOpcode) && m_nestedCalls > 0 && (!isCallStack || sp <= *m_callSp))
    {
        --m_nestedCalls;
    }
    else if (isCallStack && sp >= *m_callSp &&
             (IsReturn (m_lastOpcode) || (IsTransfer (m_lastOpcode) && (sp > *m_callSp || (m_nestedCalls == 0 && IsBackInCaller (pc))))))
    {
        m_callSp.reset();
        m_nestedCalls = 0;
    }
    else if (!m_callSp.has_value() && m_lastOpcode == kJsr && (m_request.kind == RunKind::StepOver || isFiltered || m_isInlineOut))
    {
        m_callSp      = (Byte) (sp + kReturnAddressBytes);
        m_callStack   = GetStack();
        m_nestedCalls = 0;
        m_callReturn  = (Word) (m_lastPc + kJsrBytes);
        m_callTarget  = pc;
    }
    else if (!m_callSp.has_value() && m_inlineCallPc.has_value() && *m_inlineCallPc == m_lastPc && !m_isInterruptTaken)
    {
        m_callSp      = (Byte) (sp + kInterruptBytes);
        m_callStack   = GetStack();
        m_nestedCalls = 0;
        m_callReturn  = (Word) (m_lastPc + Disassembler::kInlineCallBytes);
        m_callTarget  = pc;
        m_inlineCallPc.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsBackInCaller
//
//  Whether pc is where the call the step is inside returns to, or within
//  the inline parameters that may follow its JSR, and short of the routine
//  itself when that comes next in memory.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsBackInCaller (Word pc) const
{
    static constexpr int  kMaxInlineBytes = 0x100;
    int                   last            = m_callReturn + kMaxInlineBytes;



    if (m_callTarget > m_callReturn)
    {
        last = std::min (last, (int) m_callTarget - 1);
    }

    return pc >= m_callReturn && (int) pc <= last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::GetStack
//
//  The memory mapped at the stack page now: page $01 on an Apple II, and on the
//  Apple /// the page the zero page register and the alternate stack bit
//  select.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress RunStopHook::GetStack() const
{
    static constexpr Word  kStackPage = 0x0100;



    return m_view.ResolveCurrentView (kStackPage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsRunThroughInterrupts
//
//  A step over and a step out run an interrupt's handler to its end, as a
//  step over runs a call; the other runs stop in it where they would anywhere
//  else. A step of the Z80 doesn't end in the 6502's code, handler or not.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsRunThroughInterrupts() const
{
    return m_request.processor == DebugProcessor::M6502 && (m_request.kind == RunKind::StepOver || m_request.kind == RunKind::StepOut);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::HasLeftInterrupt
//
//  The handler is over once the stack pointer is back at its level before
//  the interrupt and a return or a jump has just executed: the same rule as
//  the end of a call.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::HasLeftInterrupt (Byte sp) const
{
    return GetStack() == m_interruptStack && sp >= *m_interruptSp && IsTransfer (m_lastOpcode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsTransfer
//
//  A return, or a jump in any of its forms: the instructions that can take
//  control back out of a routine.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsTransfer (Byte opcode)
{
    static constexpr Byte  kRts         = 0x60;
    static constexpr Byte  kRti         = 0x40;
    static constexpr Byte  kJmp         = 0x4C;
    static constexpr Byte  kJmpIndirect = 0x6C;
    static constexpr Byte  kJmpIndexed  = 0x7C;



    return opcode == kRts || opcode == kRti || opcode == kJmp || opcode == kJmpIndirect || opcode == kJmpIndexed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsReturn
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsReturn (Byte opcode)
{
    static constexpr Byte  kRts = 0x60;
    static constexpr Byte  kRti = 0x40;



    return opcode == kRts || opcode == kRti;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::GetStepLine
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::pair<int, int>> RunStopHook::GetStepLine (Word pc) const
{
    const SourcePosition  * chosen = GetStepPosition (pc);



    if (chosen == nullptr)
    {
        return std::nullopt;
    }

    return std::pair<int, int> (chosen->file, chosen->line);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::GetStepPosition
//
//  The position at an address that a source step compares: a C line where
//  there is one, or else the innermost for a step into or out, and the
//  outermost for a step over. Null where no line produced the address, and
//  where the line table's bank isn't mapped.
//
////////////////////////////////////////////////////////////////////////////////

const SourcePosition * RunStopHook::GetStepPosition (Word pc) const
{
    return GetStepPosition (m_request, pc);
}



const SourcePosition * RunStopHook::GetStepPosition (const RunRequest & request, Word pc)
{
    const std::vector<SourcePosition>  * positions = nullptr;



    if (request.lineTable == nullptr)
    {
        return nullptr;
    }

    positions = &request.lineTable->GetPositionsAt (pc);

    if (positions->empty() || (request.isInLineBank && !request.isInLineBank (pc)))
    {
        return nullptr;
    }

    return (request.kind == RunKind::StepOver) ? &positions->front() : request.lineTable->GetInnermostAt (pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsInlineStepOut
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsInlineStepOut (const RunRequest & request, Word pc)
{
    const SourcePosition  * position = nullptr;



    if (request.kind != RunKind::StepOut)
    {
        return false;
    }

    position = GetStepPosition (request, pc);

    return position != nullptr && position->inlineDepth > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsInterruptDue
//
//  Whether the CPU takes an interrupt instead of the next instruction: a
//  pending NMI, or an IRQ with interrupts enabled.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsInterruptDue() const
{
    static constexpr Byte  kInterruptDisable = 0x04;
    const Cpu6502        * cpu               = m_host.GetCpu()->GetCpu6502();



    return cpu->IsNmiPending() || (cpu->IsIrqLineAsserted() && (cpu->GetRegisters().p & kInterruptDisable) == 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::IsInlineCall
//
//  A SOS call on an Apple /// outside Apple II emulation: a BRK, then a SOS
//  call number.
//
////////////////////////////////////////////////////////////////////////////////

bool RunStopHook::IsInlineCall (Word pc) const
{
    const Apple3System  * apple3 = m_host.GetApple3();



    return apple3 != nullptr && !apple3->GetVideo().IsEmulationMode() &&
           PeekOpcode (pc) == kBrk && SosCallNames::GetName (PeekOpcode ((Word) (pc + 1))) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook::PeekOpcode
//
////////////////////////////////////////////////////////////////////////////////

Byte RunStopHook::PeekOpcode (Word pc) const
{
    Byte  opcode = 0;



    m_view.TryPeek (pc, opcode);
    return opcode;
}
