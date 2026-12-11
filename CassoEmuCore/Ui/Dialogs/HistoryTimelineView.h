#pragma once

#include "Pch.h"

#include "Ui/Debugger/HistoryTimelineControl.h"
#include "Ui/Debugger/ViewOnlyStripSource.h"
#include "Ui/Dialogs/IDialogAboveBody.h"

class HistoryThumbnails;





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView
//
//  The history timeline above a dialog's body, view only, over the
//  machine's thumbnails. The pictures are drawn while the view exists, in
//  the view's cell layout, pinned so the debugger's strip can't change it.
//  When the view is destroyed, the thumbnails return to the layout last set
//  by another strip and the visibility they had before the view.
//
////////////////////////////////////////////////////////////////////////////////

class HistoryTimelineView : public IDialogAboveBody
{
public:
    static constexpr int  kHeightDip = 100;   // eight pictures across kWidthDip, and the end labels under them
    static constexpr int  kWidthDip  = 960;

    explicit HistoryTimelineView (HistoryThumbnails & thumbnails);
    ~HistoryTimelineView() override;

    HistoryTimelineView             (const HistoryTimelineView &) = delete;
    HistoryTimelineView & operator= (const HistoryTimelineView &) = delete;

    int   GetHeightDip     () const override { return kHeightDip; }
    int   GetWidthDip      () const override { return kWidthDip; }
    void  AttachToWindow   (DxuiWindow & window) override;
    void  DetachFromWindow () override;

    void  Layout           (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint            (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse          (const DxuiMouseEvent & ev) override { return m_timeline.OnMouse (ev); }
    void  Tick             (int64_t nowMs) override;

    const HistoryTimelineControl & GetTimeline () const { return m_timeline; }

private:
    //  The thumbnails, with the strip's layout pinned.
    class PinnedLayoutSource : public ViewOnlyStripSource
    {
    public:
        explicit PinnedLayoutSource (HistoryThumbnails & thumbnails);

        void  SetCellLayout (int count, SIZE cellPx) override;

    private:
        HistoryThumbnails  & m_thumbnails;
    };

    HistoryThumbnails       & m_thumbnails;
    PinnedLayoutSource        m_source;
    HistoryTimelineControl    m_timeline;
    bool                      m_wasVisible = false;
};
