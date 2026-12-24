#include "Pch.h"

#include "CassoExplorer/Model/WizardryLevelPlanner.h"
#include "CassoExplorer/Model/IWizardryRandom.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::Init
//
//  The plan starts at the character's level and experience, even when the
//  experience allows a higher level, as in the game until the next inn
//  visit.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::Init (Game game, const WizardryCharacter & start, const WizardryLevelRules::ExperienceTable & table, IWizardryRandom & random)
{
    m_game   = game;
    m_start  = start;
    m_table  = table;
    m_random = &random;

    m_gains.clear();
    m_wizardry5Gains.clear();
    m_declines.clear();
    m_spellRolls.clear();
    m_hpChosen.reset();

    for (std::optional<int> & value : m_overrides)
    {
        value.reset();
    }

    m_plan            = LevelPlan();
    m_plan.experience = start.experience;
    m_plan.level      = (std::max) (start.level, W::kLevelMin);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::SetExperience
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::SetExperience (uint64_t experience)
{
    m_plan.experience = (std::min) (experience, W::kAmountMax);
    m_plan.level      = WizardryLevelRules::GetLevelForExperience (m_table, m_start.kind, m_plan.experience);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::SetLevel
//
//  The least experience for the level.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::SetLevel (int level)
{
    SetExperience (GetExperienceForLevel (std::clamp (level, W::kLevelMin, W::kLevelMax)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::GetExperienceForLevel
//
////////////////////////////////////////////////////////////////////////////////

uint64_t WizardryLevelPlanner::GetExperienceForLevel (int level) const
{
    return WizardryLevelRules::GetExperienceForLevel (m_table, m_start.kind, level);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::SetHpMost
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::SetHpMost (int hpMost)
{
    m_hpChosen = hpMost;

    BuildHitPoints();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::SetAttribute
//
//  The value replaces the rolls, and stays while the level changes.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::SetAttribute (int attribute, int value)
{
    if (attribute < 0 || attribute >= W::kAttributeCount)
    {
        return;
    }

    m_overrides[attribute] = std::clamp (value, W::kAttributeMin, W::kAttributeMax);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::Reroll
//
//  New attribute and spell rolls for every level, and new hit points from
//  the game's dice.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::Reroll()
{
    m_gains.clear();
    m_wizardry5Gains.clear();
    m_declines.clear();
    m_spellRolls.clear();
    m_hpChosen.reset();

    Rebuild();

    m_hpChosen = RollHitPoints();

    BuildHitPoints();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::ApplyGain
//
//  The inn's attribute changes for one level made: each attribute changes
//  3 times in 4. It drops when a roll of 0 to 129 is below the age in
//  years, except that an 18 drops only 1 time in 6; otherwise it rises, up
//  to 18. Vitality stops at 3, where the game would kill the character of
//  old age.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::ApplyGain (int level, int (&ioAttributes)[W::kAttributeCount])
{
    auto        found = m_gains.find (level);
    int         years = m_start.ageWeeks / W::kWeeksPerYear;



    if (found == m_gains.end())
    {
        GainRoll  roll;

        for (int i = 0; i < W::kAttributeCount; i++)
        {
            roll.change[i] = m_random->Next (kChangeRoll);
            roll.drop[i]   = m_random->Next (kAgeRoll);
            roll.stay[i]   = m_random->Next (kStayRoll);
        }

        found = m_gains.emplace (level, roll).first;
    }

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        const GainRoll  & roll = found->second;

        if (roll.change[i] == 0)
        {
            continue;
        }

        if (roll.drop[i] < years)
        {
            if (ioAttributes[i] == W::kAttributeMax && roll.stay[i] != kStayDrops)
            {
                continue;
            }

            m_plan.vitalityStopped = m_plan.vitalityStopped || (i == W::kVitality && ioAttributes[i] <= W::kAttributeMin);
            ioAttributes[i]        = (std::max) (ioAttributes[i] - 1, W::kAttributeMin);
        }
        else if (ioAttributes[i] < W::kAttributeMax)
        {
            ioAttributes[i]++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::ApplyWizardry5Gain
//
//  Wizardry V's attribute changes for one level made: each attribute may
//  change 3 times in 4. When a roll of 0 to 149 is below the age in years,
//  it drops only when a roll of 0 to 19 is over its value and a roll of 0
//  to the level is over 3; otherwise it rises, up to 18, when a roll of 0 to
//  41 is over its value. An attribute at 3 doesn't drop, and Vitality stops
//  there, where the game would kill the character of old age.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::ApplyWizardry5Gain (int level, int (&ioAttributes)[W::kAttributeCount])
{
    auto        found = m_wizardry5Gains.find (level);
    int         years = m_start.ageWeeks / W::kWeeksPerYear;



    if (found == m_wizardry5Gains.end())
    {
        Wizardry5GainRoll  roll;

        for (int i = 0; i < W::kAttributeCount; i++)
        {
            roll.change[i] = m_random->Next (kChangeRoll);
            roll.drop[i]   = m_random->Next (kAgeRoll5);
            roll.value[i]  = m_random->Next (kValueRoll5);
            roll.level[i]  = m_random->Next (level + 1);
            roll.gain[i]   = m_random->Next (kGainRoll5);
        }

        found = m_wizardry5Gains.emplace (level, roll).first;
    }

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        const Wizardry5GainRoll  & roll  = found->second;
        int                      & value = ioAttributes[i];

        if (roll.change[i] == 0)
        {
            continue;
        }

        if (roll.drop[i] < years)
        {
            if (value <= W::kAttributeMin)
            {
                m_plan.vitalityStopped = m_plan.vitalityStopped || i == W::kVitality;
            }
            else if (roll.value[i] > value && roll.level[i] > kLevelOver5)
            {
                value--;
            }
        }
        else if (value < W::kAttributeMax && roll.gain[i] > value)
        {
            value++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::RollFirstSpell
//
//  The spell learned in a spell level with no spell known: the first one in
//  Wizardry I to III, and in Wizardry V one of the spells the game can
//  teach, each as likely.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelPlanner::RollFirstSpell (int first, int last)
{
    std::vector<int>  spells;



    if (m_game != Game::Wizardry5)
    {
        return first;
    }

    for (int spell = first; spell <= last; spell++)
    {
        if (WizardryLevelRules::CanLearn (m_game, spell))
        {
            spells.push_back (spell);
        }
    }

    return spells[(size_t) m_random->Next ((int) spells.size())];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::LearnSpells
//
//  The spells the game teaches at one level made, before that level's
//  attribute changes: in each spell level the class can cast, the first
//  spell's roll when none is known, then each unknown spell whose roll of 0 to 29 is
//  below I.Q. for a mage spell or Piety for a priest spell. An override of
//  either attribute is used in place of its value.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::LearnSpells (int level, const int (&attributes)[W::kAttributeCount])
{
    auto  [found, isNew] = m_spellRolls.try_emplace (level);
    SpellRoll  & roll    = found->second;
    int          first   = 0;
    int          last    = 0;



    for (int isMage = 1; isMage >= 0; isMage--)
    {
        int  attribute = isMage != 0 ? W::kIq : W::kPiety;
        int  chance    = m_overrides[attribute].value_or (attributes[attribute]);

        for (int spellLevel = 1; spellLevel <= W::kSpellLevels; spellLevel++)
        {
            if (!WizardryLevelRules::CanCast (m_start.kind, level, isMage != 0, spellLevel))
            {
                continue;
            }

            WizardrySpells::GetLevelRange (m_game, isMage != 0, spellLevel, first, last);

            if (isNew)
            {
                roll.first[first] = RollFirstSpell (first, last);
            }

            if (WizardryLevelRules::CountKnown (m_game, m_plan.spellsKnown, isMage != 0, spellLevel) == 0)
            {
                m_plan.spellsKnown |= 1ull << roll.first[first];
            }

            for (int spell = first; spell <= last; spell++)
            {
                if (!WizardryLevelRules::CanLearn (m_game, spell))
                {
                    continue;
                }

                if (isNew)
                {
                    roll.learn[spell] = m_random->Next (kLearnRoll);
                }

                if (roll.learn[spell] < chance)
                {
                    m_plan.spellsKnown |= 1ull << spell;
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::ApplyDecline
//
//  One level removed below the starting level: each attribute drops with
//  the chance the game changes it on a level made, 3 in 4, never below 3.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::ApplyDecline (int level, int (&ioAttributes)[W::kAttributeCount])
{
    auto  found = m_declines.find (level);



    if (found == m_declines.end())
    {
        DeclineRoll  roll;

        for (int i = 0; i < W::kAttributeCount; i++)
        {
            roll.change[i] = m_random->Next (kChangeRoll);
        }

        found = m_declines.emplace (level, roll).first;
    }

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        if (found->second.change[i] == 0)
        {
            continue;
        }

        m_plan.vitalityStopped = m_plan.vitalityStopped || (i == W::kVitality && ioAttributes[i] <= W::kAttributeMin);
        ioAttributes[i]        = (std::max) (ioAttributes[i] - 1, W::kAttributeMin);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::Rebuild
//
//  The attributes from the start through each level gained or removed, the
//  overrides, the highest level, the spells and the hit points. Wizardry V's
//  field for the highest level is the level when the game last checked for a
//  drain, so it is the new level whenever the level changes.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::Rebuild()
{
    int  attributes[W::kAttributeCount] = {};



    std::copy (std::begin (m_start.attributes), std::end (m_start.attributes), attributes);
    m_plan.vitalityStopped = false;
    m_plan.spellsKnown     = m_start.spellsKnown;

    for (int level = m_start.level + 1; level <= m_plan.level; level++)
    {
        LearnSpells (level, attributes);

        if (m_game == Game::Wizardry5)
        {
            ApplyWizardry5Gain (level, attributes);
        }
        else
        {
            ApplyGain (level, attributes);
        }
    }

    for (int level = m_start.level; !IsDrained() && level > m_plan.level; level--)
    {
        ApplyDecline (level, attributes);
    }

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        m_plan.attributes[i] = m_overrides[i].value_or (attributes[i]);
        m_plan.changes[i]    = m_plan.attributes[i] - m_start.attributes[i];
    }

    m_plan.maxLevel = (std::max) (m_start.maxLevel, m_plan.level);

    if (m_game == Game::Wizardry5)
    {
        m_plan.maxLevel = (m_plan.level == m_start.level) ? m_start.maxLevel : m_plan.level;
    }

    BuildSpells();
    BuildHitPoints();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::BuildSpells
//
//  The spells known that weren't at the start, and the spell points, which
//  follow from the spells known, except after a Wizardry V drain, which
//  doesn't change them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::BuildSpells()
{
    m_plan.newSpells.clear();

    for (int spell = 0; spell < W::kSpellBits; spell++)
    {
        if (((m_plan.spellsKnown >> spell) & 1) != 0 && !m_start.IsSpellKnown (spell))
        {
            m_plan.newSpells.push_back (spell);
        }
    }

    if (IsDrained())
    {
        std::copy (std::begin (m_start.mageSp),   std::end (m_start.mageSp),   m_plan.mageSp.begin());
        std::copy (std::begin (m_start.priestSp), std::end (m_start.priestSp), m_plan.priestSp.begin());
    }
    else
    {
        WizardryLevelRules::GetSpellPoints (m_game, m_start.kind, m_plan.level, m_plan.spellsKnown, m_plan.mageSp, m_plan.priestSp);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::BuildHitPoints
//
//  The range for the level and the plan's Vitality. The chosen value, or
//  else the starting most, is the value when it is in the range, and
//  otherwise the nearer end is. At the starting level the range includes the
//  starting most. A Wizardry V drain has one result: the starting most div
//  the starting level, times the new level.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::BuildHitPoints()
{
    int  low  = 0;
    int  high = 0;



    WizardryLevelRules::GetHpRange (m_game, m_start.kind, m_plan.attributes[W::kVitality], m_plan.level, m_start.hpMost, m_plan.level > m_start.level, low, high);

    if (m_plan.level == m_start.level)
    {
        low  = (std::min) (low,  m_start.hpMost);
        high = (std::max) (high, m_start.hpMost);
    }

    if (IsDrained())
    {
        low  = (std::max) (m_start.hpMost / m_start.level * m_plan.level, W::kHpMostMin);
        high = low;
    }

    m_plan.hpLow  = low;
    m_plan.hpHigh = high;
    m_plan.hpMost = std::clamp (m_hpChosen.value_or (m_start.hpMost), low, high);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::RollHitPoints
//
//  The game's roll for the plan's level: one die per level, plus one for a
//  Samurai, each with the Vitality bonus and at least 1.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryLevelPlanner::RollHitPoints()
{
    int                        rolls = WizardryLevelRules::GetHpRollCount (m_start.kind, m_plan.level);
    int                        bonus = WizardryLevelRules::GetVitalityBonus (m_plan.attributes[W::kVitality]);
    WizardryLevelRules::HpDie  die   = WizardryLevelRules::GetHpDie (m_game, m_start.kind);
    int                        total = 0;



    for (int i = 0; i < rolls && total < W::kHpMax; i++)
    {
        total += (std::max) (1, m_random->Next (die.high - die.low + 1) + die.low + bonus);
    }

    return total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::Apply
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::Apply (WizardryCharacter & ioCharacter) const
{
    ioCharacter.experience  = m_plan.experience;
    ioCharacter.level       = m_plan.level;
    ioCharacter.maxLevel    = m_plan.maxLevel;
    ioCharacter.hpMost      = m_plan.hpMost;
    ioCharacter.hpLeft      = (std::min) (ioCharacter.hpLeft, m_plan.hpMost);
    ioCharacter.spellsKnown = m_plan.spellsKnown;

    std::copy (std::begin (m_plan.attributes), std::end (m_plan.attributes), ioCharacter.attributes);
    std::copy (m_plan.mageSp.begin(),   m_plan.mageSp.end(),   ioCharacter.mageSp);
    std::copy (m_plan.priestSp.begin(), m_plan.priestSp.end(), ioCharacter.priestSp);
}
