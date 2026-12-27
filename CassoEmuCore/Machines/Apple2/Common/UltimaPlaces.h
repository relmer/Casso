#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces
//
//  The words for where a character or a party is, in each game.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaPlaces
{
public:
    using Game = UltimaSavedGame::Game;

    //  Empty in a game with one map, or with no names for them.
    static std::wstring  GetMapName       (Game game, int map);
    static std::wstring  GetTransportName (Game game, int transport);

    //  "Britannia (column 86, row 108)", or "Column 86, row 108" for a map
    //  with no name.
    static std::wstring  GetLocationText  (Game game, int map, int column, int row);

    //  The line over a preview's map, as "Saved game, the party in Britannia
    //  (column 86, row 108)".
    static std::wstring  GetSavedGameText (Game game, bool hasParty, int map, int column, int row);
};
