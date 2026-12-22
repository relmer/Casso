#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFields
//
//  The fields of a character record that the game computes from the others
//  when a party enters the maze: the saving throws, the to-hit bonus, the
//  damage bonus, the swings per round, and a bare-handed Ninja's armor class.
//  After an edit of the level, strength or luck they are computed again, so
//  the record has the bytes the game would write.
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

    //  What one equipped item adds. An item whose alignment doesn't match the
    //  character's takes 1 from the to-hit bonus and adds nothing.
    struct Equipment
    {
        bool  isMatch     = false;
        bool  isWeapon    = false;
        int   toHit       = 0;
        int   damageBonus = 0;
        int   swings      = 0;
    };

    //  Whether the edit changes a value the fields are computed from.
    static bool   IsAffected (const WizardryCharacter & original, const WizardryCharacter & edited);

    //  The five saving throws. A smaller value is better.
    static Saves  GetSaves   (Game game, const WizardryCharacter & character);

    //  The fields, into the character's record. `equipment` is each equipped
    //  item in inventory order. With `isEquipmentKnown` false, only the
    //  saving throws are written, since the others depend on the items.
    static void   Write      (Game game, const WizardryCharacter & character, std::span<const Equipment> equipment, bool isEquipmentKnown, std::span<Byte> ioRecord);

private:
    //  What a class or a race takes from one of the saving throws.
    struct SaveChange
    {
        int  owner  = 0;
        int  save   = 0;
        int  amount = 0;
    };

    //  Where each field begins in a game's record; kNone for one that isn't
    //  written.
    struct Layout
    {
        size_t  toHit;
        size_t  armorClass;
        size_t  swings;
        size_t  damageSides;
        size_t  damageBonus;
        size_t  range;
    };

    static constexpr size_t  kNone     = SIZE_MAX;
    static constexpr size_t  kSavesAt  = 48;

    static const Layout &  GetLayout  (Game game);
    static void            WriteSaves (const Saves & saves, std::span<Byte> ioRecord);
    static void            WriteNinja (Game game, int level, const Layout & layout, std::span<Byte> ioRecord);
};
