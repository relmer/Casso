#include "Pch.h"

#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardrySpells.h"
#include "FileTypes/WizardryVolume.h"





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

    ReadTable (scenario, at, outTable);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::TryReadWizardry5Table
//
//  DRAGON.DATA's zone 7. A table whose entries don't rise isn't an
//  experience table, as when the disk's blocks couldn't be decoded and read
//  as zeros.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::TryReadWizardry5Table (std::span<const Byte> diskSectors, ExperienceTable & outTable)
{
    static constexpr const char  * kpszFile = "DRAGON.DATA";
    constexpr size_t               kBlock   = WizardryVolume::kBlockBytes;
    std::vector<Byte>              header;
    std::vector<Byte>              table;
    size_t                         zoneAt   = 2 * (size_t) kExperienceZone;
    int                            first    = 0;
    bool                           isFound  = WizardryVolume::TryReadBlocks (diskSectors, kpszFile, 0, 1, header);



    outTable = ExperienceTable();
    isFound  = isFound && WizardryScenario::ReadWord (header, kZoneSizesAt + zoneAt) == (int) kTableBytes;

    if (isFound)
    {
        first   = WizardryScenario::ReadWord (header, kZoneBlocksAt + zoneAt);
        isFound = first > 0 && WizardryVolume::TryReadBlocks (diskSectors, kpszFile, first, (int) ((kTableBytes + kBlock - 1) / kBlock), table);
    }

    if (isFound)
    {
        ReadTable (table, 0, outTable);
        isFound = IsRising (outTable);
    }

    if (!isFound)
    {
        outTable = ExperienceTable();
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::ReadTable
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelRules::ReadTable (std::span<const Byte> bytes, size_t at, ExperienceTable & outTable)
{
    for (int kind = 0; kind < kClassCount; kind++)
    {
        for (int entry = 0; entry <= kTableLevels; entry++)
        {
            outTable.entries[kind][entry] = WizardryScenario::ReadAmount (bytes, at + ((size_t) kind * (kTableLevels + 1) + (size_t) entry) * kAmountBytes);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::IsRising
//
//  Every class needs more experience for each level than for the one before.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::IsRising (const ExperienceTable & table)
{
    bool  isRising = true;



    for (const uint64_t (& row)[kTableLevels + 1] : table.entries)
    {
        isRising = isRising && row[0] > 0 && row[1] > 0;

        for (int entry = 2; entry <= kTableLevels; entry++)
        {
            isRising = isRising && row[entry] > row[entry - 1];
        }
    }

    return isRising;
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
//  Wizardry V's rolls have the same largest value and start higher.
//
////////////////////////////////////////////////////////////////////////////////

WizardryLevelRules::HpDie WizardryLevelRules::GetHpDie (Game game, int kind)
{
    HpDie  die;



    switch (kind)
    {
        case WizardryCharacter::kClassFighter:
        case WizardryCharacter::kClassLord:
            die = HpDie { 4, 10 };
            break;

        case WizardryCharacter::kClassPriest:
        case WizardryCharacter::kClassSamurai:
            die = HpDie { 3, 8 };
            break;

        case WizardryCharacter::kClassMage:
            die = HpDie { 2, 4 };
            break;

        default:
            die = HpDie { 3, 6 };
            break;
    }

    if (game != Game::Wizardry5)
    {
        die.low = 1;
    }

    return die;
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

void WizardryLevelRules::GetHpRange (Game game, int kind, int vitality, int level, int oldMost, bool isGain, int & outLow, int & outHigh)
{
    HpDie  die    = GetHpDie (game, kind);
    int    rolls  = GetHpRollCount (kind, level);
    int    bonus  = GetVitalityBonus (vitality);
    int    lowest = (std::max) (1, die.low + bonus);
    int    most   = (std::max) (1, die.high + bonus);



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
//  WizardryLevelRules::IsSpellClass
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::IsSpellClass (int kind)
{
    CasterRule  rule;



    return GetCasterRule (kind, true, rule) || GetCasterRule (kind, false, rule);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::CountKnown
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::CountKnown (Game game, uint64_t spellsKnown, bool isMage, int spellLevel)
{
    int  first = 0;
    int  last  = 0;
    int  count = 0;



    WizardrySpells::GetLevelRange (game, isMage, spellLevel, first, last);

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

void WizardryLevelRules::GetSpellPoints (Game game, int kind, int level, uint64_t spellsKnown, SpellPoints & outMage, SpellPoints & outPriest)
{
    for (int i = 0; i < WizardryCharacter::kSpellLevels; i++)
    {
        int  mage   = (std::max) (CountKnown (game, spellsKnown, true,  i + 1), GetCastCount (kind, level, true,  i + 1));
        int  priest = (std::max) (CountKnown (game, spellsKnown, false, i + 1), GetCastCount (kind, level, false, i + 1));

        outMage[(size_t) i]   = (std::min) (mage,   kSpellPointsMax);
        outPriest[(size_t) i] = (std::min) (priest, kSpellPointsMax);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetSwings
//
//  One, plus level div 5 for the fighting classes, plus one for a Ninja, at
//  most 10. In Wizardry V a Thief adds level div 8, up to 4 swings, and a
//  caster level div 12, up to 3 for a Priest and 2 for a Mage or Bishop. A
//  weapon with more swings replaces this in the maze.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetSwings (Game game, int kind, int level)
{
    constexpr int  kLevelsPerSwing       = 5;
    constexpr int  kThiefLevelsPerSwing  = 8;
    constexpr int  kThiefSwingsMax       = 4;
    constexpr int  kCasterLevelsPerSwing = 12;
    constexpr int  kPriestSwingsMax      = 3;
    constexpr int  kMageSwingsMax        = 2;
    int            swings                = 1;
    bool           isFighting            = kind == WizardryCharacter::kClassFighter || kind >= WizardryCharacter::kClassSamurai;



    if (isFighting)
    {
        swings += level / kLevelsPerSwing + ((kind == WizardryCharacter::kClassNinja) ? 1 : 0);
    }
    else if (game == Game::Wizardry5 && kind == WizardryCharacter::kClassThief)
    {
        swings = (std::min) (swings + level / kThiefLevelsPerSwing, kThiefSwingsMax);
    }
    else if (game == Game::Wizardry5)
    {
        swings = (std::min) (swings + level / kCasterLevelsPerSwing, (kind == WizardryCharacter::kClassPriest) ? kPriestSwingsMax : kMageSwingsMax);
    }

    return (std::min) (swings, kSwingsMax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetWizardry5ClassToHit
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetWizardry5ClassToHit (int kind, int level)
{
    constexpr int  kFighterPerLevel = 2;
    constexpr int  kFighterBase     = 1;
    constexpr int  kEliteBase       = 2;
    constexpr int  kPriestPerLevel  = 3;
    constexpr int  kPriestBase      = 1;
    constexpr int  kMagePerLevel    = 4;



    switch (kind)
    {
        case WizardryCharacter::kClassFighter:
            return level / kFighterPerLevel + kFighterBase;

        case WizardryCharacter::kClassSamurai:
        case WizardryCharacter::kClassLord:
        case WizardryCharacter::kClassNinja:
            return level / kFighterPerLevel + kEliteBase;

        case WizardryCharacter::kClassPriest:
            return level / kPriestPerLevel + kPriestBase;

        case WizardryCharacter::kClassThief:
            return level / kPriestPerLevel;

        default:
            return level / kMagePerLevel;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetToHitBonus
//
//  2 plus level div 3 for Priests and the fighting classes, otherwise level
//  div 5; plus strength over 15, or less 6 minus strength under 6. In
//  Wizardry V it is level div 2, plus 1 for a Fighter and 2 for a Samurai,
//  Lord or Ninja; level div 3, plus 1 for a Priest, or for a Thief alone;
//  and level div 4 for a Mage or Bishop. Low strength doesn't make it
//  negative there.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelRules::GetToHitBonus (Game game, int kind, int level, int strength)
{
    constexpr int  kFighterBase     = 2;
    constexpr int  kFighterPerLevel = 3;
    constexpr int  kOtherPerLevel   = 5;
    constexpr int  kStrongFrom      = 15;
    constexpr int  kWeakBelow       = 6;
    bool           isFighting       = kind == WizardryCharacter::kClassPriest || kind == WizardryCharacter::kClassFighter || kind >= WizardryCharacter::kClassSamurai;
    int            bonus            = isFighting ? kFighterBase + level / kFighterPerLevel : level / kOtherPerLevel;



    if (game == Game::Wizardry5)
    {
        bonus = GetWizardry5ClassToHit (kind, level);
    }

    if (strength > kStrongFrom)
    {
        bonus += strength - kStrongFrom;
    }
    else if (strength < kWeakBelow)
    {
        bonus += strength - kWeakBelow;
        bonus  = (game == Game::Wizardry5) ? (std::max) (bonus, 0) : bonus;
    }

    return bonus;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetDisarmLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryLevelRules::GetDisarmLine (int chance)
{
    return std::format (L"Disarm a trap on maze level 1: {}%. Reduced by 1% for each level below.", std::clamp (chance, 0, kPercent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetInspectLine
//
//  Agility, times 6 for a Thief or 4 for a Ninja, at most 95 percent.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryLevelRules::GetInspectLine (const WizardryCharacter & character)
{
    using W = WizardryCharacter;

    constexpr int  kThiefInspect = 6;
    constexpr int  kNinjaInspect = 4;
    constexpr int  kInspectMax   = 95;
    int            factor        = (character.kind == W::kClassThief) ? kThiefInspect : (character.kind == W::kClassNinja) ? kNinjaInspect : 1;



    return std::format (L"Inspect a chest for traps: {}%", (std::min) (character.attributes[W::kAgility] * factor, kInspectMax));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::CanDispel
//
//  A Priest at any level, a Bishop from level 4 and a Lord from level 9.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelRules::CanDispel (int kind, int level)
{
    constexpr int  kLordFrom   = 9;
    constexpr int  kBishopFrom = 4;



    return kind == WizardryCharacter::kClassPriest
        || (kind == WizardryCharacter::kClassLord   && level >= kLordFrom)
        || (kind == WizardryCharacter::kClassBishop && level >= kBishopFrom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetDispelLine
//
//  The chance against undead of level 1, from the class's penalty and the
//  game's least chance.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryLevelRules::GetDispelLine (int level, int penalty, int least)
{
    constexpr int  kBase            = 50;
    constexpr int  kPerLevel        = 5;
    constexpr int  kPerMonsterLevel = 10;
    int            chance           = kBase + kPerLevel * level - kPerMonsterLevel - penalty;



    return std::format (L"Dispel undead of level 1: {}%, 10% less for each level more", std::clamp (chance, least, kPercent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRules::GetWizardry5Abilities
//
//  The to-hit bonus without items; the chance to disarm a trap on maze
//  level 1 and to find a chest's trap; a Bishop's chance to identify an
//  item of the same level, which is higher for an item of a lower one; the
//  chance to dispel undead of level 1; for a Thief or a Ninja, the chance to
//  hide in combat, where a roll below the level plus 2 hides on 2 or more;
//  a Ninja's chance of a critical hit, which is lower against a monster of a
//  higher level; and the swimming skill as the game displays it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> WizardryLevelRules::GetWizardry5Abilities (const WizardryCharacter & character)
{
    using W = WizardryCharacter;

    constexpr int              kDisarmSkill  = 60;
    constexpr int              kHideRoll     = 2;
    constexpr int              kIdentify     = 20;
    constexpr int              kIdentifyMost = 75;
    constexpr int              kSwimDivisor  = 10;
    constexpr int              kDispelLeast  = 5;
    constexpr int              kBishopDispel = 20;
    constexpr int              kLordDispel   = 30;
    constexpr int              kCriticalPer  = 2;
    constexpr int              kCriticalMax  = 50;
    std::vector<std::wstring>  lines;
    int                        kind          = character.kind;
    int                        level         = (std::max) (character.level, W::kLevelMin);
    bool                       isThief       = kind == W::kClassThief || kind == W::kClassNinja;



    lines.push_back (std::format (L"To-hit bonus: {:+}", GetToHitBonus (Game::Wizardry5, kind, level, character.attributes[W::kStrength])));
    lines.push_back (GetDisarmLine (level - 1 + (isThief ? kDisarmSkill : 0)));
    lines.push_back (GetInspectLine (character));

    if (kind == W::kClassBishop)
    {
        lines.push_back (std::format (L"Identify an item of level {}: {}%. {}% more for each level below, up to {}%.", level, kIdentify, kIdentify, kIdentifyMost));
    }

    if (CanDispel (kind, level))
    {
        lines.push_back (GetDispelLine (level, (kind == W::kClassLord) ? kLordDispel : (kind == W::kClassBishop) ? kBishopDispel : 0, kDispelLeast));
    }

    if (isThief)
    {
        lines.push_back (std::format (L"{}% chance to hide during combat", kPercent * level / (level + kHideRoll)));
    }

    if (kind == W::kClassNinja)
    {
        lines.push_back (std::format (L"Critical hits: up to a {}% chance to kill with one blow", (std::min) (kCriticalPer * level, kCriticalMax)));
    }

    lines.push_back (std::format (L"Swim: {}", (character.swim + character.attributes[W::kAgility]) / kSwimDivisor));

    return lines;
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

std::vector<std::wstring> WizardryLevelRules::GetAbilities (Game game, const WizardryCharacter & character)
{
    using W = WizardryCharacter;

    constexpr int              kDisarmRoll       = 70;
    constexpr int              kDisarmSkill      = 50;
    constexpr int              kIdentifyBase     = 10;
    constexpr int              kIdentifyPer      = 5;
    constexpr int              kCurseBase        = 35;
    constexpr int              kCursePer         = 3;
    constexpr int              kLordDispel       = 40;
    constexpr int              kBishopDispel     = 20;
    std::vector<std::wstring>  lines;
    int                        kind              = character.kind;
    int                        level             = character.level;
    bool                       isThief           = kind == W::kClassThief || kind == W::kClassNinja;
    int                        disarm            = std::clamp (level - 1 + (isThief ? kDisarmSkill : 0), 0, kDisarmRoll);



    if (game == Game::Wizardry5)
    {
        return GetWizardry5Abilities (character);
    }

    lines.push_back (std::format (L"To-hit bonus: {:+}", GetToHitBonus (game, kind, level, character.attributes[W::kStrength])));
    lines.push_back (std::format (L"Disarm a trap on maze level 1: {} in {}. Reduced by 1 for each level below.", disarm, kDisarmRoll));
    lines.push_back (GetInspectLine (character));

    if (kind == W::kClassBishop)
    {
        lines.push_back (std::format (L"Identify an item: {}%, with a {}% chance of a curse",
                                      (std::min) (kIdentifyBase + kIdentifyPer * level, kPercent),
                                      std::clamp (kCurseBase - kCursePer * level, 0, kPercent)));
    }

    if (CanDispel (kind, level))
    {
        lines.push_back (GetDispelLine (level, (kind == W::kClassLord) ? kLordDispel : (kind == W::kClassBishop) ? kBishopDispel : 0, 0));
    }

    if (kind == W::kClassNinja)
    {
        lines.push_back (L"Critical hits: can kill with one blow");
    }

    return lines;
}
