#include "Pch.h"

#include "FileTypes/WizardryCombatFields.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryScenario.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::GetLayout
//
////////////////////////////////////////////////////////////////////////////////

const WizardryCombatFields::Layout & WizardryCombatFields::GetLayout (Game game)
{
    static constexpr Layout  kScenario = { .toHit = 174, .armorClass = 176, .swings = 182, .damageSides = kNone, .damageBonus = 188, .range = kNone };
    static constexpr Layout  kPlayer   = { .toHit = 130, .armorClass = 132, .swings = 142, .damageSides = 146,   .damageBonus = 148, .range = 150   };



    return (game == Game::Wizardry5) ? kPlayer : kScenario;
}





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
//  WizardryCombatFields::WriteNinja
//
//  A Ninja with nothing equipped has an armor class that improves with the
//  level. In Wizardry V the damage dice and the range do too.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::WriteNinja (Game game, int level, const Layout & layout, std::span<Byte> ioRecord)
{
    constexpr int  kBareArmor      = 10 - 2;
    constexpr int  kLevelsPerArmor = 3;
    constexpr int  kLevelsPerFive  = 2;
    constexpr int  kSidesBase      = 4;
    constexpr int  kSidesStep      = 2;
    constexpr int  kLevelsPerStep  = 8;
    constexpr int  kSidesMax       = 10;
    bool           isFive          = game == Game::Wizardry5;



    WizardryScenario::WriteWord (ioRecord, layout.armorClass, kBareArmor - level / (isFive ? kLevelsPerFive : kLevelsPerArmor));

    if (isFive)
    {
        WizardryScenario::WriteWord (ioRecord, layout.damageSides, (std::min) (kSidesBase + kSidesStep * (level / kLevelsPerStep), kSidesMax));
        WizardryScenario::WriteWord (ioRecord, layout.range,      (level > kLevelsPerStep) ? 1 : 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields::Write
//
//  Strength over 15 adds to the hit and damage bonuses. The swings are the
//  most of the level's and each matching item's.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCombatFields::Write (Game game, const WizardryCharacter & character, std::span<const Equipment> equipment, bool isEquipmentKnown, std::span<Byte> ioRecord)
{
    using W = WizardryCharacter;

    constexpr int   kStrongFrom = 15;
    const Layout  & layout      = GetLayout (game);
    int             strength    = character.attributes[W::kStrength];
    int             toHit       = WizardryLevelRules::GetToHitBonus (game, character.kind, character.level, strength);
    int             damage      = (std::max) (0, strength - kStrongFrom);
    int             swings      = WizardryLevelRules::GetSwings (game, character.kind, character.level);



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

    WizardryScenario::WriteWord (ioRecord, layout.toHit,       toHit);
    WizardryScenario::WriteWord (ioRecord, layout.swings,      swings);
    WizardryScenario::WriteWord (ioRecord, layout.damageBonus, damage);

    if (character.kind == W::kClassNinja && equipment.empty())
    {
        WriteNinja (game, character.level, layout, ioRecord);
    }
}





