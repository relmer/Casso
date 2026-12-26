#include "Pch.h"

#include "Machines/Apple2/Common/UltimaRules.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima1Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"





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



//  The Ultima IV classes that can use each weapon and each armor, a bit for
//  each class from the high bit, in the order of s_kUltima4Classes.
static constexpr Byte  s_kUltima4WeaponClasses[] = { 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0x6F, 0x6F, 0x7E, 0x7E, 0xFF, 0x2C, 0x0C, 0x2E, 0x5E, 0xD0, 0xFF };
static constexpr Byte  s_kUltima4ArmorClasses[]  = { 0xFF, 0xFF, 0x7F, 0x2C, 0x2C, 0x24, 0x04, 0xFF };





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetLevel
//
//  A level is 1,000 of the time in the 1981 Ultima, 1,000 experience in
//  Ultima I, and 100 in Ultima II, from level 0, and in Ultima III. In
//  Ultima IV and V, 100 experience is level 2, and each level after it takes
//  twice the experience, up to level 8.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetLevel (Game game, int64_t experience)
{
    constexpr int64_t   kExperiencePerLevel = 100;
    constexpr int64_t   kUltima1PerLevel    = 1000;
    constexpr int       kMostLevel          = 8;
    uint64_t            hundreds            = (uint64_t) (experience / kExperiencePerLevel);
    std::optional<int>  level;



    if (game == Game::Ultima1981 || game == Game::Ultima1)
    {
        level = (int) (experience / kUltima1PerLevel) + 1;
    }
    else if (game == Game::Ultima2)
    {
        level = (int) hundreds;
    }
    else if (game == Game::Ultima3)
    {
        level = (int) hundreds + 1;
    }
    else if (game == Game::Ultima4 || game == Game::Ultima5)
    {
        level = (std::min) ((int) std::bit_width (hundreds) + 1, kMostLevel);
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
    constexpr int         kMostUltima4 = 50;
    constexpr int         kMostUltima5 = 30;
    const Race          * found        = std::ranges::find (s_kUltima3Races, race, &Race::letter);
    bool                  isIn         = attribute >= 0 && attribute < (int) std::size (s_kUltima3Races[0].attributes);
    std::optional<int>    most;



    if (game == Game::Ultima4)
    {
        most = kMostUltima4;
    }
    else if (game == Game::Ultima5)
    {
        most = kMostUltima5;
    }
    else if (game == Game::Ultima3 && isIn && found != std::end (s_kUltima3Races))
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
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetMostMagic (Game game, wchar_t characterClass, int intelligence, int wisdom)
{
    switch (game)
    {
        case Game::Ultima3: return GetUltima3Magic (characterClass, intelligence, wisdom);
        case Game::Ultima4: return GetUltima4Magic (characterClass, intelligence);
        case Game::Ultima5: return GetUltima5Magic (characterClass, intelligence);
        default:            return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetUltima3Magic
//
//  A half is rounded down.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetUltima3Magic (wchar_t characterClass, int intelligence, int wisdom)
{
    const Class  * found = FindClass (characterClass);



    if (found == nullptr)
    {
        return std::nullopt;
    }

    switch (found->magic)
    {
        case Magic::Intelligence:     return intelligence;
        case Magic::Wisdom:           return wisdom;
        case Magic::HalfIntelligence: return intelligence / s_kHalf;
        case Magic::HalfWisdom:       return wisdom / s_kHalf;
        case Magic::HalfLower:        return (std::min) (intelligence, wisdom) / s_kHalf;
        case Magic::HalfHigher:       return (std::max) (intelligence, wisdom) / s_kHalf;
        default:                      return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetUltima4Magic
//
//  Twice the intelligence is more than the field can store for a mage with
//  50, so the most is 99.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetUltima4Magic (wchar_t characterClass, int intelligence)
{
    constexpr int  kMostStored = 99;



    switch (characterClass)
    {
        case L'M': return (std::min) (intelligence * s_kHalf, kMostStored);
        case L'D': return intelligence + intelligence / s_kHalf;
        case L'B':
        case L'P':
        case L'R': return intelligence;
        case L'T': return intelligence / s_kHalf;
        case L'F':
        case L'S': return 0;
        default:   return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetUltima5Magic
//
//  Only the Avatar, a mage, and a bard have magic.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaRules::GetUltima5Magic (wchar_t characterClass, int intelligence)
{
    constexpr std::wstring_view  kNoMagic = L"FDTPRS";



    switch (characterClass)
    {
        case L'A':
        case L'M': return intelligence;
        case L'B': return intelligence / s_kHalf;
        default:   return kNoMagic.contains (characterClass) ? std::optional (0) : std::nullopt;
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
    constexpr int       kAnyAttribute = 50;
    std::optional<int>  most          = GetMostMagic (game, characterClass, kAnyAttribute, kAnyAttribute);



    return !most.has_value() || *most > 0;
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
//  UltimaRules::CanUseByBits
//
//  True for an item or a class that isn't in the game's list.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::CanUseByBits (std::span<const Byte> classes, wchar_t characterClass, int item)
{
    constexpr Byte  kFirstClass = 0x80;
    size_t          index       = s_kUltima4Classes.find (characterClass);
    bool            isKnown     = index != std::wstring_view::npos && item >= 0 && (size_t) item < classes.size();



    return !isKnown || (classes[(size_t) item] & (kFirstClass >> index)) != 0;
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



    if (game == Game::Ultima4)
    {
        return CanUseByBits (s_kUltima4WeaponClasses, characterClass, weapon);
    }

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



    if (game == Game::Ultima4)
    {
        return CanUseByBits (s_kUltima4ArmorClasses, characterClass, armor);
    }

    return game != Game::Ultima3 || found == nullptr || CanUse (armor, found->armor, kExotic);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::HasAttributeFor
//
//  The game compares 8 times the item's number with the byte that stores the
//  attribute, whose two digits are 4 bits each. An 18 is then 24.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::HasAttributeFor (Game game, int item, int attribute)
{
    constexpr int  kTen     = 10;
    constexpr int  kSixteen = 16;
    constexpr int  kPerItem = 8;
    int            stored   = attribute / kTen * kSixteen + attribute % kTen;



    return game != Game::Ultima2 || item == 0 || item * kPerItem < stored;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::IsEquippedCounted
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaRules::IsEquippedCounted (Game game)
{
    return game == Game::Ultima1981 || game == Game::Ultima1 || game == Game::Ultima2 || game == Game::Ultima3;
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
    switch (game)
    {
        case Game::Ultima1981: return Ultima1981Save::GetWeaponName (weapon);
        case Game::Ultima1:    return Ultima1Save::GetWeaponName (weapon);
        case Game::Ultima2:    return Ultima2Save::GetWeaponName (weapon);
        case Game::Ultima3:    return Ultima3Save::GetWeaponName (weapon);
        case Game::Ultima4:    return Ultima4Save::GetWeaponName (weapon);
        default:               return std::wstring();
    }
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
    switch (game)
    {
        case Game::Ultima1981: return Ultima1981Save::GetArmorName (armor);
        case Game::Ultima1:    return Ultima1Save::GetArmorName (armor);
        case Game::Ultima2:    return Ultima2Save::GetArmorName (armor);
        case Game::Ultima3:    return Ultima3Save::GetArmorName (armor);
        case Game::Ultima4:    return Ultima4Save::GetArmorName (armor);
        default:               return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetSpellName
//
//  Empty for a game with no names here.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaRules::GetSpellName (Game game, int spell)
{
    switch (game)
    {
        case Game::Ultima1981: return Ultima1981Save::GetSpellName (spell);
        case Game::Ultima1:    return Ultima1Save::GetSpellName (spell);
        case Game::Ultima2:    return Ultima2Save::GetSpellName (spell);
        default:               return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules::GetUltima4Class
//
////////////////////////////////////////////////////////////////////////////////

wchar_t UltimaRules::GetUltima4Class (int classIndex)
{
    bool  isClass = classIndex >= 0 && (size_t) classIndex < s_kUltima4Classes.size();



    return isClass ? s_kUltima4Classes[(size_t) classIndex] : (wchar_t) 0;
}
