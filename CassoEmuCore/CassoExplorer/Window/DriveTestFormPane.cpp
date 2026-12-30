#include "Pch.h"

#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DiskPicture.h"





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
    CreatePanels();
    ShowPanels (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::AddPanel
//
////////////////////////////////////////////////////////////////////////////////

DxuiScrollPanel * DriveTestFormPane::AddPanel()
{
    DxuiScrollPanel  * panel = m_host.GetChildPanel().CreateChild<DxuiScrollPanel>();



    panel->SetLineStepPx (ToPx (kRowHeightDip));

    return panel;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::RemovePanel
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::RemovePanel (DxuiScrollPanel *& panel)
{
    HRESULT  hr = S_OK;



    if (panel != nullptr)
    {
        hr = m_host.GetChildPanel().Remove (panel);
        IGNORE_RETURN_VALUE (hr, S_OK);

        panel = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreatePanels
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::CreatePanels()
{
    m_panel = AddPanel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::RemovePanels
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::RemovePanels()
{
    RemovePanel (m_panel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::ShowPanels
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::ShowPanels (bool isShown)
{
    if (m_panel != nullptr)
    {
        m_panel->SetVisible (isShown);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateAreas
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::CreateAreas()
{
    CreateControls();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::LayoutAreas
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::LayoutAreas (const RECT & content, int left, int right)
{
    PlaceControls (left, right, content.top + ToPx (kPaddingDip));

    m_panel->Layout (content, m_host.GetScaler());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Rebuild
//
//  The panels are removed and made again, since a scroll panel has the places
//  of its earlier children.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Rebuild()
{
    ClearFocus();
    m_stops.clear();
    m_header.reset();

    m_helpLink         = nullptr;
    m_isRebuildPending = false;

    RemovePanels();
    CreatePanels();
    CreateAreas();

    m_isVisible = true;

    Layout (m_content);
    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateHelpLink
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::CreateHelpLink (const std::string & section)
{
    if (!m_onHelp || section.empty())
    {
        return;
    }

    m_helpLink = m_panel->CreateChild<DxuiButton> (kHelpLinkText);
    m_helpLink->SetVariant      (DxuiButton::Variant::Link);
    m_helpLink->SetLinkCentered (true);
    m_helpLink->SetOnClick      ([this, section]() { m_onHelp (section); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::PlaceHelpLink
//
//  The link's text is in line with the text above it, so its edge is to the left of
//  that.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::PlaceHelpLink (int left, int top)
{
    int  inset  = ToPx (kHelpInsetDip);
    int  height = ToPx (kHelpHeightDip);
    int  width  = 0;



    if (m_helpLink == nullptr)
    {
        return top;
    }

    width = GetButtonWidthPx (kHelpLinkText) - 2 * ToPx (kButtonPadDip) + 2 * inset;
    m_panel->PlaceChild (*m_helpLink, RECT { left - inset, top, left - inset + width, top + height });

    return top + height + ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::GetHelpLinkRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveTestFormPane::GetHelpLinkRect() const
{
    RECT  shown = {};
    RECT  link  = {};
    RECT  view  = {};



    if (m_helpLink != nullptr && m_helpLink->GetParent() != nullptr && m_helpLink->IsVisible())
    {
        link = m_helpLink->GetBounds();
        view = m_helpLink->GetParent()->GetBounds();
        IntersectRect (&shown, &link, &view);
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::ClipToPanel
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveTestFormPane::ClipToPanel (const RECT & rect) const
{
    RECT  view    = (m_panel != nullptr) ? m_panel->GetBounds() : RECT {};
    RECT  clipped = {};



    IntersectRect (&clipped, &rect, &view);

    return clipped;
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
//  The control with the focus is deleted in the rebuild, so the focus moves
//  to a new one. A rename or an open list delays the rebuild to its end.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::ApplyPending()
{
    IDxuiControl  * focused  = GetFocusedControl();
    bool            hasFocus = focused != nullptr;
    int             index    = m_focused;
    std::string     kind;



    if (IsEditing())
    {
        return;
    }

    if (hasFocus)
    {
        kind = typeid (*focused).name();
    }

    if (m_isRebuildPending && m_isVisible)
    {
        Rebuild();

        if (hasFocus)
        {
            RestoreFocus (index, kind);
        }
    }

    m_isRebuildPending = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Tick
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Tick (int64_t nowMs)
{
    if (m_panel != nullptr && m_isVisible)
    {
        m_panel->Tick (nowMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::Layout
//
//  One column no wider than kPageWidthDip, with a scrollbar in the strip at the
//  right edge when the controls run past the pane.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::Layout (const RECT & content)
{
    const DxuiDpiScaler  & scaler = m_host.GetScaler();
    int                    pad    = ToPx (kPaddingDip);
    int                    barW   = scaler.ToPx (DxuiScrollPanel::kScrollbarWidthDip);
    int                    left   = content.left + pad;
    int                    right  = (std::max) (left, (std::min) ((int) content.right - pad - barW, left + ToPx (kPageWidthDip)));



    m_content = content;

    if (m_panel != nullptr)
    {
        LayoutAreas (content, left, right);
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

    ShowPanels (false);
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
    control.SetFocusable (true);

    m_stops.push_back (&control);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::IsUsable
//
//  Whether the control can have the focus. A control in a hidden panel can't.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::IsUsable (const IDxuiControl & control)
{
    bool  isShown = true;



    for (const IDxuiControl * at = &control; at != nullptr && isShown; at = at->GetParent())
    {
        isShown = at->IsVisible();
    }

    return isShown && control.IsEnabled() && control.IsFocusable();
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
//  -1 takes focus off every control. The focused control draws its focus
//  rectangle, and with isRevealed is scrolled into view. Moving off the text box
//  of a rename ends the rename with the new label.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::FocusAt (int index, bool isRevealed)
{
    bool  hasPrevious   = m_focused >= 0 && m_focused < (int) m_stops.size();
    bool  hasNext       = index >= 0 && index < (int) m_stops.size();
    bool  isLeavingEdit = hasPrevious && index != m_focused && m_header != nullptr && m_header->IsRenaming() && m_stops[(size_t) m_focused] == m_header->GetInput();



    if (isLeavingEdit)
    {
        EndRename (true);
    }

    if (hasPrevious)
    {
        m_stops[(size_t) m_focused]->OnFocusChanged (false);
    }

    m_focused = hasNext ? index : -1;

    if (hasNext)
    {
        m_stops[(size_t) index]->SetFocusCueVisible (true);
        m_stops[(size_t) index]->OnFocusChanged (true);
    }

    for (IDxuiControl * at = (hasNext && isRevealed) ? m_stops[(size_t) index]->GetParent() : nullptr; at != nullptr; at = at->GetParent())
    {
        at->RevealDescendant (*m_stops[(size_t) index]);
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
//  DriveTestFormPane::FindMainButton
//
//  The first enabled button.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestFormPane::FindMainButton() const
{
    auto  found = std::find_if (m_stops.begin(), m_stops.end(), [] (IDxuiControl * stop) { return dynamic_cast<DxuiButton *> (stop) != nullptr && stop->IsEnabled(); });



    return (found != m_stops.end()) ? *found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::RestoreFocus
//
//  The focus returns to the control at the same place in the walk when it is of
//  the same kind, as a setting is when another one changes. From a button, it
//  goes to the page's main button, or to the first stop on a page with none.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::RestoreFocus (int index, const std::string & kind)
{
    bool            isThere  = index >= 0 && index < (int) m_stops.size() && IsUsable (*m_stops[(size_t) index]);
    IDxuiControl  * stop     = isThere ? m_stops[(size_t) index] : nullptr;
    bool            isButton = kind == typeid (DxuiButton).name();
    bool            isSame   = stop != nullptr && !isButton && kind == typeid (*stop).name();
    int             main     = FindStop (FindMainButton());
    int             target   = FindStop (TakeFocusTarget());



    if (target >= 0)
    {
        FocusAt (target);
    }
    else if (isSame || main >= 0)
    {
        FocusAt (isSame ? index : main);
    }
    else
    {
        FocusOnOpen();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::LeaveUnusableStop
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::LeaveUnusableStop()
{
    bool  isUnusable = m_focused >= 0 && !IsUsable (*m_stops[(size_t) m_focused]);
    int   next       = -1;



    if (isUnusable)
    {
        next = GetNextStop (m_focused, false);
        next = (next >= 0) ? next : GetNextStop (m_focused, true);

        FocusAt (next);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::FocusAtPoint
//
//  A click on a stop focuses it, so the keys that follow go to it. A click
//  on anything else does not move focus. The page doesn't scroll, since a button
//  that moves between the press and the release isn't clicked.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::FocusAtPoint (POINT point)
{
    for (int index = 0; index < (int) m_stops.size(); index++)
    {
        RECT  bounds = m_stops[(size_t) index]->GetBounds();
        bool  isHit  = IsUsable (*m_stops[(size_t) index]) && PtInRect (&bounds, point);

        for (IDxuiControl * at = m_stops[(size_t) index]->GetParent(); at != nullptr; at = at->GetParent())
        {
            isHit = isHit && !at->IsPointClipped (point);
        }



        if (isHit && index != m_focused)
        {
            FocusAt (index, false);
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
//  DriveTestFormPane::FocusOnOpen
//
//  The first stop other than the link to the help page, so Enter on a test with
//  no settings starts it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::FocusOnOpen()
{
    int  next = -1;



    HandleFocusEntered (true);

    if (m_helpLink != nullptr && GetFocusedControl() == m_helpLink)
    {
        next = GetNextStop (m_focused, false);
    }

    if (next >= 0)
    {
        FocusAt (next);
    }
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
//  button of the row. In a rename, Enter ends it with the new label and
//  Escape with the old one. Every other key, and the typed characters, go to
//  the focused control.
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
    bool            isEditKey = false;
    bool            isHandled = false;
    int             next      = -1;



    if (!m_isVisible || control == nullptr)
    {
        return false;
    }

    isEditKey = m_header != nullptr && m_header->IsRenaming() && control == m_header->GetInput() && isDown && isPlain && (ev.vk == VK_RETURN || ev.vk == VK_ESCAPE);

    if (isEditKey)
    {
        EndRename (ev.vk == VK_RETURN);
        FocusAt (FindStop (m_header->GetPencil()));

        isHandled = true;
    }
    else if (button != nullptr && isDown && isPlain && isPress)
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
//  DriveTestFormPane::CreateHeader
//
//  The header's text box, pencil, and link are the first stops of the walk.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::CreateHeader (const DriveHeaderModel & model, DriveTestHeader::RenameFn onRename, DriveTestHeader::ActionFn onLink)
{
    m_header = std::make_unique<DriveTestHeader>();

    m_header->Create (*m_panel, m_host, model, std::move (onRename), std::move (onLink), [this]() { BeginRename(); });

    for (IDxuiControl * stop : m_header->GetStops())
    {
        AddStop (*stop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::PlaceHeader
//
//  A page with no header places nothing and has the top it was given.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::PlaceHeader (int left, int right, int top)
{
    return (m_header != nullptr) ? m_header->Place (*m_panel, left, right, top) : top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::BeginRename
//
//  The text box replaces the title and has the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::BeginRename()
{
    bool  canRename = m_isVisible && m_header != nullptr;



    if (canRename)
    {
        m_header->BeginRename();

        FocusAt (FindStop (m_header->GetInput()));
    }

    return canRename;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::HasMotion
//
//  The outlines of a disk picture move.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::HasMotion() const
{
    const DiskPicture  * picture = nullptr;



    for (const IDxuiControl * stop : m_stops)
    {
        picture = dynamic_cast<const DiskPicture *> (stop);

        if (picture != nullptr && picture->HasMotion())
        {
            return m_isVisible;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::IsEditing
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestFormPane::IsEditing() const
{
    const DxuiComboBox  * combo      = dynamic_cast<const DxuiComboBox *> (GetFocusedControl());
    bool                  isRenaming = m_header != nullptr && m_header->IsRenaming();



    return isRenaming || (combo != nullptr && combo->IsOpen());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::EndRename
//
//  The title is placed again, since a new label changes its width.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestFormPane::EndRename (bool isCommitted)
{
    m_header->EndRename (isCommitted);

    Layout (m_content);
    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::FindStop
//
//  The index of the control in the walk; -1 for a control that is not in it.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::FindStop (const IDxuiControl * control) const
{
    auto  found = std::find (m_stops.begin(), m_stops.end(), control);



    return (found != m_stops.end()) ? (int) (found - m_stops.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateSectionHeading
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * DriveTestFormPane::CreateSectionHeading (const std::wstring & text)
{
    DxuiLabel  * label = CreateLabel (text, DxuiTextRole::Muted);



    label->SetFontSizeDip (kSectionFontDip);
    label->SetFontWeight  (DxuiFontWeight::SemiBold);

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateColumnHeading
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * DriveTestFormPane::CreateColumnHeading (const std::wstring & text)
{
    DxuiLabel  * label = CreateLabel (text, DxuiTextRole::Muted);



    label->SetFontSizeDip (kColumnFontDip);

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::CreateHealthDot
//
////////////////////////////////////////////////////////////////////////////////

DxuiStatusDot * DriveTestFormPane::CreateHealthDot (DriveHealth health)
{
    DxuiStatusDot  * dot = m_panel->CreateChild<DxuiStatusDot>();



    dot->SetColorFn ([health] (const IDxuiTheme & theme) { return DriveTestTreeModel::GetHealthColor (health, theme); });

    return dot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::GetButtonWidthPx
//
//  The label's width at the button's font, and a pad on each side. A host with
//  no text renderer has a width from the label's length.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::GetButtonWidthPx (const std::wstring & label) const
{
    IDxuiTextRenderer  * renderer = m_host.GetTextRenderer();
    float                fontPx   = m_host.GetScaler().ToPxf (kButtonFontDip);
    float                width    = (float) label.size() * fontPx * kAverageEm;
    float                height   = 0.0f;
    HRESULT              hr       = S_OK;



    if (renderer != nullptr)
    {
        hr = renderer->MeasureString (label.c_str(), fontPx, DxuiTheme::GetUiFace(), width, height);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return (int) std::ceil (width) + 2 * ToPx (kButtonPadDip);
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
//  DriveTestFormPane::GetLineCount
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::GetLineCount (const DxuiLabel & label)
{
    const std::wstring  & text = label.GetText();



    return text.empty() ? 0 : 1 + (int) std::count (text.begin(), text.end(), L'\n');
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane::GetTextHeightPx
//
//  A label's height with its text wrapped to `widthPx`: at least a row for
//  each of its lines, for a host that can't measure text.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestFormPane::GetTextHeightPx (const DxuiLabel & label, int widthPx) const
{
    const DxuiDpiScaler & scaler    = m_host.GetScaler();
    int                   rows      = (std::max) (GetLineCount (label), 1);
    float                 widthDip  = (float) widthPx * 96.0f / (float) scaler.GetDpi();
    float                 heightDip = 0.0f;
    HRESULT               hr        = S_OK;



    //  A page not laid out yet has no width to wrap to.
    if (widthDip > 0.0f)
    {
        hr = label.MeasureWrappedDip (widthDip, heightDip);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return (std::max) (rows * ToPx (kLabelHeightDip), (int) std::ceil (scaler.ToPxf (heightDip)));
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





