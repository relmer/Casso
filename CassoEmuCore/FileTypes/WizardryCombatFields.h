#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryItemRecords.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields
//
//  The fields of a character record that the game computes from the others
//  when a party enters the maze: the saving throws, the to-hit bonus, the
//  damage bonus, the swings per round, and a bare-handed Ninja's armor class.
//  In Wizardry V, also the rest of what the items add. After an edit of the
//  level, strength or luck they are computed again, so the record has the
//  bytes the game would write.
//
//  The formulas are EQUIPCHR's in Wizardry I's Pascal source. Wizardry II and
//  III have the same code. Wizardry V's are from its p-code.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCombatFields
{
public:
    using Game = WizardryCharacter::Game;

    static constexpr int  kSaveCount = 5;

    using Saves = std::array<int, kSaveCount>;

    //  What one equipped item adds in Wizardry I, II and III. An item whose
    //  alignment doesn't match the character's takes 1 from the to-hit bonus
    //  and adds nothing.
    struct Equipment
    {
        bool  isMatch     = false;
        bool  isWeapon    = false;
        int   toHit       = 0;
        int   damageBonus = 0;
        int   swings      = 0;
    };

    //  One item a Wizardry V character has. Some add to the fields without
    //  being equipped.
    struct CarriedItem
    {
        WizardryItemRecords::Item  record;
        bool                       isEquipped = false;
    };

    //  Whether the edit changes a value the fields are computed from.
    static bool   IsAffected     (const WizardryCharacter & original, const WizardryCharacter & edited);

    //  The five saving throws. A smaller value is better.
    static Saves  GetSaves       (Game game, const WizardryCharacter & character);

    //  The fields, into a Wizardry I, II or III character's record.
    //  `equipment` is each equipped item in inventory order. With
    //  `isEquipmentKnown` false, only the saving throws are written, since the
    //  others depend on the items.
    static void   Write          (Game game, const WizardryCharacter & character, std::span<const Equipment> equipment, bool isEquipmentKnown, std::span<Byte> ioRecord);

    //  The fields, into a Wizardry V character's record. `items` is every item
    //  in inventory order.
    static void   WriteWizardry5 (const WizardryCharacter & character, std::span<const CarriedItem> items, bool areItemsKnown, std::span<Byte> ioRecord);

private:
    //  What a class or a race takes from one of the saving throws.
    struct SaveChange
    {
        int  owner  = 0;
        int  save   = 0;
        int  amount = 0;
    };

    //  Wizardry V's fields that depend on the items, as they are with none.
    //  One whose rule wasn't checked in the game for the character's items is
    //  not known, and isn't written.
    struct ItemFields
    {
        int                 toHit           = 0;
        int                 armorClass      = 10;
        std::array<int, 2>  bonuses         = {};
        int                 healing         = 0;
        bool                isCritical      = false;
        bool                isCriticalKnown = true;
        int                 swings          = 0;
        int                 damageDice      = 2;
        int                 damageSides     = 2;
        int                 damageBonus     = 0;
        int                 range           = 0;
        int                 protection      = 0;
        int                 resistance      = 0;
        int                 monsterKinds    = 0;
        int                 bodyArmor       = 0;
        bool                hasMismatch     = false;
    };

    static constexpr size_t  kSavesAt    = 48;
    static constexpr int     kStrongFrom = 15;

    static void  WriteSaves   (const Saves & saves, std::span<Byte> ioRecord);
    static bool  IsMatch      (const WizardryCharacter & character, const WizardryItemRecords::Item & item);
    static void  AddCarried   (const WizardryCharacter & character, const WizardryItemRecords::Item & item, ItemFields & ioFields);
    static void  AddEquipped  (const WizardryCharacter & character, const WizardryItemRecords::Item & item, ItemFields & ioFields);
    static void  SetBareNinja (int level, ItemFields & ioFields);
    static void  WriteFields  (const ItemFields & fields, std::span<Byte> ioRecord);
};
