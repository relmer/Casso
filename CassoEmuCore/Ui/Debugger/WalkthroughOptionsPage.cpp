#include "Pch.h"

#include "Ui/Debugger/WalkthroughOptionsPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptionsPage::WalkthroughOptionsPage
//
//  Reset walkthroughs is chosen once, and is disabled after.
//
////////////////////////////////////////////////////////////////////////////////

WalkthroughOptionsPage::WalkthroughOptionsPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    Adopt (m_auto);
    Adopt (m_reset);

    m_auto.SetLabel           (kpszAutoLabel);
    m_auto.SetSingleLineLabel (true);

    m_reset.SetOnClick ([this]()
    {
        m_isResetChosen = true;
        m_reset.SetEnabled (false);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptionsPage::SetAutoWalkthroughs
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughOptionsPage::SetAutoWalkthroughs (bool isAuto)
{
    m_auto.SetChecked (isAuto);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptionsPage::IsAutoWalkthroughs
//
////////////////////////////////////////////////////////////////////////////////

bool WalkthroughOptionsPage::IsAutoWalkthroughs() const
{
    return m_auto.IsChecked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptionsPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughOptionsPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int   pad       = scaler.ToPx (kPagePadDp);
    int   rowHeight = scaler.ToPx (kRowHeightDp);
    int   innerW    = std::max (0, (int) (rect.right - rect.left) - pad * 2);
    RECT  autoRect  = { rect.left + pad, rect.top + pad, rect.left + pad + innerW, rect.top + pad + rowHeight };
    RECT  resetRect = { autoRect.left, autoRect.bottom + scaler.ToPx (kRowGapDp), autoRect.left + scaler.ToPx (kButtonWidthDp), 0 };



    resetRect.bottom = resetRect.top + rowHeight;

    m_auto.Layout  (autoRect,  scaler);
    m_reset.Layout (resetRect, scaler);

    DxuiPanel::SetBounds (rect);

    SetContentHeightPx (GetLowestChildBottomPx() + pad - rect.top);
}
