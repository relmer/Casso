#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IPseudoDmaCard
//
//  A card in an Apple /// slot that moves a byte to or from RAM on each read
//  of the ROM's page $F8 while its memory space is selected. The card drives
//  the R/W line during those cycles, so it sets the direction.
//
////////////////////////////////////////////////////////////////////////////////

class IPseudoDmaCard
{
public:
    virtual ~IPseudoDmaCard() = default;

    //  True for card to RAM, false for RAM to card.
    virtual bool  IsDmaToMemory () const = 0;

    virtual Byte  ReadDmaByte   () = 0;
    virtual void  WriteDmaByte  (Byte value) = 0;
};
