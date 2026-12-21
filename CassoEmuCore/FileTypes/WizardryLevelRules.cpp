#include "Pch.h"

#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::TryReadExperienceTable
//
//  The table is record 0 of the scenario's experience zone: for each class,
//  13 amounts of three words each.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::TryReadExperienceTable (std::span<const Byte> scenario, ExperienceTable & outTable)
{
    WizardryScenario::Contents  contents;
    size_t                      at      = 0;
    bool                        isFound = false;



    outTable = ExperienceTable();

    isFound = WizardryScenario::ReadContents (scenario, contents)
           && contents.count[kExperienceZone] > 0
           && WizardryScenario::TryLocate (scenario, contents, kExperienceZone, 0, kTableBytes, at);

    if (!isFound)
    {
        return false;
    }

    for (int kind = 0; kind < kClassCount; kind++)
    {
        for (int entry = 0; entry <= kTableLevels; entry++)
        {
            outTable.entries[kind][entry] = WizardryScenario::ReadAmount (scenario, at + ((size_t) kind * (kTableLevels + 1) + (size_t) entry) * kAmountBytes);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetExperienceToLeave
//
//  Past level 12, the entry for 12 plus the step for each level past 12, as
//  the inn adds it.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t WizardryLevelRules::GetExperienceToLeave (const ExperienceTable & table, int kind, int level)
{
    const uint64_t  * row = table.entries[std::clamp (kind, 0, kClassCount - 1)];



    if (level < 1)
    {
        return 0;
    }

    if (level <= kTableLevels)
    {
        return row[level];
    }

    return row[kTableLevels] + (uint64_t) (level - kTableLevels) * row[0];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetExperienceForLevel
//
////////////////////////////////////////////////////////////////////////////////

uint64_t WizardryLevelRules::GetExperienceForLevel (const ExperienceTable & table, int kind, int level)
{
    return (level <= 1) ? 0 : GetExperienceToLeave (table, kind, level - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetLevelForExperience
//
//  The highest level whose requirement is at most the experience, up to the
//  record's largest level.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetLevelForExperience (const ExperienceTable & table, int kind, uint64_t experience)
{
    int  level = 1;



    while (level < WizardryCharacter::kLevelMax && GetExperienceToLeave (table, kind, level) <= experience)
    {
        level++;
    }

    return level;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetHpDie
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetHpDie (int kind)
{
    switch (kind)
    {
        case WizardryCharacter::kClassFighter:
        case WizardryCharacter::kClassLord:
            return 10;

        case WizardryCharacter::kClassPriest:
        case WizardryCharacter::kClassSamurai:
            return 8;

        case WizardryCharacter::kClassMage:
            return 4;

        default:
            return 6;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetVitalityBonus
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetVitalityBonus (int vitality)
{
    static constexpr int  s_kBonuses[] = { -2, -1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3 };



    if (vitality < WizardryCharacter::kAttributeMin || vitality > WizardryCharacter::kAttributeMax)
    {
        return 0;
    }

    return s_kBonuses[vitality - WizardryCharacter::kAttributeMin];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetHpRollCount
//
//  One roll for each level, and one more for a Samurai.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetHpRollCount (int kind, int level)
{
    return (std::max) (level, 1) + ((kind == WizardryCharacter::kClassSamurai) ? 1 : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetHpRange
//
//  Each roll is the die plus the vitality bonus, at least 1. When the level
//  is gained and the sum isn't more than the old most, the game sets the
//  old most plus 1, so a gain never lowers the most.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelRules::GetHpRange (int kind, int vitality, int level, int oldMost, bool isGain, int & outLow, int & outHigh)
{
    int  rolls  = GetHpRollCount (kind, level);
    int  bonus  = GetVitalityBonus (vitality);
    int  lowest = (std::max) (1, 1 + bonus);
    int  most   = (std::max) (1, GetHpDie (kind) + bonus);



    outLow  = (std::min) (rolls * lowest, WizardryCharacter::kHpMax);
    outHigh = (std::min) (rolls * most,   WizardryCharacter::kHpMax);

    if (isGain)
    {
        outLow  = (std::max) (outLow,  (std::min) (oldMost + 1, WizardryCharacter::kHpMax));
        outHigh = (std::max) (outHigh, outLow);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetCasterRule
//
//  The level subtracted before the first spell level gets points, and how
//  many fewer each next spell level gets.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::GetCasterRule (int kind, bool isMage, CasterRule & outRule)
{
    using W = WizardryCharacter;

    static constexpr struct { int kind; bool isMage; CasterRule rule; }  s_kRules[] =
    {
        { W::kClassPriest,  false, { 0, 2 } },
        { W::kClassMage,    true,  { 0, 2 } },
        { W::kClassBishop,  false, { 3, 4 } },
        { W::kClassBishop,  true,  { 0, 4 } },
        { W::kClassLord,    false, { 3, 2 } },
        { W::kClassSamurai, true,  { 3, 3 } },
    };



    for (const auto & entry : s_kRules)
    {
        if (entry.kind == kind && entry.isMage == isMage)
        {
            outRule = entry.rule;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetCastCount
//
//  The points from the level alone for a spell level, before the spells
//  known count: the level less the offset for spell level 1, then less the step
//  for each next spell level, at most 9.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetCastCount (int kind, int level, bool isMage, int spellLevel)
{
    CasterRule  rule;
    int         count = 0;



    if (!GetCasterRule (kind, isMage, rule))
    {
        return 0;
    }

    count = level - rule.offset - (spellLevel - 1) * rule.step;

    return std::clamp (count, 0, kSpellPointsMax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::CanCast
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::CanCast (int kind, int level, bool isMage, int spellLevel)
{
    return GetCastCount (kind, level, isMage, spellLevel) > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::CountKnown
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::CountKnown (uint64_t spellsKnown, bool isMage, int spellLevel)
{
    int  first = 0;
    int  last  = 0;
    int  count = 0;



    WizardrySpells::GetLevelRange (isMage, spellLevel, first, last);

    for (int spell = first; spell <= last; spell++)
    {
        count += (int) ((spellsKnown >> spell) & 1);
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetSpellPoints
//
//  Each spell level gets as many points as spells known in it, raised to
//  the count for the class and level, as the inn sets them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelRules::GetSpellPoints (int kind, int level, uint64_t spellsKnown, SpellPoints & outMage, SpellPoints & outPriest)
{
    for (int i = 0; i < WizardryCharacter::kSpellLevels; i++)
    {
        int  mage   = (std::max) (CountKnown (spellsKnown, true,  i + 1), GetCastCount (kind, level, true,  i + 1));
        int  priest = (std::max) (CountKnown (spellsKnown, false, i + 1), GetCastCount (kind, level, false, i + 1));

        outMage[(size_t) i]   = (std::min) (mage,   kSpellPointsMax);
        outPriest[(size_t) i] = (std::min) (priest, kSpellPointsMax);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetSwings
//
//  One, plus level div 5 for the fighting classes, plus one for a Ninja, at
//  most 10. A weapon with more swings replaces this in the maze.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetSwings (int kind, int level)
{
    constexpr int  kLevelsPerSwing = 5;
    int            swings          = 1;
    bool           isFighting      = kind == WizardryCharacter::kClassFighter || kind >= WizardryCharacter::kClassSamurai;



    if (isFighting)
    {
        swings += level / kLevelsPerSwing + ((kind == WizardryCharacter::kClassNinja) ? 1 : 0);
    }

    return (std::min) (swings, kSwingsMax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetToHitBonus
//
//  2 plus level div 3 for Priests and the fighting classes, otherwise level
//  div 5; plus strength over 15, or less 6 minus strength under 6.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetToHitBonus (int kind, int level, int strength)
{
    constexpr int  kFighterBase     = 2;
    constexpr int  kFighterPerLevel = 3;
    constexpr int  kOtherPerLevel   = 5;
    constexpr int  kStrongFrom      = 15;
    constexpr int  kWeakBelow       = 6;
    bool           isFighting       = kind == WizardryCharacter::kClassPriest || kind == WizardryCharacter::kClassFighter || kind >= WizardryCharacter::kClassSamurai;
    int            bonus            = isFighting ? kFighterBase + level / kFighterPerLevel : level / kOtherPerLevel;



    if (strength > kStrongFrom)
    {
        bonus += strength - kStrongFrom;
    }
    else if (strength < kWeakBelow)
    {
        bonus += strength - kWeakBelow;
    }

    return bonus;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetAbilities
//
//  The to-hit bonus; the chance to disarm a trap on maze level 1 and to
//  find a chest's trap; a Bishop's chance to identify an item; the chance
//  to dispel undead of level 1; and a Ninja's critical hits.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> WizardryLevelRules::GetAbilities (const WizardryCharacter & character)
{
    using W = WizardryCharacter;

    constexpr int              kDisarmRoll       = 70;
    constexpr int              kDisarmSkill      = 50;
    constexpr int              kThiefInspect     = 6;
    constexpr int              kNinjaInspect     = 4;
    constexpr int              kInspectMax       = 95;
    constexpr int              kIdentifyBase     = 10;
    constexpr int              kIdentifyPer      = 5;
    constexpr int              kCurseBase        = 35;
    constexpr int              kCursePer         = 3;
    constexpr int              kDispelBase       = 50;
    constexpr int              kDispelPer        = 5;
    constexpr int              kDispelPerLevel   = 10;
    constexpr int              kLordDispel       = 40;
    constexpr int              kBishopDispel     = 20;
    constexpr int              kLordDispelFrom   = 9;
    constexpr int              kBishopDispelFrom = 4;
    constexpr int              kPercent          = 100;
    std::vector<std::wstring>  lines;
    int                        kind              = character.kind;
    int                        level             = character.level;
    int                        agility           = character.attributes[W::kAgility];
    bool                       isThief           = kind == W::kClassThief || kind == W::kClassNinja;
    int                        disarm            = std::clamp (level - 1 + (isThief ? kDisarmSkill : 0), 0, kDisarmRoll);
    int                        inspect           = (std::min) (agility * ((kind == W::kClassThief) ? kThiefInspect : (kind == W::kClassNinja) ? kNinjaInspect : 1), kInspectMax);
    int                        dispel            = kDispelBase + kDispelPer * level - kDispelPerLevel;
    bool                       canDispel         = kind == W::kClassPriest || (kind == W::kClassLord && level >= kLordDispelFrom) || (kind == W::kClassBishop && level >= kBishopDispelFrom);



    lines.push_back (std::format (L"To-hit bonus: {:+}", GetToHitBonus (kind, level, character.attributes[W::kStrength])));
    lines.push_back (std::format (L"Disarm a trap on maze level 1: {} in {}, 1 less on each level below", disarm, kDisarmRoll));
    lines.push_back (std::format (L"Inspect a chest for traps: {}%", inspect));

    if (kind == W::kClassBishop)
    {
        lines.push_back (std::format (L"Identify an item: {}%, with a {}% chance of a curse",
                                      (std::min) (kIdentifyBase + kIdentifyPer * level, kPercent),
                                      std::clamp (kCurseBase - kCursePer * level, 0, kPercent)));
    }

    if (canDispel)
    {
        dispel -= (kind == W::kClassLord) ? kLordDispel : (kind == W::kClassBishop) ? kBishopDispel : 0;
        lines.push_back (std::format (L"Dispel undead of level 1: {}%, 10% less for each level more", std::clamp (dispel, 0, kPercent)));
    }

    if (kind == W::kClassNinja)
    {
        lines.push_back (L"Critical hits: can kill with one blow");
    }

    return lines;
}
