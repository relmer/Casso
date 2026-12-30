#include "Pch.h"

#include "Debugger/Pascal/PascalStopMonitor.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalConditionContext.h"
#include "Debugger/Pascal/PascalExpressionEvaluator.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/Pascal/PascalWatchContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::PascalStopMonitor
//
////////////////////////////////////////////////////////////////////////////////

PascalStopMonitor::PascalStopMonitor (BreakpointTable & table, IPascalMemory & memory) :
    m_table   (table),
    m_machine (memory)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsArmed
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsArmed() const
{
    return m_step.has_value() || std::ranges::any_of (m_table.GetAll(), [] (const Breakpoint & entry) { return entry.enabled && entry.IsPascal(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::MarkFetches
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::MarkFetches (const PascalInterpreterInfo & info, DebugHookFilter::Table & pages)
{
    for (Word address : { info.fetch, info.otherFetches[0], info.otherFetches[1], info.otherFetches[2], info.error })
    {
        pages[address >> 8] = pages[address >> 8] || address != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::MarkPages
//
//  Every interpreter's fetch is marked, since a breakpoint can be set before
//  Pascal is booted.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::MarkPages (DebugHookFilter::Table & pages)
{
    if (!IsArmed())
    {
        return;
    }

    if (m_step.has_value() && m_step->kind == PascalStepKind::Into && !m_isReplay)
    {
        pages.fill (true);
        return;
    }

    for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
    {
        MarkFetches (row.info, pages);
    }

    if (m_machine.HasInterpreter())
    {
        MarkFetches (m_machine.GetInterpreter(), pages);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::Rebase
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::Rebase()
{
    m_segments.clear();
    m_changes.Clear();
    m_machine.Update (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::TryBeginStep
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::TryBeginStep (PascalStepKind kind, uint32_t count, bool isByLine, std::string & outError)
{
    PascalRegisters  registers;
    bool             isAtStart = false;



    if (!m_machine.Update (true) || !m_machine.TryGetRegisters (registers))
    {
        outError = "No Apple Pascal interpreter is in memory.";
        return false;
    }

    m_segments.clear();
    m_call.reset();
    m_step           = Step { kind, (std::max) (count, 1u), registers.mp, isByLine ? GetLine (isAtStart) : std::nullopt };
    m_step->isSystem = IsSystem (m_step->line);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::SetReplayStep
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::SetReplayStep (std::optional<PascalStepKind> kind, Word mp, const std::optional<PascalStepLine> & line)
{
    m_step = kind.has_value() ? std::optional<Step> (Step { *kind, 1, mp, line, IsSystem (line) }) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsFetchOfAnother
//
//  The fetch of an interpreter that isn't the one found last, which is what a
//  boot from another Pascal disk leads to.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsFetchOfAnother (Word pc) const
{
    return std::ranges::any_of (PascalInterpreterTable::GetRows(), [pc] (const PascalInterpreterTable::Row & row) { return row.info.fetch == pc; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::Poll
//
//  The address of one build's fetch is some other instruction in another build,
//  so an address in the table can be passed with the same interpreter running.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::Poll (Word pc, const IDebugExpressionContext & context)
{
    bool  isFetch = m_machine.HasInterpreter() && m_machine.GetInterpreter().IsFetch (pc);
    Word  before  = m_machine.HasInterpreter() ? m_machine.GetInterpreter().fetch : (Word) 0;



    if (m_call.has_value() && !isFetch && PollAssembly (pc))
    {
        return true;
    }

    if (m_machine.HasInterpreter() && pc != 0 && pc == m_machine.GetInterpreter().error)
    {
        return IsArmed() && PollError (context);
    }

    if (!isFetch && !IsFetchOfAnother (pc))
    {
        return false;
    }

    if (!IsArmed())
    {
        return false;
    }

    if (m_isLoading && isFetch && m_onLoad)
    {
        m_isLoading = false;
        m_onLoad();
    }

    if (!isFetch)
    {
        m_machine.Update (false);

        if (m_machine.HasInterpreter() && m_machine.GetInterpreter().fetch == before)
        {
            return false;
        }

        Rebase();
    }

    return m_machine.IsAtFetch() && PollInstruction (context);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::PollInstruction
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::PollInstruction (const IDebugExpressionContext & context)
{
    PascalRegisters  registers;
    PascalLocation   location;
    int              hitId      = -1;
    bool             hasPlace   = m_machine.TryGetRegisters (registers) &&
                                  m_machine.TryGetLocation (registers.seg, registers.jtab, registers.ipc, location);
    bool             isStepDone = m_step.has_value() && (hasPlace || !m_step->line.has_value()) && IsStepDone (registers.mp, location, registers.seg);
    auto             isMatch    = [&] (const Breakpoint & entry)
    {
        return hasPlace && ((entry.kind == BreakpointKind::PascalChange) ? m_changes.FindHit (entry.id) != nullptr : IsAt (entry, location, registers.seg));
    };
    PascalConditionContext               pascalContext (*this, context);
    const PascalChangeMonitor::Change  * change  = nullptr;
    Breakpoint                           hit;



    NoteLoad (registers.ipc);

    if (hasPlace && PascalChangeMonitor::IsArmed (m_table))
    {
        PollChanges (registers, location);
    }

    if (m_isReplay)
    {
        return isStepDone || (!m_step.has_value() && m_table.IsInterpreterStop (isMatch, pascalContext));
    }

    if (m_table.TryMatchInterpreter (isMatch, pascalContext, hitId))
    {
        m_stop = PascalStop { StopReason::Breakpoint, hitId };
        change = m_changes.FindHit (hitId);

        if (change != nullptr && m_table.TryFind (hitId, hit))
        {
            m_stop->variable = hit.pascalSpec->expression;
            m_stop->previous = change->previous;
            m_stop->value    = change->value;
        }

        return true;
    }

    if (isStepDone)
    {
        m_stop = PascalStop { StopReason::PascalStep, std::nullopt };
    }

    m_call.reset();

    if (hasPlace && !isStepDone && m_step.has_value() && m_step->kind == PascalStepKind::Into)
    {
        NoteCall (registers, location);
    }

    return isStepDone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsAt
//
//  The numbers are compared first, so the hash is of a segment that has a
//  breakpoint at this very offset.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsAt (const Breakpoint & entry, const PascalLocation & location, PCodeAddress seg)
{
    if (!entry.pascalSpec.has_value() || !entry.pascalSpec->hasPosition || entry.kind == BreakpointKind::PascalChange)
    {
        return false;
    }

    const PascalPosition & position = entry.pascalSpec->position;



    return position.offset  == location.offset  && position.procedure == location.procedure &&
           position.segment == location.segment && (position.segmentHash.empty() || position.segmentHash == GetHash (seg));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsStepDone
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsStepDone (Word mp, const PascalLocation & location, PCodeAddress seg)
{
    bool  isEnd     = m_step->kind == PascalStepKind::Into ||
                      (m_step->kind == PascalStepKind::Over && mp >= m_step->mp) ||
                      (m_step->kind == PascalStepKind::Out  && mp >  m_step->mp);
    bool  isAtStart = false;



    if (m_step->line.has_value())
    {
        isEnd = isEnd && IsLineStepDone (mp, location, seg);
    }

    if (isEnd && m_step->count > 1)
    {
        m_step->count--;
        m_step->mp = mp;
        isEnd      = false;

        if (m_step->line.has_value())
        {
            m_step->line = FindLine (location, seg, isAtStart);
        }
    }

    return isEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsLineStepDone
//
//  The step is in a frame it can end in, and ends at the start of a line that
//  is not the one it began in. After a return from the frame it began in, a step
//  over or out goes on in the caller's: that frame's next line, with any call
//  on the way to it run through. A replay looks for the latest place to stop, so
//  its step stays that of the frame it began in.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsLineStepDone (Word mp, const PascalLocation & location, PCodeAddress seg)
{
    bool                           isAtStart  = false;
    bool                           isNewFrame = mp != m_step->mp;
    std::optional<PascalStepLine>  line       = FindLine (location, seg, isAtStart);
    bool                           isSystem   = IsSystem (line) && !m_step->isSystem;
    bool                           isEnd      = isAtStart && !isSystem && (isNewFrame || line != m_step->line);



    if (!isEnd && !m_isReplay && m_step->kind != PascalStepKind::Into && mp > m_step->mp)
    {
        m_step->kind = PascalStepKind::Over;
        m_step->mp   = mp;
        m_step->line = PascalStepLine();
    }

    return isEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::FindLine
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalStepLine> PascalStopMonitor::FindLine (const PascalLocation & location, PCodeAddress seg, bool & outIsAtStart)
{
    const PascalLineRange  * range    = nullptr;
    PascalPosition           position { GetHash (seg), location.segment, location.procedure, location.offset };
    const PascalSource     * source   = PascalSources::Find (*m_sources, position, &range);



    outIsAtStart = source != nullptr && range->isStart && range->first.offset == location.offset;

    return (source != nullptr) ? std::optional<PascalStepLine> ({ source->id, range->line }) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsSystem
//
//  Whether a line is of the operating system.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsSystem (const std::optional<PascalStepLine> & line) const
{
    return line.has_value() && std::ranges::any_of (*m_sources, [&line] (const std::shared_ptr<const PascalSource> & source) { return source->id == line->source && source->isSystem; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::GetLine
//
//  In an assembly procedure, IPC is after the call, so the line is that of the
//  byte before.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalStepLine> PascalStopMonitor::GetLine (bool & outIsAtStart)
{
    PascalRegisters  registers;
    PascalLocation   location;



    outIsAtStart = false;

    if (!m_machine.TryGetRegisters (registers) || !m_machine.TryGetLocation (registers.seg, registers.jtab, registers.ipc, location))
    {
        return std::nullopt;
    }

    if (IsInAssembly())
    {
        location.offset--;
    }

    return FindLine (location, registers.seg, outIsAtStart);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::FindCode
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalCodeSegment> PascalStopMonitor::FindCode (PCodeAddress last)
{
    auto  [found, isNew] = m_segments.try_emplace (last);



    if (isNew)
    {
        PascalLoadedSegment  segment;



        if (PascalSegmentTable::TryRead (m_machine, last, segment))
        {
            found->second = std::make_shared<const PascalCodeSegment> (std::move (segment.code));
        }
    }

    return found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::GetHash
//
////////////////////////////////////////////////////////////////////////////////

const std::string & PascalStopMonitor::GetHash (PCodeAddress last)
{
    static const std::string                  kNone;
    std::shared_ptr<const PascalCodeSegment>  code = FindCode (last);



    return (code != nullptr) ? code->hash : kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::MakeFrameView
//
//  The part of a stop's view that the variables of one frame are read with.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::MakeFrameView (const PascalFrame & frame, const PascalRegisters & registers, PascalView & outView)
{
    std::shared_ptr<const PascalCodeSegment>  code = FindCode (frame.seg);
    PascalFrameView                           view;



    view.frame              = frame;
    view.position.segment   = frame.location.segment;
    view.position.procedure = frame.location.procedure;
    view.position.offset    = frame.location.offset;
    outView.interpreter     = m_machine.GetInterpreter();
    outView.registers       = registers;

    if (code != nullptr)
    {
        view.position.segmentHash = code->hash;
        outView.segments.push_back ({ .number = code->number, .last = frame.seg, .code = code });
    }

    outView.frames.push_back (std::move (view));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::TryTest
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::TryTest (const std::string & text, bool & outIsTrue, std::string & outError)
{
    const PascalSyntax  * syntax = m_expressions.Find (m_sources, text);
    PascalRegisters       registers;
    PascalFrame           frame;
    PascalView            view;



    outError = IDebugExpressionContext::kpszNoPascalProgram;

    if (syntax == nullptr || !m_machine.TryGetRegisters (registers) || !m_machine.TryGetLocation (registers.seg, registers.jtab, registers.ipc, frame.location))
    {
        return false;
    }

    frame.seg = registers.seg;
    frame.mp  = registers.mp;
    MakeFrameView (frame, registers, view);

    PascalWatchContext  context (view, 0, *m_sources, [this] (Word address, Byte & outValue) { return m_machine.GetMemory().TryPeekData (address, outValue); });

    return PascalExpressionEvaluator (context).TryTest (*syntax, outIsTrue, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::FindFrame
//
//  The innermost active frame of a procedure.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::FindFrame (const PascalPosition & scope, const PascalFrame & running, PascalFrame & outFrame)
{
    std::vector<PascalFrame>  frames;
    auto                      isOf   = [&] (const PascalFrame & frame) { return frame.location.procedure == scope.procedure && GetHash (frame.seg) == scope.segmentHash; };
    auto                      found  = frames.end();



    if (isOf (running))
    {
        outFrame = running;
        return true;
    }

    PascalFrameWalker::Walk (m_machine, frames);
    found    = std::ranges::find_if (frames, isOf);
    outFrame = (found != frames.end()) ? *found : PascalFrame();
    return found != frames.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::ReadChange
//
//  The program's variables are where BASE points while the program runs, so they
//  are read only at its lines.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::ReadChange (const Breakpoint & entry, const PascalFrame & running, const PascalRegisters & registers, int runningSource, PascalChangeSample & outSample)
{
    const PascalPosition  & scope    = entry.pascalSpec->position;
    auto                    source   = std::ranges::find_if (*m_sources, [&scope] (const std::shared_ptr<const PascalSource> & each) { return each->FindScope (scope) >= 0; });
    const PascalSyntax    * syntax   = m_expressions.Find (m_sources, entry.pascalSpec->expression);
    bool                    isGlobal = false;
    PascalFrame             frame    = running;
    PascalView              view;
    PascalValue             value;
    std::string             error;



    if (source == m_sources->end() || syntax == nullptr)
    {
        return false;
    }

    isGlobal = (*source)->declarations->scopes[(size_t) (*source)->FindScope (scope)].isGlobal;

    if (isGlobal ? (*source)->id != runningSource : !FindFrame (scope, running, frame))
    {
        return false;
    }

    outSample.mp = isGlobal ? registers.base : frame.mp;
    MakeFrameView (frame, registers, view);

    if (isGlobal)
    {
        view.frames.front().position = scope;
    }

    PascalWatchContext  context (view, 0, *m_sources, [this] (Word address, Byte & outValue) { return m_machine.GetMemory().TryPeekData (address, outValue); });

    if (!PascalExpressionEvaluator (context).TryEvaluate (*syntax, value, error))
    {
        return false;
    }

    outSample.text  = value.GetText ((*source)->declarations->types);
    outSample.words = std::move (value.words);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::PollChanges
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::PollChanges (const PascalRegisters & registers, const PascalLocation & location)
{
    bool                           isAtStart = false;
    std::optional<PascalStepLine>  line      = FindLine (location, registers.seg, isAtStart);
    PascalFrame                    running;



    running.location = location;
    running.seg      = registers.seg;
    running.mp       = registers.mp;

    m_changes.Poll (m_table, registers.mp, isAtStart, [&] (const Breakpoint & entry, PascalChangeSample & outSample)
    {
        return ReadChange (entry, running, registers, line.has_value() ? line->source : 0, outSample);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::NoteCall
//
//  A step by line stops in what the program's lines call, not in what the
//  operating system or a procedure with no lines calls.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::NoteCall (const PascalRegisters & registers, const PascalLocation & location)
{
    const IPascalMemory            & memory    = m_machine.GetMemory();
    Byte                             opcode    = 0;
    Byte                             first     = 0;
    Byte                             second    = 0;
    bool                             isAtStart = false;
    bool                             isSkipped = false;
    std::optional<PascalStepLine>    line;



    memory.TryPeekCode (registers.ipc,              opcode);
    memory.TryPeekCode (registers.ipc + 1, first);
    memory.TryPeekCode (registers.ipc + 2, second);

    if (opcode == (Byte) PCodeOp::Cxp)
    {
        m_call = Call { first, second, 0 };
    }
    else if (opcode == (Byte) PCodeOp::Clp || opcode == (Byte) PCodeOp::Cgp || opcode == (Byte) PCodeOp::Cip || opcode == (Byte) PCodeOp::Cbp)
    {
        m_call = Call { location.segment, first, registers.seg };
    }

    if (m_call.has_value() && m_step->line.has_value())
    {
        line      = FindLine (location, registers.seg, isAtStart);
        isSkipped = !line.has_value() || (IsSystem (line) && !m_step->isSystem);
    }

    if (isSkipped)
    {
        m_call.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::PollAssembly
//
//  The attribute table of an assembly procedure has 0 for its number.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::PollAssembly (Word pc)
{
    const IPascalMemory  & memory   = m_machine.GetMemory();
    PCodeAddress           seg      = m_call->seg;
    Word                   last     = 0;
    Word                   distance = 0;
    Word                   back     = 0;
    Word                   number   = 0;
    PCodeAddress           pointer  = 0;
    PCodeAddress           table    = 0;
    PCodeAddress           enter    = 0;
    bool                   isThere  = seg != 0 || PascalSegmentTable::TryGetAddress (m_machine, m_call->segment, seg);



    pointer = seg - (PCodeAddress) m_call->procedure * 2;
    isThere = isThere && memory.TryPeekCodeWord (seg, last) && (last & 0xFF) == m_call->segment && (last >> 8) >= m_call->procedure &&
              memory.TryPeekCodeWord (pointer, distance);
    table   = pointer - distance;
    isThere = isThere && memory.TryPeekCodeWord (table, number) && memory.TryPeekCodeWord (table - 2, back);
    enter   = PascalAddress::Make (PascalAddress::GetExtension (table), (Word) (table - 2 - back));

    if (!isThere || (number & 0xFF) != 0 || memory.GetMappedPlace (pc) != PascalAddress::GetPlace (enter))
    {
        return false;
    }

    m_stop           = PascalStop { .reason = StopReason::PascalStep };
    m_stop->assembly = PascalPosition { GetHash (seg), m_call->segment, m_call->procedure, 0 };
    m_call.reset();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsInAssembly
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsInAssembly (Word pc)
{
    std::vector<PascalLoadedSegment>  segments;
    bool                              isIn  = false;
    uint32_t                          place = m_machine.GetMemory().GetMappedPlace (pc);
    auto                              hasIt = [place] (const PascalLoadedSegment::Assembly & each) { return place >= PascalAddress::GetPlace (each.first) && place < PascalAddress::GetPlace (each.end); };



    if (m_machine.Update (false))
    {
        PascalSegmentTable::Read (m_machine, segments);
    }

    for (const PascalLoadedSegment & segment : segments)
    {
        isIn = isIn || std::ranges::any_of (segment.assembly, hasIt);
    }

    return isIn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::PollError
//
//  Every execution error goes to one routine, with its number in A. IPC is the
//  failing instruction's, since an instruction's handler moves it only at the end.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::PollError (const IDebugExpressionContext & context)
{
    PascalConditionContext  pascalContext (*this, context);
    int                     hitId    = -1;
    Word                    number   = 0;
    Byte                    opcode   = 0;
    bool                    isThere  = m_machine.GetMemory().TryPeekMapped (m_machine.GetInterpreter().error, opcode) && opcode == m_machine.GetInterpreter().GetErrorOpcode() && context.TryGetRegister ("A", number);
    auto                    isMatch  = [number] (const Breakpoint & entry)
    {
        return entry.kind == BreakpointKind::PascalError && entry.pascalSpec.has_value() && entry.pascalSpec->error.value_or (number) == number;
    };



    if (!isThere)
    {
        return false;
    }

    if (m_isReplay)
    {
        return !m_step.has_value() && m_table.IsInterpreterStop (isMatch, pascalContext);
    }

    if (!m_table.TryMatchInterpreter (isMatch, pascalContext, hitId))
    {
        return false;
    }

    m_stop = PascalStop { .reason = StopReason::Breakpoint, .breakpointId = hitId, .error = number };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::NoteLoad
//
//  The interpreter reads a segment from the disk at a call to it when no
//  other call is active, or at the program's request. The segment can go
//  where another one was, so every hash is computed again.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::NoteLoad (PCodeAddress ipc)
{
    const PascalInterpreterInfo  & info      = m_machine.GetInterpreter();
    const IPascalMemory          & memory    = m_machine.GetMemory();
    Byte                           opcode    = 0;
    Byte                           operand   = 0;
    Word                           calls     = 0;
    bool                           isLoading = false;



    if (!memory.TryPeekCode (ipc, opcode) || (opcode != (Byte) PCodeOp::Cxp && opcode != (Byte) PCodeOp::Csp))
    {
        return;
    }

    memory.TryPeekCode (ipc + 1, operand);

    if (opcode == (Byte) PCodeOp::Csp)
    {
        isLoading = operand == (Byte) PCodeStandard::LoadSegment;
    }
    else
    {
        memory.TryPeekSystemWord ((Word) (info.segmentCounts + operand * 2), calls);
        isLoading = calls == 0;
    }

    if (isLoading)
    {
        m_segments.clear();
        m_isLoading = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsInAssembly
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsInAssembly()
{
    return IsInAssembly (m_machine.GetMemory().GetPc());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::IsLeavingAssembly
//
//  Whether the 6502's next instruction ends an assembly procedure: an RTS to an
//  address outside it, or a JMP there.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::IsLeavingAssembly()
{
    constexpr Byte         kRts         = 0x60;
    constexpr Byte         kJmpAbsolute = 0x4C;
    constexpr Byte         kJmpIndirect = 0x6C;
    constexpr Word         kStack       = 0x0100;
    const IPascalMemory  & memory       = m_machine.GetMemory();
    Word                   pc           = memory.GetPc();
    Word                   to           = 0;
    Byte                   opcode       = 0;
    bool                   isRead       = IsInAssembly (pc) && memory.TryPeekMapped (pc, opcode);



    if (isRead && opcode == kRts)
    {
        isRead = memory.TryPeekSystemWord ((Word) (kStack + (Byte) (memory.GetStackPointer() + 1)), to);
        to++;
    }
    else if (isRead && (opcode == kJmpAbsolute || opcode == kJmpIndirect))
    {
        isRead = memory.TryPeekMappedWord ((Word) (pc + 1), to) && (opcode == kJmpAbsolute || memory.TryPeekMappedWord (to, to));
    }
    else
    {
        isRead = false;
    }

    return isRead && !IsInAssembly (to);
}
