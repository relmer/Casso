#include "Pch.h"

#include "Debugger/TraceEntryFilter.h"

#include "Debugger/ConditionContext.h"
#include "Debugger/TraceRecordContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::TraceEntryFilter
//
////////////////////////////////////////////////////////////////////////////////

TraceEntryFilter::TraceEntryFilter (const TraceSkip & skip) :
    m_skip (skip)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::TraceEntryFilter
//
////////////////////////////////////////////////////////////////////////////////

TraceEntryFilter::TraceEntryFilter (const TraceSkip & skip, const Expression & condition, const IDebugExpressionContext & symbols) :
    m_skip      (skip),
    m_condition (condition.IsEmpty() ? nullptr : &condition),
    m_symbols   (&symbols)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::Filter
//
////////////////////////////////////////////////////////////////////////////////

void TraceEntryFilter::Filter (std::vector<TraceRecord> & entries)
{
    if (m_skip.IsEmpty() && m_condition == nullptr)
    {
        return;
    }

    std::erase_if (entries, [this] (const TraceRecord & record) { return !IsPassed (record); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::IsPassed
//
////////////////////////////////////////////////////////////////////////////////

bool TraceEntryFilter::IsPassed (const TraceRecord & record)
{
    bool  isOther = record.isAvailable && m_skip.processor.has_value() && record.processor != *m_skip.processor;



    return !isOther && !IsSkipped (record) && (m_condition == nullptr || (record.isAvailable && IsConditionMet (record)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::IsConditionMet
//
////////////////////////////////////////////////////////////////////////////////

bool TraceEntryFilter::IsConditionMet (const TraceRecord & record) const
{
    TraceRecordContext      context (record, *m_symbols);
    std::optional<int32_t>  value;



    return ConditionContext::IsMet (*m_condition, context, std::nullopt, std::nullopt, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::IsSkipped
//
////////////////////////////////////////////////////////////////////////////////

bool TraceEntryFilter::IsSkipped (const TraceRecord & record)
{
    bool  isInstruction = record.isAvailable && record.dispatch == TraceInterrupt::None;
    Word  target        = (Word) (record.op1 | (record.op2 << 8));
    bool  isSkipped     = false;



    if (record.isAvailable && record.processor == DebugProcessor::Z80)
    {
        return false;
    }

    m_isInRoutine = m_isInRoutine && record.isAvailable && !HasReturned (record);
    isSkipped     = m_isInRoutine;

    if (!isSkipped && isInstruction && record.opcode == s_kOpcodeJsr && m_skip.IsRoutineSkipped (target))
    {
        m_isInRoutine   = true;
        m_callerSp      = record.sp;
        m_returnAddress = (Word) (record.pc + s_kJsrLength);
    }

    m_previousOpcode = isInstruction ? record.opcode : (Byte) 0;

    return isSkipped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter::HasReturned
//
//  With the stack pointer back at the JSR's, the routine has taken its return
//  address off the stack. It can be reading the data after its JSR through
//  that address, so it ends only at the return address or once it jumps.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceEntryFilter::HasReturned (const TraceRecord & record) const
{
    bool  hasJumped = m_previousOpcode == s_kOpcodeRts         ||
                      m_previousOpcode == s_kOpcodeJmp         ||
                      m_previousOpcode == s_kOpcodeJmpIndirect ||
                      m_previousOpcode == s_kOpcodeJmpIndirectX;



    return record.sp > m_callerSp || (record.sp == m_callerSp && (record.pc == m_returnAddress || hasJumped));
}
