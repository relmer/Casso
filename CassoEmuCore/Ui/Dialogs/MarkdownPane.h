#pragma once

#include "Pch.h"

#include "Ui/Dialogs/ReleaseNotesView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MarkdownPane
//
//  A page of markdown in a scroll area: ReleaseNotesView's formatting, with
//  a scrollbar when the page is taller than the pane. The page's height is
//  known only after it is painted, so the host calls SyncHeight after each
//  paint, and paints again when it returns true.
//
////////////////////////////////////////////////////////////////////////////////

class MarkdownPane : public DxuiPanel
{
public:
    using OpenLinkFn = ReleaseNotesView::OpenLinkFn;

    MarkdownPane();

    MarkdownPane             (const MarkdownPane &) = delete;
    MarkdownPane & operator= (const MarkdownPane &) = delete;

    void  SetMarkdown   (const std::string & markdown);
    void  SetOnOpenLink (OpenLinkFn fn) { m_view.SetOnOpenLink (std::move (fn)); }

    //  Scrolls to a heading, by its ReleaseNotesView::GetHeadingKey, once the
    //  page has been measured. An empty key does nothing.
    void  ShowHeading   (const std::string & key) { m_heading = key; }
    bool  SyncHeight    ();

    //  The page's height: an estimate until a paint measures it.
    int   GetContentHeightPx () const { return m_scroll.GetContentHeightPx(); }

    void  Layout        (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

private:
    void  PlaceView     ();

    DxuiScrollPanel   m_scroll;
    ReleaseNotesView  m_view;
    DxuiDpiScaler     m_scaler;
    std::string       m_heading;
    int               m_placedHeightPx = 0;
    bool              m_isLaidOut      = false;
};
