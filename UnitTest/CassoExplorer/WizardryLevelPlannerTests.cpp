#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/IWizardryRandom.h"
#include "CassoExplorer/Model/WizardryLevelPlanner.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPlannerTests
//
//  The Level dialog's model on a synthetic experience table, entry n of
//  each class n times 1,000, with a fake random source. A fake that always
//  returns 129 makes every attribute rise on a level gained; one that
//  returns 1 makes each drop for a character of 20 years.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryLevelPlannerTests)
{
public:

    using W     = WizardryCharacter;
    using Rules = WizardryLevelRules;
    using Game  = WizardryCharacter::Game;


    struct FakeRandom : IWizardryRandom
    {
        int   fallback = 0;
        bool  counting = false;
        int   calls    = 0;

        int  Next (int modulo) override
        {
            int  value = counting ? calls * 7 : fallback;

            calls++;

            return value % modulo;
        }
    };


    //  Returns the given rolls in order, then fails the test.
    struct ScriptedRandom : IWizardryRandom
    {
        std::vector<int>  rolls;
        size_t            next = 0;

        int  Next (int modulo) override
        {
            Assert::IsTrue (next < rolls.size(), L"More rolls than the script has");
            Assert::IsTrue (rolls[next] < modulo, L"A roll the game can't make");

            return rolls[next++];
        }
    };


    static Rules::ExperienceTable MakeTable()
    {
        Rules::ExperienceTable  table;

        for (int kind = 0; kind < Rules::kClassCount; kind++)
        {
            table.entries[kind][0] = 50'000;

            for (int entry = 1; entry <= Rules::kTableLevels; entry++)
            {
                table.entries[kind][entry] = (uint64_t) entry * 1'000;
            }
        }

        return table;
    }


    //  A level 1 Mage of 20 years with every attribute 10, 4 of 4 hit
    //  points, and HALITO known.
    static WizardryCharacter MakeMage()
    {
        WizardryCharacter  mage;

        mage.kind     = W::kClassMage;
        mage.level    = 1;
        mage.maxLevel = 1;
        mage.hpLeft   = 4;
        mage.hpMost   = 4;
        mage.ageWeeks = 20 * W::kWeeksPerYear;

        std::fill (std::begin (mage.attributes), std::end (mage.attributes), 10);
        mage.SetSpellKnown (1, true);

        return mage;
    }


    TEST_METHOD (TheLevelFollowsTheExperience)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);

        planner.SetExperience (4'999);
        Assert::AreEqual (5, planner.GetPlan().level);

        planner.SetExperience (5'000);
        Assert::AreEqual (6, planner.GetPlan().level);

        planner.SetLevel (3);
        Assert::AreEqual ((uint64_t) 2'000, planner.GetPlan().experience);
    }


    TEST_METHOD (OpensAtTheCurrentLevelWhenTheExperienceAllowsMore)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.experience = 9'000;
        planner.Init (Game::Wizardry1, mage, MakeTable(), random);

        Assert::AreEqual (1, planner.GetPlan().level);
        Assert::AreEqual ((uint64_t) 9'000, planner.GetPlan().experience);
    }


    TEST_METHOD (TheHitPointsStayInTheLevelsRange)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);
        planner.SetLevel (5);

        Assert::AreEqual (5,  planner.GetPlan().hpLow);
        Assert::AreEqual (20, planner.GetPlan().hpHigh);
        Assert::AreEqual (5,  planner.GetPlan().hpMost);

        planner.SetHpMost (12);
        planner.SetLevel  (6);
        Assert::AreEqual (12, planner.GetPlan().hpMost);

        planner.SetHpMost (99);
        Assert::AreEqual (24, planner.GetPlan().hpMost);
    }


    //  HALITO is known. Rolls of 0 to 29 are for spells 1 to 4, then at
    //  level 3 for those and spells 5 and 6. Spell 5 is learned with none
    //  known at its level, whatever its roll.
    TEST_METHOD (SpellsAreLearnedByTheirRolls)
    {
        WizardryLevelPlanner  planner;
        ScriptedRandom        random;

        random.rolls = { 29, 9, 10, 29 };
        random.rolls.resize (random.rolls.size() + 3 * W::kAttributeCount, 0);
        random.rolls.insert (random.rolls.end(), { 0, 0, 11, 8, 29, 10 });
        random.rolls.resize (random.rolls.size() + 3 * W::kAttributeCount, 0);

        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);
        planner.SetLevel (3);

        Assert::AreEqual (random.rolls.size(), random.next);
        Assert::IsTrue   (planner.GetPlan().newSpells == std::vector<int> { 2, 4, 5 });
        Assert::IsTrue   (planner.GetPlan().mageSp == Rules::SpellPoints { 3, 1, 0, 0, 0, 0, 0 });

        planner.SetLevel (2);
        Assert::IsTrue   (planner.GetPlan().newSpells == std::vector<int> { 2 });

        planner.SetLevel (3);
        Assert::IsTrue   (planner.GetPlan().newSpells == std::vector<int> { 2, 4, 5 }, L"the rolls are stored");
    }


    //  Piety is the chance for a priest spell.
    TEST_METHOD (PriestSpellsAreRolledAgainstPiety)
    {
        WizardryCharacter     priest = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        priest.kind                 = W::kClassPriest;
        priest.spellsKnown          = 0;
        priest.attributes[W::kIq]    = 18;
        priest.attributes[W::kPiety] = 5;
        random.fallback             = 5;

        planner.Init (Game::Wizardry1, priest, MakeTable(), random);
        planner.SetLevel (2);
        Assert::AreEqual ((size_t) 1, planner.GetPlan().newSpells.size(), L"only the first");

        planner.SetAttribute (W::kPiety, 6);
        Assert::IsTrue (planner.GetPlan().newSpells.size() > 1);
    }


    TEST_METHOD (RerollRollsTheSpellsAgain)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        random.fallback = 29;
        planner.Init (Game::Wizardry2, MakeMage(), MakeTable(), random);
        planner.SetLevel (2);
        Assert::IsTrue (planner.GetPlan().newSpells.empty());

        random.fallback = 0;
        planner.Reroll();
        Assert::IsTrue (planner.GetPlan().newSpells == std::vector<int> { 2, 3, 4 });
    }


    TEST_METHOD (ALowerLevelKeepsTheHighestLevelAndLimitsHitPoints)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryCharacter     result;
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.level    = 5;
        mage.maxLevel = 5;
        mage.hpLeft   = 20;
        mage.hpMost   = 20;

        planner.Init (Game::Wizardry1, mage, MakeTable(), random);
        planner.SetLevel (3);

        result = mage;
        planner.Apply (result);

        Assert::AreEqual (3,  result.level);
        Assert::AreEqual (5,  result.maxLevel);
        Assert::AreEqual (12, result.hpMost);
        Assert::AreEqual (12, result.hpLeft);
        Assert::AreEqual ((uint64_t) 2'000, result.experience);
    }


    TEST_METHOD (AGainRaisesTheHighestLevelAndSetsTheSpells)
    {
        WizardryCharacter     result = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        planner.Init (Game::Wizardry1, result, MakeTable(), random);
        planner.SetLevel (2);
        planner.Apply (result);

        Assert::AreEqual (2, result.level);
        Assert::AreEqual (2, result.maxLevel);
        Assert::IsTrue   (result.IsSpellKnown (4));
        Assert::AreEqual (4, result.mageSp[0]);
    }


    TEST_METHOD (EachLevelGainedRaisesTheAttributes)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        random.fallback = 129;
        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);
        planner.SetLevel (4);

        Assert::AreEqual (13, planner.GetPlan().attributes[W::kStrength]);
        Assert::AreEqual (3,  planner.GetPlan().changes[W::kLuck]);
    }


    TEST_METHOD (AnOldCharacterLosesAttributesOnAGain)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.attributes[W::kIq] = 18;
        random.fallback         = 1;
        planner.Init (Game::Wizardry1, mage, MakeTable(), random);
        planner.SetLevel (2);

        Assert::AreEqual (9,  planner.GetPlan().attributes[W::kStrength]);
        Assert::AreEqual (-1, planner.GetPlan().changes[W::kStrength]);
        Assert::AreEqual (18, planner.GetPlan().attributes[W::kIq]);
    }


    TEST_METHOD (TheSameLevelGivesTheSameRollsUntilReroll)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;
        int                   first[W::kAttributeCount] = {};
        int                   calls                     = 0;

        random.counting = true;
        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);
        planner.SetLevel (3);

        std::copy (std::begin (planner.GetPlan().attributes), std::end (planner.GetPlan().attributes), first);

        planner.SetLevel (5);
        planner.SetLevel (3);
        calls = random.calls;
        planner.SetLevel (5);
        planner.SetLevel (3);

        Assert::AreEqual (calls, random.calls);
        Assert::IsTrue   (std::equal (std::begin (first), std::end (first), planner.GetPlan().attributes));

        planner.Reroll();
        Assert::IsTrue (random.calls > calls);
    }


    TEST_METHOD (MovingBackRemovesTheChanges)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        random.fallback = 129;
        planner.Init (Game::Wizardry1, mage, MakeTable(), random);
        planner.SetLevel (4);
        planner.SetLevel (1);

        Assert::IsTrue (std::equal (std::begin (mage.attributes), std::end (mage.attributes), planner.GetPlan().attributes));
        Assert::IsTrue (planner.GetPlan().newSpells.empty());
    }


    TEST_METHOD (LevelsBelowTheStartDeclineToThree)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.level                    = 5;
        mage.attributes[W::kStrength] = 4;
        random.fallback               = 1;

        planner.Init (Game::Wizardry1, mage, MakeTable(), random);
        planner.SetLevel (2);

        Assert::AreEqual (7, planner.GetPlan().attributes[W::kIq]);
        Assert::AreEqual (3, planner.GetPlan().attributes[W::kStrength]);
        Assert::IsFalse  (planner.GetPlan().vitalityStopped);
    }


    TEST_METHOD (VitalityStopsAtThreeWithANote)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.level                    = 2;
        mage.attributes[W::kVitality] = 3;
        random.fallback               = 1;

        planner.Init (Game::Wizardry1, mage, MakeTable(), random);
        planner.SetLevel (1);

        Assert::AreEqual (3, planner.GetPlan().attributes[W::kVitality]);
        Assert::IsTrue   (planner.GetPlan().vitalityStopped);
    }


    TEST_METHOD (AnOverrideStaysWhileTheLevelMoves)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        random.fallback = 129;
        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);
        planner.SetAttribute (W::kPiety, 15);
        planner.SetLevel (6);

        Assert::AreEqual (15, planner.GetPlan().attributes[W::kPiety]);
        Assert::AreEqual (5,  planner.GetPlan().changes[W::kPiety]);
        Assert::AreEqual (15, planner.GetPlan().attributes[W::kStrength]);
    }


    TEST_METHOD (RerollSetsRolledHitPoints)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        random.fallback = 3;
        planner.Init (Game::Wizardry1, MakeMage(), MakeTable(), random);
        planner.SetLevel (5);
        planner.Reroll();

        Assert::AreEqual (20, planner.GetPlan().hpMost);
    }


    //  A level 2 Mage of Wizardry V with no spell known: one spell at
    //  random, then a roll for each spell of the spell level against I.Q.
    TEST_METHOD (Wizardry5TeachesOneSpellAtRandomAndTheRestByIq)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        ScriptedRandom        random;

        mage.spellsKnown = 0;
        random.rolls     = { 2, 9, 10, 29, 0 };
        random.rolls.resize (random.rolls.size() + 5 * W::kAttributeCount, 0);

        planner.Init (Game::Wizardry5, mage, MakeTable(), random);
        planner.SetLevel (2);

        Assert::AreEqual (random.rolls.size(), random.next);
        Assert::IsTrue   (planner.GetPlan().newSpells == std::vector<int> { 1, 3, 4 });
        Assert::AreEqual (3, planner.GetPlan().mageSp[0]);
    }


    TEST_METHOD (Wizardry5NeverTeachesAbriel)
    {
        WizardryCharacter     mage    = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;
        bool                  hasLast = false;

        random.fallback = 3;
        planner.Init (Game::Wizardry5, mage, MakeTable(), random);
        planner.SetLevel (13);

        for (int spell : planner.GetPlan().newSpells)
        {
            hasLast = hasLast || spell == 31;

            Assert::AreNotEqual (30, spell);
        }

        Assert::IsTrue (hasLast);
    }


    //  Five rolls for each attribute: whether it may change, the decline
    //  against 20 years, the value and level conditions, and the gain.
    TEST_METHOD (Wizardry5sAttributesFollowTheirRolls)
    {
        WizardryCharacter     fighter = MakeMage();
        WizardryLevelPlanner  planner;
        ScriptedRandom        random;

        fighter.kind                 = W::kClassFighter;
        fighter.level                = 4;
        fighter.attributes[W::kLuck] = 18;

        random.rolls =
        {
            0, 0,  19, 5, 41,       // no change
            1, 19, 11, 4, 0,        // a drop
            1, 19, 10, 4, 0,        // the value isn't exceeded
            1, 19, 11, 3, 0,        // nor 3 by the level's roll
            1, 20, 0,  0, 11,       // a gain
            1, 20, 0,  0, 41,       // no gain past 18
        };

        planner.Init (Game::Wizardry5, fighter, MakeTable(), random);
        planner.SetLevel (5);

        Assert::AreEqual (10, planner.GetPlan().attributes[W::kStrength]);
        Assert::AreEqual (9,  planner.GetPlan().attributes[W::kIq]);
        Assert::AreEqual (10, planner.GetPlan().attributes[W::kPiety]);
        Assert::AreEqual (10, planner.GetPlan().attributes[W::kVitality]);
        Assert::AreEqual (11, planner.GetPlan().attributes[W::kAgility]);
        Assert::AreEqual (18, planner.GetPlan().attributes[W::kLuck]);
        Assert::IsFalse  (planner.GetPlan().vitalityStopped);
    }


    TEST_METHOD (Wizardry5sGainMustExceedTheValue)
    {
        WizardryCharacter     fighter = MakeMage();
        WizardryLevelPlanner  planner;
        ScriptedRandom        random;

        fighter.kind = W::kClassFighter;

        for (int i = 0; i < W::kAttributeCount; i++)
        {
            random.rolls.insert (random.rolls.end(), { 3, 149, 19, 1, 10 });
        }

        planner.Init (Game::Wizardry5, fighter, MakeTable(), random);
        planner.SetLevel (2);

        Assert::AreEqual (10, planner.GetPlan().attributes[W::kStrength]);
    }


    TEST_METHOD (Wizardry5sVitalityStopsAtThreeWithANote)
    {
        WizardryCharacter     fighter = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        fighter.kind                    = W::kClassFighter;
        fighter.attributes[W::kVitality] = 3;
        random.fallback                 = 1;

        planner.Init (Game::Wizardry5, fighter, MakeTable(), random);
        planner.SetLevel (2);

        Assert::AreEqual (3, planner.GetPlan().attributes[W::kVitality]);
        Assert::IsTrue   (planner.GetPlan().vitalityStopped);
    }


    //  The game's level drain: 23 hit points at level 5 are 4 a level. No
    //  roll is made, and HALITO and its points stay.
    TEST_METHOD (ALowerWizardry5LevelIsTheGamesDrain)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryCharacter     result;
        WizardryLevelPlanner  planner;
        ScriptedRandom        random;

        mage.level       = 5;
        mage.maxLevel    = 5;
        mage.hpLeft      = 20;
        mage.hpMost      = 23;
        mage.mageSp[0]   = 3;
        mage.priestSp[6] = 1;

        planner.Init (Game::Wizardry5, mage, MakeTable(), random);
        planner.SetLevel  (3);
        planner.SetHpMost (99);

        result = mage;
        planner.Apply (result);

        Assert::AreEqual (3,  result.level);
        Assert::AreEqual (3,  result.maxLevel);
        Assert::AreEqual (12, result.hpMost);
        Assert::AreEqual (12, result.hpLeft);
        Assert::AreEqual ((uint64_t) 2'000, result.experience);
        Assert::AreEqual (mage.spellsKnown, result.spellsKnown);
        Assert::IsTrue   (std::equal (std::begin (mage.attributes), std::end (mage.attributes), result.attributes));
        Assert::IsTrue   (std::equal (std::begin (mage.mageSp),     std::end (mage.mageSp),     result.mageSp));
        Assert::IsTrue   (std::equal (std::begin (mage.priestSp),   std::end (mage.priestSp),   result.priestSp));
        Assert::IsTrue   (planner.GetPlan().newSpells.empty());
        Assert::IsFalse  (planner.GetPlan().vitalityStopped);
    }


    TEST_METHOD (AWizardry5DrainLeavesAHitPoint)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        ScriptedRandom        random;

        mage.level = 9;

        planner.Init (Game::Wizardry5, mage, MakeTable(), random);
        planner.SetLevel (2);

        Assert::AreEqual (1, planner.GetPlan().hpMost);
    }


    //  The highest level of a character drained in the game is over its
    //  level until the level changes.
    TEST_METHOD (Wizardry5sHighestLevelIsTheNewLevel)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.level    = 4;
        mage.maxLevel = 9;

        planner.Init (Game::Wizardry5, mage, MakeTable(), random);
        Assert::AreEqual (9, planner.GetPlan().maxLevel);

        planner.SetLevel (6);
        Assert::AreEqual (6, planner.GetPlan().maxLevel);

        planner.SetLevel (2);
        Assert::AreEqual (2, planner.GetPlan().maxLevel);
    }


    TEST_METHOD (Wizardry5sHitPointsAreRolledFromItsDice)
    {
        WizardryCharacter     fighter = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        fighter.kind = W::kClassFighter;

        planner.Init (Game::Wizardry5, fighter, MakeTable(), random);
        planner.SetLevel (3);

        Assert::AreEqual (12, planner.GetPlan().hpLow);
        Assert::AreEqual (30, planner.GetPlan().hpHigh);

        random.fallback = 6;
        planner.Reroll();

        Assert::AreEqual (30, planner.GetPlan().hpMost);
    }
};
