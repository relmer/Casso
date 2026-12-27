#include "Pch.h"

#include "Debugger/TraceWrites.h"

#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites::IsWriteTo
//
//  The stack pointer in an entry is the one before its instruction, so an
//  interrupt's pushes are above it.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceWrites::IsWriteTo (const TraceRecord & record, Word address)
{
    if (!record.isAvailable)
    {
        return false;
    }

    if (record.hasAccess && record.accessIsWrite && record.accessAddress == address)
    {
        return true;
    }

    return (record.opcode == kJsr && IsPushedTo (address, record.sp, kJsrPushes)) ||
           (record.opcode == kBrk && record.dispatch == TraceInterrupt::None && IsPushedTo (address, record.sp, kInterruptBytes)) ||
           (record.interrupt != TraceInterrupt::None && IsPushedTo (address, (Byte) (record.sp + kInterruptBytes), kInterruptBytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites::IsPushedTo
//
////////////////////////////////////////////////////////////////////////////////

bool TraceWrites::IsPushedTo (Word address, Byte sp, Byte count)
{
    static constexpr Byte  kStackPage = 0x01;



    return (address >> 8) == kStackPage && (Byte) (sp - (Byte) address) < count;
}





