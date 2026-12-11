#include "Pch.h"

#include "Ui/Dialogs/HistoryTimelineView.h"

#include "Debugger/Reverse/HistoryThumbnails.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::HistoryTimelineView
//
//  The thumbnails are drawn only while they are marked visible. They are
//  marked visible here, and their previous state is saved for the destructor.
//
////////////////////////////////////////////////////////////////////////////////

HistoryTimelineView::HistoryTimelineView (HistoryThumbnails & thumbnails) :
    m_thumbnails (thumbnails),
    m_source     (thumbnails)
{
    m_wasVisible = m_thumbnails.IsVisible();

    m_timeline.SetSource        (&m_source);
    m_timeline.SetViewOnly      (true);
    m_timeline.SetLabelsOutside (true);
    m_timeline.SetEndLabelsBelow (true);

    m_thumbnails.SetVisible (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::~HistoryTimelineView
//
//  The layout is unpinned and the visibility restored, for a timeline
//  elsewhere, such as the debugger's.
//
////////////////////////////////////////////////////////////////////////////////

HistoryTimelineView::~HistoryTimelineView()
{
    m_timeline.HidePreview();
    m_timeline.SetPopupHost (nullptr);

    m_thumbnails.UnpinCellLayout();
    m_thumbnails.SetVisible (m_wasVisible);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::PinnedLayoutSource::PinnedLayoutSource
//
////////////////////////////////////////////////////////////////////////////////

HistoryTimelineView::PinnedLayoutSource::PinnedLayoutSource (HistoryThumbnails & thumbnails) :
    ViewOnlyStripSource (thumbnails),
    m_thumbnails        (thumbnails)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::PinnedLayoutSource::SetCellLayout
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineView::PinnedLayoutSource::SetCellLayout (
    int   count,
    SIZE  cellPx)
{
    m_thumbnails.PinCellLayout (count, cellPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::AttachToWindow
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineView::AttachToWindow (DxuiWindow & window)
{
    m_timeline.SetPopupHost    (window.GetPopupHost());
    m_timeline.SetTextRenderer (window.GetTextRenderer());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::DetachFromWindow
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineView::DetachFromWindow()
{
    m_timeline.HidePreview();
    m_timeline.SetPopupHost    (nullptr);
    m_timeline.SetTextRenderer (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_timeline.Layout (boundsPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_timeline.Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView::Tick
//
//  The thumbnails are marked visible again each tick, in case another
//  timeline marked them hidden.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineView::Tick (int64_t nowMs)
{
    m_thumbnails.SetVisible (true);
    m_timeline.Tick (nowMs);
}
