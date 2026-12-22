#include "Pch.h"

#include "Ui/Debugger/CDebuggingOptionsPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CDebuggingOptionsPage::CDebuggingOptionsPage
//
////////////////////////////////////////////////////////////////////////////////

CDebuggingOptionsPage::CDebuggingOptionsPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    Adopt (m_notice);

    m_notice.SetLabel           (kpszNoticeLabel);
    m_notice.SetSingleLineLabel (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CDebuggingOptionsPage::SetNoticeShown
//
////////////////////////////////////////////////////////////////////////////////

void CDebuggingOptionsPage::SetNoticeShown (bool isShown)
{
    m_notice.SetChecked (isShown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CDebuggingOptionsPage::IsNoticeShown
//
////////////////////////////////////////////////////////////////////////////////

bool CDebuggingOptionsPage::IsNoticeShown() const
{
    return m_notice.IsChecked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CDebuggingOptionsPage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT CDebuggingOptionsPage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CDebuggingOptionsPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CDebuggingOptionsPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int  pad       = scaler.ToPx (kPagePadDp);
    int  rowHeight = scaler.ToPx (kRowHeightDp);
    int  innerW    = std::max (0, (int) (rect.right - rect.left) - pad * 2);



    m_notice.Layout (MakeRect (rect.left + pad, rect.top + pad, innerW, rowHeight), scaler);

    DxuiPanel::SetBounds (rect);

    SetContentHeightPx (GetLowestChildBottomPx() + pad - rect.top);
}





