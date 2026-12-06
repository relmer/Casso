#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorTips.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorTips::BlockInspectorTips
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorTips::BlockInspectorTips (IBlockDisplay & display, IBlockJobs & jobs) :
    m_display (display),
    m_jobs    (jobs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorTips::Layout
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorTips::Layout (const DxuiDpiScaler & scaler, int widthPx, int heightPx)
{
    m_tooltip.Layout          (m_tooltip.GetBounds(), scaler);
    m_tooltip.SetViewportSize (widthPx, heightPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorTips::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorTips::OnMouse (const DxuiMouseEvent & ev)
{
    if (ev.kind == DxuiMouseEventKind::Move)
    {
        m_moved   = ev.positionDip;
        m_isMoved = true;
    }
    else if (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel || ev.kind == DxuiMouseEventKind::Leave)
    {
        m_isMoved = false;
        m_tooltip.RequestHide ((int64_t) GetTickCount64());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorTips::Tick
//
//  The tip is updated once a frame, for the last place the pointer moved
//  to. Moving the tip's window is slow, and the pointer moves many times
//  between frames.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorTips::Tick (int64_t nowMs)
{
    if (m_isMoved)
    {
        m_isMoved = false;
        Update (m_moved);
    }

    m_tooltip.Tick (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorTips::Update
//
//  The map's tip with its swatches, or the file strip's, at once, and again only when its text
//  changes or the pointer moves. The hex view's, after the delay and only
//  when its text changes. A hex tip whose text changes
//  with the pointer stationary has had its bytes scrolled away, so it is
//  hidden. None while a job runs.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorTips::Update (POINT pointPx)
{
    std::wstring               tip;
    RECT                       anchor = {};
    vector<DxuiTooltipSwatch>  swatches;
    int64_t                    now    = (int64_t) GetTickCount64();
    bool                       isNow  = false;



    if (!m_jobs.IsBusy() && m_display.GetMap().GetTooltip (pointPx, tip, anchor))
    {
        (void) m_display.GetMap().GetTooltipSwatches (pointPx, swatches);
        isNow = true;
    }
    else if (!m_jobs.IsBusy() && m_display.GetStripTooltip (pointPx, tip, anchor))
    {
        isNow = true;
    }
    else if (!m_jobs.IsBusy() && !m_display.GetHexTooltip (pointPx, tip, anchor, swatches))
    {
        tip.clear();
    }

    if (tip.empty())
    {
        m_tooltip.RequestHide (now);
    }
    else if (isNow)
    {
        if (tip != m_text || pointPx.x != m_point.x || pointPx.y != m_point.y || !m_tooltip.IsShown())
        {
            m_tooltip.SetSwatches    (swatches);
            m_tooltip.RequestShowNow (anchor, tip, now);
        }
    }
    else if (tip != m_text && pointPx.x == m_point.x && pointPx.y == m_point.y)
    {
        m_tooltip.RequestHide (now);
    }
    else if (tip != m_text || (!m_tooltip.IsShown() && !m_tooltip.IsPending()))
    {
        m_tooltip.SetSwatches (swatches);
        m_tooltip.RequestShow (anchor, tip, now);
    }

    m_text  = tip;
    m_point = pointPx;
}
