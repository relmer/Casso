#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaSavedGame.h"

class IWizardryRandom;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlan
//
//  What the Level dialog would set. The maximum hit points have a range for
//  the level. The attributes are in the game's order, each with its change
//  from the start.
//
////////////////////////////////////////////////////////////////////////////////

struct UltimaLevelPlan
{
    int64_t           experience    = 0;
    int               level         = 1;
    int64_t           hitPointsMost = 0;
    int64_t           hitPointsLow  = 0;
    int64_t           hitPointsHigh = 0;
    std::vector<int>  attributes;
    std::vector<int>  changes;
    int               mostMagic     = 0;       // for the class and the attributes
    bool              isRaised      = false;   // to a higher level than at the start
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlanner
//
//  The Level dialog's model for Ultima III, IV, and V. The experience sets the
//  level by the game's rule, and the plan is built from it. The dice for a
//  level are rolled once, so returning to a level has the same result until
//  Reroll. At the start's level, no other value changes.
//
//  A lower level has fewer hit points, and the attributes don't change. Hit
//  points and attributes typed in the dialog stay while the experience changes.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaLevelPlanner
{
public:
    using Game = UltimaSavedGame::Game;

    struct Start
    {
        Game              game           = Game::Ultima3;
        int64_t           experience     = 0;
        int               level          = 1;
        int64_t           hitPointsMost  = 0;
        wchar_t           characterClass = 0;
        std::vector<int>  attributes;
        std::vector<int>  mostAttributes;       // the most each can be edited to
    };

    static constexpr int64_t  kMostExperience = 9999;

    //  Whether the game grants levels that change other values.
    static bool             HasLevels          (Game game);
    static bool             HasAttributeGains  (Game game);
    static int              GetMostLevel       (Game game);

    //  The maximum hit points for each level, in a game whose level has one
    //  value, or 0.
    static int64_t          GetHitPointsPerLevel (Game game);

    //  The least experience for the level.
    static int64_t          GetExperienceFor   (Game game, int level);

    void                    Init               (const Start & start, IWizardryRandom & random);
    void                    SetExperience      (int64_t experience);
    void                    SetLevel           (int level);

    //  Limited to the level's range.
    void                    SetHitPointsMost   (int64_t hitPoints);

    //  The value replaces the roll.
    void                    SetAttribute       (int attribute, int value);
    void                    Reroll             ();

    const Start           & GetStart           () const { return m_start; }
    const UltimaLevelPlan & GetPlan            () const { return m_plan; }

private:
    void                    Rebuild            ();
    void                    BuildHitPoints     ();
    void                    BuildAttributes    ();
    void                    BuildMagic         ();
    std::vector<int>        RollGains          ();

    Start                             m_start;
    UltimaLevelPlan                   m_plan;
    IWizardryRandom                 * m_random = nullptr;
    std::map<int, std::vector<int>>   m_gains;               // by level
    std::map<int, int>                m_attributesTyped;     // by attribute
    std::optional<int64_t>            m_hitPointsTyped;
};
