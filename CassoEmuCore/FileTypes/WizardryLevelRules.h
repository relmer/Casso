#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules
//
//  The rules a game uses when a character makes a level at the inn: the
//  experience each class needs, the hit points it can roll, the spell
//  points it gets, and the abilities that follow from its level. Wizardry
//  II and III use Wizardry I's record and are taken to use its rules.
//  Wizardry V has the same spell point formula with other hit dice, swings
//  and abilities.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryLevelRules
{
public:
    static constexpr int  kClassCount     = 8;
    static constexpr int  kTableLevels    = 12;
    static constexpr int  kSwingsMax      = 10;

    using Game        = WizardryCharacter::Game;
    using SpellPoints = std::array<int, WizardryCharacter::kSpellLevels>;

    //  The scenario's experience table: for each class, entry n of 1 to 12 is
    //  the experience needed to go from level n to n + 1, and entry 0 is the amount
    //  added for each level past 12.
    struct ExperienceTable
    {
        uint64_t  entries[kClassCount][kTableLevels + 1] = {};
    };

    //  One roll's hit points, smallest and largest, before the vitality
    //  bonus.
    struct HpDie
    {
        int  low  = 1;
        int  high = 1;
    };

    //  The table in a SCENARIO.DATA, or on a Wizardry V disk's sectors.
    static bool      TryReadExperienceTable (std::span<const Byte> scenario, ExperienceTable & outTable);
    static bool      TryReadWizardry5Table  (std::span<const Byte> diskSectors, ExperienceTable & outTable);

    //  The experience needed to go up from a level, and for a level; and
    //  the level for an amount of experience.
    static uint64_t  GetExperienceToLeave   (const ExperienceTable & table, int kind, int level);
    static uint64_t  GetExperienceForLevel  (const ExperienceTable & table, int kind, int level);
    static int       GetLevelForExperience  (const ExperienceTable & table, int kind, uint64_t experience);

    //  One level's roll of hit points, before the floor of 1; and the most
    //  hit points a level can have.
    static HpDie     GetHpDie               (Game game, int kind);
    static int       GetVitalityBonus       (int vitality);
    static int       GetHpRollCount         (int kind, int level);
    static void      GetHpRange             (Game game, int kind, int vitality, int level, int oldMost, bool isGain, int & outLow, int & outHigh);

    //  The spell points a class has at a level with the spells known.
    static void      GetSpellPoints         (Game game, int kind, int level, uint64_t spellsKnown, SpellPoints & outMage, SpellPoints & outPriest);
    static int       CountKnown             (Game game, uint64_t spellsKnown, bool isMage, int spellLevel);

    //  Whether the class gets points in a spell level at a level, before the
    //  spells known count.
    static bool      CanCast                (int kind, int level, bool isMage, int spellLevel);

    //  Whether the class learns spells at any level. The rule is the same in
    //  every game.
    static bool      IsSpellClass           (int kind);

    //  Whether the inn can teach the spell. Wizardry V never teaches ABRIEL.
    static bool      CanLearn               (Game game, int spell) { return game != Game::Wizardry5 || spell != kAbriel; }

    static int       GetSwings              (Game game, int kind, int level);
    static int       GetToHitBonus          (Game game, int kind, int level, int strength);

    //  The abilities that follow from the class, level and attributes, one
    //  line each.
    static std::vector<std::wstring>  GetAbilities (Game game, const WizardryCharacter & character);

private:
    struct CasterRule
    {
        int  offset = 0;
        int  step   = 0;
    };

    static bool  GetCasterRule   (int kind, bool isMage, CasterRule & outRule);
    static int   GetCastCount    (int kind, int level, bool isMage, int spellLevel);
    static void  ReadTable       (std::span<const Byte> bytes, size_t at, ExperienceTable & outTable);
    static bool  IsRising        (const ExperienceTable & table);

    static std::wstring               GetDisarmLine          (int chance);
    static std::wstring               GetInspectLine         (const WizardryCharacter & character);
    static bool                       CanDispel              (int kind, int level);
    static std::wstring               GetDispelLine          (int level, int penalty, int least);
    static int                        GetWizardry5ClassToHit (int kind, int level);
    static std::vector<std::wstring>  GetWizardry5Abilities  (const WizardryCharacter & character);

    static constexpr int     kExperienceZone  = 7;
    static constexpr size_t  kAmountBytes     = 6;
    static constexpr size_t  kTableBytes      = kClassCount * (kTableLevels + 1) * kAmountBytes;
    static constexpr int     kSpellPointsMax  = 9;
    static constexpr int     kAbriel          = 30;
    static constexpr int     kPercent         = 100;

    //  Wizardry V's zones are in the first block of DRAGON.DATA: a word for
    //  each zone's record size, then a word for each zone's first block.
    static constexpr size_t  kZoneSizesAt     = 78;
    static constexpr size_t  kZoneBlocksAt    = 96;
};
