#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocus
//
//  A group of controls that is one stop in the tab order, as a list is:
//  Tab reaches only the active member, and the arrow keys move between the
//  members. Up and Down move one member, Home and Page Up go to the first,
//  and End and Page Down go to the last, with no wrap at either end.
//
//  The host lists the members, sets the active one, and passes its keys to
//  GetTarget; moving the focus and refreshing the tab order are the host's.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiRovingFocus
{
public:
    void  SetMembers (std::vector<IDxuiControl *> members);
    void  SetActive  (int index);
    int   GetActive  () const { return m_active; }

    const std::vector<IDxuiControl *> & GetMembers () const { return m_members; }

    // The member a key moves to, or -1 for a key that doesn't move between
    // members. A move past either end returns the end member.
    int   GetTarget  (const DxuiKeyEvent & ev) const;

    // The member that is `ctl`, or -1.
    int   IndexOf    (const IDxuiControl * ctl) const;

private:
    void  ApplyTabStops ();

    std::vector<IDxuiControl *>  m_members;
    int                          m_active = 0;
};
