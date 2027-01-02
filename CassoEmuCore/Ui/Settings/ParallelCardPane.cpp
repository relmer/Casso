#include "Pch.h"

#include "Ui/Settings/ParallelCardPane.h"
#include "Ui/Settings/SettingsPanelState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::ParallelCardPane
//
////////////////////////////////////////////////////////////////////////////////

ParallelCardPane::ParallelCardPane()
{
    m_label.SetText     (L"Attached:");
    m_attached.SetItems ({ L"ImageWriter II", L"Nothing" });
    m_attached.SetSelect ([this] (int choice) { OnPicked (choice); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::AdoptInto
//
////////////////////////////////////////////////////////////////////////////////

void ParallelCardPane::AdoptInto (DxuiPanel & panel)
{
    panel.Adopt (m_label);
    panel.Adopt (m_attached);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void ParallelCardPane::SetVisible (bool visible)
{
    m_label.SetVisible    (visible);
    m_attached.SetVisible (visible);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::Rebuild
//
//  The dropdown from the staged card in the pane's slot.
//
////////////////////////////////////////////////////////////////////////////////

void ParallelCardPane::Rebuild()
{
    bool  hasPrinter = m_state != nullptr && m_state->HasParallelPrinter (m_slot);



    m_attached.SetSelected (hasPrinter ? kPrinterChoice : kNothingChoice);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::Layout
//
////////////////////////////////////////////////////////////////////////////////

int ParallelCardPane::Layout (int x, int y, int labelWidth, int controlsWidth, int rowHeight, const DxuiDpiScaler & scaler)
{
    m_label.Layout    ({ x, y, x + labelWidth, y + rowHeight }, scaler);
    m_attached.Layout ({ x + labelWidth, y, x + labelWidth + controlsWidth, y + rowHeight }, scaler);

    return y + rowHeight;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::GetControlsMinWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int ParallelCardPane::GetControlsMinWidthPx (const DxuiDpiScaler & scaler)
{
    float  textPx = 0.0f;



    m_attached.Layout (m_attached.GetBounds(), scaler);

    for (const std::wstring & item : m_attached.GetItems())
    {
        textPx = std::max (textPx, m_attached.MeasureTextPx (item));
    }

    return m_attached.GetWidthForTextPx (textPx, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPane::OnPicked
//
////////////////////////////////////////////////////////////////////////////////

void ParallelCardPane::OnPicked (int choice)
{
    HRESULT  hr = E_FAIL;



    if (m_state != nullptr)
    {
        hr = m_state->SetParallelPrinter (m_slot, choice == kPrinterChoice);
    }

    if (m_onChange)
    {
        m_onChange (hr);
    }
}
