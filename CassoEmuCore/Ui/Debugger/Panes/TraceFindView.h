#pragma once

#include "Debugger/TraceFinder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindView
//
//  The trace pane's find. As the text is typed, the rows read are searched,
//  as any list's are. Next and Previous search all of history from the
//  selected row, toward newer or older instructions, on the machine's
//  thread in the background; the box has how far the search is, and the
//  match is selected and scrolled to once it arrives. Counting every match
//  would replay all of history, so the box has the match's cycle instead
//  of a count, and a search stops at either end of history with a message
//  rather than wrapping.
//
////////////////////////////////////////////////////////////////////////////////

class TraceFindView : public IDxuiFindTarget
{
public:
    using StartFn  = std::function<void (const TraceFindRequest & request)>;
    using CancelFn = std::function<void ()>;

    TraceFindView (DxuiListView & list, StartFn start, CancelFn cancel);

    //  The state of the find on the machine's thread, from each snapshot.
    void  Apply (const TraceFindState & state);

    //  The trace pane's columns, which a find searches the visible ones of.
    void  SetLayout (TraceLayout layout) { m_layout = layout; }

    //  The find box's text for a state.
    static std::wstring  GetStatusText (const TraceFindState & state);

    IDxuiControl    * GetFindControl          () override            { return m_list.GetFindControl(); }
    RECT              GetFindBounds           () const override      { return m_list.GetFindBounds(); }
    bool              IsFindVisible           () const override      { return m_list.IsFindVisible(); }
    std::wstring      GetSelectionText        () const override      { return m_list.GetSelectionText(); }
    DxuiFindResult    SelectMatch             (const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex, bool forward, int & outIndex, int & outCount) override;
    DxuiFindResult    SelectMatchInView       (const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex, int & outIndex, int & outCount) override;
    void              SetFindScopeToSelection () override            {}
    void              ClearFindScope          () override            {}
    void              ClearFindHighlights     () override            { m_list.ClearFindHighlights(); }
    void              SetFindColors           (uint32_t matchArgb, uint32_t currentArgb) override { m_list.SetFindColors (matchArgb, currentArgb); }
    void              SetFindCoveredPx        (int coveredPx) override { m_list.SetFindCoveredPx (coveredPx); }
    bool              TryGetFindStatus        (std::wstring & outStatus) const override;
    void              SetFindStatusSink       (std::function<void (const std::wstring &)> sink) override { m_sink = std::move (sink); }
    bool              TryCancelFind           () override;

private:
    DxuiListView                                 & m_list;
    StartFn                                        m_start;
    CancelFn                                       m_cancel;
    std::function<void (const std::wstring &)>     m_sink;
    uint64_t                                       m_nextId    = 1;
    TraceFindState                                 m_state;            // the last find's, as last reported
    bool                                           m_isStarted = false; // m_state is of a find started here, not of a search as typed
    TraceLayout                                    m_layout    = TraceLayout::Casso;
};
