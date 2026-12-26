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

    //  The map, if it has a name, the column and row, and any transport, as
    //  "The Lands of Lord British, column 39, row 33, on foot".
    static std::wstring  GetLocationText  (Game game, int map, int column, int row, std::optional<int> transport = std::nullopt);
};
