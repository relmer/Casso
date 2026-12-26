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
    if (std::ranges::contains (m_plan.hitPointChoices, hitPoints))
    {
        m_plan.hitPointsMost = hitPoints;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::Reroll
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::Reroll()
{
    int64_t  hitPoints = m_plan.hitPointsMost;



    m_gains.clear();
    Rebuild();
    SetHitPointsMost (hitPoints);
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
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::BuildHitPoints
//
//  In Ultima III, Lord British adds 100 for each visit, until the hundreds
//  are the level, and 25 at most. The tens and ones are the ones the
//  character started with. In Ultima IV and V, a level has one value.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::BuildHitPoints()
{
    constexpr int64_t  kHundred       = 100;
    constexpr int64_t  kMostHundreds  = 25;
    constexpr int64_t  kUltima5Points = 30;
    bool               isSame         = m_plan.level == m_start.level;
    int64_t            rest           = m_start.hitPointsMost % kHundred;



    m_plan.hitPointChoices.clear();

    if (m_start.game == Game::Ultima3)
    {
        for (int64_t hundreds = 1; hundreds <= (std::min) ((int64_t) m_plan.level, kMostHundreds); hundreds++)
        {
            m_plan.hitPointChoices.push_back (hundreds * kHundred + rest);
        }
    }
    else if (!isSame)
    {
        m_plan.hitPointChoices.push_back (m_plan.level * (m_start.game == Game::Ultima4 ? kHundred : kUltima5Points));
    }

    if (isSame && !std::ranges::contains (m_plan.hitPointChoices, m_start.hitPointsMost))
    {
        m_plan.hitPointChoices.push_back (m_start.hitPointsMost);
        std::ranges::sort (m_plan.hitPointChoices);
    }

    m_plan.hitPointsMost = isSame ? m_start.hitPointsMost : m_plan.hitPointChoices.back();

    if (m_start.game == Game::Ultima3 && m_plan.level < m_start.level)
    {
        m_plan.hitPointsMost = (std::min) (m_plan.hitPointsMost, m_start.hitPointsMost);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner::BuildAttributes
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelPlanner::BuildAttributes()
{
    m_plan.changes.assign (m_plan.attributes.size(), 0);

    if (!m_plan.isRaised || !HasAttributeGains (m_start.game))
    {
        return;
    }

    if (!m_gains.contains (m_plan.level))
    {
        m_gains[m_plan.level] = RollGains();
    }

    for (size_t i = 0; i < m_plan.attributes.size(); i++)
    {
        int  before = m_start.attributes[i];
        int  most   = UltimaRules::GetMostAttribute (m_start.game, 0, (int) i).value_or (before);



        m_plan.attributes[i] = (std::max) (before, (std::min) (before + m_gains[m_plan.level][i], most));
        m_plan.changes[i]    = m_plan.attributes[i] - before;
    }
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
