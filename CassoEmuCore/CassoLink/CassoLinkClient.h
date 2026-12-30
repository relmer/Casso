#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkClient
//
//  Casso's client as its last Ready packet reported it, and the Status packet
//  that ends each of its operations. A shim with no program loaded reports
//  program version 0.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoLinkClient
{
    Word  programVersion = 0;
    Byte  shimVersion    = 0;
    Byte  driveMap       = 0;

    //  The program found a language card that is present and free, and has
    //  the Ready bit for it (LinkProgram::kReadyFreeCard), which is not in
    //  driveMap. Earlier programs report none.
    bool  hasFreeCard    = false;

    //  The program's Full Send screen is up (LinkProgram::kReadyFullSend),
    //  which is not in driveMap. Earlier programs report none.
    bool  isFullSendScreen = false;

    //  The program's Ready has the ROM's identification bytes: $FBB3,
    //  $FBC0, $FBBF, $FB1E, and 1 for a IIgs. The shim's has none.
    bool                 hasRomId = false;
    std::array<Byte, 5>  romId    = {};

    //  The CRC-16/XMODEM the program computed over itself as loaded, which
    //  the host compares with the image it sent. Earlier programs sent none.
    bool                 hasProgramCrc = false;
    Word                 programCrc    = 0;

    //  The SOS program's Ready, from an Apple ///.
    bool                 isSos = false;

    //  The bytes at $Cn01, $Cn03, $Cn05 and $Cn07 of slots 1 to 7, which
    //  identify the card's firmware. Earlier programs sent none.
    bool                  hasSlotIds = false;
    std::array<Byte, 28>  slotIds    = {};

    //  The model the bytes identify, as Apple //c (ROM 4); empty without them.
    std::wstring  GetModelName () const;

    //  Whether the bytes identify a IIgs, by its ROM's ID call.
    bool          IsIIgs       () const { return hasRomId && !isSos && romId[4] != 0; }

    //  True for a //e, //c or IIgs, whose screen has small letters; false
    //  for a ][ or ][+, and without the bytes.
    bool          HasLowercase () const;

    //  The card each slot's firmware bytes identify, as "6: Disk II", one
    //  slot to a line; empty without the bytes.
    std::string   GetSlotCards () const;
};
