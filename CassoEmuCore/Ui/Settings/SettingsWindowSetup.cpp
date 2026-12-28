#include "Pch.h"

#include "SettingsWindowSetup.h"

#include "Config/GlobalUserPrefs.h"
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
