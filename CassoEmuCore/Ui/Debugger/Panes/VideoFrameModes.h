#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/LogLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameModes
//
//  The display modes over one video frame, from the video log's rows: a span of
//  the frame's cycles for each mode, in order and with no gap between them.
//
////////////////////////////////////////////////////////////////////////////////

class VideoFrameModes
{
public:
    using Rows = std::vector<IoLogRow>;

    struct Span
    {
        uint32_t               first    = 0;    // cycles into the frame, [first, last)
        uint32_t               last     = 0;
        uint16_t               modeBits = 0;
        std::optional<size_t>  change;          // the row that turned the mode on, when the log has it

        bool  operator== (const Span &) const = default;
    };

    //  The spans of the frame that has the row at `index`; none without a
    //  video row there. Rows from the machine's position `before` on are not
    //  used.
    static std::vector<Span>  Build     (const Rows & rows, size_t index, uint64_t before);

    //  The spans of the frame that has a cycle, with a row in it or not, and the
    //  cycle the frame starts at. None with no video row in the log.
    static std::vector<Span>  BuildAt   (const Rows & rows, uint64_t cycle, uint64_t before, uint64_t & outStart);

    //  The row before `end` that turned on the mode there, or none.
    static std::optional<size_t>  FindChange (const Rows & rows, size_t end);

    //  The span with a cycle of the frame, or null.
    static const Span *       Find      (const std::vector<Span> & spans, uint32_t cycleInFrame);

    static bool               IsVideo   (const IoLogRow & row) { return LogLanes::IsEntry (row, IoLogKind::Video); }
    static uint64_t           GetStart  (const IoEvent & event) { return event.cycle - event.cycleInFrame; }
    static uint16_t           GetBefore (const IoEvent & event) { return LogLanes::GetBefore (event); }
};
