#pragma once

#include "Pch.h"

#include "Debugger/Reply.h"
#include "Debugger/TraceEntryFilter.h"
#include "Debugger/TraceSkip.h"

class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap
//
//  The trace pane's rows while it skips routines: the number of each entry it
//  lists (IDebugTarget::GetTraceOrigin), on the thread that runs the machine.
//
//  The newest entries, as many as the trace has in memory, are filtered
//  kBuildChunk at a time, one chunk for each Update, so a full trace doesn't
//  stall the machine's thread. A step, or the machine as it runs, adds only
//  the new entries. Until every entry has been filtered once, the rows are
//  the filtered newest kTailEntries, and so are they all the time while the
//  machine runs faster than its entries can be filtered.
//
////////////////////////////////////////////////////////////////////////////////

class TraceRowMap
{
public:
    static constexpr size_t  kBuildChunk  = 50'000;
    static constexpr size_t  kTailEntries = 4'096;

    //  The rows a pane reads at one time: how many there are in all, and the
    //  entries from the row first on.
    struct Window
    {
        size_t                    total = 0;
        size_t                    first = 0;
        std::vector<TraceRecord>  entries;
    };

    void               SetSkip (const TraceSkip & skip);
    const TraceSkip  & GetSkip () const { return m_skip; }

    //  Whether the pane's rows are the map's, not every entry.
    bool    IsOn       () const { return !m_skip.IsEmpty(); }
    bool    IsComplete () const { return m_isComplete; }

    //  Whether the map was complete since it started, so its rows are all but
    //  the newest.
    bool    IsListed   () const { return m_isListed; }

    size_t  GetCount   () const { return m_rows.size(); }

    //  The rows ahead of the first one that are gone, their entries with them.
    uint64_t  GetDropped  () const { return m_dropped; }

    //  Goes up each time rows other than the oldest and the newest change, so
    //  a search through them is out of date.
    uint64_t  GetRevision () const { return m_revision; }

    //  Filters the next entries. True when the pane has other rows to list
    //  than before: paused, the map became complete, or running, for the
    //  first time.
    bool    Update     (const IDebugTarget & target, bool isPaused);

    //  Up to count rows from top, or the newest rows with no top.
    Window  Read       (const IDebugTarget & target, bool isPaused, std::optional<uint64_t> top, size_t count);

    //  The entries of count rows from first on. IsListed must be true. After
    //  the first one history is rebuilding, the rest are placeholders too.
    void    GetRows    (const IDebugTarget & target, size_t first, size_t count, std::vector<TraceRecord> & entries) const;

private:
    //  A gap between two rows' entries up to this is read with them, since
    //  one longer read costs less than two.
    static constexpr size_t  s_kMostGap = 64;

    void  Restart    (uint64_t first);
    void  DropBefore (uint64_t number);

    //  Whether history is rebuilding the entry a Read waits for. A second
    //  request for other entries would cancel that rebuild.
    bool  IsReadWaiting (const IDebugTarget & target);

    TraceSkip                          m_skip;
    std::unique_ptr<TraceEntryFilter>  m_filter;
    std::deque<uint64_t>               m_rows;
    uint64_t                           m_next        = 0;       // the next entry to filter
    uint64_t                           m_end         = 0;       // the number after the trace's newest entry, and that entry's cycle
    uint64_t                           m_newestCycle = 0;
    std::optional<uint64_t>            m_awaited;               // the entry a Read waits for
    uint64_t                           m_dropped     = 0;
    bool                               m_isComplete  = false;
    bool                               m_isListed    = false;
    uint64_t                           m_revision    = 0;
};
