#pragma once

#include "Pch.h"

#include "Debugger/Reply.h"
#include "Debugger/TraceSkip.h"

class IDebugExpressionContext;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceEntryFilter
//
//  Drops trace entries, in three steps: the instructions of the processor not
//  chosen in a TraceSkip, the ones of the routines in it, and then the entries
//  for which a condition isn't met. The entries
//  go through it oldest first, in as many calls as the caller likes, since a
//  skipped routine can run on from one chunk into the next.
//
//  A skipped routine starts after its JSR, which isn't dropped, and ends at
//  the first entry past its return: the stack pointer is above the JSR's, or
//  equal to it at the return address or straight after an RTS or a JMP. So
//  a routine that drops its return address, jumps out, sets the stack
//  pointer, or returns past data after its JSR ends too, and an interrupt
//  taken inside a skipped routine is skipped with it. The routines are the
//  6502's, so a Z80 instruction that ran inside one isn't skipped.
//
////////////////////////////////////////////////////////////////////////////////

class TraceEntryFilter
{
public:
    explicit TraceEntryFilter (const TraceSkip & skip);
             TraceEntryFilter (const TraceSkip & skip, const Expression & condition, const IDebugExpressionContext & symbols);

    //  Drops the skipped entries and the ones without the condition.
    void  Filter   (std::vector<TraceRecord> & entries);

    //  Whether the next entry passes the filter. An entry history couldn't
    //  rebuild passes when there is no condition, and ends a skipped routine,
    //  since what ran there is unknown.
    bool  IsPassed (const TraceRecord & record);

private:
    bool  IsSkipped   (const TraceRecord & record);
    bool  HasReturned (const TraceRecord & record) const;

    static constexpr Byte  s_kOpcodeJsr              = 0x20;
    static constexpr Byte  s_kOpcodeRts              = 0x60;
    static constexpr Byte  s_kOpcodeJmp              = 0x4C;
    static constexpr Byte  s_kOpcodeJmpIndirect      = 0x6C;
    static constexpr Byte  s_kOpcodeJmpIndirectX     = 0x7C;
    static constexpr Word  s_kJsrLength              = 3;

    bool  IsConditionMet (const TraceRecord & record) const;

    const TraceSkip                & m_skip;
    const Expression               * m_condition      = nullptr;   // null for none
    const IDebugExpressionContext  * m_symbols        = nullptr;

    bool                             m_isInRoutine    = false;
    Byte                             m_callerSp       = 0;
    Word                             m_returnAddress  = 0;
    Byte                             m_previousOpcode = 0;
};
