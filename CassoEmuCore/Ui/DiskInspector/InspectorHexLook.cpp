#include "Pch.h"

#include "Ui/DiskInspector/InspectorHexLook.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::InitView
//
//  The view's columns line up whether or not it is edited, since the edit
//  frame is reserved either way.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorHexLook::InitView (DxuiHexView & view)
{
    view.GetHostEdit().SetEditable (true);
    view.SetColumns          (0);
    view.SetTextEncoding     (DxuiHexViewTypes::TextEncoding::AppleHighBit);
    view.SetMarkColor        ([] (uint8_t, uint32_t &) { return false; });
    view.SetShowRegions      (true);
    view.SetTightRegionEdges (true);

    view.GetHostEdit().SetIsChanged ([] (uint64_t, uint8_t mark)
    {
        return mark == kMarkChanged || mark == kMarkConflict;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::SetTheme
//
//  The bytes are on a near-black panel with a blue tint (FR-150).
//
////////////////////////////////////////////////////////////////////////////////

void InspectorHexLook::SetTheme (const IDxuiTheme & surface, const DiskInspectorColors & colors)
{
    const DxuiTheme  * theme = dynamic_cast<const DxuiTheme *> (&surface);



    m_panelTheme           = (theme != nullptr) ? *theme : DxuiTheme::Dark();
    m_panelTheme.contentBg = kPanelArgb;

    m_differenceArgb = colors.difference     | 0xFF000000u;
    m_changedArgb    = colors.pendingEdit    | 0xFF000000u;
    m_findHitArgb    = colors.findHit        | 0xFF000000u;
    m_failedArgb     = colors.failedChecksum | 0xFF000000u;
    m_hoverArgb      = surface.ContentHover();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::GetEdgeArgb
//
//  A box's edge, between the panel and the text.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorHexLook::GetEdgeArgb() const
{
    return DxuiColor::Mix (kPanelArgb, m_panelTheme.Foreground(), kRegionShare);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::GetMarkArgb
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorHexLook::GetMarkArgb (uint8_t mark) const
{
    switch (mark)
    {
        case kMarkDiffers:  return m_differenceArgb;
        case kMarkChanged:  return m_changedArgb;
        case kMarkConflict: return m_failedArgb;
        case kMarkHit:
        case kMarkCurrent:  return m_findHitArgb;
        case kMarkField:    return m_hoverArgb;
        case kMarkLink:     return GetSelectedArgb();
        default:            return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::PickStyle
//
//  While comparing, a byte that matches the other side's is dimmed and one
//  that differs is drawn at full strength with the difference band under
//  it. A byte of a find hit has the find color with an outline, and a byte
//  the guest also wrote an outline in the failure color. A byte of a link
//  is in the accent color, and the field under the pointer has the hover
//  fill. Otherwise a zero byte is muted. A selected byte is the hex view's
//  selection.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorHexLook::PickStyle (const IDxuiHexSource & source, uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const
{
    uint8_t  value = 0;



    outStyle = DxuiHexViewTypes::ByteStyle();

    if (isSelected)
    {
        return false;
    }

    switch (mark)
    {
        case kMarkDiffers:
        case kMarkSuspect:
            outStyle.ink       = m_panelTheme.Foreground();
            outStyle.underline = m_differenceArgb;
            break;

        case kMarkMatches:
            outStyle.ink = DxuiColor::Mix (kPanelArgb, m_panelTheme.Foreground(), kMatchInkShare);
            break;

        case kMarkMissing:
        case kMarkPad:
            outStyle.ink = kPanelArgb;
            break;

        case kMarkHit:
            outStyle.fill = kOtherHitArgb;
            break;

        case kMarkCurrent:
            outStyle.fill    = DxuiColor::Mix (kPanelArgb, m_findHitArgb, kHitShare);
            outStyle.outline = m_findHitArgb;
            break;

        case kMarkConflict:
            outStyle.fill    = DxuiColor::Mix (kPanelArgb, m_failedArgb, kConflictShare);
            outStyle.outline = m_failedArgb;
            break;

        case kMarkLink:
            outStyle.ink = GetSelectedArgb();
            break;

        case kMarkField:
            outStyle.fill = m_hoverArgb;
            break;

        default:
            break;
    }

    if (mark != kMarkDiffers && mark != kMarkMatches && mark != kMarkMissing && mark != kMarkPad && mark != kMarkLink && offset < source.GetByteCount())
    {
        source.ReadBytes (offset, std::span<uint8_t> (&value, 1));

        if (value == 0)
        {
            outStyle.ink = m_panelTheme.ForegroundMuted();
        }
    }

    return outStyle.fill != 0 || outStyle.ink != 0 || outStyle.underline != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::PaintPanel
//
//  The panel starts kPanelPadDip left of the views' left edge and has
//  rounded corners.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorHexLook::PaintPanel (IDxuiPainter & painter, const RECT & area, const DxuiDpiScaler & scaler) const
{
    float  pad = scaler.ToPxf (kPanelPadDip);



    painter.FillRoundedRect ((float) area.left - pad, (float) area.top, (float) (area.right - area.left) + pad, (float) (area.bottom - area.top),
                             scaler.ToPxf (kPanelRadiusDip), kPanelArgb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::PaintTitle
//
////////////////////////////////////////////////////////////////////////////////

void InspectorHexLook::PaintTitle (IDxuiTextRenderer & text, const std::wstring & name, const RECT & row, const DxuiDpiScaler & scaler) const
{
    text.DrawString (name.c_str(), (float) row.left, (float) row.top, (float) (row.right - row.left), (float) (row.bottom - row.top),
                     m_panelTheme.HeadingForeground(), scaler.ToPxf (kTitleTextDip), DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center,
                     DxuiFontWeight::SemiBold, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::AddArrangementMenu
//
//  Auto, side by side or stacked, as radio items; `onChanged` is called
//  after a choice, to place the views again.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorHexLook::AddArrangementMenu (std::vector<DxuiPopupMenuItem> & items, Arrangement & ioArrangement, std::function<void()> onChanged)
{
    std::vector<DxuiPopupMenuItem>  places;
    std::shared_ptr<DxuiCommand>    parent  = std::make_shared<DxuiCommand>();
    Arrangement                   * current = &ioArrangement;



    for (const auto & [label, choice] : { std::pair<LPCWSTR, Arrangement> { L"&Auto", Arrangement::Auto },
                                          std::pair<LPCWSTR, Arrangement> { L"&Side by side", Arrangement::SideBySide },
                                          std::pair<LPCWSTR, Arrangement> { L"S&tacked", Arrangement::Stacked } })
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        Arrangement                   value   = choice;



        command->label     = label;
        command->radio     = true;
        command->isChecked = [current, value] () { return *current == value; };
        command->dispatch  = [current, value, onChanged] ()
        {
            *current = value;

            if (onChanged)
            {
                onChanged();
            }
        };

        places.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    parent->label = L"Second &image";
    items.push_back (DxuiPopupMenuItem::ForSubmenu (parent, std::move (places)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook::CopySelection
//
////////////////////////////////////////////////////////////////////////////////

void InspectorHexLook::CopySelection (DxuiHexView & from, DxuiHexView & to, bool & ioIsCopying)
{
    if (ioIsCopying || !to.IsVisible())
    {
        return;
    }

    ioIsCopying = true;

    if (!from.HasSelection())
    {
        if (to.HasSelection())
        {
            to.ClearSelection();
        }
    }
    else if (!to.HasSelection() || to.GetSelectionAnchor() != from.GetSelectionAnchor() || to.GetCaret() != from.GetCaret())
    {
        to.SelectByte (from.GetSelectionAnchor(), from.GetActiveColumn());

        if (from.GetCaret() != from.GetSelectionAnchor())
        {
            to.ExtendSelectionTo (from.GetCaret());
        }
    }

    ioIsCopying = false;
}





