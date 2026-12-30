#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalPosition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineRange
//
//  A run of a procedure's code that one source line made: from its position up to
//  end, both offsets in the procedure. isStart is false for code a step by line
//  does not stop at, as the jump that ends a loop.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalLineRange
{
    PascalPosition  first;
    int             end     = 0;
    int             line    = 0;
    bool            isStart = false;

    bool  operator== (const PascalLineRange & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap
//
//  The lines of one source, a listing or decompiled text, and the p-code each
//  made. A Pascal segment moves in memory, so a line has a PascalPosition and
//  not an address.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSourceMap
{
public:
    void                                     Set           (std::vector<PascalLineRange> ranges);
    const std::vector<PascalLineRange>     & GetRanges     () const { return m_ranges; }
    bool                                     IsEmpty       () const { return m_ranges.empty(); }

    //  The range with the position, or null.
    const PascalLineRange                  * Find          (const PascalPosition & position) const;

    //  Whether a step by line can stop at the position.
    bool                                     IsLineStart   (const PascalPosition & position) const;

    //  The first code of a line, or of the next line that has code. Absent
    //  after the last.
    std::optional<PascalLineRange>           FindLine      (int line) const;
    bool                                     HasCode       (int line) const;

    //  Whether any line has code of the procedure.
    bool                                     HasProcedure  (const PascalPosition & position) const;

private:
    //  In order of segment, procedure and offset.
    std::vector<PascalLineRange>  m_ranges;
    std::map<int, size_t>         m_starts;     // the first range of a line that has a start, by the line
};
