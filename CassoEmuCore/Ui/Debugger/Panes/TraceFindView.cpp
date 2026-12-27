#include "Pch.h"

#include "Ui/Debugger/Panes/TraceFindView.h"

#include "Ui/Debugger/DebuggerStatusText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::TraceFindView
//
////////////////////////////////////////////////////////////////////////////////

TraceFindView::TraceFindView (DxuiListView & list, StartFn start, CancelFn cancel) :
    m_list   (list),
    m_start  (std::move (start)),
    m_cancel (std::move (cancel))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::SelectMatch
//
//  Next starts at the row after the selected one, Previous at the one
//  before it; with no row selected, at the top row. The visible columns are
//  the ones searched, as the list's find searches them. The rows read are
//  highlighted at once; the match arrives later, through Apply.
//
////////////////////////////////////////////////////////////////////////////////

DxuiFindResult TraceFindView::SelectMatch (const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex, bool forward, int & outIndex, int & outCount)
{
    TraceFindRequest  request;
    int               selected = m_list.GetSelectedRow();
    size_t            c        = 0;



    if (selected < 0)
    {
        selected = m_list.GetTopRow();
    }

    request.id              = m_nextId++;
    request.query.needle    = needle;
    request.query.matchCase = matchCase;
    request.query.wholeWord = wholeWord;
    request.query.isRegex   = isRegex;
    request.query.layout    = m_layout;
    request.first           = forward ? (size_t) selected + 1 : (size_t) selected;
    request.isForward       = forward;

    for (c = 0; c < TraceRowText::GetColumnCount (m_layout); c++)
    {
        request.query.columns.push_back (m_list.IsColumnVisible (c));
    }

    m_list.HighlightFindMatches (needle, matchCase, wholeWord, isRegex);

    m_state           = TraceFindState();
    m_state.id        = request.id;
    m_state.isForward = forward;
    m_state.outcome   = TraceSearchOutcome::Running;
    m_isStarted       = true;

    m_start (request);

    outIndex = 0;
    outCount = 0;

    return DxuiFindResult::Found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::SelectMatchInView
//
//  The rows read, as the text is typed; a search of history under way stops.
//
////////////////////////////////////////////////////////////////////////////////

DxuiFindResult TraceFindView::SelectMatchInView (const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex, int & outIndex, int & outCount)
{
    (void) TryCancelFind();
    m_isStarted = false;

    return m_list.SelectMatchInView (needle, matchCase, wholeWord, isRegex, outIndex, outCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::Apply
//
//  A state of another find, or one already applied, changes nothing. A match
//  is selected and brought into view below the find box.
//
////////////////////////////////////////////////////////////////////////////////

void TraceFindView::Apply (const TraceFindState & state)
{
    if (!m_isStarted || state.id != m_state.id || state == m_state)
    {
        return;
    }

    //  Canceled here already; a later report of the same search is stale.
    if (m_state.outcome == TraceSearchOutcome::Canceled)
    {
        return;
    }

    m_state = state;

    if (state.outcome == TraceSearchOutcome::Found)
    {
        m_list.SetSelectedRow     ((int) state.index);
        m_list.KeepRowClearOfFind ((int) state.index);
    }

    if (m_sink)
    {
        m_sink (GetStatusText (m_state));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::TryGetFindStatus
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFindView::TryGetFindStatus (std::wstring & outStatus) const
{
    if (!m_isStarted)
    {
        return false;
    }

    outStatus = GetStatusText (m_state);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::TryCancelFind
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFindView::TryCancelFind()
{
    if (!m_isStarted || m_state.outcome != TraceSearchOutcome::Running)
    {
        return false;
    }

    m_cancel();
    m_state.outcome = TraceSearchOutcome::Canceled;

    if (m_sink)
    {
        m_sink (GetStatusText (m_state));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView::GetStatusText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceFindView::GetStatusText (const TraceFindState & state)
{
    static constexpr uint64_t  kPercent = 100;



    switch (state.outcome)
    {
    case TraceSearchOutcome::Running:
        return (state.total > 0) ? std::format (L"Searching... {}%", state.searched * kPercent / state.total) : std::wstring (L"Searching...");

    case TraceSearchOutcome::Found:
        return std::format (L"Match at cycle {}", DebuggerStatusText::FormatCount (state.cycle));

    case TraceSearchOutcome::NotFound:
        if (state.isInRows)
        {
            return state.isForward ? L"No more matches up to the newest row" : L"No more matches back to the oldest row";
        }

        return state.isForward ? L"No more matches up to the newest instruction" : L"No more matches back to the start of history";

    case TraceSearchOutcome::Canceled:
        return L"Search canceled";

    default:
        return L"Search failed";
    }
}





