#include "Pch.h"

#include "Microcode.h"
#include "OpcodeTable.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/DebugHook.h"
#include "Debugger/DebugStopMonitor.h"
#include "Debugger/DiskBreakpointMonitor.h"
#include "Debugger/DiskCallVector.h"
#include "Debugger/EffectiveAddress.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/InstructionSemantics.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/WatchpointTable.h"
#include "Debugger/Z80AccessPredictor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::DebugStopMonitor
//
////////////////////////////////////////////////////////////////////////////////

DebugStopMonitor::DebugStopMonitor (
    IDebugTarget             & target,
    IDebugExpressionContext  & context,
    IDebugExpressionContext  & z80Context,
    BreakpointTable          & breakpoints,
    WatchpointTable          & watchpoints,
    DiskBreakpointMonitor    & diskMonitor,
    BasicStopMonitor         & basicMonitor,
    PascalDebugger           & pascalDebugger) :
    m_target          (target),
    m_context         (context),
    m_z80Context      (z80Context),
    m_breakpoints     (breakpoints),
    m_watchpoints     (watchpoints),
    m_diskMonitor     (diskMonitor),
    m_basicMonitor    (basicMonitor),
    m_pascal          (pascalDebugger),
    m_beamBreaks      (target),
    m_registerChanges (breakpoints, target)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ShouldStopBefore
