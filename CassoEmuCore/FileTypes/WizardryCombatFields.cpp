#include "Pch.h"

#include "FileTypes/WizardryCombatFields.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryScenario.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::IsAffected
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCombatFields::IsAffected (const WizardryCharacter & original, const WizardryCharacter & edited)
{
    using W = WizardryCharacter;



    return original.level                     != edited.level
        || original.attributes[W::kStrength]  != edited.attributes[W::kStrength]
        || original.attributes[W::kLuck]      != edited.attributes[W::kLuck];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::GetSaves
//
//  20, less one for each five levels and each six points of luck, less what
//  the class and the race take from some of the five. No value is below 1.
//  Wizardry V limits the first part to 16, and its Bishop is better in one.
//
////////////////////////////////////////////////////////////////////////////////

WizardryCombatFields::Saves WizardryCombatFields::GetSaves (Game game, const WizardryCharacter & character)
{
    using W = WizardryCharacter;

    static constexpr SaveChange  s_kClassChanges[] =
    {
        { W::kClassFighter, 0, 3 },
        { W::kClassMage,    4, 3 },
        { W::kClassPriest,  1, 3 },
        { W::kClassThief,   3, 3 },
        { W::kClassBishop,  2, 2 }, { W::kClassBishop,  4, 2 }, { W::kClassBishop, 1, 2 },
        { W::kClassSamurai, 0, 2 }, { W::kClassSamurai, 4, 2 },
        { W::kClassLord,    0, 2 }, { W::kClassLord,    1, 2 },
        { W::kClassNinja,   0, 3 }, { W::kClassNinja,   1, 2 }, { W::kClassNinja,  2, 4 }, { W::kClassNinja, 3, 3 }, { W::kClassNinja, 4, 2 },
    };

    //  Human, Elf, Dwarf, Gnome and Hobbit are 1 to 5.
    static constexpr SaveChange  s_kRaceChanges[] = { { 1, 0, 1 }, { 2, 2, 2 }, { 3, 3, 4 }, { 4, 1, 2 }, { 5, 4, 3 } };

    constexpr int  kStart          = 20;
    constexpr int  kLevelsPerPoint = 5;
    constexpr int  kLuckPerPoint   = 6;
    constexpr int  kWizardry5Most  = 16;
    constexpr int  kBishopSave     = 4;
    Saves          saves           = {};
    int            start           = (std::max) (1, kStart - character.level / kLevelsPerPoint - character.attributes[W::kLuck] / kLuckPerPoint);



    if (game == Game::Wizardry5)
    {
        start = (std::min) (start, kWizardry5Most);
    }

    saves.fill (start);

    for (const SaveChange & change : s_kClassChanges)
    {
        if (change.owner == character.kind)
        {
            bool  isBetter = game == Game::Wizardry5 && character.kind == W::kClassBishop && change.save == kBishopSave;

            saves[(size_t) change.save] = (std::max) (1, saves[(size_t) change.save] - change.amount - (isBetter ? 1 : 0));
        }
    }

    for (const SaveChange & change : s_kRaceChanges)
    {
        if (change.owner == character.race)
        {
            saves[(size_t) change.save] = (std::max) (1, saves[(size_t) change.save] - change.amount);
        }
    }

    return saves;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::WriteSaves
//
//  Five bits each, three to a word from bit 0, as the game packs them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::WriteSaves (const Saves & saves, std::span<Byte> ioRecord)
{
    constexpr int  kBits    = 5;
    constexpr int  kPerWord = 3;



    for (int first = 0; first < kSaveCount; first += kPerWord)
    {
        int  word = 0;

        for (int i = first; i < (std::min) (first + kPerWord, kSaveCount); i++)
        {
            word |= saves[(size_t) i] << ((i - first) * kBits);
        }

        WizardryScenario::WriteWord (ioRecord, kSavesAt + 2 * (size_t) (first / kPerWord), word);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::Write
//
//  Strength over 15 adds to the hit and damage bonuses. The swings are the
//  most of the level's and each matching item's. A Ninja with nothing
//  equipped has an armor class that improves with the level.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::Write (Game game, const WizardryCharacter & character, std::span<const Equipment> equipment, bool isEquipmentKnown, std::span<Byte> ioRecord)
{
    using W = WizardryCharacter;

    constexpr size_t  kToHitAt        = 174;
    constexpr size_t  kArmorClassAt   = 176;
    constexpr size_t  kSwingsAt       = 182;
    constexpr size_t  kDamageBonusAt  = 188;
    constexpr int     kNinjaArmor     = 8;
    constexpr int     kLevelsPerArmor = 3;
    int               strength        = character.attributes[W::kStrength];
    int               toHit           = WizardryLevelRules::GetToHitBonus (game, character.kind, character.level, strength);
    int               damage          = (std::max) (0, strength - kStrongFrom);
    int               swings          = WizardryLevelRules::GetSwings (game, character.kind, character.level);



    WriteSaves (GetSaves (game, character), ioRecord);

    if (!isEquipmentKnown)
    {
        return;
    }

    for (const Equipment & item : equipment)
    {
        toHit  += item.isMatch ? item.toHit : -1;
        damage += (item.isMatch && item.isWeapon) ? item.damageBonus : 0;
        swings  = item.isMatch ? (std::max) (swings, item.swings) : swings;
    }

    WizardryScenario::WriteWord (ioRecord, kToHitAt,       toHit);
    WizardryScenario::WriteWord (ioRecord, kSwingsAt,      swings);
    WizardryScenario::WriteWord (ioRecord, kDamageBonusAt, damage);

    if (character.kind == W::kClassNinja && equipment.empty())
    {
        WizardryScenario::WriteWord (ioRecord, kArmorClassAt, kNinjaArmor - character.level / kLevelsPerArmor);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::IsMatch
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCombatFields::IsMatch (const WizardryCharacter & character, const WizardryItemRecords::Item & item)
{
    return item.alignment == WizardryCharacter::kAlignUnaligned || item.alignment == character.alignment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::AddCarried
//
//  An item adds its healing, protection and resistance without being
//  equipped, when the character's class can use it, its alignment matches and
//  it isn't cursed. The healing is the most of the items'.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::AddCarried (const WizardryCharacter & character, const WizardryItemRecords::Item & item, ItemFields & ioFields)
{
    using W = WizardryCharacter;

    bool  isUsable = character.kind >= W::kClassFighter && character.kind <= W::kClassNinja && ((item.classes >> character.kind) & 1) != 0;



    if (!isUsable || item.isCursed || !IsMatch (character, item))
    {
        return;
    }

    ioFields.healing     = (std::max) (ioFields.healing, item.healing);
    ioFields.protection |= item.protection;
    ioFields.resistance |= item.resistance;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::AddEquipped
//
//  An item that doesn't match takes 1 from the to-hit bonus, makes the armor
//  class 1 worse, and clears the critical hits. A weapon that matches sets
//  the damage, the range and the monster kinds.
//
//  Two cases of the critical hits weren't checked in the game: a Ninja with an
//  item that doesn't match, and such an item before a weapon with critical
//  hits in the inventory.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::AddEquipped (const WizardryCharacter & character, const WizardryItemRecords::Item & item, ItemFields & ioFields)
{
    ioFields.healing    += (std::min) (item.healing, 0);
    ioFields.protection |= item.protection;
    ioFields.resistance |= item.resistance;

    if (item.type == WizardryItemRecords::kArmor)
    {
        ioFields.bodyArmor = (std::max) (item.armorClass, 0);
    }

    if (!IsMatch (character, item))
    {
        ioFields.toHit--;
        ioFields.armorClass++;
        ioFields.isCritical  = false;
        ioFields.hasMismatch = true;

        if (character.kind == WizardryCharacter::kClassNinja)
        {
            ioFields.isCriticalKnown = false;
        }

        return;
    }

    ioFields.toHit      += item.toHit;
    ioFields.armorClass -= item.armorClass;
    ioFields.swings      = (std::max) (ioFields.swings, item.swings);

    for (size_t i = 0; i < item.bonuses.size(); i++)
    {
        ioFields.bonuses[i] += item.bonuses[i];
    }

    if (item.type == WizardryItemRecords::kWeapon)
    {
        ioFields.damageDice   = item.damageDice;
        ioFields.damageSides  = item.damageSides;
        ioFields.damageBonus += item.damageBonus;
        ioFields.range        = item.range;
        ioFields.monsterKinds = item.monsterKinds;

        if (item.isCritical)
        {
            ioFields.isCritical      = true;
            ioFields.isCriticalKnown = ioFields.isCriticalKnown && !ioFields.hasMismatch;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::SetBareNinja
//
//  A Wizardry V Ninja with nothing equipped has an armor class, damage dice
//  and a range that improve with the level.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::SetBareNinja (int level, ItemFields & ioFields)
{
    constexpr int  kBareArmor      = 8;
    constexpr int  kLevelsPerArmor = 2;
    constexpr int  kSidesBase      = 4;
    constexpr int  kSidesStep      = 2;
    constexpr int  kLevelsPerStep  = 8;
    constexpr int  kSidesMax       = 10;



    ioFields.armorClass  = kBareArmor - level / kLevelsPerArmor;
    ioFields.damageSides = (std::min) (kSidesBase + kSidesStep * (level / kLevelsPerStep), kSidesMax);
    ioFields.range       = (level > kLevelsPerStep) ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::WriteFields
//
//  The two bonuses are a byte each. The game's code limits them to 100, which
//  wasn't checked in the game, so neither is written when one is over it.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::WriteFields (const ItemFields & fields, std::span<Byte> ioRecord)
{
    constexpr size_t  kBonusesAt  = 134;
    constexpr size_t  kCriticalAt = 140;
    constexpr int     kBonusMax   = 100;



    for (auto [at, value] : { std::pair<size_t, int> { 130, fields.toHit        },
                              std::pair<size_t, int> { 132, fields.armorClass   },
                              std::pair<size_t, int> { 136, fields.healing      },
                              std::pair<size_t, int> { 142, fields.swings       },
                              std::pair<size_t, int> { 144, fields.damageDice   },
                              std::pair<size_t, int> { 146, fields.damageSides  },
                              std::pair<size_t, int> { 148, fields.damageBonus  },
                              std::pair<size_t, int> { 150, fields.range        },
                              std::pair<size_t, int> { 152, fields.protection   },
                              std::pair<size_t, int> { 156, fields.resistance   },
                              std::pair<size_t, int> { 160, fields.monsterKinds },
                              std::pair<size_t, int> { 204, fields.bodyArmor    } })
    {
        WizardryScenario::WriteWord (ioRecord, at, value);
    }

    if (fields.isCriticalKnown)
    {
        WizardryScenario::WriteWord (ioRecord, kCriticalAt, fields.isCritical ? 1 : 0);
    }

    if (fields.bonuses[0] <= kBonusMax && fields.bonuses[1] <= kBonusMax)
    {
        ioRecord[kBonusesAt]     = (Byte) fields.bonuses[0];
        ioRecord[kBonusesAt + 1] = (Byte) fields.bonuses[1];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::WriteWizardry5
//
//  Every item is applied for what it adds when carried, then the equipped
//  ones for the rest.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::WriteWizardry5 (const WizardryCharacter & character, std::span<const CarriedItem> items, bool areItemsKnown, std::span<Byte> ioRecord)
{
    using W = WizardryCharacter;

    ItemFields  fields;
    int         strength    = character.attributes[W::kStrength];
    bool        hasEquipped = false;



    WriteSaves (GetSaves (Game::Wizardry5, character), ioRecord);

    if (!areItemsKnown)
    {
        return;
    }

    fields.toHit       = WizardryLevelRules::GetToHitBonus (Game::Wizardry5, character.kind, character.level, strength);
    fields.damageBonus = (std::max) (0, strength - kStrongFrom);
    fields.swings      = WizardryLevelRules::GetSwings (Game::Wizardry5, character.kind, character.level);
    fields.isCritical  = character.kind == W::kClassNinja;

    for (const CarriedItem & item : items)
    {
        AddCarried (character, item.record, fields);
    }

    for (const CarriedItem & item : items)
    {
        if (item.isEquipped)
        {
            AddEquipped (character, item.record, fields);
            hasEquipped = true;
        }
    }

    if (character.kind == W::kClassNinja && !hasEquipped)
    {
        SetBareNinja (character.level, fields);
    }

    WriteFields (fields, ioRecord);
}
