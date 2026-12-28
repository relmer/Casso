#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes
//
//
//  The lanes of a log's graph over a span of cycles, from the log's rows.
//
////////////////////////////////////////////////////////////////////////////////

class LogLanes
{
public:
    using Rows = std::vector<IoLogRow>;

    //  A switch's lane, and its bit in the entries.
    struct Switch
    {
        const wchar_t  * name = L"";
        uint16_t         bit  = 0;
    };

    //  Whether a row is an entry of the log.
    static bool                       IsEntry       (const IoLogRow & row, IoLogKind log);

    //  The entries [from, to) for the cycles [first, last): from the anchor
    //  row, back to the entry at or before `first` and forward to `last`. A
    //  stretch with no entries, a reset or a power cycle ends the search
    //  either way. Rows from the machine's position `before` on aren't used.
    static std::pair<size_t, size_t>  FindEntries   (const Rows & rows, IoLogKind log, size_t anchor, uint64_t before, uint64_t first, uint64_t last);

    //  A lane for each switch, from entries with the bits after a change in
    //  their length, and those the change turned on and off.
    static void                       BuildSwitches (const Rows & rows, IoLogKind log, std::span<const Switch> switches, size_t anchor, uint64_t before,
                                                     uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

    //  The bits before an entry's change.
    static uint16_t                   GetBefore     (const IoEvent & event) { return (uint16_t) ((event.length & ~event.turnedOn) | event.turnedOff); }
};
