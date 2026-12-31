#pragma once

#include "Pch.h"

struct TraceRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceInterruptMarks
//
//  The marks at the end of a trace row for an interrupt: [IRQ] or [NMI] on
//  the first instruction of a hardware interrupt's handler, [BRK] on a BRK
//  and [RTI] on an RTI, so each [RTI] can be paired with the mark the
//  handler was entered at. A handler that is only an RTI has two.
//
////////////////////////////////////////////////////////////////////////////////

class TraceInterruptMarks
{
public:
    //  The marks, one space between them; empty for most instructions.
    static std::string  GetText (const TraceRecord & record);

    //  Adds the marks to a row's text, after two spaces when it has any.
    static void  Append (std::string  & text, const TraceRecord & record);
    static void  Append (std::wstring & text, const TraceRecord & record);

private:
    static constexpr Byte  kBrk = 0x00;
    static constexpr Byte  kRti = 0x40;
};
