#pragma once

#include "Pch.h"

#include "Debugger/DebugProcessor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSkip
//
//  The instructions a trace is saved or listed without: the ones of the other
//  processor, when it has only one processor's, and the ones of the routines
//  skipped. Those are every one a JSR calls, or the ones a JSR calls at an
//  address in a range.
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

    bool                           areCallsSkipped = false;
    std::vector<Range>             routines;
    std::optional<DebugProcessor>  processor;                 // none for both

    bool  operator== (const TraceSkip & other) const = default;

    bool  HasRoutines () const { return areCallsSkipped || !routines.empty(); }
    bool  IsEmpty     () const { return !HasRoutines() && !processor.has_value(); }

    //  HISTORY SAVE SKIP's word for the routines.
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
