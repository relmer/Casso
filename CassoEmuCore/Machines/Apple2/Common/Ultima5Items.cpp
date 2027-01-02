#include "Pch.h"

#include "Machines/Apple2/Common/Ultima5Items.h"





//  The game's armaments, in the order of their counts. The strengths of all
//  of a character's equipment are added.
const Ultima5Items::Armament  Ultima5Items::s_kArmaments[] =
{
    { L"Leather helm",          Kind::Helmet,      0  },
    { L"Chain coif",            Kind::Helmet,      1  },
    { L"Iron helm",             Kind::Helmet,      2  },
    { L"Spiked helm",           Kind::Helmet,      3  },
    { L"Small shield",          Kind::OneHand,     2  },
    { L"Large shield",          Kind::OneHand,     3  },
    { L"Spiked shield",         Kind::OneHand,     4  },
    { L"Magic shield",          Kind::OneHand,     0  },
    { L"Jeweled shield",        Kind::OneHand,     0  },
    { L"Cloth",                 Kind::Armor,       0  },
    { L"Leather",               Kind::Armor,       2  },
    { L"Ring mail",             Kind::Armor,       4  },
    { L"Scale",                 Kind::Armor,       6  },
    { L"Chain",                 Kind::Armor,       10 },
    { L"Plate",                 Kind::Armor,       12 },
    { L"Mystic armor",          Kind::Armor,       0  },
    { L"Dagger",                Kind::OneHand,     1  },
    { L"Sling",                 Kind::TwoHands,    2  },
    { L"Club",                  Kind::OneHand,     3  },
    { L"Flaming oil",           Kind::TwoHands,    2  },
    { L"Main gauche",           Kind::OneHand,     3  },
    { L"Spear",                 Kind::OneHand,     4  },
    { L"Throwing axe",          Kind::OneHand,     6  },
    { L"Short sword",           Kind::OneHand,     5  },
    { L"Mace",                  Kind::OneHand,     7  },
    { L"Morning star",          Kind::OneHand,     8  },
    { L"Bow",                   Kind::TwoHands,    8  },
    { L"Arrows",                Kind::Ammunition,  0  },
    { L"Crossbow",              Kind::TwoHands,    6  },
    { L"Quarrels",              Kind::Ammunition,  0  },
    { L"Long sword",            Kind::OneHand,     9  },
    { L"Two-handed hammer",     Kind::TwoHands,    16 },
    { L"Two-handed axe",        Kind::TwoHands,    15 },
    { L"Two-handed sword",      Kind::TwoHands,    13 },
    { L"Halberd",               Kind::TwoHands,    18 },
    { L"Chaos sword",           Kind::TwoHands,    0  },
    { L"Magic bow",             Kind::TwoHands,    0  },
    { L"Silver sword",          Kind::OneHand,     8  },
    { L"Magic axe",             Kind::OneHand,     0  },
    { L"Glass sword",           Kind::OneHand,     5  },
    { L"Jeweled sword",         Kind::OneHand,     0  },
    { L"Mystic sword",          Kind::TwoHands,    0  },
    { L"Ring of invisibility",  Kind::Ring,        0  },
    { L"Ring of protection",    Kind::Ring,        0  },
    { L"Ring of regeneration",  Kind::Ring,        0  },
    { L"Amulet of turning",     Kind::Amulet,      0  },
    { L"Spiked collar",         Kind::Amulet,      0  },
    { L"Ankh",                  Kind::Amulet,      0  },
};

//  The spells, whose counts are of mixtures.
static constexpr const wchar_t * s_kSpells[] =
{
    L"In Lor", L"Grav Por", L"An Zu", L"An Nox", L"Mani", L"An Ylem", L"An Sanct", L"An Xen Corp", L"Rel Hur",
    L"In Wis", L"Kal Xen", L"In Xen Mani", L"Vas Lor", L"Vas Flam", L"In Flam Grav", L"In Nox Grav",
    L"In Zu Grav", L"In Por", L"An Grav", L"In Sanct", L"In Sanct Grav", L"Uus Por", L"Des Por", L"Wis Quas",
    L"In Bet Xen", L"An Ex Por", L"In Ex Por", L"Vas Mani", L"In Zu", L"Rel Tym", L"In Vas Por Ylem",
    L"Quas An Wis", L"In An", L"Wis An Ylem", L"An Xen Ex", L"Rel Xen Bet", L"Sanct Lor", L"Xen Corp",
    L"In Quas Xen", L"In Quas Wis", L"In Nox Hur", L"In Quas Corp", L"In Mani Corp", L"Kal Xen Corp",
    L"In Vas Grav Corp", L"In Flam Hur", L"Vas Rel Por", L"An Tym"
};

static constexpr const wchar_t * s_kReagents[] =
{
    L"Sulfur ash", L"Ginseng", L"Garlic", L"Spider silk", L"Blood moss", L"Black pearl", L"Nightshade",
    L"Mandrake"
};

static constexpr const wchar_t * s_kScrolls[] =
{
    L"Vas Lor", L"Rel Hur", L"In Sanct", L"In An", L"In Quas Wis", L"Kal Xen Corp", L"In Mani Corp",
    L"An Tym"
};

