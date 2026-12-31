#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CDebuggingOptionsPage
//
//  The C debugging tab of the debugger's Options: a check box that shows the
//  cc65 debug file notice again after "Don't show again" turned it off.
//
////////////////////////////////////////////////////////////////////////////////

class CDebuggingOptionsPage : public DxuiPropertyPage
{
public:
    static constexpr const wchar_t  * kpszNoticeLabel = L"Show the cc65 debug file notice";

    explicit CDebuggingOptionsPage (std::wstring title);

    void  SetNoticeShown (bool isShown);
    bool  IsNoticeShown  () const;

    void  Layout (const RECT & rect, const DxuiDpiScaler & scaler) override;

    // Test accessors.
    DxuiCheckbox  & GetNoticeCheckbox () { return m_notice; }

private:
    static constexpr int  kPagePadDp   = 16;
    static constexpr int  kRowHeightDp = 28;

    static RECT  MakeRect (int l, int t, int w, int h);

    DxuiCheckbox  m_notice;
};
