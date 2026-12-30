#include "Pch.h"

#include "Debugger/Pascal/PascalStopMonitor.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalSegmentTable.h"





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

    for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
    {
        pages[row.info.fetch       >> 8] = true;
        pages[row.info.secondFetch >> 8] = pages[row.info.secondFetch >> 8] || row.info.secondFetch != 0;
    }

    if (m_machine.HasInterpreter())
    {
        const PascalInterpreterInfo & info = m_machine.GetInterpreter();



        pages[info.fetch       >> 8] = true;
        pages[info.secondFetch >> 8] = pages[info.secondFetch >> 8] || info.secondFetch != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::Rebase
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::Rebase()
{
    m_hashes.clear();
    m_machine.Update (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::TryBeginStep
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::TryBeginStep (PascalStepKind kind, uint32_t count, std::string & outError)
{
    PascalRegisters  registers;



    if (!m_machine.Update (true) || !m_machine.TryGetRegisters (registers))
    {
        outError = "No Apple Pascal interpreter is in memory.";
        return false;
    }

    m_hashes.clear();
    m_step = Step { kind, (std::max) (count, 1u), registers.mp };

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::SetReplayStep
//
////////////////////////////////////////////////////////////////////////////////

void PascalStopMonitor::SetReplayStep (std::optional<PascalStepKind> kind, Word mp)
{
    m_step = kind.has_value() ? std::optional<Step> (Step { *kind, 1, mp }) : std::nullopt;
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
////////////////////////////////////////////////////////////////////////////////

bool PascalStopMonitor::Poll (Word pc, const IDebugExpressionContext & context)
{
    bool  isFetch = m_machine.HasInterpreter() && (pc == m_machine.GetInterpreter().fetch || pc == m_machine.GetInterpreter().secondFetch);



    if (!isFetch && !IsFetchOfAnother (pc))
    {
        return false;
    }

    if (!IsArmed())
    {
        return false;
    }

    if (!isFetch)
    {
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
    bool             isStepDone = m_step.has_value() && IsStepDone (registers.mp);
    auto             isMatch    = [&] (const Breakpoint & entry) { return hasPlace && IsAt (entry, location, registers.seg); };



    NoteLoad (registers.ipc);

    if (m_isReplay)
    {
        return isStepDone || (!m_step.has_value() && m_table.IsInterpreterStop (isMatch, context));
    }

    if (m_table.TryMatchInterpreter (isMatch, context, hitId))
    {
        m_stop = PascalStop { StopReason::Breakpoint, hitId };
        return true;
    }

    if (isStepDone)
    {
        m_stop = PascalStop { StopReason::PascalStep, std::nullopt };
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

bool PascalStopMonitor::IsAt (const Breakpoint & entry, const PascalLocation & location, Word seg)
{
    if (!entry.pascalSpec.has_value() || !entry.pascalSpec->hasPosition)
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

bool PascalStopMonitor::IsStepDone (Word mp)
{
    bool  isEnd = m_step->kind == PascalStepKind::Into ||
                  (m_step->kind == PascalStepKind::Over && mp >= m_step->mp) ||
                  (m_step->kind == PascalStepKind::Out  && mp >  m_step->mp);



    if (isEnd && m_step->count > 1)
    {
        m_step->count--;
        m_step->mp = mp;
        isEnd      = false;
    }

    return isEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor::GetHash
//
////////////////////////////////////////////////////////////////////////////////

const std::string & PascalStopMonitor::GetHash (Word last)
{
    auto  [found, isNew] = m_hashes.try_emplace (last);



    if (isNew)
    {
        PascalLoadedSegment  segment;



        if (PascalSegmentTable::TryRead (m_machine, last, segment))
        {
            found->second = segment.code.hash;
        }
    }

    return found->second;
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

void PascalStopMonitor::NoteLoad (Word ipc)
{
    const PascalInterpreterInfo  & info      = m_machine.GetInterpreter();
    const IPascalMemory          & memory    = m_machine.GetMemory();
    Byte                           opcode    = 0;
    Byte                           operand   = 0;
    Word                           calls     = 0;
    bool                           isLoading = false;



    if (m_hashes.empty() || !memory.TryPeekCode (ipc, opcode) || (opcode != (Byte) PCodeOp::Cxp && opcode != (Byte) PCodeOp::Csp))
    {
        return;
    }

    memory.TryPeekCode ((Word) (ipc + 1), operand);

    if (opcode == (Byte) PCodeOp::Csp)
    {
        isLoading = operand == (Byte) PCodeStandard::LoadSegment;
    }
    else
    {
        memory.TryPeekDataWord ((Word) (info.segmentCounts + operand * 2), calls);
        isLoading = calls == 0;
    }

    if (isLoading)
    {
        m_hashes.clear();
    }
}
