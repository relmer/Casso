#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockToolbarRow.h"
#include "Ui/DiskInspector/Components/InspectorCommands.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::Create
//
//  Both toolbars draw their icons in the face Casso Explorer's toolbar
//  uses, so Back and Forward are its arrows.
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::Create (DxuiPanel & parent, const InspectorCommands * commands, IDxuiTextRenderer * text, HWND hwnd)
{
    const wchar_t  * face = DxuiTextRenderer::IsFontFamilyInstalled (DxuiToolbar::kFluentIconFace) ? DxuiToolbar::kFluentIconFace : DxuiToolbar::kMdl2IconFace;



    m_commands = commands;

    if (commands == nullptr || commands->goTo == nullptr)
    {
        return;
    }

    m_goToBox.SetHint           (L"Block: 2748 or $ABC");
    m_goToBox.SetTooltip        (L"Type a block number in decimal, or in hex after $, and press Enter");
    m_goToBox.SetWidthDip       (kGoToWidthDip);
    m_goToBox.SetHwnd           (hwnd);
    m_goToBox.SetTextRenderer   (text);
    m_goToBox.SetOnChange       ([this] (const std::wstring &) { m_goToBox.SetError (false); });
    m_goToBox.SetOnSubmit       ([this] () { SubmitGoTo(); });
    m_goToBox.SetOnCancel       ([this] () { LeaveGoTo(); });
    m_goToBox.SetOnFocusRequest ([this] () { m_goToBox.SetFocused (true); });

    m_tools        = parent.CreateChild<DxuiToolbar>();
    m_compareTools = parent.CreateChild<DxuiToolbar>();

    for (DxuiToolbar * tools : { m_tools, m_compareTools })
    {
        tools->SetTextRenderer (text);
        tools->SetIconFace     (face);
    }

    SetEntries();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::SetComparing
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::SetComparing (bool isComparing)
{
    if (isComparing != m_isComparing)
    {
        m_isComparing = isComparing;
        SetEntries();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::SetEntries
//
//  Back and Forward as bare arrows, then the Go to box and Compare with...
//  on the left toolbar; the comparison's buttons on the other.
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::SetEntries()
{
    vector<DxuiToolbar::Entry>  entries;
    vector<DxuiToolbar::Entry>  compare;
    DxuiToolbar::Entry          box;
    int                         group   = 0;



    if (m_tools == nullptr || m_commands == nullptr)
    {
        return;
    }

    for (const InspectorCommands::Command & command : { m_commands->back, m_commands->forward })
    {
        if (command != nullptr)
        {
            DxuiToolbar::Entry  entry = { command, DxuiToolbar::Kind::Command, group };

            entry.iconOnly = command->glyph != nullptr;
            entries.push_back (entry);
        }
    }

    box.command = m_commands->goTo;
    box.group   = ++group;
    box.custom  = &m_goToBox;
    entries.push_back (box);

    if (m_commands->compareWith != nullptr)
    {
        entries.push_back ({ m_commands->compareWith, DxuiToolbar::Kind::Command, ++group });
    }

    if (m_isComparing && m_commands->previousDifference != nullptr && m_commands->nextDifference != nullptr && m_commands->differenceCount != nullptr)
    {
        DxuiToolbar::Entry  previous = { m_commands->previousDifference, DxuiToolbar::Kind::Command, 0 };
        DxuiToolbar::Entry  next     = { m_commands->nextDifference,     DxuiToolbar::Kind::Command, 0 };

        previous.iconOnly = true;
        next.iconOnly     = true;

        compare.push_back (previous);
        compare.push_back ({ m_commands->differenceCount, DxuiToolbar::Kind::Command, 0 });
        compare.push_back (next);

        if (m_commands->endComparison != nullptr)
        {
            compare.push_back ({ m_commands->endComparison, DxuiToolbar::Kind::Command, 1 });
        }
    }

    m_tools->SetEntries        (std::move (entries));
    m_compareTools->SetVisible (!compare.empty());
    m_compareTools->SetEntries (std::move (compare));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::GetHeightPx
//
//  The toolbar's band, and no less than `leastPx`.
//
////////////////////////////////////////////////////////////////////////////////

int BlockToolbarRow::GetHeightPx (const DxuiDpiScaler & scaler, int leastPx) const
{
    return m_tools != nullptr ? std::max (scaler.ToPx (m_tools->GetBandDp()), leastPx) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::Layout
//
//  While comparing, the left toolbar ends where the right column starts,
//  and the comparison's toolbar has the rest of the row.
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::Layout (const RECT & row, int splitX, const DxuiDpiScaler & scaler)
{
    RECT  left  = row;
    RECT  right = row;



    if (m_tools == nullptr)
    {
        return;
    }

    if (m_compareTools->IsVisible())
    {
        left.right = std::clamp ((LONG) splitX, row.left, row.right);
        right.left = left.right;
    }
    else
    {
        right.left = row.right;
    }

    for (const auto & [tools, rect] : { std::pair<DxuiToolbar *, RECT> (m_tools, left), std::pair<DxuiToolbar *, RECT> (m_compareTools, right) })
    {
        (void) tools->PlanForWidth (rect.right - rect.left, scaler);
        tools->Layout (rect, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::OnMouse
//
//  A press anywhere but in the Go to box takes the keys from it.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockToolbarRow::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  box = m_goToBox.GetRect();



    if (m_tools == nullptr)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && m_goToBox.IsFocused() && PtInRect (&box, ev.positionDip) == FALSE)
    {
        UnfocusGoTo();
    }

    if (ev.kind == DxuiMouseEventKind::Up && m_pressed != nullptr)
    {
        (void) m_pressed->OnToolbarLButtonUp (ev.positionDip.x, ev.positionDip.y);
        m_pressed = nullptr;
        return true;
    }

    return RouteMouse (m_tools, ev) || RouteMouse (m_compareTools, ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::RouteMouse
//
//  A press on a toolbar and its release run the button under them, and a
//  move over it hovers its buttons. True for an event it took.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockToolbarRow::RouteMouse (DxuiToolbar * tools, const DxuiMouseEvent & ev)
{
    RECT  bounds   = tools->GetBounds();
    bool  isInside = tools->IsVisible() && PtInRect (&bounds, ev.positionDip) != FALSE;
    int   x        = ev.positionDip.x;
    int   y        = ev.positionDip.y;



    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && isInside)
    {
        m_pressed = tools;
        (void) tools->OnToolbarLButtonDown (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && isInside)
    {
        (void) tools->OnToolbarMouseMove (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
    {
        tools->OnToolbarMouseLeave();
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::FocusGoTo
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::FocusGoTo()
{
    if (m_tools != nullptr)
    {
        m_goToBox.SetFocused (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::OnGoToKey
//
//  Tab unfocuses the box, and focus moves to the window's next control.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockToolbarRow::OnGoToKey (const DxuiKeyEvent & ev)
{
    if (!m_goToBox.IsFocused())
    {
        return false;
    }

    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_TAB)
    {
        UnfocusGoTo();
        return false;
    }

    return m_goToBox.OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::SubmitGoTo
//
//  A block gone to empties the box and takes the keys from it; anything
//  else marks the box in error.
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::SubmitGoTo()
{
    if (m_onGoTo && m_onGoTo (m_goToBox.GetText()))
    {
        LeaveGoTo();
        return;
    }

    m_goToBox.SetError (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::LeaveGoTo
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::LeaveGoTo()
{
    m_goToBox.SetText    (std::wstring());
    m_goToBox.SetError   (false);
    m_goToBox.SetFocused (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::UnfocusGoTo
//
//  Clear the box's focus and its error mark.
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::UnfocusGoTo()
{
    m_goToBox.SetError   (false);
    m_goToBox.SetFocused (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::OnSelectionChanged
//
//  A selection made elsewhere clears the error mark of an empty box.
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::OnSelectionChanged()
{
    if (m_goToBox.GetText().empty())
    {
        m_goToBox.SetError (false);
    }
}
