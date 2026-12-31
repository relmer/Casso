#pragma once

#include "Pch.h"

class  SymbolTable;
struct ProfileData;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames
//
//  The symbols in a profile: each routine's, with its description, each
//  listed address's, and the nearest one at or before each of Top level's
//  hottest addresses. They can be set again on a finished profile, since its
//  addresses are what was counted, so symbols loaded later appear in a
//  profile built before them.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileNames
{
public:
    static void  Set (ProfileData & data, const SymbolTable & symbols);

    //  How far before one of Top level's addresses its symbol can be.
    static constexpr Word  kMaxBack = 64;
};
