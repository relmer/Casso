#include "Pch.h"

#include "Core/DxuiWindowFrame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::GetVisibleRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::GetVisibleRect (HWND hwnd)
{
    RECT     rect    = {};
    RECT     visible = {};
    HRESULT  hr      = E_FAIL;



    if (hwnd == nullptr || !GetWindowRect (hwnd, &rect))
    {
        return rect;
    }

    //  A hidden window has no composited frame. DWM can report the frame of
    //  the window as it was created, which after a move or resize differs
    //  from the window by any amount, and would read as a border that wide.
    if (!IsWindowVisible (hwnd))
    {
        return rect;
    }

    hr = DwmGetWindowAttribute (hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof (visible));

    //  An empty answer is no answer: DWM reports zeros for a window that has
    //  not been composited yet, and a zero rect would move the window to the
    //  top-left corner of the desktop.
    if (FAILED (hr) || (visible.right - visible.left) <= 0 || (visible.bottom - visible.top) <= 0)
    {
        return rect;
    }

    return visible;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::GetBorder
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::GetBorder (HWND hwnd)
{
    RECT  window  = {};
    RECT  visible = GetVisibleRect (hwnd);
    RECT  border  = {};



    if (hwnd == nullptr || !GetWindowRect (hwnd, &window))
    {
        return border;
    }

    border.left   = (std::max) (0L, visible.left   - window.left);
    border.top    = (std::max) (0L, visible.top    - window.top);
    border.right  = (std::max) (0L, window.right   - visible.right);
    border.bottom = (std::max) (0L, window.bottom  - visible.bottom);

    return border;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::ToWindowRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::ToWindowRect (HWND hwnd, const RECT & visible)
{
    return AddBorder (visible, GetBorder (hwnd));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::GetRestoredBorder
//
//  DWM returns the drawn thickness for hidden and maximized windows too.
//  Windows 10 doesn't have the attribute, and draws one pixel.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::GetRestoredBorder (HWND hwnd)
{
    constexpr UINT  kDefaultDrawnPx = 1;
    UINT            drawnPx         = 0;
    UINT            dpi             = DxuiDisplay::Get().GetDpiForWindow (hwnd);
    HRESULT         hr              = S_OK;
    int             framePx         = 0;



    hr      = DwmGetWindowAttribute (hwnd, DWMWA_VISIBLE_FRAME_BORDER_THICKNESS, &drawnPx, sizeof (drawnPx));
    drawnPx = SUCCEEDED (hr) ? drawnPx : kDefaultDrawnPx;
    framePx = DxuiDisplay::Get().GetSystemMetricsForDpi (SM_CXFRAME, dpi) +
              DxuiDisplay::Get().GetSystemMetricsForDpi (SM_CXPADDEDBORDER, dpi);

    return GetRestoredBorder (framePx, (int) drawnPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::GetRestoredBorder
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::GetRestoredBorder (int framePx, int drawnPx)
{
    LONG  margin = (std::max) (0, framePx - drawnPx);



    return RECT { margin, 0, margin, margin };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::AddBorder
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::AddBorder (const RECT & visible, const RECT & border)
{
    return RECT { visible.left   - border.left,
                  visible.top    - border.top,
                  visible.right  + border.right,
                  visible.bottom + border.bottom };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrame::RemoveBorder
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindowFrame::RemoveBorder (const RECT & window, const RECT & border)
{
    return RECT { window.left   + border.left,
                  window.top    + border.top,
                  window.right  - border.right,
                  window.bottom - border.bottom };
}
