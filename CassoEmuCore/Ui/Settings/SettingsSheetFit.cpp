#include "Pch.h"

#include "SettingsSheetFit.h"

#include "Config/GlobalUserPrefs.h"
#include "SettingsSheetSize.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FitToContent
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheetFit::FitToContent()
{
    m_window.GetSizer().ResizeToMaxSize (DxuiWindow::MaxSizeMode::Fit);
    m_fittedSizeDip = GetSizeDip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FollowContent
//
//  The window is never larger than its tallest and widest pages need, and a
//  page scrolls only when the monitor is too small for it. So the window
//  shrinks when a machine with fewer options is picked, and grows when a page
//  gains some, such as the Controllers page with a controller attached.
//
//  A window the user made smaller stays that size until its content is
//  smaller yet. A page's minimum width applies even after a resize, so
//  nothing on it is cut short. Whether the user resized the window is read
//  first, because growing to that minimum changes the size too.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheetFit::FollowContent()
{
    bool  isUserResized = IsUserResized();



    m_window.GetSizer().GrowToMinSize();

    if (isUserResized)
    {
        m_window.GetSizer().ResizeToMaxSize (DxuiWindow::MaxSizeMode::Shrink);
        return;
    }

    m_window.GetSizer().ResizeToMaxSize (DxuiWindow::MaxSizeMode::Follow);
    m_fittedSizeDip = GetSizeDip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryStoreResizedSize
//
//  Only a size the user changed is stored. One the window merely opened at,
//  such as the design size fitted to a small screen, would otherwise pin it
//  there on every larger screen after.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheetFit::TryStoreResizedSize (GlobalUserPrefs & prefs) const
{
    if (!IsUserResized())
    {
        return false;
    }

    return SettingsSheetSize::TryStoreSizeDip (prefs, m_prefsWindow, GetSizeDip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsUserResized
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheetFit::IsUserResized() const
{
    SIZE  sizeDip = GetSizeDip();



    return sizeDip.cx != m_fittedSizeDip.cx || sizeDip.cy != m_fittedSizeDip.cy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSizeDip
//
//  The window's size in DIPs at its current DPI, or zero before it exists.
//
////////////////////////////////////////////////////////////////////////////////

SIZE SettingsSheetFit::GetSizeDip() const
{
    HRESULT  hr     = S_OK;
    HWND     hwnd   = m_window.GetHwnd();
    RECT     rect   = {};
    SIZE     result = {};
    BOOL     gotIt  = FALSE;



    CBRA (hwnd != nullptr);

    gotIt = GetWindowRect (hwnd, &rect);
    CWRA (gotIt);

    result = SettingsSheetSize::PxToDip (SIZE { rect.right - rect.left, rect.bottom - rect.top }, m_window.GetDpi());

Error:
    return result;
}
