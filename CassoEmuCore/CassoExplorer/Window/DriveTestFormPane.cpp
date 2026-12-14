#include "Pch.h"

#include "CassoExplorer/Window/DriveTestFormPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::DriveTestFormPane
//
////////////////////////////////////////////////////////////////////////////////

DriveTestFormPane::DriveTestFormPane (IDriveTestHost & host)
    : m_host (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::~DriveTestFormPane
//
////////////////////////////////////////////////////////////////////////////////

DriveTestFormPane::~DriveTestFormPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Create
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Create()
{
    CreatePanel();

    m_panel->SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreatePanel
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::CreatePanel()
{
    m_panel = m_host.GetChildPanel().CreateChild<DxuiScrollPanel>();
    m_panel->SetLineStepPx (ToPx (kRowHeightDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Rebuild
//
//  The panel is removed and made again, since a scroll panel has the places
//  of its earlier children.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Rebuild()
{
    HRESULT  hr = S_OK;



    ClearFocus();
    m_stops.clear();

    m_isRebuildPending = false;

    if (m_panel != nullptr)
    {
        hr = m_host.GetChildPanel().Remove (m_panel);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    CreatePanel();
    CreateControls();

    m_isVisible = true;

    Layout (m_content);
    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::RequestRebuild
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::RequestRebuild()
{
    m_isRebuildPending = true;

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::ApplyPending
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::ApplyPending()
{
    if (m_isRebuildPending && m_isVisible)
    {
        Rebuild();
    }

    m_isRebuildPending = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Layout
//
//  One column no wider than kPageWidthDip. The panel scrolls the controls
//  when they run past the pane, with its scrollbar in the strip at the right
//  edge.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Layout (const RECT & content)
{
    const DxuiDpiScaler  & scaler = m_host.GetScaler();
    int                    pad    = ToPx (kPaddingDip);
    int                    barW   = scaler.ToPx (DxuiScrollPanel::kScrollbarWidthDip);
    int                    left   = content.left + pad;
    int                    right  = (std::max) (left, (std::min) ((int) content.right - pad - barW, left + ToPx (kPageWidthDip)));
    int                    top    = content.top + pad;



    m_content = content;

    if (m_panel != nullptr)
    {
        PlaceControls (left, right, top);

        m_panel->Layout (content, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Hide
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Hide()
{
    ClearFocus();

    m_isVisible        = false;
    m_isRebuildPending = false;

    if (m_panel != nullptr)
    {
        m_panel->SetVisible (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::AddStop
//
//  A control that Tab visits, in the order added.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::AddStop (IDxuiControl & control)
{
    m_stops.push_back (&control);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::IsUsable
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::IsUsable (const IDxuiControl & control)
{
    return control.IsVisible() && control.IsEnabled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::GetNextStop
//
//  The index of the visible, enabled stop after or before `from`; -1 past
//  the last or first.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::GetNextStop (int from, bool backward) const
{
    int  step = backward ? -1 : 1;
    int  at   = from + step;



    while (at >= 0 && at < (int) m_stops.size() && !IsUsable (*m_stops[(size_t) at]))
    {
        at += step;
    }

    return (at >= 0 && at < (int) m_stops.size()) ? at : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::FocusAt
//
//  -1 takes focus off every control. The focused control is scrolled into
//  view and draws its focus rectangle.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::FocusAt (int index)
{
    bool  hasPrevious = m_focused >= 0 && m_focused < (int) m_stops.size();
    bool  hasNext     = index >= 0 && index < (int) m_stops.size();



    if (hasPrevious)
    {
        m_stops[(size_t) m_focused]->OnFocusChanged (false);
    }

    m_focused = hasNext ? index : -1;

    if (hasNext)
    {
        m_stops[(size_t) index]->SetFocusCueVisible (true);
        m_stops[(size_t) index]->OnFocusChanged (true);

        m_panel->RevealDescendant (*m_stops[(size_t) index]);
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::ClearFocus
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::ClearFocus()
{
    if (m_focused >= 0)
    {
        FocusAt (-1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::FocusAtPoint
//
//  A click on a stop focuses it, so the keys that follow go to it. A click
//  on anything else does not move focus.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::FocusAtPoint (POINT point)
{
    for (int index = 0; index < (int) m_stops.size(); index++)
    {
        RECT  bounds = m_stops[(size_t) index]->GetBounds();
        bool  isHit  = IsUsable (*m_stops[(size_t) index]) && PtInRect (&bounds, point);



        if (isHit && index != m_focused)
        {
            FocusAt (index);
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::HandleFocusEntered
//
//  Focus goes to the first stop for Tab, or the last for Shift+Tab.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::HandleFocusEntered (bool forward)
{
    int  from = forward ? -1 : (int) m_stops.size();



    if (!m_isVisible)
    {
        return;
    }

    ClearFocus();
    FocusAt (GetNextStop (from, !forward));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::HandleTabKey
//
//  False once the walk passes the first or last stop, so the walk moves on
//  to the next part of the window.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::HandleTabKey (const DxuiKeyEvent & ev)
{
    int  next = -1;



    if (!m_isVisible || m_focused < 0)
    {
        return false;
    }

    next = GetNextStop (m_focused, ev.shift);

    if (next < 0)
    {
        ClearFocus();
        return false;
    }

    FocusAt (next);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::GetFocusedControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestFormPane::GetFocusedControl() const
{
    bool  hasFocus = m_focused >= 0 && m_focused < (int) m_stops.size();



    return hasFocus ? m_stops[(size_t) m_focused] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::HandleKey
//
//  Enter and Space press a focused button. Left and Right move to the next
//  button of the row. Every other key, and the typed characters, go to the
//  focused control.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::HandleKey (const DxuiKeyEvent & ev)
{
    IDxuiControl  * control   = GetFocusedControl();
    DxuiButton    * button    = dynamic_cast<DxuiButton *> (control);
    bool            isDown    = ev.kind == DxuiKeyEventKind::Down;
    bool            isPlain   = !ev.ctrl && !ev.alt;
    bool            isBack    = ev.vk == VK_LEFT || ev.vk == VK_UP;
    bool            isArrow   = isBack || ev.vk == VK_RIGHT || ev.vk == VK_DOWN;
    bool            isPress   = ev.vk == VK_RETURN || ev.vk == VK_SPACE;
    bool            isHandled = false;
    int             next      = -1;



    if (!m_isVisible || control == nullptr)
    {
        return false;
    }

    if (button != nullptr && isDown && isPlain && isPress)
    {
        button->Click();
        isHandled = true;
    }
    else if (button != nullptr && isDown && isPlain && isArrow)
    {
        next = GetNextStop (m_focused, isBack);

        if (next >= 0 && dynamic_cast<DxuiButton *> (m_stops[(size_t) next]) != nullptr && m_stops[(size_t) next]->GetBounds().top == button->GetBounds().top)
        {
            FocusAt (next);
        }

        isHandled = true;
    }
    else if (button == nullptr)
    {
        isHandled = control->OnKey (ev);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateLabel
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * DriveTestFormPane::CreateLabel (const std::wstring & text, DxuiTextRole role)
{
    DxuiLabel  * label = m_panel->CreateChild<DxuiLabel>();



    label->SetText     (text);
    label->SetTextRole (role);

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateHeading
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * DriveTestFormPane::CreateHeading (const std::wstring & text)
{
    DxuiLabel  * label = CreateLabel (text, DxuiTextRole::Heading);



    label->SetFontSizeDip (kHeadingFontDip);
    label->SetFontWeight  (DxuiFontWeight::SemiBold);

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::ToPx
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::ToPx (int dip) const
{
    return m_host.GetScaler().ToPx (dip);
}





