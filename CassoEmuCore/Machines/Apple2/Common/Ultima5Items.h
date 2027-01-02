#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items
//
//  The items of Ultima V by their numbers, and the rules for equipping them.
//  A character's six equipment slots have an item's number plus 1, or 0, in
//  any order.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima5Items
{
public:
    enum class Kind
    {
        Helmet,
        Armor,
        OneHand,
        TwoHands,
        Ring,
        Amulet,
        Ammunition,
    };

    //  The editor's drop-downs, one for each slot.
    enum Place
    {
        kHelmet,
        kArmor,
        kLeftHand,
        kRightHand,
        kRing,
        kAmulet,
        kPlaces,
    };

    static constexpr int  kArmaments   = 48;
    static constexpr int  kFirstWeapon = 16;
    static constexpr int  kFirstRing   = 42;

    //  `slotValue` is an item's number plus 1. The name for 0 is None.
    static std::wstring                      GetEquipmentName    (int slotValue);
    static const wchar_t                   * GetPlaceName        (int place);

    //  The slot values that can be chosen for a place, from 0 for none.
    static std::vector<int>                  GetEquipmentChoices (int place);

    //  The slot for each place: the one with an item of the place's kind, or
    //  one that is left over.
    static std::array<size_t, kPlaces>       GetSlots            (std::span<const Byte> equipment);

    static bool                              NeedsBothHands      (int slotValue);
    static int                               GetStrengthNeed     (int slotValue);

    static const wchar_t                   * GetArmamentName     (int item);
    static std::span<const wchar_t * const>  GetSpellNames       ();
    static std::span<const wchar_t * const>  GetReagentNames     ();
    static std::span<const wchar_t * const>  GetScrollNames      ();
    static std::span<const wchar_t * const>  GetPotionNames      ();
    static std::span<const wchar_t * const>  GetShardNames       ();

    //  The items the game stores after the shards, except the skull keys.
    static std::span<const wchar_t * const>  GetToolNames        ();
    static std::span<const wchar_t * const>  GetRegaliaNames     ();
    static std::span<const wchar_t * const>  GetMoonstoneNames   ();

private:
    struct Armament
    {
        const wchar_t  * pszName;
        Kind             kind;
        int              strength;       // to equip it
    };

    static const Armament * FindArmament (int slotValue);
    static bool             IsForPlace   (Kind kind, int place);

    static const Armament  s_kArmaments[];
};
