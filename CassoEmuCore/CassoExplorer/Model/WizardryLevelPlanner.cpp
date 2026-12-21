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

void WizardryLevelPlanner::Init (const WizardryCharacter & start, const WizardryLevelRules::ExperienceTable & table, IWizardryRandom & random)
{
    m_start  = start;
    m_table  = table;
    m_random = &random;

    m_gains.clear();
    m_declines.clear();
    m_unchecked.clear();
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
//  WizardryLevelPlanner::SetOfferChecked
//
//  A required spell stays checked.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::SetOfferChecked (size_t offer, bool checked)
{
    if (offer >= m_plan.offers.size() || m_plan.offers[offer].required)
    {
        return;
    }

    if (checked)
    {
        m_unchecked.erase (m_plan.offers[offer].spell);
    }
    else
    {
        m_unchecked.insert (m_plan.offers[offer].spell);
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::Reroll
//
//  New attribute rolls for every level, and new hit points from the game's
//  dice.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::Reroll()
{
    m_gains.clear();
    m_declines.clear();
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
//  overrides, the highest level, the spells and the hit points.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::Rebuild()
{
    int  attributes[W::kAttributeCount] = {};



    std::copy (std::begin (m_start.attributes), std::end (m_start.attributes), attributes);
    m_plan.vitalityStopped = false;

    for (int level = m_start.level + 1; level <= m_plan.level; level++)
    {
        ApplyGain (level, attributes);
    }

    for (int level = m_start.level; level > m_plan.level; level--)
    {
        ApplyDecline (level, attributes);
    }

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        m_plan.attributes[i] = m_overrides[i].value_or (attributes[i]);
        m_plan.changes[i]    = m_plan.attributes[i] - m_start.attributes[i];
    }

    m_plan.maxLevel = (std::max) (m_start.maxLevel, m_plan.level);

    BuildOffers();
    BuildHitPoints();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::BuildOffers
//
//  Above the starting level, every unknown spell of each spell level the
//  class can now cast, checked unless the user cleared it. In a spell level
//  with no spell known, the first one is required, as the game always
//  teaches it. The spell points follow from the spells known.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::BuildOffers()
{
    int  first = 0;
    int  last  = 0;



    m_plan.offers.clear();
    m_plan.spellsKnown = m_start.spellsKnown;

    for (int isMage = 0; m_plan.level > m_start.level && isMage <= 1; isMage++)
    {
        for (int spellLevel = 1; spellLevel <= W::kSpellLevels; spellLevel++)
        {
            bool  noneKnown = WizardryLevelRules::CountKnown (m_start.spellsKnown, isMage != 0, spellLevel) == 0;

            if (!WizardryLevelRules::CanCast (m_start.kind, m_plan.level, isMage != 0, spellLevel))
            {
                continue;
            }

            WizardrySpells::GetLevelRange (isMage != 0, spellLevel, first, last);

            for (int spell = first; spell <= last; spell++)
            {
                LevelPlan::Offer  offer;

                if (m_start.IsSpellKnown (spell))
                {
                    continue;
                }

                offer.spell    = spell;
                offer.required = noneKnown && spell == first;
                offer.checked  = offer.required || !m_unchecked.contains (spell);

                if (offer.checked)
                {
                    m_plan.spellsKnown |= 1ull << spell;
                }

                m_plan.offers.push_back (offer);
            }
        }
    }

    WizardryLevelRules::GetSpellPoints (m_start.kind, m_plan.level, m_plan.spellsKnown, m_plan.mageSp, m_plan.priestSp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner::BuildHitPoints
//
//  The range for the level and the plan's Vitality. The chosen value, or
//  else the starting most, is the value when it is in the range, and
//  otherwise the nearer end is. At the starting level the range includes the
//  starting most.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPlanner::BuildHitPoints()
{
    int  low  = 0;
    int  high = 0;



    WizardryLevelRules::GetHpRange (m_start.kind, m_plan.attributes[W::kVitality], m_plan.level, m_start.hpMost, m_plan.level > m_start.level, low, high);

    if (m_plan.level == m_start.level)
    {
        low  = (std::min) (low,  m_start.hpMost);
        high = (std::max) (high, m_start.hpMost);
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
    int  rolls = WizardryLevelRules::GetHpRollCount (m_start.kind, m_plan.level);
    int  bonus = WizardryLevelRules::GetVitalityBonus (m_plan.attributes[W::kVitality]);
    int  die   = WizardryLevelRules::GetHpDie (m_start.kind);
    int  total = 0;



    for (int i = 0; i < rolls && total < W::kHpMax; i++)
    {
        total += (std::max) (1, m_random->Next (die) + 1 + bonus);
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
    ioCharacter.maxLevel    = (std::max) (ioCharacter.maxLevel, m_plan.level);
    ioCharacter.hpMost      = m_plan.hpMost;
    ioCharacter.hpLeft      = (std::min) (ioCharacter.hpLeft, m_plan.hpMost);
    ioCharacter.spellsKnown = m_plan.spellsKnown;

    std::copy (std::begin (m_plan.attributes), std::end (m_plan.attributes), ioCharacter.attributes);
    std::copy (m_plan.mageSp.begin(),   m_plan.mageSp.end(),   ioCharacter.mageSp);
    std::copy (m_plan.priestSp.begin(), m_plan.priestSp.end(), ioCharacter.priestSp);
}
