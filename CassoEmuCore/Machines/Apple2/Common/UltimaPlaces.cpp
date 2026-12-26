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

std::wstring UltimaPlaces::GetLocationText (Game game, int map, int column, int row, std::optional<int> transport)
{
    std::wstring  mapName = GetMapName (game, map);
    std::wstring  vehicle = transport.has_value() ? GetTransportName (game, *transport) : std::wstring();
    std::wstring  text    = mapName.empty() ? L"Column " : mapName + L", column ";



    text += std::format (L"{}, row {}", column, row);

    if (!vehicle.empty())
    {
        vehicle.front() = (wchar_t) towlower (vehicle.front());
        text           += L", " + vehicle;
    }

    return text;
}
