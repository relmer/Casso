#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptionsPage
//
//  The General tab of the debugger's Options (FR-436): a check box that
//  turns the topic walkthroughs that open by themselves on or off, and a
//  button that marks every topic not seen when the sheet's OK is clicked.
//
////////////////////////////////////////////////////////////////////////////////

class WalkthroughOptionsPage : public DxuiPropertyPage
{
public:
    static constexpr const wchar_t  * kpszAutoLabel  = L"Show walkthroughs automatically";
    static constexpr const wchar_t  * kpszResetLabel = L"Reset walkthroughs";

    explicit WalkthroughOptionsPage (std::wstring title);

    void  SetAutoWalkthroughs (bool isAuto);
    bool  IsAutoWalkthroughs  () const;
    bool  IsResetChosen       () const { return m_isResetChosen; }

    void  Layout (const RECT & rect, const DxuiDpiScaler & scaler) override;

    // Test accessors.
    DxuiCheckbox  & GetAutoCheckbox () { return m_auto; }
    DxuiButton    & GetResetButton  () { return m_reset; }

private:
    static constexpr int  kPagePadDp     = 16;
    static constexpr int  kRowHeightDp   = 28;
    static constexpr int  kRowGapDp      = 12;
    static constexpr int  kButtonWidthDp = 160;

    DxuiCheckbox  m_auto;
    DxuiButton    m_reset          { kpszResetLabel };
    bool          m_isResetChosen  = false;
};