static constexpr const wchar_t * s_kPotions[] =
{
    L"Blue potion", L"Yellow potion", L"Red potion", L"Green potion", L"Orange potion", L"Purple potion",
    L"Black potion", L"White potion"
};

static constexpr const wchar_t * s_kShards[] =
{
    L"Shard of Falsehood", L"Shard of Hatred", L"Shard of Cowardice"
};

static constexpr const wchar_t * s_kTools[] =
{
    L"Spyglass", L"HMS Cape plans", L"Sextant", L"Pocket watch"
};

static constexpr const wchar_t * s_kRegalia[] =
{
    L"Amulet", L"Crown", L"Scepter", L"Black badge", L"Wooden box"
};

//  By the phase of the moons each belongs to.
static constexpr const wchar_t * s_kMoonstones[] =
{
    L"New moonstone", L"Waxing crescent moonstone", L"First quarter moonstone", L"Waxing gibbous moonstone",
    L"Full moonstone", L"Waning gibbous moonstone", L"Last quarter moonstone", L"Waning crescent moonstone"
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::FindArmament
//
//  Null for an empty slot and for a number that isn't an item.
//
////////////////////////////////////////////////////////////////////////////////

const Ultima5Items::Armament * Ultima5Items::FindArmament (int slotValue)
{
    bool  isItem = slotValue > 0 && slotValue <= kArmaments;



    return isItem ? &s_kArmaments[slotValue - 1] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetEquipmentName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima5Items::GetEquipmentName (int slotValue)
{
    const Armament  * found = FindArmament (slotValue);



    if (slotValue == 0)
    {
        return L"None";
    }

    return found == nullptr ? std::format (L"Item {}", slotValue) : found->pszName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetPlaceName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * Ultima5Items::GetPlaceName (int place)
{
    switch (place)
    {
        case kHelmet:    return L"Helmet";
        case kArmor:     return L"Armor";
        case kLeftHand:  return L"Left hand";
        case kRightHand: return L"Right hand";
        case kRing:      return L"Ring";
        case kAmulet:    return L"Amulet";
        default:         return L"";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::IsForPlace
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima5Items::IsForPlace (Kind kind, int place)
{
    switch (kind)
    {
        case Kind::Helmet:   return place == kHelmet;
        case Kind::Armor:    return place == kArmor;
        case Kind::OneHand:
        case Kind::TwoHands: return place == kLeftHand || place == kRightHand;
        case Kind::Ring:     return place == kRing;
        case Kind::Amulet:   return place == kAmulet;
        default:             return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetEquipmentChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> Ultima5Items::GetEquipmentChoices (int place)
{
    std::vector<int>  choices = { 0 };



    for (int item = 0; item < kArmaments; item++)
    {
        if (IsForPlace (s_kArmaments[item].kind, place))
        {
            choices.push_back (item + 1);
        }
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetSlots
//
//  An item with no free place of its kind gets one that is left over, so
//  every item has a place.
//
////////////////////////////////////////////////////////////////////////////////

std::array<size_t, Ultima5Items::kPlaces> Ultima5Items::GetSlots (std::span<const Byte> equipment)
{
    constexpr size_t             kNoSlot = SIZE_MAX;
    std::array<size_t, kPlaces>  slots;
    std::vector<size_t>          rest;
    auto                         next    = rest.begin();



    slots.fill (kNoSlot);

    for (size_t slot = 0; slot < slots.size(); slot++)
    {
        const Armament  * item  = slot < equipment.size() ? FindArmament (equipment[slot]) : nullptr;
        int               place = 0;

        while (place < kPlaces && (item == nullptr || slots[(size_t) place] != kNoSlot || !IsForPlace (item->kind, place)))
        {
            place++;
        }

        if (place < kPlaces)
        {
            slots[(size_t) place] = slot;
        }
        else
        {
            rest.push_back (slot);
        }
    }

    next = rest.begin();

    for (size_t & slot : slots)
    {
        if (slot == kNoSlot)
        {
            slot = *next++;
        }
    }

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::NeedsBothHands
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima5Items::NeedsBothHands (int slotValue)
{
    const Armament  * found = FindArmament (slotValue);



    return found != nullptr && found->kind == Kind::TwoHands;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetStrengthNeed
//
////////////////////////////////////////////////////////////////////////////////

int Ultima5Items::GetStrengthNeed (int slotValue)
{
    const Armament  * found = FindArmament (slotValue);



    return found == nullptr ? 0 : found->strength;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetArmamentName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * Ultima5Items::GetArmamentName (int item)
{
    const Armament  * found = FindArmament (item + 1);



    return found == nullptr ? L"" : found->pszName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetSpellNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetSpellNames()
{
    return s_kSpells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetReagentNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetReagentNames()
{
    return s_kReagents;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetScrollNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetScrollNames()
{
    return s_kScrolls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetPotionNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetPotionNames()
{
    return s_kPotions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetShardNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetShardNames()
{
    return s_kShards;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetToolNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetToolNames()
{
    return s_kTools;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetRegaliaNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetRegaliaNames()
{
    return s_kRegalia;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Items::GetMoonstoneNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima5Items::GetMoonstoneNames()
{
    return s_kMoonstones;
}
