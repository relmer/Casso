#include "Pch.h"

#include "CassoExplorer/Model/WizardrySheetLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySheetLayout::Fit
//
//  The abilities row has its usual height unless the rows under it need the
//  room, so the rows move as little as they can from character to character.
//
////////////////////////////////////////////////////////////////////////////////

WizardrySheetLayout::Heights WizardrySheetLayout::Fit (const Heights & measured, const Limits & limits)
{
    Heights  rows;
    int      note = (std::min) (measured.note, limits.noteMax);
    int      room = 0;
    auto     left = [&] () { return limits.total - rows.equipped - rows.carried - note; };



    rows.equipped = (std::max) (limits.equippedMin, (std::min) (measured.equipped, limits.itemsMax));
    rows.carried  = limits.hasCarried ? std::clamp (measured.carried, limits.line, limits.itemsMax) : 0;

    if (left() < measured.abilities && limits.hasCarried)
    {
        rows.carried = limits.line;
    }

    if (left() < measured.abilities)
    {
        rows.equipped = limits.equippedMin;
    }

    room           = (std::max) (0, left());
    rows.abilities = (std::min) (limits.abilitiesRoom, room);
    rows.note      = limits.total - rows.abilities - rows.equipped - rows.carried;

    return rows;
}





