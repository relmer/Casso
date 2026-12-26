#include "Pch.h"

#include "Machines/Apple2/Common/UltimaPlaces.h"

#include "Machines/Apple2/Common/Ultima1Map.h"
#include "Machines/Apple2/Common/Ultima1Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetMapName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetMapName (Game game, int map)
{
    return game == Game::Ultima1 ? Ultima1Map::GetContinentName (map) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetTransportName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetTransportName (Game game, int transport)
{
    return game == Game::Ultima1 ? Ultima1Save::GetTransportName (transport) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlaces::GetLocationText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPlaces::GetLocationText (Game game, int map, int column, int row, int transport)
{
    std::wstring  mapName = GetMapName (game, map);
    std::wstring  vehicle = GetTransportName (game, transport);
    std::wstring  text    = mapName.empty() ? L"Column " : mapName + L", column ";



    text += std::format (L"{}, row {}", column, row);

    if (!vehicle.empty())
    {
        vehicle.front() = (wchar_t) towlower (vehicle.front());
        text           += L", " + vehicle;
    }

    return text;
}
