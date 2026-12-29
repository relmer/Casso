#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ILogHexRows
//
//  The rows of an event log whose bytes a LogHexPart displays.
//
////////////////////////////////////////////////////////////////////////////////

class ILogHexRows
{
public:
    using Bytes = std::shared_ptr<const std::vector<Byte>>;

    //  Differs once the rows or their order in the list may have changed.
    struct Stamp
    {
        size_t    buildCount  = 0;
        size_t    rowCount    = 0;
        uint64_t  shownBefore = 0;

        bool  operator== (const Stamp &) const = default;
    };

    virtual ~ILogHexRows() = default;

    virtual Stamp  GetHexStamp    () const = 0;

    //  The bytes of a row in the list's order, and those of the newest row
    //  that has any; null for none.
    virtual Bytes  GetHexBytes    (int viewRow) const = 0;
    virtual Bytes  GetNewestBytes () const = 0;

    //  The bytes of each entry a row of the list has.
    virtual std::vector<Bytes>  GetHexParts (int viewRow) const { return { GetHexBytes (viewRow) }; }
};
