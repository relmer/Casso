#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockToolbarRow.h"
#include "Ui/DiskInspector/Components/InspectorCommands.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::Create
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::Create (DxuiPanel & parent, const InspectorCommands * commands, IDxuiTextRenderer * text)
{
    m_commands = commands;

    if (commands == nullptr || commands->goTo == nullptr)
    {
        return;
    }

    m_tools = parent.CreateChild<DxuiToolbar>();
    m_tools->SetTextRenderer (text);
    SetEntries (false);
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
        SetEntries (isComparing);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::SetEntries
//
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::SetEntries (bool isComparing)
{
    vector<DxuiToolbar::Entry>  entries;
    int                         group   = 0;



    m_isComparing = isComparing;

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

    for (const InspectorCommands::Command & command : { m_commands->goTo, m_commands->editSector, m_commands->save, m_commands->compareWith })
    {
        if (command != nullptr)
        {
            entries.push_back ({ command, DxuiToolbar::Kind::Command, ++group });
        }
    }

    if (isComparing && m_commands->previousDifference != nullptr && m_commands->nextDifference != nullptr && m_commands->differenceCount != nullptr)
    {
        DxuiToolbar::Entry  previous = { m_commands->previousDifference, DxuiToolbar::Kind::Command, ++group };
        DxuiToolbar::Entry  next     = { m_commands->nextDifference,     DxuiToolbar::Kind::Command, group };

        previous.iconOnly = true;
        next.iconOnly     = true;

        entries.push_back (previous);
        entries.push_back ({ m_commands->differenceCount, DxuiToolbar::Kind::Command, group });
        entries.push_back (next);

        if (m_commands->endComparison != nullptr)
        {
            entries.push_back ({ m_commands->endComparison, DxuiToolbar::Kind::Command, group });
        }
    }

    m_tools->SetEntries (std::move (entries));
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
////////////////////////////////////////////////////////////////////////////////

void BlockToolbarRow::Layout (const RECT & row, const DxuiDpiScaler & scaler)
{
    if (m_tools != nullptr)
    {
        (void) m_tools->PlanForWidth (row.right - row.left, scaler);
        m_tools->Layout (row, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool BlockToolbarRow::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds   = m_tools != nullptr ? m_tools->GetBounds() : RECT {};
    bool  isInside = m_tools != nullptr && m_tools->IsVisible() && PtInRect (&bounds, ev.positionDip) != FALSE;
    int   x        = ev.positionDip.x;
    int   y        = ev.positionDip.y;



    if (m_tools == nullptr)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && isInside)
    {
        m_isPressed = true;
        (void) m_tools->OnToolbarLButtonDown (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up && m_isPressed)
    {
        m_isPressed = false;
        (void) m_tools->OnToolbarLButtonUp (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && isInside)
    {
        (void) m_tools->OnToolbarMouseMove (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
    {
        m_tools->OnToolbarMouseLeave();
    }

    return false;
}
