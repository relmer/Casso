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

    //  The order of the attributes in Ultima III.
    static constexpr int  kStrength     = 0;
    static constexpr int  kDexterity    = 1;
    static constexpr int  kIntelligence = 2;
    static constexpr int  kWisdom       = 3;

    static std::optional<int>  GetLevel         (Game game, int64_t experience);
    static std::optional<int>  GetMostAttribute (Game game, wchar_t race, int attribute);

    //  0 for a class with no magic.
    static std::optional<int>  GetMostMagic     (Game game, wchar_t characterClass, int intelligence, int wisdom);
    static bool                HasMagic         (Game game, wchar_t characterClass);

    static bool                CanUseWeapon     (Game game, wchar_t characterClass, int weapon);
    static bool                CanUseArmor      (Game game, wchar_t characterClass, int armor);

    //  Whether a count of weapons or armor includes the equipped one.
    static bool                IsEquippedCounted (Game game);

    static std::wstring        GetWeaponName    (Game game, int weapon);
    static std::wstring        GetArmorName     (Game game, int armor);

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

    static const Race   s_kUltima3Races[];
    static const Class  s_kUltima3Classes[];
};
