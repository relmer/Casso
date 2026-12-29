#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes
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

    //  The rows [from, to) for the cycles [first, last): from the last entry at
    //  or before `first`, or with none there the first one after it, to the
    //  entry at or after `last`. Rows between that aren't entries, such as a
    //  reset's, are in it. With no entry in the log, both are its row count.
    //  Rows from the machine's position `before` on aren't used.
    static std::pair<size_t, size_t>  FindEntries   (const Rows & rows, IoLogKind log, uint64_t before, uint64_t first, uint64_t last);

    //  The first entry from row `from` on, or `end` with none before it.
    static size_t                     FindNextEntry (const Rows & rows, IoLogKind log, size_t from, size_t end);

    //  The rows before the machine's position.
    static size_t                     GetEnd        (const Rows & rows, uint64_t before);

    //  The cycle of a row that isn't an entry, where what the entries before it
    //  set can have changed: no earlier than `previous`, the last entry's.
    static uint64_t                   GetBreakCycle (const IoLogRow & row, uint64_t previous) { return std::max (row.event.cycle, previous); }

    //  A lane for each switch, from entries with the bits after a change in
    //  their length, and those the change turned on and off.
    static void                       BuildSwitches (const Rows & rows, IoLogKind log, std::span<const Switch> switches, uint64_t before,
                                                     uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

    //  The times of entries across the cycles [first, last), and the power
    //  cycles in them.
    static CommTimeScale              GetTimes      (const Rows & rows, IoLogKind log, uint64_t before, uint64_t first, uint64_t last);

    //  The rows in each of `count` equal parts of the cycles [first, last). One
    //  that isn't an entry is with the entry before it.
    static std::vector<size_t>        CountParts    (const Rows & rows, IoLogKind log, uint64_t before, uint64_t first, uint64_t last, size_t count);

    //  The bits before an entry's change.
    static uint16_t                   GetBefore     (const IoEvent & event) { return (uint16_t) ((event.length & ~event.turnedOn) | event.turnedOff); }

private:
    static size_t                     FindFrom      (const Rows & rows, IoLogKind log, size_t end, uint64_t cycle);
};
