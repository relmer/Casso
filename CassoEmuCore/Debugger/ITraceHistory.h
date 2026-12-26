#pragma once

#include "Pch.h"

#include "Cpu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSpan
//
//  Positions [from, to) history can rebuild the instructions of, with no
//  gap in recording between them.
//
////////////////////////////////////////////////////////////////////////////////

using TraceSpan = JamLog::Span;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistoryEntry
//
//  An instruction rebuilt from history; isAvailable is false for one whose
//  stretch could not be replayed (its keyframe was taken with other disks).
//
////////////////////////////////////////////////////////////////////////////////

struct TraceHistoryEntry
{
    CpuTrace::Entry  entry       = {};
    bool             isAvailable = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceTail
//
//  The trace ring's entries at the positions from from on, newer than
//  history's.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceTail
{
    uint64_t                      from = 0;
    std::vector<CpuTrace::Entry>  entries;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSearchOutcome
//
//  How a search of history's instructions ended.
//
////////////////////////////////////////////////////////////////////////////////

enum class TraceSearchOutcome
{
    Found,
    NotFound,
    Canceled,
    Failed,
    Running,
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSearchStatus
//
//  Where a search running in the background is: the outcome is Running until
//  it ends.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceSearchStatus
{
    TraceSearchOutcome  outcome  = TraceSearchOutcome::NotFound;
    uint64_t            position = 0;     // the match's, once found
    uint64_t            cycle    = 0;     // and its cycle
    uint64_t            reached  = 0;     // the cycle of the farthest instruction searched, 0 for none
    uint64_t            searched = 0;     // instructions searched so far
    uint64_t            total    = 0;     // instructions to search in all
};





////////////////////////////////////////////////////////////////////////////////
//
//  ITraceHistory
//
//  The instruction trace's depth (FR-198, FR-210 to FR-212): the
//  instructions the machine ran, rebuilt from history on demand.
//
////////////////////////////////////////////////////////////////////////////////

class ITraceHistory
{
public:
    //  Whether an instruction is the one a search is for.
    using MatchFn    = std::function<bool (const CpuTrace::Entry &)>;

    //  The instructions searched so far and in all; false cancels the
    //  search.
    using ProgressFn = std::function<bool (uint64_t searched, uint64_t total)>;

    virtual ~ITraceHistory() = default;

    //  The spans history covers, oldest first, ending at the machine's
    //  position, or while it runs live, at its newest keyframe. The positions
    //  a jammed CPU counted are in none of them.
    virtual void      GetSpans      (std::vector<TraceSpan> & outSpans) = 0;

    //  The instructions of [from, to), inside one span, oldest first. False,
    //  with nothing in outEntries, while a rebuild of their stretch is
    //  running; the next call after it finishes returns them.
    virtual bool      TryGetEntries (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries) = 0;

    //  As TryGetEntries, with their stretches rebuilt now even while the
    //  machine runs, so it returns them unless the rebuild fails.
    virtual bool      TryGetEntriesNow (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries) = 0;

    //  The position of the first instruction at or after cycle; UINT64_MAX
    //  when every one history covers is before it.
    virtual uint64_t  FindCycle     (uint64_t cycle) = 0;

    //  The position of the first instruction at or after from that matches,
    //  in position order, so in cycle order too.
    virtual TraceSearchOutcome  Search (uint64_t from, const MatchFn & matches, const ProgressFn & progress, uint64_t & outPosition) = 0;

    //  A search in the background of the instructions from from on, or with
    //  isForward false of those before it, nearest first. The tails, oldest
    //  first, are searched last going forward and first going back. matches
    //  is called on other
    //  threads, a copy of it on each. PollSearch starts each next part and
    //  returns where the search is; CancelSearch stops it.
    virtual void  StartSearch  (uint64_t from, bool isForward, const MatchFn & matches, std::vector<TraceTail> tails) = 0;
    virtual void  PollSearch   (TraceSearchStatus & outStatus) = 0;
    virtual void  CancelSearch () = 0;
};
