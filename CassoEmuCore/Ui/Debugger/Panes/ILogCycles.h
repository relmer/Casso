#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ILogCycles
//
//  A log whose list follows a zoom of its graph: it scrolls to the cycles the
//  graph covers, and the rows in them are marked apart from the selection.
//
////////////////////////////////////////////////////////////////////////////////

class ILogCycles
{
public:
    using Range = std::pair<uint64_t, uint64_t>;    // the first cycle, and the one after the last

    virtual ~ILogCycles() = default;

    //  The rows with an entry in the range have the list's row mark in `argb`.
    //  No row does with no range.
    virtual void  SetMarkedCycles (std::optional<Range> cycles, uint32_t argb) = 0;

    //  Scrolls to the first row with an entry in the range, with the rows just
    //  before it above, or with none, to the row after it.
    virtual void  ShowCycles      (Range cycles) = 0;
};
