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

        planner.Init (MakeMage(), MakeTable(), random);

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
        planner.Init (mage, MakeTable(), random);

        Assert::AreEqual (1, planner.GetPlan().level);
        Assert::AreEqual ((uint64_t) 9'000, planner.GetPlan().experience);
    }


    TEST_METHOD (TheHitPointsStayInTheLevelsRange)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        planner.Init (MakeMage(), MakeTable(), random);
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


    TEST_METHOD (NewSpellsAreOfferedCheckedWithOneRequired)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;
        std::vector<int>      offered;

        planner.Init (MakeMage(), MakeTable(), random);
        planner.SetLevel (3);

        for (const LevelPlan::Offer & offer : planner.GetPlan().offers)
        {
            offered.push_back (offer.spell);
            Assert::IsTrue (offer.checked);
            Assert::AreEqual (offer.spell == 5, offer.required);
        }

        Assert::IsTrue (offered == std::vector<int> { 2, 3, 4, 5, 6 });
        Assert::IsTrue (planner.GetPlan().mageSp == Rules::SpellPoints { 4, 2, 0, 0, 0, 0, 0 });

        planner.SetOfferChecked (4, false);
        planner.SetOfferChecked (3, false);

        Assert::IsFalse (planner.GetPlan().offers[4].checked);
        Assert::IsTrue  (planner.GetPlan().offers[3].checked);
        Assert::IsTrue  (planner.GetPlan().mageSp == Rules::SpellPoints { 4, 1, 0, 0, 0, 0, 0 });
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

        planner.Init (mage, MakeTable(), random);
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

        planner.Init (result, MakeTable(), random);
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
        planner.Init (MakeMage(), MakeTable(), random);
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
        planner.Init (mage, MakeTable(), random);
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
        planner.Init (MakeMage(), MakeTable(), random);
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
        planner.Init (mage, MakeTable(), random);
        planner.SetLevel (4);
        planner.SetLevel (1);

        Assert::IsTrue (std::equal (std::begin (mage.attributes), std::end (mage.attributes), planner.GetPlan().attributes));
        Assert::IsTrue (planner.GetPlan().offers.empty());
    }


    TEST_METHOD (LevelsBelowTheStartDeclineToThree)
    {
        WizardryCharacter     mage = MakeMage();
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        mage.level                    = 5;
        mage.attributes[W::kStrength] = 4;
        random.fallback               = 1;

        planner.Init (mage, MakeTable(), random);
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

        planner.Init (mage, MakeTable(), random);
        planner.SetLevel (1);

        Assert::AreEqual (3, planner.GetPlan().attributes[W::kVitality]);
        Assert::IsTrue   (planner.GetPlan().vitalityStopped);
    }


    TEST_METHOD (AnOverrideStaysWhileTheLevelMoves)
    {
        WizardryLevelPlanner  planner;
        FakeRandom            random;

        random.fallback = 129;
        planner.Init (MakeMage(), MakeTable(), random);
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
        planner.Init (MakeMage(), MakeTable(), random);
        planner.SetLevel (5);
        planner.Reroll();

        Assert::AreEqual (20, planner.GetPlan().hpMost);
    }
};
