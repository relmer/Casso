#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules
//
//  The rules Wizardry I uses when a character makes a level at the inn:
//  the experience each class needs, the hit points it can roll, the spell
//  points it gets, and the abilities that follow from its level. Wizardry
//  II and III use the same record and are taken to use the same rules.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryLevelRules
{
public:
    static constexpr int  kClassCount     = 8;
    static constexpr int  kTableLevels    = 12;
    static constexpr int  kSwingsMax      = 10;

    using SpellPoints = std::array<int, WizardryCharacter::kSpellLevels>;

    //  The scenario's experience table: for each class, entry n of 1 to 12 is
    //  the experience needed to go from level n to n + 1, and entry 0 is the amount
    //  added for each level past 12.
    struct ExperienceTable
    {
        uint64_t  entries[kClassCount][kTableLevels + 1] = {};
    };

    //  Whether the game's level rules and spell fields are known.
    static bool      IsSupported            (WizardryCharacter::Game game) { return game != WizardryCharacter::Game::Wizardry5; }

    static bool      TryReadExperienceTable (std::span<const Byte> scenario, ExperienceTable & outTable);

    //  The experience needed to go up from a level, and for a level; and
    //  the level for an amount of experience.
    static uint64_t  GetExperienceToLeave   (const ExperienceTable & table, int kind, int level);
    static uint64_t  GetExperienceForLevel  (const ExperienceTable & table, int kind, int level);
    static int       GetLevelForExperience  (const ExperienceTable & table, int kind, uint64_t experience);

    //  One level's roll of hit points, smallest and largest, before the
    //  floor of 1; and the most hit points a level can have.
    static int       GetHpDie               (int kind);
    static int       GetVitalityBonus       (int vitality);
    static int       GetHpRollCount         (int kind, int level);
    static void      GetHpRange             (int kind, int vitality, int level, int oldMost, bool isGain, int & outLow, int & outHigh);

    //  The spell points a class has at a level with the spells known.
    static void      GetSpellPoints         (int kind, int level, uint64_t spellsKnown, SpellPoints & outMage, SpellPoints & outPriest);
    static int       CountKnown             (uint64_t spellsKnown, bool isMage, int spellLevel);

    //  Whether the class gets points in a spell level at a level, before the
    //  spells known count.
    static bool      CanCast                (int kind, int level, bool isMage, int spellLevel);

    static int       GetSwings              (int kind, int level);
    static int       GetToHitBonus          (int kind, int level, int strength);

    //  The abilities that follow from the class, level and attributes, one
    //  line each.
    static std::vector<std::wstring>  GetAbilities (const WizardryCharacter & character);

private:
    struct CasterRule
    {
        int  offset = 0;
        int  step   = 0;
    };

    static bool  GetCasterRule   (int kind, bool isMage, CasterRule & outRule);
    static int   GetCastCount    (int kind, int level, bool isMage, int spellLevel);

    static constexpr int     kExperienceZone  = 7;
    static constexpr size_t  kAmountBytes     = 6;
    static constexpr size_t  kTableBytes      = kClassCount * (kTableLevels + 1) * kAmountBytes;
    static constexpr int     kSpellPointsMax  = 9;
};
