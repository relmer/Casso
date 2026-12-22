#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryLevelRules.h"

class IWizardryRandom;





////////////////////////////////////////////////////////////////////////////////
//
//  LevelPlan
//
//  What the Level dialog would set: the experience and level, the range of
//  the most hit points and the value chosen, the attributes with their
//  changes from the start, the spells learned, and the spell points.
//
////////////////////////////////////////////////////////////////////////////////

struct LevelPlan
{
    using W = WizardryCharacter;

    uint64_t                         experience                     = 0;
    int                              level                          = 1;
    int                              maxLevel                       = 1;
    int                              hpLow                          = 1;
    int                              hpHigh                         = 1;
    int                              hpMost                         = 1;
    int                              attributes[W::kAttributeCount] = {};
    int                              changes[W::kAttributeCount]    = {};
    bool                             vitalityStopped                = false;   // a drop to 2 was stopped at 3
    std::vector<int>                 newSpells;
    uint64_t                         spellsKnown                    = 0;
    WizardryLevelRules::SpellPoints  mageSp                         = {};
    WizardryLevelRules::SpellPoints  priestSp                       = {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlanner
//
//  The Level dialog's model. Moving the experience sets the level from the
//  scenario's table and rebuilds the plan. Each level gained above the
//  starting level has one stored roll of the spells learned and of the
//  attribute changes, and each level below it one stored roll of the
//  declines, so returning to a level returns to the same result until Reroll. An attribute override and the
//  chosen hit points stay while the experience moves.
//
//  In Wizardry V a level below the start is the game's level drain: the most
//  hit points drop in proportion, and the attributes, spells and spell points
//  don't change.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryLevelPlanner
{
public:
    using W    = WizardryCharacter;
    using Game = WizardryCharacter::Game;

    void              Init               (Game game, const WizardryCharacter & start, const WizardryLevelRules::ExperienceTable & table, IWizardryRandom & random);

    void              SetExperience      (uint64_t experience);
    void              SetLevel           (int level);
    void              SetHpMost          (int hpMost);
    void              SetAttribute       (int attribute, int value);
    void              Reroll             ();

    const LevelPlan          & GetPlan   () const { return m_plan; }
    const WizardryCharacter  & GetStart  () const { return m_start; }

    uint64_t          GetExperienceForLevel (int level) const;

    //  The plan's values into a character: experience, level, highest
    //  level, most hit points with hit points left limited to them,
    //  attributes, spells known, and spell points.
    void              Apply              (WizardryCharacter & ioCharacter) const;

private:
    struct GainRoll
    {
        int  change[W::kAttributeCount] = {};   // 0 for no change, from 0 to 3
        int  drop[W::kAttributeCount]   = {};   // a drop when below the age in years, from 0 to 129
        int  stay[W::kAttributeCount]   = {};   // an 18 drops only on 4, from 0 to 5
    };

    struct Wizardry5GainRoll
    {
        int  change[W::kAttributeCount] = {};   // 0 for no change, from 0 to 3
        int  drop[W::kAttributeCount]   = {};   // a decline when below the age in years, from 0 to 149
        int  value[W::kAttributeCount]  = {};   // a decline only when over the value, from 0 to 19
        int  level[W::kAttributeCount]  = {};   // and when over 3, from 0 to the level
        int  gain[W::kAttributeCount]   = {};   // a gain when over the value, from 0 to 41
    };

    struct DeclineRoll
    {
        int  change[W::kAttributeCount] = {};   // a drop when not 0, from 0 to 3
    };

    struct SpellRoll
    {
        std::map<int, int>  first;              // by a spell level's first spell, the one learned with none known
        std::map<int, int>  learn;              // by spell, learned when below I.Q. or Piety, from 0 to 29
    };

    bool  IsDrained          () const { return m_game == Game::Wizardry5 && m_plan.level < m_start.level; }
    void  Rebuild            ();
    void  ApplyGain          (int level, int (&ioAttributes)[W::kAttributeCount]);
    void  ApplyWizardry5Gain (int level, int (&ioAttributes)[W::kAttributeCount]);
    void  LearnSpells        (int level, const int (&attributes)[W::kAttributeCount]);
    int   RollFirstSpell     (int first, int last);
    void  ApplyDecline       (int level, int (&ioAttributes)[W::kAttributeCount]);
    void  BuildSpells        ();
    void  BuildHitPoints     ();
    int   RollHitPoints      ();

    static constexpr int  kChangeRoll  = 4;
    static constexpr int  kAgeRoll     = 130;
    static constexpr int  kStayRoll    = 6;
    static constexpr int  kStayDrops   = 4;
    static constexpr int  kAgeRoll5    = 150;
    static constexpr int  kValueRoll5  = 20;
    static constexpr int  kLevelOver5  = 3;
    static constexpr int  kGainRoll5   = 42;
    static constexpr int  kLearnRoll   = 30;

    Game                                   m_game        = Game::Wizardry1;
    WizardryCharacter                      m_start;
    WizardryLevelRules::ExperienceTable    m_table;
    IWizardryRandom                      * m_random      = nullptr;
    LevelPlan                              m_plan;
    std::map<int, GainRoll>                m_gains;
    std::map<int, Wizardry5GainRoll>       m_wizardry5Gains;
    std::map<int, DeclineRoll>             m_declines;
    std::map<int, SpellRoll>               m_spellRolls;
    std::optional<int>                     m_overrides[W::kAttributeCount];
    std::optional<int>                     m_hpChosen;
};
