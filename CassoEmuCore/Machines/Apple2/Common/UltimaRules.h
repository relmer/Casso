#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRules
//
//  The rules each game has for its characters. Every rule here was confirmed
//  in the game. A game or a letter with no confirmed rule has no limit.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaRules
{
public:
    using Game = UltimaSavedGame::Game;

    //  The place of the agility in the games with six attributes.
    static constexpr int  kAgility      = 1;

    //  The order of the attributes in Ultima III.
    static constexpr int  kStrength     = 0;
    static constexpr int  kDexterity    = 1;
    static constexpr int  kIntelligence = 2;
    static constexpr int  kWisdom       = 3;

    //  In the 1981 Ultima, the second parameter is the time in place of the
    //  experience, which has no effect on the level.
    static std::optional<int>  GetLevel         (Game game, int64_t experience);
    static std::optional<int>  GetMostAttribute (Game game, wchar_t race, int attribute);

    //  0 for a class with no magic.
    static std::optional<int>  GetMostMagic     (Game game, wchar_t characterClass, int intelligence, int wisdom);
    static bool                HasMagic         (Game game, wchar_t characterClass);

    static bool                CanUseWeapon     (Game game, wchar_t characterClass, int weapon);
    static bool                CanUseArmor      (Game game, wchar_t characterClass, int armor);

    //  In Ultima II, whether the agility is enough for a weapon, or the
    //  strength for armor. True in the other games.
    static bool                HasAttributeFor  (Game game, int item, int attribute);

    //  Whether a count of weapons or armor includes the equipped one.
    static bool                IsEquippedCounted (Game game);

    static std::wstring        GetWeaponName    (Game game, int weapon);
    static std::wstring        GetArmorName     (Game game, int armor);
    static std::wstring        GetSpellName     (Game game, int spell);

    //  An Ultima IV class by its number, as a letter: M, B, F, D, T, P, R, or
    //  S. 0 for a number that isn't a class.
    static wchar_t             GetUltima4Class  (int classIndex);

private:
    enum class Magic
    {
        None,
        Intelligence,
        Wisdom,
        HalfIntelligence,
        HalfWisdom,
        HalfLower,
        HalfHigher,
    };

    struct Race
    {
        wchar_t  letter;
        int      attributes[4];
    };

    struct Class
    {
        wchar_t  letter;
        int      weapon;       // the best it can use
        int      armor;
        Magic    magic;
    };

    static const Class * FindClass (wchar_t characterClass);
    static bool          CanUse    (int item, int best, int exotic);

    static std::optional<int>  GetUltima3Magic (wchar_t characterClass, int intelligence, int wisdom);
    static std::optional<int>  GetUltima4Magic (wchar_t characterClass, int intelligence);
    static std::optional<int>  GetUltima5Magic (wchar_t characterClass, int intelligence);
    static bool                CanUseByBits    (std::span<const Byte> classes, wchar_t characterClass, int item);

    static const Race   s_kUltima3Races[];
    static const Class  s_kUltima3Classes[];

    static constexpr std::wstring_view  s_kUltima4Classes = L"MBFDTPRS";
    static constexpr int                s_kHalf           = 2;
};
