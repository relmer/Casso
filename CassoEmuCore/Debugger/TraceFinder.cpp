#include "Pch.h"

#include "Debugger/TraceFinder.h"

#include "Debugger/DebugSession.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/SymbolTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Start
//
////////////////////////////////////////////////////////////////////////////////

void TraceFinder::Start (DebugSession & session, const TraceFindRequest & request)
{
    IDebugTarget  & target = session.GetTarget();
    TraceRowText    text   (target.GetInstructionSet(), std::make_shared<const SymbolTable> (session.GetSymbols()));



    text.SetMachine (target.GetDisassemblyMachine (false, session.GetSeparator()));
    text.SetQuery   (request.query);

    m_state           = TraceFindState();
    m_state.id        = request.id;
    m_state.isForward = request.isForward;
    m_state.outcome   = TraceSearchOutcome::Running;

    target.StartTraceSearch (request.first, request.isForward, MakeMatch (text));
    (void) Pump (target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Cancel
//
////////////////////////////////////////////////////////////////////////////////

void TraceFinder::Cancel (IDebugTarget & target)
{
    if (m_state.outcome != TraceSearchOutcome::Running)
    {
        return;
    }

    target.CancelTraceSearch();
    m_state.outcome = TraceSearchOutcome::Canceled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Pump
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFinder::Pump (IDebugTarget & target)
{
    TraceFindState     before = m_state;
    TraceSearchStatus  status;
    size_t             index  = 0;



    if (m_state.outcome != TraceSearchOutcome::Running)
    {
        return false;
    }

    target.PollTraceSearch (status, index);

    m_state.outcome  = status.outcome;
    m_state.searched = status.searched;
    m_state.total    = status.total;

    if (status.outcome == TraceSearchOutcome::Found)
    {
        m_state.index = index;
        m_state.cycle = status.cycle;
    }

    return m_state != before;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::MakeMatch
//
//  The lambda is copied with the function, so each search thread has a
//  separate copy of the text and its cache.
//
////////////////////////////////////////////////////////////////////////////////

std::function<bool (const TraceRecord &)> TraceFinder::MakeMatch (const TraceRowText & text)
{
    return [rowText = text] (const TraceRecord & record) mutable { return rowText.Matches (record); };
}





