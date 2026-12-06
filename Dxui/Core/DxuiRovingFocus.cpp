#include "Pch.h"

#include "Core/DxuiRovingFocus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocus::SetMembers
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRovingFocus::SetMembers (std::vector<IDxuiControl *> members)
{
    m_members = std::move (members);
    m_active  = std::clamp (m_active, 0, std::max (0, (int) m_members.size() - 1));

    ApplyTabStops();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocus::SetActive
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRovingFocus::SetActive (int index)
{
    m_active = std::clamp (index, 0, std::max (0, (int) m_members.size() - 1));

    ApplyTabStops();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocus::ApplyTabStops
//
//  The active member is in the tab order and the rest are left out of it.
//  A member left out still takes the focus from a click.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRovingFocus::ApplyTabStops()
{
    for (size_t i = 0; i < m_members.size(); i++)
    {
        if (m_members[i] != nullptr)
        {
            m_members[i]->SetTabIndex (((int) i == m_active) ? IDxuiControl::kTabIndexGeometry : IDxuiControl::kTabIndexExcluded);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocus::GetTarget
//
////////////////////////////////////////////////////////////////////////////////

int DxuiRovingFocus::GetTarget (const DxuiKeyEvent & ev) const
{
    int  last   = (int) m_members.size() - 1;
    int  target = -1;



    if (ev.kind == DxuiKeyEventKind::Down && last >= 0 && !ev.alt && !ev.ctrl)
    {
        switch (ev.vk)
        {
            case VK_UP:    target = std::max (m_active - 1, 0);    break;
            case VK_DOWN:  target = std::min (m_active + 1, last); break;
            case VK_HOME:
            case VK_PRIOR: target = 0;                             break;
            case VK_END:
            case VK_NEXT:  target = last;                          break;
            default:                                               break;
        }
    }

    return target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocus::IndexOf
//
////////////////////////////////////////////////////////////////////////////////

int DxuiRovingFocus::IndexOf (const IDxuiControl * ctl) const
{
    int  index = -1;



    for (size_t i = 0; i < m_members.size() && index < 0; i++)
    {
        index = (m_members[i] == ctl) ? (int) i : -1;
    }

    return index;
}
