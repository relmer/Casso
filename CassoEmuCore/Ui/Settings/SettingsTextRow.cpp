#include "Pch.h"

#include "Ui/Settings/SettingsRowPanel.h"
#include "Ui/Settings/SettingsTextRow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTextRow::SettingsTextRow
//
////////////////////////////////////////////////////////////////////////////////

SettingsTextRow::SettingsTextRow()
{
    SetFocusable (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTextRow::Layout
//
////////////////////////////////////////////////////////////////////////////////

void SettingsTextRow::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    m_scaler = scaler;

    SetBounds (boundsDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTextRow::Paint
//
//  The text starts where a dropdown's text would in the same box, and is
//  cut short with an ellipsis when it is wider than the box. The focus ring
//  is drawn around the text.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsTextRow::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT       hr      = S_OK;
    RECT          bounds  = GetBounds();
    float         fontPx  = m_scaler.ToPxf (SettingsRowPanel::kTextDip);
    float         left    = (float) bounds.left + m_scaler.ToPxf ((float) DxuiComboBox::kTextInsetDip);
    float         width   = (float) bounds.right - left;
    float         height  = (float) (bounds.bottom - bounds.top);
    std::wstring  drawn;



    if (!IsVisible() || width <= 0.0f)
    {
        return;
    }

    drawn = DxuiTextElide::ToWidth (text, m_text, fontPx, DxuiTheme::GetUiFace(), width, DxuiElide::Tail);

    hr = text.DrawString (drawn.c_str(), left, (float) bounds.top, width, height, theme.Foreground(), fontPx,
                          DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (m_focused && IsFocusCueVisible())
    {
        DxuiFocusRing::AroundRun (painter, text, drawn, fontPx, DxuiTheme::GetUiFace(), left, left, (float) bounds.top, height, 0.0f, m_scaler, theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTextRow::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsTextRow::OnKey (const DxuiKeyEvent & ev)
{
    bool  isMove = ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_UP || ev.vk == VK_DOWN);



    if (isMove && m_onMove)
    {
        m_onMove ((ev.vk == VK_UP) ? -1 : 1);
    }

    return isMove;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTextRow::OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void SettingsTextRow::OnFocusChanged (bool focused)
{
    m_focused = focused;

    if (focused && m_onFocus)
    {
        m_onFocus();
    }
}
