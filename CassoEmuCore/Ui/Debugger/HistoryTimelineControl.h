#pragma once

#include "Pch.h"

#include "Ui/Debugger/ViewOnlyStripSource.h"

class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl
//
//  A history timeline: a strip of thumbnails of a machine's history, with a
//  preview of the picture under the pointer. The pictures come from an
//  IDxuiImageStripSource, so any history can feed it. It is a control, for
//  a panel or a dialog, and its strip is also a toolbar entry, for a host
//  that docks it in a toolbar, as the debugger does. View only, clicks and
//  drags on it do nothing.
//
//  The host calls Sync once a frame, or lets Tick call it, so a preview
//  that was not drawn yet appears once it is.
//
////////////////////////////////////////////////////////////////////////////////

class HistoryTimelineControl : public IDxuiControl
{
public:
    HistoryTimelineControl();

    void  SetSource        (IDxuiImageStripSource * source);
    void  SetViewOnly      (bool isViewOnly);
    void  SetPopupHost     (DxuiHwndSource * host)       { m_strip.SetPopupHost (host); }
    void  SetTextRenderer  (IDxuiTextRenderer * text)    { m_strip.SetTextRenderer (text); }
    void  SetLabelsOutside (bool isOutside)              { m_strip.SetLabelsOutside (isOutside); }
    void  SetStartCaption  (const std::wstring & caption) { m_strip.SetLeadingCaption (caption); }
    bool  IsViewOnly       () const                      { return m_viewOnly != nullptr; }

    //  The end labels under the first and last pictures, not beside them.
    void  SetEndLabelsBelow (bool isBelow) { m_strip.SetEndLabelsBelow (isBelow); }

    //  The strip as a toolbar entry.
    DxuiImageStrip       & GetStrip ()       { return m_strip; }
    const DxuiImageStrip & GetStrip () const { return m_strip; }

    void  Sync                 ()       { m_strip.Sync(); }
    void  HidePreview          ()       { m_strip.HidePreview(); }
    void  OnMouseLeave         ();
    int   GetCellCount         () const { return m_strip.GetCellCount(); }
    bool  HasOutgrownLabelRoom ()       { return m_strip.HasOutgrownLabelRoom(); }

    void  Layout           (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint            (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse          (const DxuiMouseEvent & ev) override;
    void  Tick             (int64_t nowMs) override;

private:
    IDxuiImageStripSource                 * m_source    = nullptr;
    std::unique_ptr<ViewOnlyStripSource>    m_viewOnly;
    DxuiImageStrip                          m_strip;
    DxuiDpiScaler                           m_scaler;
    bool                                    m_isHovered = false;
};
