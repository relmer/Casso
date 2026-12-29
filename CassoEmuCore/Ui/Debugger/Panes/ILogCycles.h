#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ILogCycles
//
//  A log whose list follows the region selected on its graph: it scrolls to the
//  region, and the rows in it are marked apart from the selection.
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

    //  Scrolls the first row with an entry in the range to the top, or with
    //  none, the row after it.
    virtual void  ShowCycles      (Range cycles) = 0;

    //  A number that is different after its rows change.
    virtual uint64_t                 GetRevision   () const = 0;

    //  The cycle of the oldest row, 0 when the log has no older one, or none
    //  without rows; and a request for older rows, back to a cycle.
    virtual std::optional<uint64_t>  GetFirstCycle () const = 0;
    virtual void                     RequestFrom   (uint64_t cycle) = 0;
};
