#include "Pch.h"

#include "Machines/Apple2/Common/UltimaPlaces.h"

#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima1Map.h"
#include "Machines/Apple2/Common/Ultima1Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetMapName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetMapName (Game game, int map)
{
    switch (game)
    {
        case Game::Ultima1981:
        case Game::Ultima1:    return Ultima1Map::GetContinentName (map);
        case Game::Ultima2:    return Ultima2Save::GetPeriodName (map);
        case Game::Ultima3:    return map == 0 ? L"Sosaria"   : L"";
        case Game::Ultima4:    return map == 0 ? L"Britannia" : L"";
        case Game::Ultima5:    return map == 0 ? L"Britannia" : L"The Underworld";
        default:               return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetTransportName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetTransportName (Game game, int transport)
{
    switch (game)
    {
        case Game::Ultima1981: return Ultima1981Save::GetTransportName (transport);
        case Game::Ultima1:    return Ultima1Save::GetTransportName (transport);
        case Game::Ultima3:    return Ultima3Save::GetTransportName (transport);
        case Game::Ultima4:    return Ultima4Save::GetTransportName (transport);
        case Game::Ultima5:    return Ultima5Save::GetTransportName (transport);
        default:               return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetLocationText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetLocationText (Game game, int map, int column, int row)
{
    std::wstring  mapName = GetMapName (game, map);



    return mapName.empty() ? std::format (L"Column {}, row {}", column, row) : std::format (L"{} (column {}, row {})", mapName, column, row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetSavedGameText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetSavedGameText (Game game, bool hasParty, int map, int column, int row)
{
    std::wstring  who = hasParty ? L"party" : L"player";



    return GetMapName (game, map).empty() ? std::format (L"Saved game, the {} at column {}, row {}", who, column, row)
                                          : std::format (L"Saved game, the {} in {}", who, GetLocationText (game, map, column, row));
}
