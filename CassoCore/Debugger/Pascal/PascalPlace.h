#pragma once

#include "Debugger/Pascal/PascalType.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlace
//
//  Where a variable or a part of one is: the address of its first word, and for a
//  packed one its bits in that word. isShared is a value parameter that the
//  procedure has not copied yet, so it is where the caller has it.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalPlace
{
    int   type      = PascalTypes::kUnknown;
    Word  address   = 0;
    int   bitOffset = 0;
    int   bitWidth  = 0;
    bool  isShared  = false;

    //  An array's element or a record's field.
    PascalPlace  GetPart (const PascalPart & part) const
    {
        constexpr int  kWordBytes = 2;
        PascalPlace    within     = *this;



        within.type      = part.type;
        within.address   = (Word) (address + part.offset * kWordBytes);
        within.bitOffset = part.bitOffset;
        within.bitWidth  = part.bitWidth;
        return within;
    }
};
