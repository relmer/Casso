#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IUltimaGameTables
//
//  The fields of each game's characters and party, in the order they are
//  displayed. The table is valid as long as the object is.
//
////////////////////////////////////////////////////////////////////////////////

class IUltimaGameTables
{
public:
    virtual ~IUltimaGameTables() = default;

    virtual std::span<const UltimaField>  GetFields (UltimaSavedGame::Game game) const = 0;
};
