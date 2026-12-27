#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemRecords
//
//  Wizardry V's items, from zone 4 of DRAGON.DATA on a scenario disk A. Each
//  record is 30 bytes in WizardryText's code, back to back across the blocks.
//  It decodes to its length as a character, then 58 bytes: 29 words, low byte
//  first. The fields here are the ones whose meaning was checked in the game.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryItemRecords
{
public:
    struct Item
    {
        int                 type         = 0;        // kWeapon, kArmor, or another
        int                 alignment    = 0;        // 0 for any
        bool                isCursed     = false;
        bool                isCritical   = false;    // a weapon with critical hits
        int                 classes      = 0;        // bit n is class n
        int                 healing      = 0;        // each turn; it can be negative
        int                 protection   = 0;        // a bit for each kind
        int                 resistance   = 0;        // the same
        int                 armorClass   = 0;        // subtracted from the character's
        int                 toHit        = 0;
        int                 damageDice   = 0;
        int                 damageSides  = 0;
        int                 damageBonus  = 0;
        int                 swings       = 0;        // 0 for the character's
        int                 monsterKinds = 0;        // a weapon's, a bit for each kind
        std::array<int, 2>  bonuses      = {};       // added to the bytes at 134 and 135 of the character's record
        int                 range        = 0;
    };

    //  Every item, by its number. False when a record can't be read.
    static bool  TryRead (std::span<const Byte> diskSectors, std::vector<Item> & outItems);

    static constexpr int     kWeapon      = 0;
    static constexpr int     kArmor       = 1;
    static constexpr int     kItems       = 136;
    static constexpr int     kZone        = 4;
    static constexpr size_t  kCodedBytes  = 30;
    static constexpr size_t  kRecordBytes = 58;

    //  Where each field is in a decoded record.
    static constexpr size_t  kTypeAt         = 0;
    static constexpr size_t  kAlignmentAt    = 2;
    static constexpr size_t  kBitsAt         = 4;
    static constexpr size_t  kClassesAt      = 30;
    static constexpr size_t  kHealingAt      = 34;
    static constexpr size_t  kProtectionAt   = 36;
    static constexpr size_t  kResistanceAt   = 38;
    static constexpr size_t  kArmorClassAt   = 40;
    static constexpr size_t  kToHitAt        = 42;
    static constexpr size_t  kDamageDiceAt   = 44;
    static constexpr size_t  kDamageSidesAt  = 46;
    static constexpr size_t  kDamageBonusAt  = 48;
    static constexpr size_t  kSwingsAt       = 50;
    static constexpr size_t  kMonsterKindsAt = 52;
    static constexpr size_t  kBonusesAt      = 54;
    static constexpr size_t  kRangeAt        = 56;
    static constexpr int     kCursedBit      = 1;
    static constexpr int     kCriticalBit    = 2;

private:
    static bool  TryDecode (std::span<const Byte> tree, std::span<const Byte> coded, std::vector<Byte> & outRecord);
};
