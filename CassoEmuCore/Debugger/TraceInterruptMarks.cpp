#include "Pch.h"

#include "Debugger/TraceInterruptMarks.h"

#include "Core/TextEncoding.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceInterruptMarks::GetText
//
//  BRK and RTI are read from the opcode, since the trace tags only the
//  interrupts that come from outside the program.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceInterruptMarks::GetText (const TraceRecord & record)
{
    std::string  text;



    if (!record.isAvailable)
    {
        return text;
    }

    switch (record.interrupt)
    {
    case TraceInterrupt::Irq:  text = "[IRQ]"; break;
    case TraceInterrupt::Nmi:  text = "[NMI]"; break;
    case TraceInterrupt::None:                 break;
    }

    if (record.dispatch == TraceInterrupt::None && (record.opcode == kBrk || record.opcode == kRti))
    {
        text += text.empty() ? "" : " ";
        text += (record.opcode == kBrk) ? "[BRK]" : "[RTI]";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceInterruptMarks::Append
//
////////////////////////////////////////////////////////////////////////////////

void TraceInterruptMarks::Append (std::string & text, const TraceRecord & record)
{
    std::string  marks = GetText (record);



    if (!marks.empty())
    {
        text += text.empty() ? "" : "  ";
        text += marks;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceInterruptMarks::Append
//
////////////////////////////////////////////////////////////////////////////////

void TraceInterruptMarks::Append (std::wstring & text, const TraceRecord & record)
{
    std::string  marks = GetText (record);



    if (!marks.empty())
    {
        text += text.empty() ? L"" : L"  ";
        text += TextEncoding::NarrowToWide (marks);
    }
}





