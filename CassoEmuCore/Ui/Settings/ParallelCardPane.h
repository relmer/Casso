#pragma once

#include "Pch.h"

class DxuiHwndSource;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane
//
//  The options of a parallel printer card on the Slots page: what is
//  attached to the card's connector, the ImageWriter II or nothing. The
//  choice is staged in SettingsPanelState for the card in the pane's slot,
//  and takes effect on OK without a restart.
//
//  The pane adopts its controls into the panel that has it, and Layout
//  places them from a given point and returns the bottom.
//
////////////////////////////////////////////////////////////////////////////////

class ParallelCardPane
{
public:
    static constexpr int  kPrinterChoice = 0;
    static constexpr int  kNothingChoice = 1;

    using ChangeFn = std::function<void (HRESULT hr)>;

    ParallelCardPane();

    void  AdoptInto    (DxuiPanel & panel);
    void  SetPopupHost (DxuiHwndSource * host) { m_attached.SetPopupHost (host); }
    void  SetState     (SettingsPanelState * state) { m_state = state; }
    void  SetSlot      (int slot)              { m_slot = slot; }
    void  SetOnChange  (ChangeFn fn)           { m_onChange = std::move (fn); }
    void  SetVisible   (bool visible);
    void  Rebuild      ();
    int   Layout       (int x, int y, int labelWidth, int controlsWidth, int rowHeight, const DxuiDpiScaler & scaler);

    // The narrowest the controls can be with the longest choice whole.
    int   GetControlsMinWidthPx (const DxuiDpiScaler & scaler);

    const std::wstring  & GetLabel    () const { return m_label.GetText(); }
    DxuiComboBox        & GetDropdown ()       { return m_attached; }

private:
    void  OnPicked (int choice);

    SettingsPanelState  * m_state = nullptr;
    int                   m_slot  = 1;
    ChangeFn              m_onChange;
    DxuiLabel             m_label;
    DxuiComboBox          m_attached;
};
