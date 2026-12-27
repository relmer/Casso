#include "Pch.h"

#include "Ui/Dialogs/DialogCheckboxExtra.h"
#include "Ui/Dialogs/DialogDefinition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DialogCheckboxExtra::DialogCheckboxExtra
//
////////////////////////////////////////////////////////////////////////////////

DialogCheckboxExtra::DialogCheckboxExtra (std::wstring label, bool isChecked, ChangeFn onChange, MakeTextFn makeText) :
    m_checkbox (std::move (label), isChecked),
    m_onChange (std::move (onChange)),
    m_makeText (std::move (makeText))
{
    m_focusable = true;
    m_checkbox.SetOnChange ([this] (bool isNowChecked) { OnToggle (isNowChecked); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialogCheckboxExtra::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DialogCheckboxExtra::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_checkbox.Layout (boundsPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialogCheckboxExtra::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DialogCheckboxExtra::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_checkbox.Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialogCheckboxExtra::OnToggle
//
////////////////////////////////////////////////////////////////////////////////

void DialogCheckboxExtra::OnToggle (bool isChecked)
{
    if (m_onChange)
    {
        m_onChange (isChecked);
    }

    if (m_updateText && m_makeText)
    {
        m_updateText (m_makeText());
    }
}
