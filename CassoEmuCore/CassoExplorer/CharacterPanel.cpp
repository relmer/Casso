#include "Pch.h"

#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::Init (const Parts & parts)
{
    if (parts.list != nullptr)
    {
        Adopt (*parts.list);
    }

    m_parts.list = parts.list;
    SetParts (parts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::SetParts
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::SetParts (const Parts & parts)
{
    DxuiListView  * list = m_parts.list;



    for (AppleFilePropertiesPanel * panel : m_panels)
    {
        panel->SetVisible (false);
    }

    m_parts      = parts;
    m_parts.list = list;
    m_panels     = { parts.header, parts.leftColumn, parts.rightColumn };
    m_panels.insert (m_panels.end(), parts.sections.begin(), parts.sections.end());

    for (AppleFilePropertiesPanel * panel : m_panels)
    {
        panel->SetVisible (true);

        if (m_adopted.insert (panel).second)
        {
            Adopt (*panel);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GetRightHeightDip
//
//  The header, the taller of the two columns, and the sections below, each
//  section after a rule with a gap above and below it. The rows of wrapped
//  text share one total height, so this is the same for every character.
//
////////////////////////////////////////////////////////////////////////////////

int CharacterPanel::GetRightHeightDip() const
{
    int  columns  = (std::max) (m_parts.leftColumn->GetRequiredHeightDip(), m_parts.rightColumn->GetRequiredHeightDip());
    int  rules    = (1 + (int) m_parts.sections.size()) * 2 * kSectionGapDip + 2 * kSheetPadDip;
    int  sections = 0;



    for (const AppleFilePropertiesPanel * section : m_parts.sections)
    {
        sections += section->GetRequiredHeightDip();
    }

    return m_parts.header->GetRequiredHeightDip() + columns + sections + rules;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GetListWidthPx
//
//  Wide enough for the roster's longest row and a scrollbar, within a
//  minimum and a maximum. The list is laid out first: its measurement uses
//  the scale of its last layout. 0 with no list.
//
////////////////////////////////////////////////////////////////////////////////

int CharacterPanel::GetListWidthPx (const RECT & boundsPx, const DxuiDpiScaler & scaler) const
{
    int  minPx = scaler.ToPx (kListMinWidthDip);
    int  maxPx = scaler.ToPx (kListMaxWidthDip);
    int  fitPx = minPx;



    if (m_parts.list == nullptr)
    {
        return 0;
    }

    if (m_text != nullptr)
    {
        m_parts.list->Layout (RECT { boundsPx.left, boundsPx.top, boundsPx.left + minPx, boundsPx.bottom }, scaler);
        fitPx = m_parts.list->MeasureColumnContentPx (*m_text, 0) + m_parts.list->GetScrollbarWidthPx() + 2 * (std::max) (1, scaler.ToPx (1));
    }

    return (std::clamp) (fitPx, minPx, maxPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::Layout
//
//  Text wraps at the widths of the first layout. When that changes a row's
//  height, the second one has the rows in their places. The widths don't
//  depend on the heights.
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    LayoutParts (boundsPx, scaler);

    if (m_onFitRows && m_onFitRows())
    {
        LayoutParts (boundsPx, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::LayoutParts
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::LayoutParts (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  divider    = boundsPx.left + GetListWidthPx (boundsPx, scaler);
    int  sheetPad   = scaler.ToPx (kSheetPadDip);
    int  rosterPad  = scaler.ToPx (kRosterPadDip);
    int  left       = divider + sheetPad;
    int  right      = boundsPx.right - sheetPad;
    int  top        = boundsPx.top + sheetPad;
    int  split      = left + scaler.ToPx (m_parts.leftColumnDip);
    int  gap        = scaler.ToPx (kSectionGapDip);
    int  y          = top + scaler.ToPx (m_parts.header->GetRequiredHeightDip());
    int  columnsDip = (std::max) (m_parts.leftColumn->GetRequiredHeightDip(), m_parts.rightColumn->GetRequiredHeightDip());
    int  hairline   = (std::max) (1, scaler.ToPx (1));
    auto rule       = [&] () { y += gap; m_rules.push_back (RECT { left, y, right, y + hairline }); y += gap; };
    auto section    = [&] (AppleFilePropertiesPanel * part, int heightDip) { int at = y; y += scaler.ToPx (heightDip); part->Layout (RECT { left, at, right, y }, scaler); };



    SetBounds (boundsPx);
    m_scaler = scaler;
    m_rules.clear();
    m_divider = RECT { divider, boundsPx.top, divider + hairline, boundsPx.bottom };

    if (m_parts.list != nullptr)
    {
        m_parts.list->Layout (RECT { boundsPx.left + hairline, boundsPx.top + rosterPad, divider - hairline, boundsPx.bottom - rosterPad }, scaler);
    }

    m_parts.header->Layout (RECT { left, top, right, y }, scaler);

    rule();
    m_parts.leftColumn->Layout  (RECT { left, y, split, y + scaler.ToPx (columnsDip) }, scaler);
    m_parts.rightColumn->Layout (RECT { split + scaler.ToPx (kGapDip), y, right, y + scaler.ToPx (columnsDip) }, scaler);
    y += scaler.ToPx (columnsDip);

    for (AppleFilePropertiesPanel * part : m_parts.sections)
    {
        rule();
        section (part, part->GetRequiredHeightDip());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::Paint
//
//  One rounded card in the list's surface color around the roster and the
//  sheet, a hairline between them, and a hairline above each section, all
//  in the theme's border color.
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float  x      = (float) m_boundsDip.left;
    float  y      = (float) m_boundsDip.top;
    float  width  = (float) (m_boundsDip.right - m_boundsDip.left);
    float  height = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float  radius = m_scaler.ToPxf (kCardRadiusDip);



    painter.FillRoundedRect    (x, y, width, height, radius, GetInsetColor (theme));
    painter.OutlineRoundedRect (x, y, width, height, radius, (std::max) (1.0f, m_scaler.ToPxf (1.0f)), theme.Border());
    if (m_parts.list != nullptr)
    {
        painter.FillRect ((float) m_divider.left, (float) m_divider.top, (float) (m_divider.right - m_divider.left), (float) (m_divider.bottom - m_divider.top), theme.Border());
    }

    DxuiPanel::Paint (painter, text, theme);

    for (const RECT & rule : m_rules)
    {
        painter.FillRect ((float) rule.left, (float) rule.top, (float) (rule.right - rule.left), (float) (rule.bottom - rule.top), theme.Border());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool CharacterPanel::TryMeasureHeightPx (IDxuiTextRenderer & /*text*/, const IDxuiTheme & /*theme*/, int /*widthPx*/, int & heightPx)
{
    heightPx = m_scaler.ToPx (GetRightHeightDip());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::OnMouse
//
//  The list has the pointer while it drags, wherever the pointer goes.
//
////////////////////////////////////////////////////////////////////////////////

bool CharacterPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds = m_parts.list != nullptr ? m_parts.list->GetBounds() : RECT();
    POINT point  = { ev.positionDip.x, ev.positionDip.y };
    bool  taken  = false;



    OnEveryMouse (ev);

    if (m_parts.list != nullptr && (m_parts.list->IsInteracting() || PtInRect (&bounds, point)))
    {
        //  A heading is never pressed, hovered or selected; a press on one
        //  only focuses the list.
        taken = IsHeadingPress (*m_parts.list, ev, m_isItemRow) || m_parts.list->AsControl().OnMouse (ev);

        if (m_isItemRow && m_parts.list->GetHoveredRow() >= 0 && !m_isItemRow (m_parts.list->GetHoveredRow()))
        {
            m_parts.list->SetHoveredRow (-1);
        }

        if (taken && ev.kind == DxuiMouseEventKind::Down && m_onPressed)
        {
            m_onPressed (m_parts.list);
        }

        return taken;
    }

    for (AppleFilePropertiesPanel * part : m_panels)
    {
        if (part->OnMouse (ev))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::OnEveryMouse
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::OnEveryMouse (const DxuiMouseEvent & ev)
{
    if (m_onMouse)
    {
        m_onMouse (ev);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::OnDescendantKey
//
//  The arrows, Home, End, Page Up and Page Down in the focused list move
//  between characters.
//
////////////////////////////////////////////////////////////////////////////////

bool CharacterPanel::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isMove = ev.kind == DxuiKeyEventKind::Down && !ev.alt && !ev.ctrl && WizardryListKeys::IsMoveKey (ev.vk);



    if (!isMove || m_parts.list == nullptr || !m_parts.list->IsListFocused() || !m_onListKey)
    {
        return false;
    }

    return m_onListKey (ev.vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GetInsetColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CharacterPanel::GetInsetColor (const IDxuiTheme & theme)
{
    uint32_t  background = theme.Background();
    bool      isLight    = ((background >> 8) & 0xFF) >= 0x80;



    return DxuiColor::Mix (background, 0xFF000000, isLight ? kInsetShadeLight : kInsetShadeDark);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GroupDigits
//
////////////////////////////////////////////////////////////////////////////////

void CharacterPanel::GroupDigits (DxuiTextInput & input)
{
    input.SetNumberFormat (NumberFormat::GetThousandsSeparator(), &NumberFormat::GroupDigits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GetButtonWidthDip
//
////////////////////////////////////////////////////////////////////////////////

int CharacterPanel::GetButtonWidthDip (std::initializer_list<const DxuiButton *> buttons)
{
    int  widest = 0;



    for (const DxuiButton * button : buttons)
    {
        widest = (std::max) (widest, DxuiButtonRow::GetWidthForLabel (button->GetAccessibleName()));
    }

    return widest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GetTextHeightDip
//
////////////////////////////////////////////////////////////////////////////////

int CharacterPanel::GetTextHeightDip (const DxuiLabel & label)
{
    return (int) std::ceil (label.GetWrappedHeightDip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::IsHeadingPress
//
////////////////////////////////////////////////////////////////////////////////

bool CharacterPanel::IsHeadingPress (const DxuiListView & list, const DxuiMouseEvent & ev, const std::function<bool (int)> & isItemRow)
{
    RECT  bounds = list.GetBounds();
    int   x      = ev.positionDip.x - bounds.left;
    int   y      = ev.positionDip.y - bounds.top;
    int   row    = -1;



    if (ev.kind != DxuiMouseEventKind::Down || !isItemRow || list.IsInteracting() || list.IsOverBarStrip (x, y))
    {
        return false;
    }

    row = list.HitTestRow (x, y);

    return row >= 0 && !isItemRow (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR CharacterPanel::GetCursorForPoint (POINT clientPx) const
{
    RECT  bounds = m_parts.list != nullptr ? m_parts.list->GetBounds() : RECT();



    if (m_parts.list != nullptr && PtInRect (&bounds, clientPx))
    {
        return m_parts.list->AsControl().GetCursorForPoint (clientPx);
    }

    return DxuiPanel::GetCursorForPoint (clientPx);
}





