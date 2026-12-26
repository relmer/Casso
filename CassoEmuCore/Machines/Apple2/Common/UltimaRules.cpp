#include "Pch.h"

#include "Machines/Apple2/Common/UltimaRules.h"
#include "Machines/Apple2/Common/Ultima3Save.h"





//  The most of the strength, dexterity, intelligence, and wisdom.
const UltimaRules::Race  UltimaRules::s_kUltima3Races[] =
{
    { L'H', { 75, 75, 75, 75 } },
    { L'E', { 75, 99, 75, 50 } },
    { L'D', { 99, 75, 50, 75 } },
    { L'B', { 75, 50, 75, 99 } },
    { L'F', { 25, 99, 99, 75 } },
};

//  The best weapon and armor by their numbers, and the most magic points.
const UltimaRules::Class  UltimaRules::s_kUltima3Classes[] =
{
    { L'F', 14, 6, Magic::None             },
    { L'C', 2,  3, Magic::Wisdom           },
    { L'W', 1,  1, Magic::Intelligence     },
    { L'T', 6,  2, Magic::None             },
    { L'P', 14, 4, Magic::HalfWisdom       },
    { L'B', 14, 2, Magic::None             },
    { L'L', 14, 1, Magic::HalfIntelligence },
    { L'I', 2,  2, Magic::HalfWisdom       },
    { L'D', 2,  1, Magic::HalfHigher       },
    { L'A', 1,  1, Magic::HalfIntelligence },
    { L'R', 10, 6, Magic::HalfLower        },
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetLevel
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetLevel (Game game, int64_t experience)
{
    constexpr int64_t   kExperiencePerLevel = 100;
    std::optional<int>  level;



    if (game == Game::Ultima3)
    {
        level = (int) (experience / kExperiencePerLevel) + 1;
    }

    return level;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetMostAttribute
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetMostAttribute (Game game, wchar_t race, int attribute)
{
    const Race          * found = std::ranges::find (s_kUltima3Races, race, &Race::letter);
    bool                  isIn  = attribute >= 0 && attribute < (int) std::size (s_kUltima3Races[0].attributes);
    std::optional<int>    most;



    if (game == Game::Ultima3 && isIn && found != std::end (s_kUltima3Races))
    {
        most = found->attributes[attribute];
    }

    return most;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::FindClass
//
//  Null for a letter that is not an Ultima III class.
//
////////////////////////////////////////////////////////////////////////////////

const UltimaRules::Class * UltimaRules::FindClass (wchar_t characterClass)
{
    const Class  * found = std::ranges::find (s_kUltima3Classes, characterClass, &Class::letter);



    return found == std::end (s_kUltima3Classes) ? nullptr : found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetMostMagic
//
//  A half is rounded down.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetMostMagic (Game game, wchar_t characterClass, int intelligence, int wisdom)
{
    constexpr int   kHalf = 2;
    const Class   * found = FindClass (characterClass);



    if (game != Game::Ultima3 || found == nullptr)
    {
        return std::nullopt;
    }

    switch (found->magic)
    {
        case Magic::Intelligence:     return intelligence;
        case Magic::Wisdom:           return wisdom;
        case Magic::HalfIntelligence: return intelligence / kHalf;
        case Magic::HalfWisdom:       return wisdom / kHalf;
        case Magic::HalfLower:        return (std::min) (intelligence, wisdom) / kHalf;
        case Magic::HalfHigher:       return (std::max) (intelligence, wisdom) / kHalf;
        default:                      return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::HasMagic
//
//  True when the rule isn't known.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::HasMagic (Game game, wchar_t characterClass)
{
    const Class  * found = FindClass (characterClass);



    return game != Game::Ultima3 || found == nullptr || found->magic != Magic::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::CanUse
//
//  Hands, skin, and every item up to the best one. The exotic item has no
//  restriction.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::CanUse (int item, int best, int exotic)
{
    return item <= best || item == exotic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::CanUseWeapon
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::CanUseWeapon (Game game, wchar_t characterClass, int weapon)
{
    constexpr int   kExotic = 15;
    const Class   * found   = FindClass (characterClass);



    return game != Game::Ultima3 || found == nullptr || CanUse (weapon, found->weapon, kExotic);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::CanUseArmor
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::CanUseArmor (Game game, wchar_t characterClass, int armor)
{
    constexpr int   kExotic = 7;
    const Class   * found   = FindClass (characterClass);



    return game != Game::Ultima3 || found == nullptr || CanUse (armor, found->armor, kExotic);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::IsEquippedCounted
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::IsEquippedCounted (Game game)
{
    return game == Game::Ultima3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetWeaponName
//
//  Empty for a game with no names here.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaRules::GetWeaponName (Game game, int weapon)
{
    return game == Game::Ultima3 ? Ultima3Save::GetWeaponName (weapon) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetArmorName
//
//  Empty for a game with no names here.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaRules::GetArmorName (Game game, int armor)
{
    return game == Game::Ultima3 ? Ultima3Save::GetArmorName (armor) : std::wstring();
}
