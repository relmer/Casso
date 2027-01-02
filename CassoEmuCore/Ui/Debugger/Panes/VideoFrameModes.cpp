#include "Pch.h"

#include "Ui/Debugger/Panes/VideoFrameModes.h"

#include "Machines/Apple2/Common/VideoTiming.h"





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
    span.change   = FindChange (rows, from);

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
        span.change   = i;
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
//  VideoFrameModes::FindChange
//
//  Rows that changed no mode, such as a read of the vertical blanking, are
//  passed over. The search ends after kMaxRows, since the pointer's every
//  move makes one.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> VideoFrameModes::FindChange (const Rows & rows, size_t end)
{
    constexpr size_t  kMaxRows = 4096;
    size_t            first    = end - std::min (end, kMaxRows);



    for (size_t i = end; i > first; i--)
    {
        const IoLogRow  & row = rows[i - 1];

        if (IsVideo (row) && row.event.length != GetBefore (row.event))
        {
            return i - 1;
        }
    }

    return std::nullopt;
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
    size_t                 end    = LogLanes::GetEnd (rows, before);
    size_t                 from   = LogLanes::FindEntries (rows, IoLogKind::Video, before, cycle, cycle + 1).first;



    if (from < end && rows[from].event.cycle <= cycle)
    {
        last = from;
        from = LogLanes::FindNextEntry (rows, IoLogKind::Video, from + 1, end);

        //  Entries at the pointer's cycle are all before it.
        while (from < end && rows[from].event.cycle <= cycle)
        {
            last = from;
            from = LogLanes::FindNextEntry (rows, IoLogKind::Video, from + 1, end);
        }
    }

    if (from < end)
    {
        next = from;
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

    return { Span { 0, (uint32_t) kFrame, last.has_value() ? rows[*last].event.length : GetBefore (rows[*next].event), last.has_value() ? FindChange (rows, *last + 1) : std::nullopt } };
}
