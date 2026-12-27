#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty
//
//  The changes to a saved game other than the edit of a field: the move to a
//  safe place, and the members of the party.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaParty
{
public:
    using Game = UltimaSavedGame::Game;

    //  A field of the place, and its value at the safe place.
    struct PlaceValue
    {
        UltimaField::Id  id    = UltimaField::Id::Map;
        int              index = 0;
        int64_t          value = 0;
    };

    //  Where a new game starts, or in Ultima IV and V, beside Lord British's
    //  castle, on foot.
    static std::vector<PlaceValue>  GetSafePlace       (Game game);

    static int                      GetMostMembers     (Game game);

    //  The first character of Ultima IV and V is always in the party.
    static bool                     IsFirstPermanent   (Game game);

    //  Rewrites the members as the game does when characters join and leave.
    //  `slots` has the slot of each member, in the new party's order. The
    //  characters in `ioSectors` are in their places in `save`, with any
    //  edits.
    static HRESULT                  SetMembers         (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors);

private:
    //  Where Ultima V's companions are until they join.
    struct Home
    {
        const char  * pszName;
        int           location;
        int           person;
    };

    static const Home  s_kHomes[];

    static std::vector<int>         GetOldSlots        (const UltimaSavedGame & save);
    static HRESULT                  SetUltima3Members  (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors);
    static HRESULT                  SetUltima4Members  (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors);
    static HRESULT                  SetUltima5Members  (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors);
    static void                     MarkHomeLeft       (std::span<const Byte> character, std::span<const size_t> roster, std::span<Byte> ioSectors);
};
