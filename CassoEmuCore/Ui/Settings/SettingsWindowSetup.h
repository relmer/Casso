#pragma once

#include "Pch.h"

class IWindowCloak;
struct GlobalUserPrefs;
enum class PrefsWindow;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsWindowSetup
//
//  What the Settings window and the Machine configuration window have in
//  common: their design size, their least size, and the parameters they are
//  created with. And what one does for the other while both are open: the
//  second to open is placed beside the first, and Settings is cloaked while
//  it is over the emulator's picture during a CRT preview.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsWindowSetup
{
public:
    // The width every page is laid out for, and the height a window without a
    // saved size opens at ahead of the fit to its pages.
    static constexpr int  kWidthDip  = 780;
    static constexpr int  kHeightDip = 880;

    // The least height the user can resize a window to. The pages scroll
    // vertically below their content height, so a few rows are visible between
    // the tab strip and OK / Cancel. They don't scroll sideways, so kWidthDip
    // is the least width.
    static constexpr int  kMinHeightDip = 480;

    static DxuiWindow::CreateParams  MakeCreateParams (const std::wstring    & title,
                                                       HINSTANCE               hInstance,
                                                       HWND                    ownerHwnd,
                                                       const GlobalUserPrefs & prefs,
                                                       PrefsWindow             window);

    // Where a window of sizePx opens beside the other window: down and to the
    // right of it by the caption's height, so both title bars are visible.
    // At the work area's right or bottom edge, it is to the left or above.
    static POINT  GetOffsetOrigin (const RECT & otherWindowRect, const RECT & workArea, int captionHeightPx, const SIZE & sizePx);

    // Moves a window to GetOffsetOrigin, on the other window's monitor. With
    // a null otherHwnd the window is not moved.
    static void   PlaceBeside     (HWND hwnd, HWND otherHwnd, int captionHeightPx);

    // Whether the Settings window covers any of the part of Machine
    // configuration the emulator's picture is visible through during a CRT
    // preview. Both rectangles are in screen pixels.
    static bool   IsOverReveal    (const RECT & settingsRect, const RECT & revealRect);

    // Cloaks Settings while a preview is active and it is over the reveal,
    // and uncloaks it otherwise.
    static void   UpdateCloak     (IWindowCloak & cloak, bool isPreviewActive, const RECT & settingsRect, const RECT & revealRect);

private:
    static LONG   ClampOrigin     (LONG origin, LONG lowEdge, LONG highEdge, LONG size);
};
