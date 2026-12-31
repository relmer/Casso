#include "Pch.h"

#include "SettingsSheetSize.h"

#include "Config/GlobalUserPrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetInitialSizeDip
//
//  The maximum depends on the pages' content, which is not known until they
//  are laid out, so it is applied once the sheet exists; the monitor's work
//  area is applied as the window is created.
//
////////////////////////////////////////////////////////////////////////////////

SIZE SettingsSheetSize::GetInitialSizeDip (const GlobalUserPrefs & prefs, PrefsWindow window, const SIZE & designDip, const SIZE & minDip)
{
    bool  isMachineConfig = window == PrefsWindow::MachineConfig;
    int   widthDip        = isMachineConfig ? prefs.machineConfigWidthDip  : prefs.settingsWidthDip;
    int   heightDip       = isMachineConfig ? prefs.machineConfigHeightDip : prefs.settingsHeightDip;
    bool  isRemembered    = widthDip > 0 && heightDip > 0;
    SIZE  sizeDip         = isRemembered ? SIZE { widthDip, heightDip } : designDip;



    return DxuiWindowSizeMath::ClampSize (sizeDip, minDip, sizeDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryStoreSizeDip
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheetSize::TryStoreSizeDip (GlobalUserPrefs & prefs, PrefsWindow window, const SIZE & sizeDip)
{
    bool    isMachineConfig = window == PrefsWindow::MachineConfig;
    int   & widthDip        = isMachineConfig ? prefs.machineConfigWidthDip  : prefs.settingsWidthDip;
    int   & heightDip       = isMachineConfig ? prefs.machineConfigHeightDip : prefs.settingsHeightDip;
    bool    isSame          = widthDip == sizeDip.cx && heightDip == sizeDip.cy;



    widthDip  = sizeDip.cx;
    heightDip = sizeDip.cy;

    return !isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PxToDip
//
////////////////////////////////////////////////////////////////////////////////

SIZE SettingsSheetSize::PxToDip (const SIZE & sizePx, UINT dpi)
{
    return SIZE { MulDiv (sizePx.cx, USER_DEFAULT_SCREEN_DPI, (int) dpi),
                  MulDiv (sizePx.cy, USER_DEFAULT_SCREEN_DPI, (int) dpi) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DipToPx
//
////////////////////////////////////////////////////////////////////////////////

SIZE SettingsSheetSize::DipToPx (const SIZE & sizeDip, UINT dpi)
{
    return SIZE { MulDiv (sizeDip.cx, (int) dpi, USER_DEFAULT_SCREEN_DPI),
                  MulDiv (sizeDip.cy, (int) dpi, USER_DEFAULT_SCREEN_DPI) };
}
