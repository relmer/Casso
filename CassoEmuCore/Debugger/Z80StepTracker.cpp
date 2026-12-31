#include "Pch.h"

#include "Debugger/Z80StepTracker.h"

#include "Debugger/DebugMemoryView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::Begin
//
////////////////////////////////////////////////////////////////////////////////

void Z80StepTracker::Begin (const RunRequest & request, bool isOthersTurn)
{
    m_request      = request;
    m_startKind    = Z80FlowKind::Plain;
    m_lastKind     = Z80FlowKind::Plain;
    m_instructions = 0;
    m_isOthersTurn = isOthersTurn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::IsComplete
//
////////////////////////////////////////////////////////////////////////////////

bool Z80StepTracker::IsComplete (Word pc, Word sp) const
{
    bool  isComplete  = false;
    bool  hasLeftSkip = m_request.hasSkip && (pc < m_request.skipFirst || pc > m_request.skipLast);



    if (m_instructions == 0 && !m_isOthersTurn)
    {
        return false;
    }

    switch (m_request.kind)
    {
    case RunKind::RunTo:
        isComplete = (m_request.hasUntilPc && pc == m_request.untilPc) || hasLeftSkip;
        break;

    case RunKind::Go:
        isComplete = hasLeftSkip;
        break;

    case RunKind::StepInto:
    case RunKind::Trace:
        isComplete = m_instructions >= m_request.count;
        break;

    case RunKind::StepOver:
        isComplete = IsStepOverDone (pc, sp);
        break;

    case RunKind::StepOut:
        isComplete = HasReturned (sp) && GetDistance (m_startSp, sp) > 0;
        break;

    default:
        break;
    }

    return isComplete;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::OnInstruction
//
////////////////////////////////////////////////////////////////////////////////

void Z80StepTracker::OnInstruction (Word pc, Word sp)
{
    Word  length = 0;



    if (m_request.kind == RunKind::StepOver || m_request.kind == RunKind::StepOut)
    {
        m_lastKind = ReadKind (pc, length);
    }

    if (m_instructions == 0)
    {
        m_startKind = m_lastKind;
        m_startPc   = pc;
        m_startSp   = sp;
        m_returnPc  = (Word) (pc + length);
    }
    else if (m_instructions == 1)
    {
        m_callTarget = pc;
    }

    m_lastSp = sp;
    ++m_instructions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::IsStepOverDone
//
//  A repeating block instruction runs until its count is out. A conditional
//  call that isn't taken is one instruction.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80StepTracker::IsStepOverDone (Word pc, Word sp) const
{
    bool  isCall   = m_startKind == Z80FlowKind::Call || m_startKind == Z80FlowKind::ConditionalCall || m_startKind == Z80FlowKind::Restart;
    bool  isCalled = isCall && (m_instructions > 1 || GetDistance (sp, m_startSp) == kReturnAddressBytes);



    if (m_startKind == Z80FlowKind::RepeatingBlock)
    {
        return pc != m_startPc;
    }

    return !isCalled || IsCallOver (pc, sp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::HasReturned
//
//  Whether the last instruction was a return, and one that was taken.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80StepTracker::HasReturned (Word sp) const
{
    bool  isReturn = m_lastKind == Z80FlowKind::Return || m_lastKind == Z80FlowKind::ConditionalReturn;



    return isReturn && GetDistance (m_lastSp, sp) == kReturnAddressBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::IsCallOver
//
////////////////////////////////////////////////////////////////////////////////

bool Z80StepTracker::IsCallOver (Word pc, Word sp) const
{
    bool  isJump      = m_lastKind == Z80FlowKind::Jump || m_lastKind == Z80FlowKind::ConditionalJump;
    bool  isDiscarded = HasReturned (sp) && m_lastSp == m_startSp;



    return isDiscarded || ((isJump || HasReturned (sp)) && sp == m_startSp && IsBackInCaller (pc));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::IsBackInCaller
//
////////////////////////////////////////////////////////////////////////////////

bool Z80StepTracker::IsBackInCaller (Word pc) const
{
    int  last = m_returnPc + kMaxInlineBytes;



    if (m_callTarget > m_returnPc)
    {
        last = std::min (last, (int) m_callTarget - 1);
    }

    return pc >= m_returnPc && (int) pc <= last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker::ReadKind
//
////////////////////////////////////////////////////////////////////////////////

Z80FlowKind Z80StepTracker::ReadKind (Word pc, Word & outLength) const
{
    std::array<Byte, Z80Disassembler::kMaxInstructionBytes>  bytes = {};



    for (size_t i = 0; i < bytes.size(); i++)
    {
        m_view.TryPeekZ80 ((Word) (pc + i), bytes[i]);
    }

    outLength = (Word) Z80Disassembler::GetLength (bytes);
    return Z80Disassembler::GetKind (bytes);
}
