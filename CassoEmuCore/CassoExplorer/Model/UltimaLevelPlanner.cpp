#include "Pch.h"

#include "CassoExplorer/Model/UltimaLevelPlanner.h"
#include "CassoExplorer/Model/IWizardryRandom.h"
#include "Machines/Apple2/Common/UltimaRules.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::HasLevels
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaLevelPlanner::HasLevels (Game game)
{
    return game == Game::Ultima3 || game == Game::Ultima4 || game == Game::Ultima5;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::HasAttributeGains
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaLevelPlanner::HasAttributeGains (Game game)
{
    return game == Game::Ultima4 || game == Game::Ultima5;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::GetMostLevel
//
////////////////////////////////////////////////////////////////////////////////

int UltimaLevelPlanner::GetMostLevel (Game game)
{
    return UltimaRules::GetLevel (game, kMostExperience).value_or (1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::GetHitPointsPerLevel
//
////////////////////////////////////////////////////////////////////////////////

int64_t UltimaLevelPlanner::GetHitPointsPerLevel (Game game)
{
    constexpr int64_t  kUltima4Points = 100;
    constexpr int64_t  kUltima5Points = 30;



    return game == Game::Ultima4 ? kUltima4Points
         : game == Game::Ultima5 ? kUltima5Points
                                 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::GetExperienceFor
//
////////////////////////////////////////////////////////////////////////////////

int64_t UltimaLevelPlanner::GetExperienceFor (Game game, int level)
{
    constexpr int64_t  kHundred = 100;
    int                above    = std::clamp (level, 1, GetMostLevel (game)) - 1;



    if (above == 0)
    {
        return 0;
    }

    return game == Game::Ultima3 ? above * kHundred : kHundred << (above - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::Init
//
//  The plan starts at the character's level, even when the experience is
//  enough for a higher one, as in the game until it grants the level.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::Init (const Start & start, IWizardryRandom & random)
{
    m_start  = start;
    m_random = &random;
    m_plan   = UltimaLevelPlan();
    m_gains.clear();
    m_attributesTyped.clear();
    m_hitPointsTyped.reset();

    m_plan.experience = start.experience;
    m_plan.level      = start.level;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::SetExperience
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::SetExperience (int64_t experience)
{
    m_plan.experience = std::clamp (experience, (int64_t) 0, kMostExperience);
    m_plan.level      = m_plan.experience == m_start.experience ? m_start.level : UltimaRules::GetLevel (m_start.game, m_plan.experience).value_or (m_start.level);
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::SetLevel
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::SetLevel (int level)
{
    SetExperience (level == m_start.level ? m_start.experience : GetExperienceFor (m_start.game, level));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::SetHitPointsMost
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::SetHitPointsMost (int64_t hitPoints)
{
    m_hitPointsTyped = hitPoints;

    BuildHitPoints();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::SetAttribute
//
//  A value above the limit is valid when the character already has it.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::SetAttribute (int attribute, int value)
{
    size_t  at   = (size_t) attribute;
    int     most = 0;



    if (attribute < 0 || at >= m_start.attributes.size() || at >= m_start.mostAttributes.size())
    {
        return;
    }

    most = (std::max) (m_start.mostAttributes[at], m_start.attributes[at]);

    m_attributesTyped[attribute] = std::clamp (value, 0, most);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::Reroll
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::Reroll()
{
    m_gains.clear();
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::Rebuild()
{
    m_plan.isRaised   = m_plan.level > m_start.level;
    m_plan.attributes = m_start.attributes;

    BuildHitPoints();
    BuildAttributes();
    BuildMagic();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::BuildHitPoints
//
//  In Ultima III, Lord British adds 100 for each visit, until the hundreds
//  are the level, and 25 at most, so the range is from one visit to all of
//  them, with the tens and ones the character started with. In Ultima IV and
//  V, a level has one value. At the starting level the range includes the
//  starting value.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::BuildHitPoints()
{
    constexpr int64_t  kHundred      = 100;
    constexpr int64_t  kMostHundreds = 25;
    int64_t            perLevel      = GetHitPointsPerLevel (m_start.game);
    bool               isSame        = m_plan.level == m_start.level;
    int64_t            rest          = m_start.hitPointsMost % kHundred;
    int64_t            low           = perLevel * m_plan.level;
    int64_t            high          = low;
    int64_t            value         = m_start.hitPointsMost;



    if (m_start.game == Game::Ultima3)
    {
        low  = kHundred + rest;
        high = (std::min) ((int64_t) m_plan.level, kMostHundreds) * kHundred + rest;
    }
    else if (isSame)
    {
        low  = value;
        high = value;
    }

    if (isSame)
    {
        low  = (std::min) (low,  value);
        high = (std::max) (high, value);
    }

    value = m_plan.isRaised ? high : value;

    m_plan.hitPointsLow  = low;
    m_plan.hitPointsHigh = high;
    m_plan.hitPointsMost = std::clamp (m_hitPointsTyped.value_or (value), low, high);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::BuildAttributes
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::BuildAttributes()
{
    bool  hasGains = m_plan.isRaised && HasAttributeGains (m_start.game);



    if (hasGains && !m_gains.contains (m_plan.level))
    {
        m_gains[m_plan.level] = RollGains();
    }

    m_plan.changes.assign (m_plan.attributes.size(), 0);

    for (size_t i = 0; i < m_plan.attributes.size(); i++)
    {
        int   before = m_start.attributes[i];
        auto  typed  = m_attributesTyped.find ((int) i);

        if (typed != m_attributesTyped.end())
        {
            m_plan.attributes[i] = typed->second;
        }
        else if (hasGains)
        {
            m_plan.attributes[i] = (std::max) (before, (std::min) (before + m_gains[m_plan.level][i], UltimaRules::GetMostAttribute (m_start.game, 0, (int) i).value_or (before)));
        }

        m_plan.changes[i] = m_plan.attributes[i] - before;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::BuildMagic
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::BuildMagic()
{
    auto  get = [this] (int attribute) { return (size_t) attribute < m_plan.attributes.size() ? m_plan.attributes[(size_t) attribute] : 0; };



    m_plan.mostMagic = UltimaRules::GetMostMagic (m_start.game, m_start.characterClass, get (UltimaRules::kIntelligence), get (UltimaRules::kWisdom)).value_or (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::RollGains
//
//  In Ultima IV, 1 to 8 for each attribute, and in Ultima V, 1 for one of
//  them. The number of levels gained at one time has no effect.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> UltimaLevelPlanner::RollGains()
{
    constexpr int     kUltima4Dice = 8;
    std::vector<int>  gains (m_start.attributes.size(), 0);



    if (gains.empty())
    {
        return gains;
    }

    if (m_start.game == Game::Ultima5)
    {
        gains[(size_t) m_random->Next ((int) gains.size())] = 1;
        return gains;
    }

    for (int & gain : gains)
    {
        gain = m_random->Next (kUltima4Dice) + 1;
    }

    return gains;
}
