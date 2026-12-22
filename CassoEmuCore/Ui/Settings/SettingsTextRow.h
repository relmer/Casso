#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTextRow
//
//  A row's value on a page with a row list, for a row whose options are all
//  in the panel: one line of text that is a tab stop. Taking the focus
//  selects the row, and Up and Down move to the row above or below.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsTextRow : public IDxuiControl
{
public:
    using FocusFn = std::function<void()>;
    using MoveFn  = std::function<void (int delta)>;

    SettingsTextRow();

    void                  SetText    (const std::wstring & text) { m_text = text; }
    const std::wstring &  GetText    () const { return m_text; }
    void                  SetOnFocus (FocusFn fn) { m_onFocus = std::move (fn); }
    void                  SetOnMove  (MoveFn fn)  { m_onMove = std::move (fn); }
    void                  SetFocused (bool focused) { m_focused = focused; }
    bool                  IsFocused  () const { return m_focused; }

    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnKey             (const DxuiKeyEvent & ev) override;
    void                OnFocusChanged    (bool focused) override;
    std::wstring        GetAccessibleName () const override { return m_text; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }

private:
    std::wstring   m_text;
    FocusFn        m_onFocus;
    MoveFn         m_onMove;
    DxuiDpiScaler  m_scaler;
    bool           m_focused = false;
};
