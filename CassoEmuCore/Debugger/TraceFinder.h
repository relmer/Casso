#pragma once

#include "Pch.h"

#include "Debugger/ITraceHistory.h"
#include "Debugger/TraceRowText.h"

class DebugSession;
class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindRequest
//
//  A find in the trace: the query, the place in the trace it starts from,
//  and which way it goes. Going forward the entry at first is searched;
//  going back, the ones before it.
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
////////////////////////////////////////////////////////////////////////////////

class TraceFinder
{
public:
    void  Start  (DebugSession & session, const TraceFindRequest & request);
    void  Cancel (IDebugTarget & target);
    bool  Pump   (IDebugTarget & target);

    const TraceFindState  & GetState () const { return m_state; }

    //  The text of every row's searched columns matched by a search's
    //  threads, each with a copy of text.
    static std::function<bool (const TraceRecord &)>  MakeMatch (const TraceRowText & text);

private:
    TraceFindState  m_state;
};
