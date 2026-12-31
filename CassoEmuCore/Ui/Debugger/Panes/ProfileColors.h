#pragma once

#include "Pch.h"

#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileColors
//
//  The color of each routine of a period, the same in the timeline, the lists,
//  and the flame graph, whichever of the period's cycles they are of. Each
//  profile added puts its routines after the ones already there, so the order
//  of the first one, the whole period's, sets the colors.
//
//  The timeline draws the hottest routines of the period in color, and from then
//  on any routine that is one of the hottest in a zoomed view or a region. The
//  rest of a bar is gray.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileColors
{
public:
    static constexpr size_t  kHottest = 8;

    void  Reset () { m_places.clear(); }
    void  Add   (const std::vector<ProfileRoutineEntry> & routines);
    void  Apply (std::vector<ProfileRoutineEntry> & ioRoutines) const;

private:
    struct Place
    {
        size_t  index     = 0;
        bool    isColored = false;
    };

    std::map<uint64_t, Place>  m_places;     // by ProfileRoutineEntry::GetKey
};
