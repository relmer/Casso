#include "Pch.h"

#include "Ui/Debugger/HistoryTimelineControl.h"

#include "Video/MachineFrameRenderer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::HistoryTimelineControl
//
////////////////////////////////////////////////////////////////////////////////

HistoryTimelineControl::HistoryTimelineControl()
{
    m_strip.SetAspect ((float) MachineFrameRenderer::kWidth / (float) MachineFrameRenderer::kHeight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::SetSource
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineControl::SetSource (IDxuiImageStripSource * source)
{
    bool  isViewOnly = IsViewOnly();



    m_strip.SetSource (nullptr);

    m_source = source;
    m_viewOnly.reset();

    SetViewOnly (isViewOnly);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::SetViewOnly
//
//  View only, the strip is given a source that passes the pictures and
//  labels through and ignores clicks and drags. The strip's source is removed
//  before it is destroyed.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineControl::SetViewOnly (bool isViewOnly)
{
    m_strip.SetSource (nullptr);
    m_viewOnly.reset();

    if (isViewOnly && m_source != nullptr)
    {
        m_viewOnly = std::make_unique<ViewOnlyStripSource> (*m_source);
    }

    m_strip.SetSource (isViewOnly ? m_viewOnly.get() : m_source);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::OnMouseLeave
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineControl::OnMouseLeave()
{
    m_strip.OnMouseLeave();
    m_isHovered = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::Layout
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineControl::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
    m_strip.Layout (boundsPx, false, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::Paint
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineControl::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_strip.Paint (painter, text, theme, m_isHovered, false, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::OnMouse
//
//  The preview of the picture under the pointer appears on a move over the
//  strip and is hidden once the pointer is off it. A press and release over
//  the strip go to it as a click, except view only, when they are taken
//  and do nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryTimelineControl::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds = GetBounds();
    int   x      = ev.positionDip.x;
    int   y      = ev.positionDip.y;
    bool  isOver = x >= bounds.left && x < bounds.right && y >= bounds.top && y < bounds.bottom;



    if (!isOver || ev.kind == DxuiMouseEventKind::Leave)
    {
        if (m_isHovered)
        {
            OnMouseLeave();
        }

        return false;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        m_isHovered = true;
        (void) m_strip.OnMouseMove (x, y);
        break;

    case DxuiMouseEventKind::Down:
        if (!IsViewOnly())
        {
            m_strip.HidePreview();
            (void) m_strip.OnLButtonDown (x, y);
        }

        break;

    case DxuiMouseEventKind::Up:
        if (!IsViewOnly())
        {
            m_strip.OnLButtonUp (x, y);
            (void) m_strip.OnClick (x, y);
        }

        break;

    default:
        break;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControl::Tick
//
//  A label at either end that grew past its room, as the start time does
//  once there is history, is given room by a new layout.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryTimelineControl::Tick (int64_t nowMs)
{
    (void) nowMs;

    m_strip.Sync();

    if (m_strip.HasOutgrownLabelRoom())
    {
        Layout (GetBounds(), m_scaler);
    }
}
