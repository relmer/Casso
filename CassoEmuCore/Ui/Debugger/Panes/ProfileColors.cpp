#include "Pch.h"

#include "Ui/Debugger/Panes/ProfileColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileColors::Add
//
//  The routines are in order, the hottest first.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileColors::Add (const std::vector<ProfileRoutineEntry> & routines)
{
    for (size_t i = 0; i < routines.size(); i++)
    {
        auto  [place, isNew] = m_places.try_emplace (std::pair (routines[i].kind, routines[i].address), Place { m_places.size(), false });

        place->second.isColored = place->second.isColored || i < kHottest;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileColors::Apply
//
////////////////////////////////////////////////////////////////////////////////

void ProfileColors::Apply (std::vector<ProfileRoutineEntry> & ioRoutines) const
{
    for (ProfileRoutineEntry & routine : ioRoutines)
    {
        auto  place = m_places.find (std::pair (routine.kind, routine.address));

        if (place != m_places.end())
        {
            routine.colorIndex = place->second.index;
            routine.isColored  = place->second.isColored;
        }
    }
}
