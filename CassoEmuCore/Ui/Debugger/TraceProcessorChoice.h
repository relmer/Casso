#pragma once

#include "Pch.h"

#include "Debugger/DebugProcessor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceProcessorChoice
//
//  The choices of whose instructions a trace has, on a machine with a Z80: both
//  processors', the 6502's, and the Z80's, in the order of the lists they are in.
//
////////////////////////////////////////////////////////////////////////////////

class TraceProcessorChoice
{
public:
    //  None for both.
    using Choice = std::optional<DebugProcessor>;

    static constexpr size_t  kCount = 3;

    static Choice                     GetChoice (size_t index);
    static size_t                     GetIndex  (Choice choice);

    //  name6502 is "6502" or "65C02", the machine's.
    static std::vector<std::wstring>  GetLabels (const std::string & name6502);

    //  The word in the saved settings, empty for both. Any other word is both.
    static std::string                Format    (Choice choice);
    static Choice                     Parse     (const std::string & text);
};
