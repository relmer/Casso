#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSkip
//
//  The routines whose instructions a trace is saved or listed without: every
//  one a JSR calls, or the ones a JSR calls at an address in a range.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceSkip
{
    struct Range
    {
        Word  first = 0;
        Word  last  = 0;

        bool  operator== (const Range & other) const = default;
    };

    bool                areCallsSkipped = false;
    std::vector<Range>  routines;

    bool  operator== (const TraceSkip & other) const = default;

    bool  IsEmpty() const { return !areCallsSkipped && routines.empty(); }

    //  HISTORY SAVE SKIP's word for it.
    std::string  FormatWord() const
    {
        std::string  text;



        for (const Range & range : routines)
        {
            text += text.empty() ? "" : ",";
            text += (range.first == range.last) ? std::format ("${:04X}", range.first) : std::format ("${:04X}.${:04X}", range.first, range.last);
        }

        return areCallsSkipped ? "CALLS" : text;
    }

    bool  IsRoutineSkipped (Word address) const
    {
        return areCallsSkipped || std::ranges::any_of (routines, [address] (const Range & range) { return address >= range.first && address <= range.last; });
    }
};
