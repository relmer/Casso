#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySheetLayout
//
//  The heights of the character editor's rows of wrapped text, in dip. They
//  share one total, so the dialog has the same size for every character. Text
//  taller than its row ends in an ellipsis, so no row is drawn over the next.
//
////////////////////////////////////////////////////////////////////////////////

struct WizardrySheetLayout
{
    //  The rows below the Abilities heading: the abilities, the equipped
    //  items, the carried ones, and the note, which is last.
    struct Heights
    {
        int  abilities = 0;
        int  equipped  = 0;
        int  carried   = 0;
        int  note      = 0;

        bool  operator== (const Heights &) const = default;
    };

    struct Limits
    {
        int  total         = 0;
        int  abilitiesRoom = 0;   // the abilities row's height with room to spare
        int  line          = 0;   // the least height of a row of text
        int  equippedMin   = 0;   // the height of the button on the row
        int  itemsMax      = 0;
        int  noteMax       = 0;
    };

    //  Each row from its text's measured height. Short of room, the carried
    //  items get one line, then the equipped ones, then the abilities get what
    //  is left. The rest of the total is the note's, with the abilities'
    //  blank lines when it needs them.
    static Heights  Fit (const Heights & measured, const Limits & limits);
};
