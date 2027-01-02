#include "Pch.h"

#include "SettingsWindowSetup.h"

#include "Config/GlobalUserPrefs.h"
#include "IWindowCloak.h"
#include "SettingsSheetSize.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MakeCreateParams
//
//  The window opens at the size the user last left it at, or at the design
//  size. The work area is applied as the window is created; once the pages
//  have been laid out it is fitted to their content.
//
//  It is presented without waiting for vblank: it shares the UI thread with
//  the emulator window's vsynced present, and a live-preview drag repaints it
//  on every mouse move. With the default interval of 1 each of those repaints
//  stacks a second vblank wait onto the thread and starves the emulator's
//  present cadence. Windowed flip-model presents are composed by DWM at vsync
//  either way, so 0 does not tear.
//
//  It is centered on the emulator window rather than wherever the OS would
//  drop it, which for a WS_POPUP window is the top-left corner of the primary
//  monitor, and clamped to the emulator's monitor.
//
//  The app icon is loaded LR_SHARED, which returns a process-cached handle
//  needing no DestroyIcon.
//
////////////////////////////////////////////////////////////////////////////////

DxuiWindow::CreateParams SettingsWindowSetup::MakeCreateParams (
    const std::wstring    & title,
    HINSTANCE               hInstance,
    HWND                    ownerHwnd,
    const GlobalUserPrefs & prefs,
    PrefsWindow             window)
{
    DxuiWindow::CreateParams  params;



    params.title                    = title;
    params.hInstance                = hInstance;
    params.ownerHwnd                = ownerHwnd;
    params.minSizeDip               = { kWidthDip, kMinHeightDip };
    params.initialSizeDip           = SettingsSheetSize::GetInitialSizeDip (prefs, window, { kWidthDip, kHeightDip }, params.minSizeDip);
    params.resizable                = true;
    params.insetContentBelowCaption = true;   // tab strip sits below the caption
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.presentSyncInterval      = 0;
    params.composited               = true;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;
    params.appIconBig               = (HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO),
                                                          IMAGE_ICON, GetSystemMetrics (SM_CXICON),
                                                          GetSystemMetrics (SM_CYICON),
                                                          LR_DEFAULTCOLOR | LR_SHARED);
    params.appIconSmall             = (HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO),
                                                          IMAGE_ICON, GetSystemMetrics (SM_CXSMICON),
                                                          GetSystemMetrics (SM_CYSMICON),
                                                          LR_DEFAULTCOLOR | LR_SHARED);

    return params;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOffsetOrigin
//
//  The vertical offset is what makes both title bars visible. With less than
//  a caption's height between the other window and the work area's bottom
//  edge, this one opens above it. The same rule applies to the horizontal
//  offset and the right edge.
//
////////////////////////////////////////////////////////////////////////////////

POINT SettingsWindowSetup::GetOffsetOrigin (const RECT & otherWindowRect, const RECT & workArea, int captionHeightPx, const SIZE & sizePx)
{
    POINT  origin = {};



    origin.x = ClampOrigin (otherWindowRect.left + captionHeightPx, workArea.left, workArea.right,  sizePx.cx);
    origin.y = ClampOrigin (otherWindowRect.top  + captionHeightPx, workArea.top,  workArea.bottom, sizePx.cy);

    if (origin.x - otherWindowRect.left < captionHeightPx)
    {
        origin.x = ClampOrigin (otherWindowRect.left - captionHeightPx, workArea.left, workArea.right, sizePx.cx);
    }

    if (origin.y - otherWindowRect.top < captionHeightPx)
    {
        origin.y = ClampOrigin (otherWindowRect.top - captionHeightPx, workArea.top, workArea.bottom, sizePx.cy);
    }

    return origin;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClampOrigin
//
//  One coordinate of an origin, moved so that a window of `size` is between
//  the two edges. A window larger than the work area starts at the low edge.
//
////////////////////////////////////////////////////////////////////////////////

LONG SettingsWindowSetup::ClampOrigin (LONG origin, LONG lowEdge, LONG highEdge, LONG size)
{
    return std::max (lowEdge, std::min (origin, highEdge - size));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlaceBeside
//
////////////////////////////////////////////////////////////////////////////////

void SettingsWindowSetup::PlaceBeside (HWND hwnd, HWND otherHwnd, int captionHeightPx)
{
    HRESULT      hr        = S_OK;
    RECT         rect      = {};
    RECT         otherRect = {};
    MONITORINFO  monitor   = { sizeof (monitor) };
    POINT        origin    = {};
    BOOL         isOk      = FALSE;



    BAIL_OUT_IF (hwnd == nullptr || otherHwnd == nullptr, S_OK);

    isOk = GetWindowRect (hwnd, &rect);
    CWRA (isOk);

    isOk = GetWindowRect (otherHwnd, &otherRect);
    CWRA (isOk);

    isOk = GetMonitorInfoW (MonitorFromWindow (otherHwnd, MONITOR_DEFAULTTONEAREST), &monitor);
    CWRA (isOk);

    origin = GetOffsetOrigin (otherRect, monitor.rcWork, captionHeightPx, SIZE { rect.right - rect.left, rect.bottom - rect.top });

    isOk = SetWindowPos (hwnd, nullptr, origin.x, origin.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    CWRA (isOk);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOverPicture
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsWindowSetup::IsOverPicture (const RECT & settingsRect, const RECT & pictureRect)
{
    RECT  overlap = {};



    return IntersectRect (&overlap, &settingsRect, &pictureRect) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateCloak
//
////////////////////////////////////////////////////////////////////////////////

void SettingsWindowSetup::UpdateCloak (IWindowCloak & cloak, bool isPreviewActive, const RECT & settingsRect, const RECT & pictureRect)
{
    bool  isOver = isPreviewActive && IsOverPicture (settingsRect, pictureRect);



    if (cloak.IsCloaked() != isOver)
    {
        cloak.SetCloaked (isOver);
    }
}
