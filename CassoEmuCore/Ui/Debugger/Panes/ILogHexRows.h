#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogBlock.h"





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

    //  An entry's bytes, and what each block or sector of them is on its disk,
    //  if known. With one block, all of the bytes are it.
    struct Part
    {
        Bytes                  bytes;
        std::vector<LogBlock>  blocks;

        bool  operator== (const Part &) const = default;
    };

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

    //  Those of each entry a row of the list has, by its place in the list,
    //  and those of the newest row with any, whose bytes are null for none.
    virtual std::vector<Part>  GetHexParts   (int viewRow) const = 0;
    virtual Part               GetNewestPart () const = 0;

    //  Whether a row of the list is under the open row at groupRow, whose bytes
    //  include that row's.
    virtual bool               IsUnderRow    (int viewRow, int groupRow) const = 0;
};
