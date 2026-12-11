#pragma once

#include "Pch.h"

#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Ui/Debugger/HistoryTimelineControl.h"
#include "Ui/Dialogs/IDialogBodyExtra.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineView
//
//  The history timeline below a dialog's text, view only, over the
//  machine's thumbnails, through a separate strip: its cell layout and
//  hover are apart from every other strip's, such as the debugger's. The
//  pictures are drawn while the view exists.
//
////////////////////////////////////////////////////////////////////////////////

class HistoryTimelineView : public IDialogBodyExtra
{
public:
    static constexpr int  kHeightDip = 100;   // eight pictures across kWidthDip, and the end labels under them
    static constexpr int  kWidthDip  = 960;

    explicit HistoryTimelineView (HistoryThumbnails & thumbnails);
    ~HistoryTimelineView() override;

    HistoryTimelineView             (const HistoryTimelineView &) = delete;
    HistoryTimelineView & operator= (const HistoryTimelineView &) = delete;

    DialogExtraPlacement  GetPlacement () const override { return DialogExtraPlacement::Below; }

    int   GetHeightDip     () const override { return kHeightDip; }
    int   GetWidthDip      () const override { return kWidthDip; }
    void  AttachToWindow   (DxuiWindow & window) override;
    void  DetachFromWindow () override;

    void  Layout           (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint            (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse          (const DxuiMouseEvent & ev) override { return m_timeline.OnMouse (ev); }
    void  Tick             (int64_t nowMs) override;

    const HistoryTimelineControl        & GetTimeline () const { return m_timeline; }
    const HistoryThumbnails::StripView  & GetStrip    () const { return *m_strip; }

private:
    std::unique_ptr<HistoryThumbnails::StripView>  m_strip;
    HistoryTimelineControl                         m_timeline;
};
