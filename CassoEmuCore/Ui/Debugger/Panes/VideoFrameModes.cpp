#include "Pch.h"

#include "Ui/Debugger/Panes/VideoFrameModes.h"

#include "Machines/Apple2/Common/VideoTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameModes::IsVideo
//
////////////////////////////////////////////////////////////////////////////////

bool VideoFrameModes::IsVideo (const IoLogRow & row)
{
    return row.kind == DebugLogRowKind::Event && IoEventLog::GetLog (row.event.kind) == IoLogKind::Video;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameModes::Build
//
//  The mode at the frame's start is the one before its first row.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<VideoFrameModes::Span> VideoFrameModes::Build (const Rows & rows, size_t index, uint64_t before)
{
    std::vector<Span>  spans;
    uint64_t           start = 0;
    size_t             from  = index;
    Span               span;



    if (index >= rows.size() || !IsVideo (rows[index]) || rows[index].position >= before)
    {
        return spans;
    }

    start = GetStart (rows[index].event);

    while (from > 0 && IsVideo (rows[from - 1]) && GetStart (rows[from - 1].event) == start)
    {
        from--;
    }

    span.modeBits = GetBefore (rows[from].event);

    for (size_t i = from; i < rows.size() && IsVideo (rows[i]) && rows[i].position < before && GetStart (rows[i].event) == start; i++)
    {
        const IoEvent  & event = rows[i].event;

        if (event.length == span.modeBits)
        {
            continue;
        }

        span.last = event.cycleInFrame;

        if (span.last > span.first)
        {
            spans.push_back (span);
        }

        span.first    = event.cycleInFrame;
        span.modeBits = event.length;
    }

    span.last = VideoTiming::kCyclesPerFrame;

    if (span.last > span.first)
    {
        spans.push_back (span);
    }

    return spans;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameModes::Find
//
////////////////////////////////////////////////////////////////////////////////

const VideoFrameModes::Span * VideoFrameModes::Find (const std::vector<Span> & spans, uint32_t cycleInFrame)
{
    std::vector<Span>::const_iterator  found = std::ranges::find_if (spans, [cycleInFrame] (const Span & span) { return cycleInFrame >= span.first && cycleInFrame < span.last; });



    return (found != spans.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameModes::BuildAt
//
//  A frame with no row has one mode, the one after the last row before it, or
//  before the log's first row, the one before that.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<VideoFrameModes::Span> VideoFrameModes::BuildAt (const Rows & rows, uint64_t cycle, uint64_t before, uint64_t & outStart)
{
    constexpr uint64_t     kFrame = VideoTiming::kCyclesPerFrame;
    std::optional<size_t>  last;
    std::optional<size_t>  next;
    uint64_t               start  = 0;



    for (size_t i = rows.size(); i > 0; i--)
    {
        if (!IsVideo (rows[i - 1]) || rows[i - 1].position >= before)
        {
            continue;
        }

        if (rows[i - 1].event.cycle <= cycle)
        {
            last = i - 1;
            break;
        }

        next = i - 1;
    }

    if (!last.has_value() && !next.has_value())
    {
        return {};
    }

    start    = GetStart (rows[last.has_value() ? *last : *next].event);
    outStart = (cycle >= start) ? start + (cycle - start) / kFrame * kFrame : start - std::min (start, (start - cycle + kFrame - 1) / kFrame * kFrame);

    if (last.has_value() && outStart == start)
    {
        return Build (rows, *last, before);
    }

    if (next.has_value() && outStart == GetStart (rows[*next].event))
    {
        return Build (rows, *next, before);
    }

    return { Span { 0, (uint32_t) kFrame, last.has_value() ? rows[*last].event.length : GetBefore (rows[*next].event) } };
}
