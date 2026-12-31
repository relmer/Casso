#include "Pch.h"

#include "Ui/Dialogs/MarkdownPane.h"
#include "Ui/Dialogs/ReleaseNotesLayout.h"
#include "Update/ReleaseNotesFormatter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MarkdownPane::MarkdownPane
//
////////////////////////////////////////////////////////////////////////////////

MarkdownPane::MarkdownPane()
{
    Adopt (m_scroll);
    m_scroll.Adopt (m_view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkdownPane::SetMarkdown
//
//  A new page starts at its top.
//
////////////////////////////////////////////////////////////////////////////////

void MarkdownPane::SetMarkdown (const std::string & markdown)
{
    std::vector<FormattedLine>  lines;



    ReleaseNotesFormatter::Format (markdown, lines);

    m_view.SetLines (std::move (lines));
    m_placedHeightPx = 0;

    PlaceView();
    m_scroll.SetScrollPosPx (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkdownPane::SyncHeight
//
//  Places the page again once painting has measured a height other than
//  the one it was placed at, and then scrolls to the heading passed to ShowHeading.
//
////////////////////////////////////////////////////////////////////////////////

bool MarkdownPane::SyncHeight()
{
    int   measured  = m_view.GetMeasuredHeightPx();
    bool  isChanged = m_isLaidOut && measured > 0 && measured != m_placedHeightPx;



    if (isChanged)
    {
        PlaceView();
    }

    if (!m_heading.empty() && m_isLaidOut && measured > 0)
    {
        m_scroll.SetScrollPosPx (m_view.GetHeadingTopPx (m_heading));
        m_heading.clear();
        isChanged = true;
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkdownPane::Layout
//
////////////////////////////////////////////////////////////////////////////////

void MarkdownPane::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiPanel::Layout (boundsPx, scaler);

    m_scaler    = scaler;
    m_isLaidOut = true;

    PlaceView();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkdownPane::PlaceView
//
//  The page is as tall as its content and as wide as the pane less the
//  scrollbar strip. After a resize rewraps it, the scroll position is the
//  same fraction of the way down.
//
////////////////////////////////////////////////////////////////////////////////

void MarkdownPane::PlaceView()
{
    RECT  bounds    = GetBounds();
    RECT  viewPx    = bounds;
    int   oldPos    = m_scroll.GetScrollPosPx();
    int   oldHeight = m_scroll.GetContentHeightPx();



    if (!m_isLaidOut)
    {
        return;
    }

    m_placedHeightPx = m_view.GetMeasuredHeightPx();

    viewPx.right  -= m_scaler.ToPx (DxuiScrollPanel::kScrollbarWidthDip);
    viewPx.bottom  = viewPx.top + m_view.GetEstimatedHeightPx (m_scaler);

    m_scroll.SetLineStepPx (m_scaler.ToPx (DxuiScrollPanel::kScrollbarWidthDip * 2));
    m_scroll.PlaceChild    (m_view, viewPx);
    m_scroll.Layout        (bounds, m_scaler);
    m_scroll.SetScrollPosPx (ReleaseNotesLayout::ScaleScrollPos (oldPos, oldHeight, m_scroll.GetContentHeightPx()));
}
