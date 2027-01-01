#include "Pch.h"

#include "Debugger/TraceFinder.h"

#include "Debugger/DebugSession.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/TraceRowMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Start
//
////////////////////////////////////////////////////////////////////////////////

void TraceFinder::Start (DebugSession & session, const TraceFindRequest & request)
{
    IDebugTarget  & target = session.GetTarget();
    TraceRowText    text   = Begin (session, request);



    m_rows = nullptr;

    target.StartTraceSearch (request.first, request.isForward, MakeMatch (text));
    (void) Pump (target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Start
//
//  A search of all of history under way is stopped.
//
////////////////////////////////////////////////////////////////////////////////

void TraceFinder::Start (DebugSession & session, const TraceFindRequest & request, TraceRowMap & rows, bool isPaused)
{
    Cancel (session.GetTarget());

    m_matches        = MakeMatch (Begin (session, request));
    m_rows           = &rows;
    m_firstRow       = request.first;
    m_state.isInRows = true;

    m_rowRevision.reset();

    (void) Pump (session.GetTarget(), isPaused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Begin
//
//  The state of a new find, and the text its rows are matched with.
//
////////////////////////////////////////////////////////////////////////////////

TraceRowText TraceFinder::Begin (DebugSession & session, const TraceFindRequest & request)
{
    TraceRowText  text (session.GetTarget().GetInstructionSet(), std::make_shared<const SymbolTable> (session.GetSymbols (DebugProcessor::M6502)),
                        std::make_shared<const SymbolTable> (session.GetSymbols (DebugProcessor::Z80)));



    text.SetMachine (session.GetTarget().GetDisassemblyMachine (false, session.GetSeparator()));
    text.SetQuery   (request.query);

    m_state           = TraceFindState();
    m_state.id        = request.id;
    m_state.isForward = request.isForward;
    m_state.outcome   = TraceSearchOutcome::Running;

    return text;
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

    if (m_rows == nullptr)
    {
        target.CancelTraceSearch();
    }

    m_state.outcome = TraceSearchOutcome::Canceled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFinder::Pump
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFinder::Pump (IDebugTarget & target, bool isPaused)
{
    TraceFindState     before = m_state;
    TraceSearchStatus  status;
    size_t             index  = 0;



    if (m_state.outcome != TraceSearchOutcome::Running)
    {
        return false;
    }

    if (m_rows != nullptr)
    {
        PumpRows (target, isPaused);
        return m_state != before;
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
//  TraceFinder::PumpRows
//
//  Rows history is rebuilding are searched on a later call.
//
////////////////////////////////////////////////////////////////////////////////

void TraceFinder::PumpRows (IDebugTarget & target, bool isPaused)
{
    std::vector<TraceRecord>  entries;
    size_t                    count   = 0;
    size_t                    first   = 0;
    size_t                    at      = 0;
    uint64_t                  from    = 0;
    uint64_t                  dropped = 0;
    bool                      isStale = false;
    bool                      isReady = false;



    (void) m_rows->Update (target, isPaused);

    isStale = !m_rows->IsOn() || (m_rowRevision.has_value() && *m_rowRevision != m_rows->GetRevision());

    if (isStale)
    {
        m_state.outcome = TraceSearchOutcome::Canceled;
        return;
    }

    if (!m_rows->IsListed())
    {
        return;
    }

    dropped = m_rows->GetDropped();

    if (!m_rowRevision.has_value())
    {
        m_rowRevision = m_rows->GetRevision();
        m_firstRow    = std::min<uint64_t> (m_firstRow, m_rows->GetCount());
        m_state.total = m_state.isForward ? m_rows->GetCount() - m_firstRow : m_firstRow;
        m_firstRow   += dropped;
    }

    //  The rows gone from the trace count as searched.
    if (m_state.isForward && m_firstRow + m_state.searched < dropped)
    {
        m_state.searched = std::min (m_state.total, dropped - m_firstRow);
    }

    from  = m_state.isForward ? m_firstRow + m_state.searched : m_firstRow - m_state.searched;
    count = (size_t) std::min<uint64_t> (m_rowChunk, m_state.total - m_state.searched);

    if (!m_state.isForward)
    {
        count = (size_t) std::min<uint64_t> (count, from - std::min (from, dropped));
        from -= count;
    }

    if (count == 0)
    {
        m_state.searched = m_state.total;
        m_state.outcome  = TraceSearchOutcome::NotFound;
        return;
    }

    first = (size_t) (from - dropped);

    m_rows->GetRows (target, first, count, entries);

    isReady = entries.size() == count && std::ranges::none_of (entries, [] (const TraceRecord & record) { return record.isRebuilding; });

    if (!isReady)
    {
        return;
    }

    for (size_t i = 0; i < count; i++)
    {
        at = m_state.isForward ? i : count - 1 - i;

        if (entries[at].isAvailable && m_matches (entries[at]))
        {
            m_state.outcome   = TraceSearchOutcome::Found;
            m_state.index     = first + at;
            m_state.cycle     = entries[at].cycles;
            m_state.searched += i + 1;
            return;
        }
    }

    m_state.searched += count;

    if (m_state.searched == m_state.total)
    {
        m_state.outcome = TraceSearchOutcome::NotFound;
    }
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





