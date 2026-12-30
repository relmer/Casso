#include "Pch.h"
#include "Ui/Debugger/PascalNoticeInfobar.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::PascalNoticeInfobar
//
////////////////////////////////////////////////////////////////////////////////

PascalNoticeInfobar::PascalNoticeInfobar (DxuiPanel & parent, ChangedFn onChanged) :
    m_onChanged (std::move (onChanged))
{
    m_bar         = parent.CreateChild<DxuiInfoBar>();
    m_closeButton = parent.CreateChild<DxuiButton> (s_kpszMdl2Cancel);

    m_bar->SetSeverity (DxuiInfoBar::Severity::Info);

    m_closeButton->SetGlyphFont (L"Segoe MDL2 Assets", DxuiToolbar::kCompactIconDip);
    m_closeButton->SetVariant   (DxuiButton::Variant::Toolbar);
    m_closeButton->SetTip       (L"Close");
    m_closeButton->SetOnClick   ([this] { OnCloseClicked(); });

    SetShown (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool PascalNoticeInfobar::Apply (const std::string & text)
{
    if (text == m_text)
    {
        return false;
    }

    m_text = text;
    m_bar->SetText (TextEncoding::Utf8ToWide (text));
    SetShown (!text.empty() && text != m_closed);

    if (!text.empty() && text != m_closed)
    {
        m_closed.clear();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::Place
//
//  Lays the infobar out across the top of `area` and returns its height in
//  pixels, zero while it is down.
//
////////////////////////////////////////////////////////////////////////////////

int PascalNoticeInfobar::Place (const RECT & area, const DxuiDpiScaler & scaler)
{
    int  buttonH = scaler.ToPx ((int) kButtonHeightDip);
    int  closeW  = scaler.ToPx ((int) kCloseWidthDip);
    int  edge    = scaler.ToPx ((int) kEdgeDip);
    int  closeX  = (int) area.right - edge - closeW;
    int  height  = 0;
    int  buttonY = 0;



    if (!IsShown())
    {
        return 0;
    }

    m_bar->SetTrailingReservePx ((float) (edge + closeW + scaler.ToPx ((int) kGapDip)));

    height = std::max ((int) std::ceil (m_bar->GetPreferredHeightPx ((float) (area.right - area.left), scaler)), buttonH + scaler.ToPx ((int) kBandPadDip) * 2);

    m_bar->Layout (RECT { area.left, area.top, area.right, area.top + height }, scaler);

    buttonY = area.top + (height - buttonH) / 2;
    m_closeButton->Layout (RECT { closeX, buttonY, closeX + closeW, buttonY + buttonH }, scaler);

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::OwnsControl
//
////////////////////////////////////////////////////////////////////////////////

bool PascalNoticeInfobar::OwnsControl (const IDxuiControl * control) const
{
    return control != nullptr && (control == m_bar || control == m_closeButton);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::GetButtonAt
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * PascalNoticeInfobar::GetButtonAt (POINT atDip) const
{
    return (IsShown() && m_closeButton->HitTest (atDip.x, atDip.y)) ? m_closeButton : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::RouteMouse
//
//  A press goes to the button under the pointer, and the other events go to the
//  button wherever the pointer is, for its hover and for a release that ends a
//  press.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalNoticeInfobar::RouteMouse (const DxuiMouseEvent & ev)
{
    bool  isPress = ev.kind == DxuiMouseEventKind::Down;
    bool  isOver  = GetButtonAt (ev.positionDip) != nullptr;



    if (!IsShown() || (isPress && !isOver))
    {
        return false;
    }

    return m_closeButton->OnMouse (ev) || isPress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::SetShown
//
////////////////////////////////////////////////////////////////////////////////

void PascalNoticeInfobar::SetShown (bool isShown)
{
    m_bar->SetVisible         (isShown);
    m_closeButton->SetVisible (isShown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar::OnCloseClicked
//
////////////////////////////////////////////////////////////////////////////////

void PascalNoticeInfobar::OnCloseClicked()
{
    m_closed = m_text;
    SetShown (false);
    m_onChanged();
}
