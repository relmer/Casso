#pragma once

#include "Pch.h"

#include "Ui/Debugger/HistoryTimelineControl.h"
#include "Ui/Dialogs/IDialogAboveBody.h"

class HistoryThumbnails;





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView
//
//  The history timeline above a dialog's body, view only, over the
//  machine's thumbnails. The pictures are drawn while the view exists; when
//  it is destroyed, the thumbnails return to the cell layout and visibility
//  they had before it.
//
////////////////////////////////////////////////////////////////////////////////

class HistoryTimelineView : public IDialogAboveBody
{
public:
    static constexpr int  kHeightDip = 168;   // pictures tall enough to read 40-column text, and the end labels under them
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
    HistoryThumbnails       & m_thumbnails;
    HistoryTimelineControl    m_timeline;
    bool                      m_wasVisible  = false;
    int                       m_savedCount  = 0;
    SIZE                      m_savedCellPx = {};
};
