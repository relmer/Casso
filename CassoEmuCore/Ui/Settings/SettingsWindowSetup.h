#pragma once

#include "Pch.h"

struct GlobalUserPrefs;
enum class PrefsWindow;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsWindowSetup
//
//  What the Settings window and the Machine configuration window have in
//  common: their design size, their least size, and the parameters they are
//  created with.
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
};
