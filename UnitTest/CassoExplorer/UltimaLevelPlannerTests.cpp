#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/IWizardryRandom.h"
#include "CassoExplorer/Model/UltimaLevelPlanner.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelPlannerTests
//
//  The Level dialog's model with a random source that returns a fixed
//  sequence.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaLevelPlannerTests)
{
public:

    using Game = UltimaSavedGame::Game;


    struct FakeRandom : IWizardryRandom
    {
        std::vector<int>  rolls;
        size_t            next = 0;

        int  Next (int modulo) override
        {
            Assert::IsTrue (next < rolls.size(), L"More rolls than the test has");

            return rolls[next++] % modulo;
        }
    };


    static UltimaLevelPlanner::Start MakeStart (Game game, int64_t experience, int level, int64_t hitPointsMost, std::vector<int> attributes)
    {
        UltimaLevelPlanner::Start  start;

        start.game          = game;
        start.experience    = experience;
        start.level         = level;
        start.hitPointsMost = hitPointsMost;
        start.attributes    = std::move (attributes);
        start.mostAttributes.assign (start.attributes.size(), 30);

        return start;
    }


    TEST_METHOD (EachGameHasItsThresholds)
    {
        Assert::AreEqual ((int64_t) 0,    UltimaLevelPlanner::GetExperienceFor (Game::Ultima3, 1));
        Assert::AreEqual ((int64_t) 900,  UltimaLevelPlanner::GetExperienceFor (Game::Ultima3, 10));
        Assert::AreEqual ((int64_t) 9900, UltimaLevelPlanner::GetExperienceFor (Game::Ultima3, 100));
        Assert::AreEqual (100, UltimaLevelPlanner::GetMostLevel (Game::Ultima3));

        for (Game game : { Game::Ultima4, Game::Ultima5 })
        {
            Assert::AreEqual ((int64_t) 0,    UltimaLevelPlanner::GetExperienceFor (game, 1));
            Assert::AreEqual ((int64_t) 100,  UltimaLevelPlanner::GetExperienceFor (game, 2));
            Assert::AreEqual ((int64_t) 1600, UltimaLevelPlanner::GetExperienceFor (game, 6));
            Assert::AreEqual ((int64_t) 6400, UltimaLevelPlanner::GetExperienceFor (game, 8));
            Assert::AreEqual (8, UltimaLevelPlanner::GetMostLevel (game));
        }
    }


    TEST_METHOD (ThePlanStartsAtTheCharactersValues)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        //  Enough experience for level 3, before the game grants it.
        planner.Init (MakeStart (Game::Ultima4, 250, 2, 200, { 21, 26, 16 }), random);

        Assert::AreEqual (2, planner.GetPlan().level);
        Assert::AreEqual ((int64_t) 250, planner.GetPlan().experience);
        Assert::AreEqual ((int64_t) 200, planner.GetPlan().hitPointsMost);
        Assert::IsFalse  (planner.GetPlan().isRaised);
        random.rolls = { 0, 0, 0 };
        planner.SetExperience (300);
        Assert::AreEqual (3, planner.GetPlan().level);
        planner.SetExperience (250);
        Assert::AreEqual (2, planner.GetPlan().level, L"the experience the character has");
    }


    TEST_METHOD (Ultima4sAttributesRiseUpTo50)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        random.rolls = { 7, 0, 3, 1, 1, 1 };
        planner.Init (MakeStart (Game::Ultima4, 100, 2, 200, { 21, 26, 48 }), random);
        planner.SetLevel (5);

        Assert::AreEqual ((int64_t) 800, planner.GetPlan().experience);
        Assert::AreEqual ((int64_t) 500, planner.GetPlan().hitPointsMost);
        Assert::IsTrue   (planner.GetPlan().isRaised);
        Assert::IsTrue   (planner.GetPlan().attributes == std::vector<int> { 29, 27, 50 });
        Assert::IsTrue   (planner.GetPlan().changes    == std::vector<int> { 8, 1, 2 });
        planner.SetLevel (2);
        Assert::IsTrue   (planner.GetPlan().changes    == std::vector<int> { 0, 0, 0 });
        planner.SetLevel (5);
        Assert::IsTrue   (planner.GetPlan().changes    == std::vector<int> { 8, 1, 2 }, L"the same dice");
        planner.Reroll();
        Assert::IsTrue   (planner.GetPlan().changes    == std::vector<int> { 2, 2, 2 });
    }


    TEST_METHOD (OneOfUltima5sAttributesRisesUpTo30)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        random.rolls = { 1, 2 };
        planner.Init (MakeStart (Game::Ultima5, 350, 3, 90, { 21, 19, 30 }), random);
        planner.SetLevel (4);

        Assert::AreEqual ((int64_t) 120, planner.GetPlan().hitPointsMost);
        Assert::IsTrue   (planner.GetPlan().changes == std::vector<int> { 0, 1, 0 });
        planner.Reroll();
        Assert::IsTrue   (planner.GetPlan().changes == std::vector<int> { 0, 0, 0 }, L"30 is the most");
    }


    TEST_METHOD (ALowerLevelHasFewerHitPointsOnly)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        planner.Init (MakeStart (Game::Ultima5, 1600, 6, 180, { 21, 19, 15 }), random);
        planner.SetLevel (2);

        Assert::AreEqual ((int64_t) 100, planner.GetPlan().experience);
        Assert::AreEqual ((int64_t) 60,  planner.GetPlan().hitPointsMost);
        Assert::IsFalse  (planner.GetPlan().isRaised);
        Assert::IsTrue   (planner.GetPlan().attributes == std::vector<int> { 21, 19, 15 });
    }


    TEST_METHOD (Ultima3sHitPointsHaveARangeForTheLevel)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        planner.Init (MakeStart (Game::Ultima3, 30, 1, 150, { 20, 15, 5, 10 }), random);
        Assert::AreEqual ((int64_t) 150, planner.GetPlan().hitPointsLow);
        Assert::AreEqual ((int64_t) 150, planner.GetPlan().hitPointsHigh);
        planner.SetLevel (3);

        Assert::AreEqual ((int64_t) 200, planner.GetPlan().experience);
        Assert::AreEqual ((int64_t) 150, planner.GetPlan().hitPointsLow);
        Assert::AreEqual ((int64_t) 350, planner.GetPlan().hitPointsHigh);
        Assert::AreEqual ((int64_t) 350, planner.GetPlan().hitPointsMost);
        Assert::IsTrue   (planner.GetPlan().changes == std::vector<int> { 0, 0, 0, 0 });
        planner.SetHitPointsMost (250);
        Assert::AreEqual ((int64_t) 250, planner.GetPlan().hitPointsMost);
        planner.SetLevel (4);
        Assert::AreEqual ((int64_t) 250, planner.GetPlan().hitPointsMost, L"the value typed");

        planner.SetHitPointsMost (9999);
        Assert::AreEqual ((int64_t) 450, planner.GetPlan().hitPointsMost, L"the top of the range");
        planner.SetExperience (9999);
        Assert::AreEqual (100, planner.GetPlan().level);
        Assert::AreEqual ((int64_t) 2550, planner.GetPlan().hitPointsMost);
    }


    TEST_METHOD (HitPointsOutsideTheRuleAreInTheRangeAtTheCharactersLevel)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        planner.Init (MakeStart (Game::Ultima3, 0, 1, 850, { 20, 15, 5, 10 }), random);

        Assert::AreEqual ((int64_t) 150, planner.GetPlan().hitPointsLow);
        Assert::AreEqual ((int64_t) 850, planner.GetPlan().hitPointsHigh);
        Assert::AreEqual ((int64_t) 850, planner.GetPlan().hitPointsMost);
    }


    TEST_METHOD (OneValuePerLevelCannotBeTyped)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;

        random.rolls.assign (3, 0);
        planner.Init (MakeStart (Game::Ultima4, 100, 2, 200, { 21, 26, 16 }), random);

        planner.SetLevel (3);
        planner.SetHitPointsMost (250);

        Assert::AreEqual ((int64_t) 300, planner.GetPlan().hitPointsMost);
        Assert::AreEqual ((int64_t) 100, UltimaLevelPlanner::GetHitPointsPerLevel (Game::Ultima4));
        Assert::AreEqual ((int64_t) 30,  UltimaLevelPlanner::GetHitPointsPerLevel (Game::Ultima5));
        Assert::AreEqual ((int64_t) 0,   UltimaLevelPlanner::GetHitPointsPerLevel (Game::Ultima3));
    }


    TEST_METHOD (ATypedAttributeReplacesTheRoll)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;

        random.rolls = { 1, 1 };
        planner.Init (MakeStart (Game::Ultima5, 350, 3, 90, { 21, 19, 15 }), random);

        planner.SetAttribute (0, 25);
        Assert::IsTrue (planner.GetPlan().changes    == std::vector<int> { 4, 0, 0 }, L"with no level gained");

        planner.SetLevel (4);
        planner.SetAttribute (1, 12);
        Assert::IsTrue (planner.GetPlan().attributes == std::vector<int> { 25, 12, 15 });
        Assert::IsTrue (planner.GetPlan().changes    == std::vector<int> { 4, -7, 0 });

        planner.Reroll();
        Assert::IsTrue (planner.GetPlan().attributes == std::vector<int> { 25, 12, 15 }, L"not rolled again");

        planner.SetAttribute (2, 99);
        Assert::AreEqual (30, planner.GetPlan().attributes[2], L"the most in the editor");
        planner.SetAttribute (3, 10);
        Assert::AreEqual ((size_t) 3, planner.GetPlan().attributes.size());
    }


    TEST_METHOD (TheMagicPointsFollowTheAttributes)
    {
        UltimaLevelPlanner         planner;
        FakeRandom                 random;
        UltimaLevelPlanner::Start  start = MakeStart (Game::Ultima3, 0, 1, 150, { 20, 15, 5, 10 });

        start.characterClass = L'C';
        planner.Init (start, random);
        Assert::AreEqual (10, planner.GetPlan().mostMagic, L"a cleric's wisdom");

        planner.SetAttribute (3, 22);
        Assert::AreEqual (22, planner.GetPlan().mostMagic);

        start.characterClass = L'F';
        planner.Init (start, random);
        Assert::AreEqual (0, planner.GetPlan().mostMagic, L"a fighter");
    }


    TEST_METHOD (ALevelStartsAtItsThreshold)
    {
        UltimaLevelPlanner  planner;
        FakeRandom          random;



        random.rolls.assign (100, 0);

        for (Game game : { Game::Ultima3, Game::Ultima4, Game::Ultima5 })
        {
            for (int level = 2; level <= UltimaLevelPlanner::GetMostLevel (game); level++)
            {
                int64_t  threshold = UltimaLevelPlanner::GetExperienceFor (game, level);

                planner.Init (MakeStart (game, 0, 1, 100, { 10, 10, 10 }), random);
                planner.SetExperience (threshold - 1);
                Assert::AreEqual (level - 1, planner.GetPlan().level);
                planner.SetExperience (threshold);
                Assert::AreEqual (level, planner.GetPlan().level);
            }
        }
    }
};
