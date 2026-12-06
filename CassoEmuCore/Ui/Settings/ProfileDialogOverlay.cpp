#include "Pch.h"

#include "ProfileDialogOverlay.h"

#include "Ui/Settings/ControllersPageState.h"





// Layout metrics (DIP), matching the color picker's dialog.
static constexpr int    s_kDialogWidthDp   = 460;
static constexpr int    s_kPadDp           = 18;
static constexpr int    s_kRowHeightDp     = 28;
static constexpr int    s_kLineHeightDp    = 20;
static constexpr int    s_kRowGapDp        = 10;
static constexpr int    s_kLabelWidthDp    = 90;
static constexpr int    s_kCopyWidthDp     = 84;
static constexpr int    s_kButtonWidthDp   = 96;
static constexpr int    s_kButtonGapDp     = 12;
static constexpr int    s_kErrorLineCount  = 2;
static constexpr size_t s_kNameMaxLength   = 80;
static constexpr int    s_kKeyDownMask     = 0x8000;
static constexpr float  s_kTitleFontDip    = 15.0f;
static constexpr float  s_kBorderDip       = 1.0f;





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT ProfileDialogOverlay::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenNew
//
//  The starting points are listed in the order given, the first one chosen.
//  The copy drop-down opens on `copySelected`.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OpenNew (
    const std::vector<ProfileSource>  & sources,
    const std::vector<std::wstring>   & copySources,
    size_t                              copySelected,
    AcceptFn                            onAccept)
{
    m_sources     = sources;
    m_copySources = copySources;

    m_copySource.Close();
    m_copySource.SetItems    (m_copySources);
    m_copySource.SetSelected (copySelected < m_copySources.size() ? (int) copySelected : 0);
    m_copySource.SetSelect   ([this] (int) { ChooseCopy(); });

    Open (Kind::NewProfile, std::wstring(), std::move (onAccept), nullptr);
    m_name.SetText (L"");
    m_source.SetSelected (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenRename
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OpenRename (const std::wstring & currentName, AcceptFn onAccept)
{
    Open (Kind::RenameProfile, currentName, std::move (onAccept), nullptr);
    m_name.SetText (currentName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenConfirmDelete
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OpenConfirmDelete (const std::wstring & name, AcceptFn onAccept)
{
    Open (Kind::ConfirmDelete, name, std::move (onAccept), nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenSaveOrDiscard
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OpenSaveOrDiscard (const std::wstring & name, AcceptFn onSave, DeclineFn onDiscard, DeclineFn onCancel)
{
    Open (Kind::SaveOrDiscard, name, std::move (onSave), std::move (onDiscard));
    m_onCancel = std::move (onCancel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Open
//
//  A dialog that takes a name opens with the field focused; the others open
//  on their primary button, so Enter answers them.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::Open (Kind kind, const std::wstring & name, AcceptFn onAccept, DeclineFn onDecline)
{
    m_kind      = kind;
    m_subject   = name;
    m_onAccept  = std::move (onAccept);
    m_onDecline = std::move (onDecline);
    m_onCancel  = nullptr;
    m_open      = true;
    m_focus     = HasNameField() ? Focus::Name : Focus::Primary;

    m_errorLabel.SetText (L"");
    m_errorRule.SetText  (L"");

    if (m_hasLayout)
    {
        Layout (m_panelRect, m_scaler);
    }

    ApplyFocus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasNameField
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileDialogOverlay::HasNameField() const
{
    return m_kind == Kind::NewProfile || m_kind == Kind::RenameProfile;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasCopyList
//
//  New, offering a copy.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileDialogOverlay::HasCopyList() const
{
    return m_kind == Kind::NewProfile && FindCopyIndex() >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindCopyIndex
//
//  The copy's place among the starting points, or -1 when none is offered.
//
////////////////////////////////////////////////////////////////////////////////

int ProfileDialogOverlay::FindCopyIndex() const
{
    size_t  i = 0;



    for (i = 0; i < m_sources.size(); i++)
    {
        if (m_sources[i] == ProfileSource::CopyOfProfile)
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseCopy
//
//  Using the drop-down is choosing to copy.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::ChooseCopy()
{
    int  copyIndex = FindCopyIndex();



    if (copyIndex >= 0)
    {
        m_source.SetSelected (copyIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  Centered in the sheet. From the top: the title, then for New and Rename the
//  name field (with Start from for New, a copy's drop-down beside its radio
//  button) and room for a two-line error; the buttons along the bottom right.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::Layout (const RECT & panelRect, const DxuiDpiScaler & scaler)
{
    int                           dialogW  = scaler.ToPx (s_kDialogWidthDp);
    int                           pad      = scaler.ToPx (s_kPadDp);
    int                           rowH     = scaler.ToPx (s_kRowHeightDp);
    int                           lineH    = scaler.ToPx (s_kLineHeightDp);
    int                           rowGap   = scaler.ToPx (s_kRowGapDp);
    int                           labelW   = scaler.ToPx (s_kLabelWidthDp);
    int                           copyW    = scaler.ToPx (s_kCopyWidthDp);
    int                           btnW     = scaler.ToPx (s_kButtonWidthDp);
    int                           btnGap   = scaler.ToPx (s_kButtonGapDp);
    int                           innerW   = dialogW - pad * 2;
    int                           contentH = 0;
    int                           dialogH  = 0;
    int                           left     = 0;
    int                           top      = 0;
    int                           x        = 0;
    int                           y        = 0;
    int                           by       = 0;
    int                           bx       = 0;
    int                           i        = 0;
    int                           count    = (int) m_sources.size();
    int                           copyAt   = FindCopyIndex();
    std::vector<DxuiRadioOption>  options;



    m_scaler    = scaler;
    m_panelRect = panelRect;
    m_hasLayout = true;

    if (HasNameField())
    {
        contentH = rowH + rowGap + lineH * s_kErrorLineCount;

        if (m_kind == Kind::NewProfile)
        {
            contentH += rowGap + rowH * count;
        }
    }

    dialogH = pad + rowH + rowGap + contentH + rowGap + rowH + pad;
    left    = panelRect.left + (panelRect.right  - panelRect.left - dialogW) / 2;
    top     = panelRect.top  + (panelRect.bottom - panelRect.top  - dialogH) / 2;
    x       = left + pad;
    y       = top  + pad;
    by      = top + dialogH - pad - rowH;
    bx      = left + dialogW - pad - btnW;

    m_dialogRect = MakeRect (left, top, dialogW, dialogH);

    switch (m_kind)
    {
        case Kind::NewProfile:    m_title.SetText (L"New profile");                                break;
        case Kind::RenameProfile: m_title.SetText (L"Rename profile");                             break;
        case Kind::ConfirmDelete: m_title.SetText (L"Delete the profile \"" + m_subject + L"\"?");  break;
        default:                  m_title.SetText (L"Save changes to \"" + m_subject + L"\"?");     break;
    }

    m_title.SetRect        (MakeRect (x, y, innerW, rowH));
    m_title.SetFontSizeDip (s_kTitleFontDip);
    m_title.SetFontWeight  (DxuiFontWeight::SemiBold);
    m_title.SetTextRole    (DxuiTextRole::Heading);
    y += rowH + rowGap;

    m_nameLabel.SetRect     (MakeRect (x, y, labelW, rowH));
    m_nameLabel.SetText     (L"Name:");
    m_nameLabel.SetTextRole (DxuiTextRole::Body);
    m_name.SetRect          (MakeRect (x + labelW, y, innerW - labelW, rowH));
    m_name.SetMaxLength     (s_kNameMaxLength);
    y += rowH;

    m_errorLabel.SetRect (MakeRect (x + labelW, y, innerW - labelW, lineH));
    m_errorRule.SetRect  (MakeRect (x + labelW, y + lineH, innerW - labelW, lineH));
    y += lineH * s_kErrorLineCount + rowGap;

    m_sourceLabel.SetRect     (MakeRect (x, y, labelW, rowH));
    m_sourceLabel.SetText     (L"Start from:");
    m_sourceLabel.SetTextRole (DxuiTextRole::Body);

    // A copy's radio button is only as wide as its label, so the drop-down
    // beside it takes its own clicks.
    for (i = 0; i < count; i++)
    {
        int  optionW = (i == copyAt) ? copyW : innerW - labelW;

        options.push_back ({ MakeRect (x + labelW, y + i * rowH, optionW, rowH),
                             ControllersPageState::GetStartingPointLabel (m_sources[(size_t) i]) });
    }

    m_source.SetOptions (std::move (options));
    m_source.Layout     (MakeRect (x + labelW, y, innerW - labelW, rowH * count), scaler);

    if (copyAt >= 0)
    {
        m_copySource.SetRect (MakeRect (x + labelW + copyW, y + copyAt * rowH, innerW - labelW - copyW, rowH));
    }

    if (HasCancel())
    {
        m_tertiary.Layout (MakeRect (bx, by, btnW, rowH));
        bx -= btnGap + btnW;
    }

    m_secondary.Layout   (MakeRect (bx, by, btnW, rowH));
    m_primary.Layout     (MakeRect (bx - btnGap - btnW, by, btnW, rowH));
    m_primary.SetVariant (DxuiButton::Variant::Primary);

    switch (m_kind)
    {
        case Kind::ConfirmDelete: m_primary.SetLabel (L"Delete"); m_secondary.SetLabel (L"Cancel");  break;
        case Kind::SaveOrDiscard: m_primary.SetLabel (L"Save");   m_secondary.SetLabel (L"Discard"); break;
        default:                  m_primary.SetLabel (L"OK");     m_secondary.SetLabel (L"Cancel");  break;
    }

    m_tertiary.SetLabel (L"Cancel");

    m_primary.SetOnClick   ([this] { Accept(); });
    m_secondary.SetOnClick ([this] { Decline(); });
    m_tertiary.SetOnClick  ([this] { Dismiss(); });

    m_title.Layout (m_title.GetBounds(), scaler);
    m_tertiary.Layout (m_tertiary.GetBounds(), scaler);
    m_nameLabel.Layout (m_nameLabel.GetBounds(), scaler);
    m_name.Layout (m_name.GetBounds(), scaler);
    m_sourceLabel.Layout (m_sourceLabel.GetBounds(), scaler);
    m_source.Layout (m_source.GetBounds(), scaler);
    m_copySource.Layout (m_copySource.GetBounds(), scaler);
    m_errorLabel.Layout (m_errorLabel.GetBounds(), scaler);
    m_errorRule.Layout (m_errorRule.GetBounds(), scaler);
    m_primary.Layout (m_primary.GetBounds(), scaler);
    m_secondary.Layout (m_secondary.GetBounds(), scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Accept
//
//  The callback is taken out before it runs, so a callback that opens another
//  dialog is not closed by this one finishing.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::Accept()
{
    AcceptFn           onAccept = m_onAccept;
    ProfileSource      source   = ProfileSource::DefaultMapping;
    ProfileEditResult  result   = ProfileEditResult::Ok;
    int                selected = m_source.GetSelected();
    int                copied   = m_copySource.GetSelectedIndex();
    std::wstring       label;
    std::wstring       rule;
    std::wstring       copySource;



    if (!m_open)
    {
        return;
    }

    if (m_kind == Kind::NewProfile && selected >= 0 && selected < (int) m_sources.size())
    {
        source = m_sources[(size_t) selected];
    }

    if (source == ProfileSource::CopyOfProfile && copied >= 0 && copied < (int) m_copySources.size())
    {
        copySource = m_copySources[(size_t) copied];
    }

    m_copySource.Close();
    m_open = false;

    if (onAccept)
    {
        result = onAccept (HasNameField() ? m_name.GetText() : m_subject, source, copySource);
    }

    if (ControllersPageState::TryDescribeNameError (result, label, rule))
    {
        m_open  = true;
        m_focus = Focus::Name;
        m_errorLabel.SetText (label);
        m_errorRule.SetText  (rule);
        ApplyFocus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Decline
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::Decline()
{
    DeclineFn  onDecline = m_onDecline;



    if (!m_open)
    {
        return;
    }

    m_copySource.Close();
    m_open = false;

    if (onDecline)
    {
        onDecline();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Dismiss
//
//  The save-or-discard prompt's Cancel: neither saves nor discards.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::Dismiss()
{
    DeclineFn  onCancel = m_onCancel;



    if (!m_open)
    {
        return;
    }

    m_open = false;

    if (onCancel)
    {
        onCancel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFocusOrder
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ProfileDialogOverlay::Focus> ProfileDialogOverlay::GetFocusOrder() const
{
    std::vector<Focus>  order;



    if (HasNameField())
    {
        order.push_back (Focus::Name);
    }

    if (m_kind == Kind::NewProfile)
    {
        order.push_back (Focus::Source);
    }

    if (HasCopyList())
    {
        order.push_back (Focus::CopySource);
    }

    order.push_back (Focus::Primary);
    order.push_back (Focus::Secondary);

    if (HasCancel())
    {
        order.push_back (Focus::Tertiary);
    }

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MoveFocus
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::MoveFocus (int delta)
{
    std::vector<Focus>  order   = GetFocusOrder();
    int                 count   = (int) order.size();
    int                 current = 0;
    int                 i       = 0;



    for (i = 0; i < count; i++)
    {
        if (order[(size_t) i] == m_focus)
        {
            current = i;
        }
    }

    m_focus = order[(size_t) (((current + delta) % count + count) % count)];
    ApplyFocus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyFocus
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::ApplyFocus()
{
    m_name.SetFocused       (m_focus == Focus::Name);
    m_source.SetFocused     (m_focus == Focus::Source);
    m_copySource.SetFocused (m_focus == Focus::CopySource);
    m_primary.SetFocused    (m_focus == Focus::Primary);
    m_secondary.SetFocused  (m_focus == Focus::Secondary);
    m_tertiary.SetFocused   (m_focus == Focus::Tertiary);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OnLButtonDown (int x, int y)
{
    // The drop-down first: its open list lies over the controls below it.
    if (HasCopyList() && m_copySource.OnLButtonDown (x, y))
    {
        m_focus = Focus::CopySource;
        ChooseCopy();
    }
    else if (HasNameField() && m_name.OnLButtonDown (x, y))
    {
        m_focus = Focus::Name;
    }
    else if (m_kind == Kind::NewProfile && m_source.OnLButtonDown (x, y))
    {
        m_focus = Focus::Source;
    }
    else if (m_primary.HitTest (x, y))
    {
        m_focus = Focus::Primary;
        m_primary.SetMouse (x, y, true);
    }
    else if (m_secondary.HitTest (x, y))
    {
        m_focus = Focus::Secondary;
        m_secondary.SetMouse (x, y, true);
    }
    else if (HasCancel() && m_tertiary.HitTest (x, y))
    {
        m_focus = Focus::Tertiary;
        m_tertiary.SetMouse (x, y, true);
    }

    ApplyFocus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OnLButtonUp (int x, int y)
{
    // A release on the drop-down's list is a choice from it, whatever lies
    // underneath.
    if (HasCopyList() && m_copySource.OnLButtonUp (x, y))
    {
        return;
    }

    if (HasNameField())
    {
        (void) m_name.OnLButtonUp (x, y);
    }

    if (m_kind == Kind::NewProfile)
    {
        (void) m_source.OnLButtonUp (x, y);
    }

    if (m_primary.HitTest (x, y))
    {
        m_primary.Click();
    }
    else if (m_secondary.HitTest (x, y))
    {
        m_secondary.Click();
    }
    else if (HasCancel() && m_tertiary.HitTest (x, y))
    {
        m_tertiary.Click();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseMove
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::OnMouseMove (int x, int y)
{
    if (HasNameField())
    {
        m_name.OnMouseMove   (x, y);
        m_name.SetMouseHover (x, y);
    }

    m_source.SetMouseHover     (x, y);
    m_copySource.SetMouseHover (x, y);
    m_primary.SetMouse         (x, y, false);
    m_secondary.SetMouse       (x, y, false);
    m_tertiary.SetMouse        (x, y, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCursorForPoint
//
//  The I-beam over the name field; the arrow everywhere else in the dialog.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR ProfileDialogOverlay::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = nullptr;



    if (m_open && HasNameField())
    {
        cursor = m_name.GetCursorForPoint (clientPx);
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKey
//
//  Tab and Shift+Tab move through the controls. Enter runs the focused
//  button, or the primary one from anywhere else. Escape cancels: on the
//  save-or-discard prompt that is its Cancel, which neither saves nor
//  discards. While the copy drop-down's list is open it takes every key, so
//  Enter chooses from it and Escape closes only it.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileDialogOverlay::OnKey (WPARAM vk)
{
    bool  shiftDown = (DxuiInputState::GetKeyState (VK_SHIFT) & s_kKeyDownMask) != 0;



    if (m_copySource.IsOpen())
    {
        (void) m_copySource.HandleKey (vk);
    }
    else if (vk == VK_ESCAPE)
    {
        if (HasCancel())
        {
            Dismiss();
        }
        else
        {
            Decline();
        }
    }
    else if (vk == VK_RETURN)
    {
        if (m_focus == Focus::Secondary)
        {
            Decline();
        }
        else if (m_focus == Focus::Tertiary)
        {
            Dismiss();
        }
        else
        {
            Accept();
        }
    }
    else if (vk == VK_TAB)
    {
        MoveFocus (shiftDown ? -1 : 1);
    }
    else
    {
        switch (m_focus)
        {
            case Focus::Name:       (void) m_name.OnKey (vk);           break;
            case Focus::Source:     (void) m_source.OnKey (vk);         break;
            case Focus::CopySource: (void) m_copySource.HandleKey (vk); break;
            case Focus::Primary:    (void) m_primary.OnKey (vk);        break;
            case Focus::Secondary:  (void) m_secondary.OnKey (vk);      break;
            case Focus::Tertiary:   (void) m_tertiary.OnKey (vk);       break;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnChar
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileDialogOverlay::OnChar (wchar_t ch)
{
    if (HasNameField() && m_focus == Focus::Name)
    {
        (void) m_name.OnChar (ch);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  The sheet is dimmed under the dialog, as it is under the capture prompt,
//  so the page reads as unavailable while the dialog is open.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileDialogOverlay::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr uint32_t  kDimArgb = 0x80000000u;
    float               borderPx = m_scaler.ToPxf (s_kBorderDip);
    float               dl       = (float) m_dialogRect.left;
    float               dt       = (float) m_dialogRect.top;
    float               dw       = (float) (m_dialogRect.right  - m_dialogRect.left);
    float               dh       = (float) (m_dialogRect.bottom - m_dialogRect.top);



    if (!m_open)
    {
        return;
    }

    painter.FillRect    ((float) m_panelRect.left, (float) m_panelRect.top,
                         (float) (m_panelRect.right - m_panelRect.left), (float) (m_panelRect.bottom - m_panelRect.top), kDimArgb);
    painter.FillRect    (dl, dt, dw, dh, theme.BackgroundElevated());
    painter.OutlineRect (dl, dt, dw, dh, borderPx, theme.ButtonBorder());

    m_title.Paint (painter, text, theme);

    if (HasNameField())
    {
        m_nameLabel.Paint (painter, text, theme);
        m_name.SetTheme   (&theme);
        m_name.Paint      (painter, text);

        m_errorLabel.SetColor (theme.ErrorForeground());
        m_errorRule.SetColor  (theme.ErrorForeground());
        m_errorLabel.Paint    (painter, text, theme);
        m_errorRule.Paint     (painter, text, theme);
    }

    if (m_kind == Kind::NewProfile)
    {
        m_sourceLabel.Paint (painter, text, theme);
        m_source.Paint      (painter, text, theme);
    }

    if (HasCopyList())
    {
        m_copySource.SetTheme  (&theme);
        m_copySource.PaintBase (painter, text);
    }

    m_primary.Paint   (painter, text, theme);
    m_secondary.Paint (painter, text, theme);

    if (HasCancel())
    {
        m_tertiary.Paint (painter, text, theme);
    }

    // Last, so a list painted in the sheet lies over everything under it.
    if (HasCopyList())
    {
        m_copySource.PaintMenu (painter, text);
    }
}