//
//  Records the instruction address for watchpoint hits during the
//  instruction, then checks the breakpoints, then the before-mode
//  watchpoints against what the instruction would touch.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::ShouldStopBefore (Word pc)
{
    Byte  opcode        = 0;
    int   hitId         = -1;
    int   registerId    = -1;
    bool  isHit         = false;
    bool  isRegisterHit = false;
    bool  isDiskHit     = false;
    bool  isBasicHit    = false;
    bool  isPascalHit   = false;
    bool  isPeeked      = false;



    m_watchpoints.SetAccessPc (pc);
    isPeeked = m_target.TryPeek (pc, opcode);

    //  A disk event the last instruction made stops here, after it, as a
    //  watchpoint hit does; with an address breakpoint here as well, the stop
    //  has the breakpoint's reason and the disk report beside it. Applesoft's
    //  boundary is polled here too, so its variable entries take every
    //  boundary's values.
    //  A register change the last instruction made stops here as well.
    isRegisterHit = m_registerChanges.Poll (m_context, registerId);
    isDiskHit     = m_diskMonitor.Poll (m_context);
    isBasicHit    = m_basicMonitor.Poll (pc, m_context);
    isPascalHit   = m_pascal.GetMonitor().Poll (pc, m_context);
    isHit         = m_breakpoints.TryMatchBeforeInstruction (pc, isPeeked ? std::optional<Byte> (opcode) : std::nullopt, m_context, hitId);

    if (isHit)
    {
        m_lastBreakpointId = hitId;
        return true;
    }

    if (isRegisterHit)
    {
        m_lastBreakpointId = registerId;
        return true;
    }

    if (isDiskHit)
    {
        m_isDiskStop = true;
        return true;
    }

    if (isBasicHit)
    {
        m_isBasicStop = true;
        return true;
    }

    if (isPascalHit)
    {
        m_isPascalStop = true;
        return true;
    }

    if (m_beamBreaks.Poll())
    {
        return true;
    }

    if (TryGetUnstableStop (pc, m_unstableMnemonic))
    {
        return true;
    }

    //  A Monitor `G` returning through its pushed address. It takes no id and
    //  is absent from BPL, because it is not the reader's breakpoint: it is
    //  how the Monitor gets control back from a program that ends in RTS.
    if (m_monitorReturn.has_value() && pc == *m_monitorReturn)
    {
        m_monitorReturn.reset();
        m_monitorReturned = true;
        return true;
    }

    return m_watchpoints.HasEnabledBefore() && TryMatchBeforeWatchpoint (pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ShouldStopAtRunStart
//
//  The instruction a run begins on stops only for a before-mode watchpoint,
//  and not when that watchpoint's own stop left the PC here.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::ShouldStopAtRunStart (Word pc)
{
    m_watchpoints.SetAccessPc (pc);

    if (m_watchpoints.IsSuppressingAfterStopAt (pc))
    {
        return false;
    }

    return TryMatchBeforeWatchpoint (pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ShouldStopAfterInterrupt
//
//  pc is the first instruction of the handler of an interrupt just taken.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::ShouldStopAfterInterrupt (Word pc)
{
    int  hitId = -1;



    m_watchpoints.SetAccessPc (pc);

    if (!m_breakpoints.TryMatchInterrupt (m_context, hitId))
    {
        return false;
    }

    m_lastBreakpointId = hitId;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ShouldStopBeforeZ80
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::ShouldStopBeforeZ80 (Word pc)
{
    int  hitId = -1;



    m_watchpoints.SetAccessPc (pc, DebugProcessor::Z80);

    if (m_breakpoints.TryMatchBeforeZ80Instruction (pc, m_target.GetZ80Registers().isHalted, hitId))
    {
        m_lastBreakpointId = hitId;
        return true;
    }

    return m_beamBreaks.Poll() || TryMatchBeforeWatchpoint (pc, DebugProcessor::Z80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ShouldStopAtZ80RunStart
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::ShouldStopAtZ80RunStart (Word pc)
{
    m_watchpoints.SetAccessPc (pc, DebugProcessor::Z80);

    return !m_watchpoints.IsSuppressingAfterStopAt (pc, DebugProcessor::Z80) && TryMatchBeforeWatchpoint (pc, DebugProcessor::Z80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::OnZ80Instruction
//
//  The fetches of the instruction's bytes aren't the program's reads.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::OnZ80Instruction (Word pc)
{
    m_watchpoints.SetAccessPc (pc, DebugProcessor::Z80);

    if (m_watchpoints.HasEnabled())
    {
        m_watchpoints.SetCpuOwnReads (pc, Z80AccessPredictor::GetLength (pc, m_z80Context), std::nullopt, DebugProcessor::Z80);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::HasPendingStop
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::HasPendingStop() const
{
    HeatUnwrittenRead  read;



    return m_watchpoints.HasPendingStop() || (m_isUnwrittenBreak && m_target.TryGetUnwrittenStop (read));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::NoteCpuOwnReads
//
//  The reads the instruction at pc makes that are not the program reading
//  memory: the fetch of its own bytes, and the read an indexed store makes of
//  its target before writing it. A read watchpoint passes over them.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::NoteCpuOwnReads (Word pc)
{
    Word                 length      = 0;
    std::optional<Word>  storeTarget;



    GetCpuOwnReads (pc, length, storeTarget);
    m_watchpoints.SetCpuOwnReads (pc, length, storeTarget);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::GetCpuOwnReads
//
//  The instruction at pc's own bytes, as a length, and the target an indexed
//  store reads before writing it; a length of zero where the instruction
//  cannot be read.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::GetCpuOwnReads (
    Word                  pc,
    Word                & length,
    std::optional<Word> & storeTarget) const
{
    const Microcode      * set         = m_target.GetInstructionSet();
    const Microcode      * microcode   = nullptr;
    Byte                   opcode      = 0;
    AccessPrediction       prediction;
    HRESULT                hr          = S_OK;



    length = 0;
    storeTarget.reset();

    if (set == nullptr || !m_target.TryPeek (pc, opcode))
    {
        return;
    }

    microcode = &set[opcode];
    length    = microcode->isLegal ? (Word) (1 + OpcodeTable::GetOperandSize (microcode->globalAddressingMode)) : (Word) 1;

    if (microcode->isLegal && EffectiveAddress::ClassifyOperand (*microcode) == PredictedAccess::Write)
    {
        hr = EffectiveAddress::Predict (set, pc, m_target.GetRegisters(), m_context, prediction);

        if (SUCCEEDED (hr) && !prediction.touches.empty() && prediction.touches.back().access == PredictedAccess::Write)
        {
            storeTarget = prediction.touches.back().address;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::SetUnwrittenBreak
//
//  The heat map is what sees such a read, so the target turns it on with the
//  break armed; a read held from before the break went off is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::SetUnwrittenBreak (bool isOn)
{
    m_isUnwrittenBreak = isOn;
    m_target.SetUnwrittenBreak (isOn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::HasStopConditions
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::HasStopConditions() const
{
    return m_breakpoints.HasEnabledStopCondition() || m_watchpoints.HasEnabled() || m_beamBreaks.IsArmed() || m_monitorReturn.has_value() ||
           m_isUnwrittenBreak || m_isUnstableBreak;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::IsUnstable
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::IsUnstable (const Microcode & entry)
{
    return entry.isLegal && InstructionSemantics::IsUnstable (entry.operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::HasUnstableOpcodes
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::HasUnstableOpcodes() const
{
    const Microcode  * set = m_target.GetInstructionSet();



    return set != nullptr && std::any_of (set, set + kOpcodeCount, IsUnstable);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::TryGetUnstableStop
//
//  The mnemonic of the opcode at pc, while the break is on and the opcode is
//  an unstable one.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::TryGetUnstableStop (Word pc, std::string & mnemonic) const
{
    const Microcode  * set    = m_target.GetInstructionSet();
    Byte               opcode = 0;



    if (!m_isUnstableBreak || set == nullptr || !m_target.TryPeek (pc, opcode) || !IsUnstable (set[opcode]))
    {
        return false;
    }

    mnemonic = set[opcode].instructionName;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::BuildHookFilter
//
//  Every instruction while a watchpoint, a value breakpoint, a video break
//  or a breakpoint on anything but an address or an opcode is armed: those
//  are tested before or during any instruction, and a watchpoint hit reports
//  the address of the instruction that made it. Otherwise only the pages
//  with an address breakpoint or the Monitor's return, the opcodes a
//  breakpoint specifies, and the unstable opcodes while BRKUNSTABLE is on. An
//  opcode breakpoint of the Z80's is tested before each of its instructions.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::BuildHookFilter (DebugHookFilter & filter, bool isEvery)
{
    const Microcode  * set        = m_target.GetInstructionSet();
    bool               isEveryZ80 = false;



    isEvery    = isEvery || m_watchpoints.HasEnabled() || m_beamBreaks.IsArmed() || m_isUnwrittenBreak;
    isEveryZ80 = isEvery;

    filter       = DebugHookFilter();
    filter.pages = {};

    for (const Breakpoint & entry : m_breakpoints.GetAll())
    {
        if (!entry.enabled)
        {
            continue;
        }

        switch (entry.kind)
        {
        case BreakpointKind::Address:
        {
            DebugHookFilter::Table  & pages = (entry.processor == DebugProcessor::Z80) ? filter.z80Pages : filter.pages;



            for (int page = entry.first >> 8; page <= (entry.last >> 8); ++page)
            {
                pages[page] = true;
            }

            //  A source line's other addresses can be on other pages.
            for (Word address : entry.moreAddresses)
            {
                pages[address >> 8] = true;
            }

            break;
        }

        case BreakpointKind::Opcode:
        case BreakpointKind::Brk:
            if (entry.processor == DebugProcessor::Z80)
            {
                isEveryZ80 = true;
                break;
            }

            filter.opcodes[entry.opcode] = true;
            filter.opcodesStop           = true;
            break;

        //  A disk event is raised during an instruction and reported at the
        //  next boundary, as a watchpoint hit is; an RWTS or driver call stops
        //  before its routine, whose page the filter marks once it is resolved.
        case BreakpointKind::Disk:
            isEvery = isEvery || !entry.IsDiskCall();
            filter.pages[entry.resolved.value_or (0) >> 8] = filter.pages[entry.resolved.value_or (0) >> 8] || entry.resolved.has_value();
            break;

        //  Applesoft's and Pascal's entries are tested where the interpreter
        //  passes, on the pages the monitors mark below.
        case BreakpointKind::BasicLine:
        case BreakpointKind::BasicVariable:
        case BreakpointKind::BasicError:
        case BreakpointKind::PascalCode:
        case BreakpointKind::PascalLine:
        case BreakpointKind::PascalChange:
        case BreakpointKind::PascalError:
            break;

        case BreakpointKind::Register:
            isEvery    = isEvery    || entry.processor == DebugProcessor::M6502;
            isEveryZ80 = isEveryZ80 || entry.processor == DebugProcessor::Z80;
            break;

        //  Either processor can write the byte, and the stop has the address
        //  of the instruction that did.
        case BreakpointKind::MemoryValue:
            isEvery    = true;
            isEveryZ80 = true;
            break;

        default:
            isEvery = true;
            break;
        }
    }

    for (int opcode = 0; m_isUnstableBreak && set != nullptr && opcode < kOpcodeCount; opcode++)
    {
        if (IsUnstable (set[opcode]))
        {
            filter.opcodes[opcode] = true;
            filter.opcodesStop     = true;
        }
    }

    if (m_monitorReturn.has_value())
    {
        filter.pages[*m_monitorReturn >> 8] = true;
    }

    m_basicMonitor.ForgetDisabledValues();
    m_basicMonitor.MarkPages (filter.pages);
    m_pascal.GetMonitor().MarkPages (filter.pages);

    //  With only opcode breakpoints armed, the host asks about an instruction
    //  only when its opcode is one of theirs. An address breakpoint beside
    //  them is on no such list, so every instruction is asked about instead.
    if (filter.opcodesStop && std::ranges::any_of (filter.pages, [] (bool marked) { return marked; }))
    {
        filter.opcodesStop = false;
        isEvery            = true;
    }

    if (isEveryZ80)
    {
        filter.z80Pages = DebugHookFilter::s_kAllMarked;
    }

    filter.everyInstruction = isEvery;

    if (isEvery || filter.opcodesStop)
    {
        filter.pages = DebugHookFilter::s_kAllMarked;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::TryMatchBeforeWatchpoint
//
//  Prediction runs only while a before-mode watchpoint is enabled. A hit
//  stops before the instruction and arms the one-stop rule, so the accesses
//  that instruction makes when the run resumes are not reported again.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugStopMonitor::TryMatchBeforeWatchpoint (Word pc, DebugProcessor processor)
{
    AccessPrediction  prediction;
    WatchHit          hit;
    HRESULT           hr = S_OK;



    if (!m_watchpoints.HasEnabledBefore())
    {
        return false;
    }

    if (processor == DebugProcessor::Z80)
    {
        Z80AccessPredictor::Predict (m_target.GetZ80Registers(), m_z80Context, prediction);
    }
    else
    {
        hr = EffectiveAddress::Predict (m_target.GetInstructionSet(), pc, m_target.GetRegisters(), m_context, prediction);
    }

    if (FAILED (hr) || !m_watchpoints.TryMatchBefore (pc, prediction, hit, processor))
    {
        return false;
    }

    for (const Watchpoint & entry : m_watchpoints.GetAll())
    {
        if (entry.id == hit.id)
        {
            m_watchpoints.SuppressAfterStopFor (pc, entry.first, entry.last, processor, entry.processor);
        }
    }

    m_beforeHit = hit;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::GetUnwrittenHit
//
//  The read before written the heat map has, as a watchpoint hit: the
//  address read, the value and the instruction, under no watchpoint's id.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<WatchHit> DebugStopMonitor::GetUnwrittenHit() const
{
    HeatUnwrittenRead  read;
    WatchHit           hit;



    if (!m_isUnwrittenBreak || !m_target.TryGetUnwrittenStop (read))
    {
        return std::nullopt;
    }

    hit.id          = kUnwrittenHitId;
    hit.address     = read.address;
    hit.value       = read.value;
    hit.access      = WatchAccess::Read;
    hit.accessPc    = read.pc;
    hit.isUnwritten = true;
    return hit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ReportStop
//
//  The breakpoint or watchpoint that caused the stop is attached here, where
//  it was stored, then the Applesoft, disk call and disk reports and the
//  condition of the entry that stopped the machine.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::ReportStop (StopEvent & event)
{
    AttachHit            (event);
    AttachBasicReport    (event);
    AttachPascalReport   (event);
    AttachDiskCallReport (event);
    AttachDiskReport     (event);
    AttachCondition      (event);
    AttachBreakpoint     (event);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachBreakpoint
//
//  The entry that stopped the machine, or the place in the video frame.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachBreakpoint (StopEvent & event) const
{
    Breakpoint          breakpoint;
    Watchpoint          watchpoint;
    std::optional<int>  id          = event.watch.has_value() ? std::optional<int> (event.watch->id) : event.breakpointId;



    if (event.watch.has_value() && m_watchpoints.TryFind (*id, watchpoint))
    {
        event.breakpoint = BreakpointHandlers::MakeInfo (watchpoint);
    }
    else if (id.has_value() && m_breakpoints.TryFind (*id, breakpoint))
    {
        event.breakpoint = BreakpointHandlers::MakeInfo (breakpoint);
    }
    else if (event.reason == StopReason::Breakpoint)
    {
        event.beam = m_beamBreaks.GetHit();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachHit
//
//  A BRK ON or BRKOP stop has its breakpoint's id and a reason of its own,
//  as an RWTS or driver call's stop does. A stop at the Monitor's own
//  return, with no breakpoint behind it, is the program coming back: a run
//  to there.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachHit (StopEvent & event)
{
    Breakpoint  breakpoint;



    if (event.reason == StopReason::Breakpoint && m_beforeHit.has_value())
    {
        event.reason = StopReason::Watchpoint;
        event.watch  = m_beforeHit;
    }
    else if (event.reason == StopReason::Breakpoint && !m_unstableMnemonic.empty())
    {
        event.reason   = StopReason::UnstableOpcode;
        event.mnemonic = m_unstableMnemonic;
    }
    else if (event.reason == StopReason::Breakpoint)
    {
        //  A reverse run's landing has its breakpoint already.
        event.breakpointId = event.breakpointId.has_value() ? event.breakpointId : m_lastBreakpointId;

        if (event.breakpointId.has_value() && m_breakpoints.TryFind (*event.breakpointId, breakpoint))
        {
            event.reason = (breakpoint.kind == BreakpointKind::Brk)    ? StopReason::Brk
                         : (breakpoint.kind == BreakpointKind::Opcode) ? StopReason::InvalidOpcode
                         : (breakpoint.IsDiskCall())                   ? StopReason::Disk
                         :                                                StopReason::Breakpoint;
        }
        else if (!m_lastBreakpointId.has_value() && m_monitorReturned)
        {
            event.reason = StopReason::RunTo;
        }
    }
    else if (event.reason == StopReason::Watchpoint && !event.watch.has_value())
    {
        event.watch = m_watchpoints.GetPendingHit();

        if (!event.watch.has_value())
        {
            event.watch = GetUnwrittenHit();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachBasicReport
//
//  An Applesoft stop's report: a stop of its own when its breakpoint, step
//  or error stop made it, beside another stop at the same boundary
//  otherwise. Any stop ends a BASIC step.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachBasicReport (StopEvent & event)
{
    if (m_basicMonitor.HasStop())
    {
        event.basic = m_basicMonitor.GetStop().report;

        if (m_isBasicStop)
        {
            event.basic->isBasicStop = true;
            event.reason             = m_basicMonitor.GetStop().reason;
            event.breakpointId       = m_basicMonitor.GetStop().breakpointId;
        }
    }

    m_basicMonitor.ClearStop();
    m_basicMonitor.EndStep();
    m_isBasicStop = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachPascalReport
//
//  Where the p-machine is, at every stop while Pascal runs. Any stop ends a
//  Pascal step.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachPascalReport (StopEvent & event)
{
    PascalStopMonitor  & monitor = m_pascal.GetMonitor();



    event.pascalReport = (event.processor == DebugProcessor::M6502) ? m_pascal.MakeReport() : std::nullopt;

    if (event.pascalReport.has_value() && m_isPascalStop && monitor.HasStop())
    {
        event.pascalReport->isPascalStop = true;
        event.reason                     = monitor.GetStop().reason;
        event.breakpointId               = monitor.GetStop().breakpointId;
        event.pascalReport->variable     = monitor.GetStop().variable;
        event.pascalReport->previous     = monitor.GetStop().previous;
        event.pascalReport->value        = monitor.GetStop().value;
        event.pascalReport->errorNumber  = monitor.GetStop().error;
        event.pascalReport->error        = monitor.GetStop().error.has_value() ? PascalReplyText::GetErrorText (*monitor.GetStop().error) : std::string();
        event.pascalReport->assembly     = monitor.GetStop().assembly.has_value() ? m_pascal.GetProcedureName (*monitor.GetStop().assembly) : std::string();
    }
    else if (event.pascalReport.has_value() && event.history.has_value() && m_pascal.GetBackStep().has_value())
    {
        event.pascalReport->isPascalStop = true;
        event.reason                     = StopReason::PascalStep;
    }

    monitor.ClearStop();
    monitor.EndStep();
    m_isPascalStop = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachDiskReport
//
//  The last instruction's disk events, for a stop that came another way,
//  then the disk report: a stop of its own when the disk breakpoint made it
//  or ended a step, beside a breakpoint's or watchpoint's stop otherwise
//  (FR-153).
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachDiskReport (StopEvent & event)
{
    bool  isDiskReason = false;



    m_diskMonitor.Poll (m_context);

    if (m_diskMonitor.HasStop() && !event.disk.has_value())
    {
        isDiskReason       = m_isDiskStop || event.reason == StopReason::Step || event.reason == StopReason::Pause;
        event.disk         = m_diskMonitor.GetReport();
        event.reason       = isDiskReason ? StopReason::Disk : event.reason;
        event.breakpointId = isDiskReason ? std::optional<int> (event.disk->breakpointId) : event.breakpointId;
    }

    m_diskMonitor.ClearStop();
    m_isDiskStop = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachDiskCallReport
//
//  The request of the RWTS or driver call the PC is at: the stop of that
//  breakpoint, or of an address breakpoint on the same routine, whose stop
//  has its own reason and the report of the lowest RWTS or driver id whose
//  request matches.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachDiskCallReport (StopEvent & event)
{
    DebugDiskState  state;
    DebugDiskState  other;
    DiskReport      report;
    Breakpoint      entry;
    int             mainSlot  = m_breakpoints.GetMainDiskSlot();
    bool            isStopped = event.processor == DebugProcessor::M6502 && event.breakpointId.has_value() && m_breakpoints.TryFind (*event.breakpointId, entry);
    auto            found     = std::ranges::find_if (m_breakpoints.GetAll(), [&] (const Breakpoint & candidate)
    {
        return candidate.enabled && candidate.IsDiskCall() && candidate.resolved == event.pc && DiskCallVector::IsRequestMatch (*candidate.disk, mainSlot, m_context);
    });



    if (!isStopped || (!entry.IsDiskCall() && found == m_breakpoints.GetAll().end()))
    {
        return;
    }

    entry = entry.IsDiskCall() ? entry : *found;
    report.breakpointId = entry.id;
    report.event        = entry.disk->event;
    report.request      = DiskCallVector::ReadRequest (*entry.disk, m_context);
    report.vector       = DiskCallVector::GetVectorAddress (*entry.disk, mainSlot);

    //  The card whose slot the request is for, or the main card.
    m_target.TryGetDiskState (IDebugTarget::kMainDiskBay, state);

    for (int bay : m_target.GetDiskBays())
    {
        if (bay != IDebugTarget::kMainDiskBay && m_target.TryGetDiskState (bay, other) && other.slot == report.request->slot)
        {
            state               = other;
            report.isSecondCard = true;
        }
    }

    report.slot         = state.slot;
    report.drive        = std::clamp (report.request->drive - 1, 0, 1);
    report.quarterTrack = state.quarterTrack[report.drive];
    report.isMotorOn    = state.isMotorOn;
    report.isProtected  = state.isProtected[report.drive];
    report.phases       = state.phases;
    report.imageName    = state.imageName[report.drive];
    report.instruction  = event.pc;
    event.disk          = report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::AttachCondition
//
//  The IF expression of the entry that stopped the machine, and the value it
//  had at the hit, which the table recorded then. A register breakpoint's
//  condition is the breakpoint itself, not an IF, and is not repeated.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::AttachCondition (StopEvent & event) const
{
    Breakpoint  breakpoint;
    Watchpoint  watchpoint;



    if (event.breakpointId.has_value() && m_breakpoints.TryFind (*event.breakpointId, breakpoint) && breakpoint.kind != BreakpointKind::Register)
    {
        event.condition      = breakpoint.condition.text;
        //  A reverse run's landing has its value already.
        event.conditionValue = event.history.has_value() ? event.conditionValue : m_breakpoints.GetLastConditionValue();
        event.conditionError = event.history.has_value() ? std::string()        : m_breakpoints.GetLastConditionError();
    }
    else if (event.watch.has_value() && m_watchpoints.TryFind (event.watch->id, watchpoint))
    {
        event.condition      = watchpoint.condition.text;
        event.conditionValue = event.watch->conditionValue;
    }
    else if (event.watch.has_value() && m_breakpoints.TryFind (event.watch->id, breakpoint))
    {
        event.condition      = breakpoint.condition.text;
        event.conditionValue = event.watch->conditionValue;
    }

    if (event.condition.empty())
    {
        event.conditionValue.reset();
        event.conditionError.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::OnStopped
//
//  The Monitor's return stays armed across any other stop: the address a
//  Monitor `G` pushed is on the stack, so a breakpoint partway through the
//  program does not let the final RTS run on into the ROM.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::OnStopped()
{
    m_beamBreaks.OnStopped();
    m_watchpoints.ClearPending();
    m_target.ClearUnwrittenStop();
    m_lastBreakpointId.reset();
    m_beforeHit.reset();
    m_unstableMnemonic.clear();
    m_monitorReturned = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ClearTemporary
//
//  A temporary breakpoint or watchpoint goes once it has caused a stop.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::ClearTemporary (const StopEvent & stop)
{
    Breakpoint  breakpoint;
    Watchpoint  watchpoint;



    if (stop.breakpointId.has_value() && m_breakpoints.TryFind (*stop.breakpointId, breakpoint) && breakpoint.temporary)
    {
        m_breakpoints.TryClear (breakpoint.id);
    }

    if (stop.watch.has_value() && m_watchpoints.TryFind (stop.watch->id, watchpoint) && watchpoint.temporary)
    {
        m_watchpoints.TryClear (watchpoint.id);
    }

    //  A value breakpoint stops as a watchpoint does, under its own id.
    if (stop.watch.has_value() && m_breakpoints.TryFind (stop.watch->id, breakpoint) && breakpoint.temporary)
    {
        m_breakpoints.TryClear (breakpoint.id);
        m_watchpoints.RefreshWatchedPages();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::OnRunStarting
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::OnRunStarting()
{
    m_watchpoints.ClearPending();
    m_registerChanges.Clear();
    m_target.ClearUnwrittenStop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::OnMachineChanged
//
//  A different machine makes every stored cause meaningless. With
//  isKeepingStops the breakpoints stay, so the last one's id does too, and
//  so do the beam breaks and the read-before-written break. The unstable
//  opcode break stays only on a CPU that has those opcodes.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::OnMachineChanged (bool isKeepingStops)
{
    if (!isKeepingStops)
    {
        m_lastBreakpointId.reset();
    }

    m_watchpoints.ClearPending();
    m_target.ClearUnwrittenStop();

    if (!isKeepingStops)
    {
        m_beamBreaks.ClearAll();
        m_isUnwrittenBreak = false;
    }

    m_isUnstableBreak = m_isUnstableBreak && isKeepingStops && HasUnstableOpcodes();
    m_unstableMnemonic.clear();

    m_target.SetUnwrittenBreak (m_isUnwrittenBreak);
    m_beforeHit.reset();
    m_monitorReturn.reset();
    m_monitorReturned = false;
    m_basicMonitor.EndStep();
    m_basicMonitor.ClearStop();
    m_basicMonitor.Rebase();
    m_pascal.OnReset();
    m_isBasicStop  = false;
    m_isPascalStop = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::OnReset
//
//  A reset abandons the stack a Monitor `G` pushed its return onto, so the
//  stop at that return is disarmed.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::OnReset()
{
    m_monitorReturn.reset();
    m_monitorReturned = false;
    m_basicMonitor.Rebase();
    m_pascal.OnReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopMonitor::ClearBreaks
//
//  The video, beam, read before written and unstable opcode breaks, which go
//  with the breakpoints.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopMonitor::ClearBreaks()
{
    m_beamBreaks.ClearAll();
    SetUnwrittenBreak (false);
    SetUnstableBreak  (false);
}
