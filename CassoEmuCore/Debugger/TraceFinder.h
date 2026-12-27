#pragma once

#include "Pch.h"

#include "Debugger/ITraceHistory.h"
#include "Debugger/TraceRowText.h"

class DebugSession;
class IDebugTarget;
class TraceRowMap;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindRequest
//
//  A find in the trace: the query, the place in the trace it starts from,
//  or its row while the pane skips routines, and which way it goes. Going
//  forward the entry at first is searched; going back, the ones before it.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceFindRequest
{
    uint64_t        id        = 0;
    TraceFindQuery  query;
    size_t          first     = 0;
    bool            isForward = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindState
//
//  Where the last find is: its id, and Running until it ends, with the
//  match's place and cycle once found.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceFindState
{
    uint64_t            id        = 0;
    TraceSearchOutcome  outcome   = TraceSearchOutcome::NotFound;
    bool                isForward = true;
    bool                isInRows  = false;   // only the rows of a pane that skips routines are searched, and index is a row
    size_t              index     = 0;
    uint64_t            cycle     = 0;
    uint64_t            searched  = 0;
    uint64_t            total     = 0;

    bool  operator== (const TraceFindState &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder
//
//  The trace pane's find over all of history, on the thread that runs the
//  machine. Start begins a search in the background, with a copy of the
//  session's symbol tables so the search threads read nothing the machine's
//  thread changes; Pump, each pass, returns whether the state changed; and
//  Cancel stops it. A new find replaces one under way.
//
//  While the pane skips routines, only its rows are searched, rowChunk of
//  them on each Pump. While the machine runs, the find goes through the rows
//  there were when it began, less the ones gone from the trace since. It ends
//  when other rows change under it.
//
////////////////////////////////////////////////////////////////////////////////

class TraceFinder
{
public:
    static constexpr size_t  kRowChunk = 20'000;

    explicit TraceFinder (size_t rowChunk = kRowChunk) : m_rowChunk (rowChunk) {}

    void  Start  (DebugSession & session, const TraceFindRequest & request);
    void  Start  (DebugSession & session, const TraceFindRequest & request, TraceRowMap & rows, bool isPaused = true);
    void  Cancel (IDebugTarget & target);
    bool  Pump   (IDebugTarget & target, bool isPaused = true);

    const TraceFindState  & GetState () const { return m_state; }

    //  The text of every row's searched columns matched by a search's
    //  threads, each with a copy of text.
    static std::function<bool (const TraceRecord &)>  MakeMatch (const TraceRowText & text);

private:
    TraceRowText  Begin    (DebugSession & session, const TraceFindRequest & request);
    void          PumpRows (IDebugTarget & target, bool isPaused);

    size_t                                      m_rowChunk      = kRowChunk;
    TraceFindState                              m_state;
    TraceRowMap                               * m_rows          = nullptr;   // the rows searched, null for all of history
    std::function<bool (const TraceRecord &)>   m_matches;
    std::optional<uint64_t>                     m_rowRevision;               // the rows' revision once their search began
    uint64_t                                    m_firstRow      = 0;         // counted from the rows' first, the dropped ones included
};
