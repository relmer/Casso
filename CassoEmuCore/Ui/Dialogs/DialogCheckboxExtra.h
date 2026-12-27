#pragma once

#include "Pch.h"

#include "Ui/Dialogs/IDialogBodyExtra.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DialogCheckboxExtra
//
//  A checkbox below a dialog's text, for an option the text depends on. The
//  text is made again by `makeText` after each change.
//
////////////////////////////////////////////////////////////////////////////////

class DialogCheckboxExtra : public IDialogBodyExtra
{
public:
    using ChangeFn   = std::function<void (bool isChecked)>;
    using MakeTextFn = std::function<std::vector<DialogTextRun> ()>;

    DialogCheckboxExtra (std::wstring label, bool isChecked, ChangeFn onChange, MakeTextFn makeText);

    // IDialogBodyExtra
    DialogExtraPlacement  GetPlacement     () const override                { return DialogExtraPlacement::Below; }
    int                   GetHeightDip     () const override                { return kHeightDip; }
    void                  AttachToWindow   (DxuiWindow & window) override   { (void) window; }
    void                  DetachFromWindow () override                      {}
    void                  SetTextUpdater   (TextUpdateFn update) override   { m_updateText = std::move (update); }

    // IDxuiControl
    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override  { return m_checkbox.OnMouse (ev); }
    bool                OnKey             (const DxuiKeyEvent & ev) override    { return m_checkbox.OnKey (ev); }
    void                OnFocusChanged    (bool isFocused) override             { m_checkbox.OnFocusChanged (isFocused); }
    std::wstring        GetAccessibleName () const override                     { return m_checkbox.GetAccessibleName(); }
    DxuiAccessibleRole  GetAccessibleRole () const override                     { return m_checkbox.GetAccessibleRole(); }

    static constexpr int  kHeightDip = 24;

private:
    void  OnToggle (bool isChecked);

    DxuiCheckbox  m_checkbox;
    ChangeFn      m_onChange;
    MakeTextFn    m_makeText;
    TextUpdateFn  m_updateText;
};
