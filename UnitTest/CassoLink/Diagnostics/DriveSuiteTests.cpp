#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoLink/Diagnostics/DriveSuite.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteTests
//
//  The full suite's sequence with the steps faked: the order of the steps,
//  the red speed that stops the suite, and each other stop and continue
//  rule.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteTests)
{
public:

    //  Steps that return a scripted result for each index, and log the
    //  index of each step they are called with.
    class FakeSteps : public IDriveSuiteSteps
    {
    public:
        std::map<size_t, DriveSuiteStepResult>  results;
        std::map<size_t, HRESULT>               hrs;
        std::vector<size_t>                     called;
        std::function<void (size_t)>            onStep;


        HRESULT  RunStep (size_t index, const DriveSuiteStep &, DriveSuiteStepResult & outResult) override
        {
            called.push_back (index);

            if (onStep)
            {
                onStep (index);
            }

            outResult = results.count (index) ? results[index] : DriveSuiteStepResult();

            return hrs.count (index) ? hrs[index] : S_OK;
        }
    };


    static constexpr size_t  kSpeed   = 1;
    static constexpr size_t  kStepper = 2;
    static constexpr size_t  kVerify0 = 3;


    static DriveSuiteStepResult  MakeSpeed (double meanRpm)
    {
        DriveSuiteStepResult  result;



        result.hasSpeed = true;
        result.meanRpm  = meanRpm;

        return result;
    }


    static DriveSuiteStepResult  MakeEnd (DriveSuiteStepEnd end)
    {
        DriveSuiteStepResult  result;



        result.end   = end;
        result.state = DriveSuiteStepState::Failed;

        return result;
    }


    static std::vector<DriveSuiteStepKind>  GetKinds (const std::vector<DriveSuiteStep> & plan)
    {
        std::vector<DriveSuiteStepKind>  kinds;



        for (const DriveSuiteStep & step : plan)
        {
            kinds.push_back (step.kind);
        }

        return kinds;
    }


    static void  AssertStates (const DriveSuite & suite, size_t first, DriveSuiteStepState expected, const wchar_t * what)
    {
        DriveSuite::Snapshot  snapshot = suite.GetSnapshot();



        Assert::IsTrue (first <= snapshot.states.size(), what);

        for (size_t index = first; index < snapshot.states.size(); index++)
        {
            Assert::IsTrue (snapshot.states[index] == expected, std::format (L"{}: step {}", what, index).c_str());
        }
    }



    TEST_METHOD (BuildPlan_Default_HasTheStepsInOrder_AndNoLeaveStep)
    {
        DriveSuiteSettings               settings;
        std::vector<DriveSuiteStep>      plan = DriveSuite::BuildPlan (settings);
        std::vector<DriveSuiteStepKind>  expected =
        {
            DriveSuiteStepKind::CheckAndFormat, DriveSuiteStepKind::Speed, DriveSuiteStepKind::Stepper,
            DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify,
        };



        Assert::IsTrue (GetKinds (plan) == expected);
    }



    TEST_METHOD (BuildPlan_Surface_HasNoStepperTest_AndMeasuresTheSpeedLast)
    {
        DriveSuiteSettings               settings;
        std::vector<DriveSuiteStepKind>  expected =
        {
            DriveSuiteStepKind::CheckAndFormat, DriveSuiteStepKind::Speed,
            DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify,
            DriveSuiteStepKind::Leave, DriveSuiteStepKind::Speed,
        };



        settings.kind              = DriveSuiteKind::Surface;
        settings.leave.leaveFormat = VerifyLeaveFormat::ProDos;

        Assert::IsTrue (GetKinds (DriveSuite::BuildPlan (settings)) == expected);
    }



    TEST_METHOD (BuildPlan_Verify_HasEveryPatternOnce)
    {
        DriveSuiteSettings           settings;
        std::vector<DriveSuiteStep>  plan = DriveSuite::BuildPlan (settings);
        std::vector<Byte>            patterns;



        for (const DriveSuiteStep & step : plan)
        {
            if (step.kind == DriveSuiteStepKind::Verify)
            {
                patterns.push_back (step.pattern);
            }
        }

        Assert::IsTrue (patterns == std::vector<Byte> { 0, 1, 2, 3, 4 });
    }



    TEST_METHOD (BuildPlan_Quick_HasDenseAndSparse)
    {
        DriveSuiteSettings               settings;
        std::vector<DriveSuiteStep>      plan;
        std::vector<DriveSuiteStepKind>  expected = { DriveSuiteStepKind::CheckAndFormat, DriveSuiteStepKind::Speed, DriveSuiteStepKind::Stepper, DriveSuiteStepKind::Verify, DriveSuiteStepKind::Verify };



        settings.kind = DriveSuiteKind::Quick;
        plan          = DriveSuite::BuildPlan (settings);

        Assert::IsTrue (GetKinds (plan) == expected);
        Assert::AreEqual<int> (TrackVerifyTest::kPatternDense,  plan[3].pattern);
        Assert::AreEqual<int> (TrackVerifyTest::kPatternSparse, plan[4].pattern);
        Assert::AreEqual (std::wstring (L"Dense"),  DriveTestPageModel::GetPatternLabels()[plan[3].pattern]);
        Assert::AreEqual (std::wstring (L"Sparse"), DriveTestPageModel::GetPatternLabels()[plan[4].pattern]);
    }



    TEST_METHOD (BuildPlan_ReadWrite_HasEveryPatternAndNoSpeedOrStepper)
    {
        DriveSuiteSettings           settings;
        std::vector<DriveSuiteStep>  plan;



        settings.kind = DriveSuiteKind::ReadWrite;
        plan          = DriveSuite::BuildPlan (settings);

        Assert::AreEqual<size_t> (6, plan.size());
        Assert::IsTrue (plan.front().kind == DriveSuiteStepKind::CheckAndFormat);
        Assert::IsTrue (std::all_of (plan.begin() + 1, plan.end(), [] (const DriveSuiteStep & step) { return step.kind == DriveSuiteStepKind::Verify; }));
    }



    TEST_METHOD (BuildPlan_WithALeaveFormat_EndsWithTheLeaveStep)
    {
        DriveSuiteSettings           settings;
        std::vector<DriveSuiteStep>  plan;



        settings.leave.leaveFormat = VerifyLeaveFormat::ProDos;
        plan                       = DriveSuite::BuildPlan (settings);

        Assert::IsTrue (plan.size() > 1);
        Assert::IsTrue (plan.back().kind == DriveSuiteStepKind::Leave);
        Assert::IsTrue (plan[plan.size() - 2].kind == DriveSuiteStepKind::Verify);
    }



    TEST_METHOD (Settings_Default_HasTwoPassesAndTheNeighborCheck)
    {
        DriveSuiteSettings  settings;



        Assert::AreEqual (2, settings.passes);
        Assert::IsTrue (settings.isNeighborCheck);
        Assert::AreEqual (0, settings.firstTrack);
        Assert::AreEqual (34, settings.lastTrack);
    }



    TEST_METHOD (Snapshot_BeforeRun_HasEveryStepWaiting)
    {
        DriveSuite  suite { DriveSuiteSettings() };



        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::Running);
        Assert::IsFalse (suite.GetPlan().empty());

        AssertStates (suite, 0, DriveSuiteStepState::Waiting, L"Before the run");
    }



    TEST_METHOD (Run_EveryStepPasses_CallsEachInOrder_AndEndsComplete)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;
        HRESULT     hr    = S_OK;



        steps.results[kSpeed] = MakeSpeed (300.0);

        hr = suite.Run (steps, nullptr);

        AssertSucceeded (hr);
        Assert::AreEqual (suite.GetPlan().size(), steps.called.size());

        for (size_t index = 0; index < steps.called.size(); index++)
        {
            Assert::AreEqual (index, steps.called[index], L"Steps are called in the order of the plan");
        }

        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::Complete);

        AssertStates (suite, 0, DriveSuiteStepState::Passed, L"After a clean run");
    }



    TEST_METHOD (BuildPlan_WithTheAlignmentTest_HasItLastInAFullSuiteOnly)
    {
        DriveSuiteSettings           settings;
        std::vector<DriveSuiteStep>  full;
        size_t                       plain = DriveSuite::BuildPlan (settings).size();



        settings.hasAlignment      = true;
        settings.leave.leaveFormat = VerifyLeaveFormat::ProDos;
        full                       = DriveSuite::BuildPlan (settings);

        Assert::AreEqual (plain + 2, full.size(), L"the leave step and the alignment test");
        Assert::IsTrue (full.back().kind == DriveSuiteStepKind::Alignment, L"the alignment test is after the disk's last write");
        Assert::IsTrue (full[full.size() - 2].kind == DriveSuiteStepKind::Leave);

        for (DriveSuiteKind kind : { DriveSuiteKind::Quick, DriveSuiteKind::Surface })
        {
            settings.kind = kind;

            for (const DriveSuiteStep & step : DriveSuite::BuildPlan (settings))
            {
                Assert::IsTrue (step.kind != DriveSuiteStepKind::Alignment, L"only the full suite has it");
            }
        }
    }



    TEST_METHOD (Run_ASkippedStep_IsSkipped_AndTheSuiteEndsComplete)
    {
        DriveSuiteSettings  settings;
        FakeSteps           steps;
        size_t              last = 0;



        settings.hasAlignment = true;

        {
            DriveSuite            suite { settings };
            DriveSuite::Snapshot  snapshot;

            last                  = suite.GetPlan().size() - 1;
            steps.results[kSpeed] = MakeSpeed (300.0);
            steps.results[last]   = MakeEnd (DriveSuiteStepEnd::Skipped);

            AssertSucceeded (suite.Run (steps, nullptr));

            snapshot = suite.GetSnapshot();

            Assert::IsTrue (snapshot.end == DriveSuiteEnd::Complete, L"a skipped step doesn't stop the suite");
            Assert::IsTrue (snapshot.states[last] == DriveSuiteStepState::Skipped);
            Assert::IsTrue (snapshot.states[last - 1] == DriveSuiteStepState::Passed);
        }
    }



    TEST_METHOD (Run_SpeedInTheRedBand_StopsAfterTheSpeed_AndSkipsTheRest)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[kSpeed] = MakeSpeed (290.0);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::IsTrue (steps.called == std::vector<size_t> { 0, kSpeed }, L"The stepper test and the verifies don't run");
        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::SpeedRed);
        Assert::IsTrue (suite.GetSnapshot().states[kSpeed] == DriveSuiteStepState::Failed);

        AssertStates (suite, kStepper, DriveSuiteStepState::Skipped, L"After a red speed");
    }



    TEST_METHOD (Run_SpeedInTheYellowBand_WarnsAndContinues)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[kSpeed] = MakeSpeed (297.5);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::AreEqual (suite.GetPlan().size(), steps.called.size());
        Assert::IsTrue (suite.GetSnapshot().states[kSpeed] == DriveSuiteStepState::Warning);
        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::Complete);
    }



    TEST_METHOD (Run_SpeedAboveTheRedBoundary_StopsToo)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[kSpeed] = MakeSpeed (306.5);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::SpeedRed);
    }



    TEST_METHOD (ClassifySpeed_BandEdges_AreGreenYellowAndRed)
    {
        Assert::IsTrue (DriveSuite::ClassifySpeed (298.5) == DriveSuiteStepState::Passed,  L"298.5 is green");
        Assert::IsTrue (DriveSuite::ClassifySpeed (301.5) == DriveSuiteStepState::Passed,  L"301.5 is green");
        Assert::IsTrue (DriveSuite::ClassifySpeed (298.4) == DriveSuiteStepState::Warning, L"298.4 is yellow");
        Assert::IsTrue (DriveSuite::ClassifySpeed (297.3) == DriveSuiteStepState::Warning, L"297.3 is yellow");
        Assert::IsTrue (DriveSuite::ClassifySpeed (302.8) == DriveSuiteStepState::Warning, L"302.8 is yellow");
        Assert::IsTrue (DriveSuite::ClassifySpeed (297.2) == DriveSuiteStepState::Failed,  L"297.2 is red");
        Assert::IsTrue (DriveSuite::ClassifySpeed (302.9) == DriveSuiteStepState::Failed,  L"302.9 is red");
    }



    TEST_METHOD (Run_TheDiskCheckStopsTheFirstStep_SkipsEverythingAfter)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[0] = MakeEnd (DriveSuiteStepEnd::DiskStopped);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::IsTrue (steps.called == std::vector<size_t> { 0 });
        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::DiskStopped);
        Assert::IsTrue (suite.GetSnapshot().states[0] == DriveSuiteStepState::Failed);

        AssertStates (suite, 1, DriveSuiteStepState::Skipped, L"After a disk check that stops the suite");
    }



    TEST_METHOD (Run_NoDiskOrNoDrive_StopsTheSuite)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[0] = MakeEnd (DriveSuiteStepEnd::DriveError);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::DriveError);

        AssertStates (suite, 1, DriveSuiteStepState::Skipped, L"After no disk");
    }



    TEST_METHOD (Run_AFailingStepperTest_ContinuesToTheVerifies)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[kSpeed]          = MakeSpeed (300.0);
        steps.results[kStepper].state  = DriveSuiteStepState::Failed;

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::AreEqual (suite.GetPlan().size(), steps.called.size());
        Assert::IsTrue (suite.GetSnapshot().states[kStepper] == DriveSuiteStepState::Failed);
        Assert::IsTrue (suite.GetSnapshot().states[kVerify0] == DriveSuiteStepState::Passed);
        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::Complete);
    }



    TEST_METHOD (Run_AVerifyThatFails_DoesNotStopTheNextPattern)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[kSpeed]          = MakeSpeed (300.0);
        steps.results[kVerify0].state  = DriveSuiteStepState::Failed;

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::AreEqual (suite.GetPlan().size(), steps.called.size());
        Assert::IsTrue (suite.GetSnapshot().states[kVerify0 + 1] == DriveSuiteStepState::Passed);
    }



    TEST_METHOD (Run_CanceledBetweenSteps_StopsAtOnce)
    {
        DriveSuite  suite      { DriveSuiteSettings() };
        FakeSteps   steps;
        bool        isCanceled = false;



        steps.results[kSpeed] = MakeSpeed (300.0);
        steps.onStep          = [&isCanceled] (size_t index) { isCanceled = index == kSpeed; };

        AssertSucceeded (suite.Run (steps, [&isCanceled]() { return isCanceled; }));

        Assert::IsTrue (steps.called == std::vector<size_t> { 0, kSpeed }, L"No step starts after the Cancel");
        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::Canceled);
        Assert::IsTrue (suite.GetSnapshot().states[kSpeed] == DriveSuiteStepState::Passed);

        AssertStates (suite, kStepper, DriveSuiteStepState::Skipped, L"After a Cancel");
    }



    TEST_METHOD (Run_AStepTheUserStopped_EndsTheSuiteCanceled)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;



        steps.results[kStepper] = MakeEnd (DriveSuiteStepEnd::Canceled);
        steps.results[kSpeed]   = MakeSpeed (300.0);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::Canceled);
        Assert::IsTrue (suite.GetSnapshot().states[kStepper] == DriveSuiteStepState::Skipped);

        AssertStates (suite, kVerify0, DriveSuiteStepState::Skipped, L"After a stop in the stepper test");
    }



    TEST_METHOD (Run_ALinkThatFails_EndsTheSuiteWithItsResult)
    {
        DriveSuite  suite { DriveSuiteSettings() };
        FakeSteps   steps;
        HRESULT     hr    = S_OK;



        steps.hrs[kStepper]   = HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE);
        steps.results[kSpeed] = MakeSpeed (300.0);

        hr = suite.Run (steps, nullptr);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE), hr);
        Assert::IsTrue (suite.GetSnapshot().end == DriveSuiteEnd::LinkFailed);
        Assert::IsTrue (suite.GetSnapshot().states[kStepper] == DriveSuiteStepState::Failed);

        AssertStates (suite, kVerify0, DriveSuiteStepState::Skipped, L"After a failed link");
    }



    TEST_METHOD (Run_WithALeaveFormat_CallsTheLeaveStepLast)
    {
        DriveSuiteSettings  settings;
        FakeSteps           steps;



        settings.leave.leaveFormat = VerifyLeaveFormat::Dos33;

        DriveSuite  suite { settings };

        steps.results[kSpeed] = MakeSpeed (300.0);

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::AreEqual (suite.GetPlan().size(), steps.called.size());
        Assert::IsTrue (suite.GetPlan()[steps.called.back()].kind == DriveSuiteStepKind::Leave);
    }



    TEST_METHOD (Run_ReportsEachChange_AndTheSnapshotIsReadableInTheReport)
    {
        DriveSuite  suite   { DriveSuiteSettings() };
        FakeSteps   steps;
        int         changes = 0;
        bool        isRead  = true;



        steps.results[kSpeed] = MakeSpeed (300.0);

        suite.SetOnChanged ([&]()
        {
            changes++;
            isRead = isRead && suite.GetSnapshot().states.size() == suite.GetPlan().size();
        });

        AssertSucceeded (suite.Run (steps, nullptr));

        Assert::IsTrue (changes > (int) suite.GetPlan().size(), L"Each step reports when it starts and when it ends");
        Assert::IsTrue (isRead);
    }



    //  The disk check takes 5 seconds, and a question is open for 60 more.
    TEST_METHOD (Run_PausedForAQuestion_HasNoTimeForIt)
    {
        DriveSuite            suite    { DriveSuiteSettings() };
        FakeSteps             steps;
        DriveSuite::Snapshot  snapshot;
        int64_t               now      = 1'000;



        steps.results[kSpeed] = MakeSpeed (300.0);
        steps.onStep          = [&] (size_t index)
        {
            if (index == 0)
            {
                now += 2'000;
                suite.SetPaused (true);
                now += 60'000;
                Assert::AreEqual<int64_t> (2'000, suite.GetSnapshot().total.GetElapsedMs (suite.GetSnapshot().nowMs), L"the clock is stopped");
                suite.SetPaused (false);
                now += 3'000;
            }
            else
            {
                now += 1'000;
            }
        };

        suite.SetNow ([&now] () { return now; });
        AssertSucceeded (suite.Run (steps, nullptr));
        snapshot = suite.GetSnapshot();

        Assert::AreEqual<int64_t> (5'000, snapshot.spans[0].GetElapsedMs (snapshot.nowMs));
        Assert::AreEqual<int64_t> (1'000, snapshot.spans[1].GetElapsedMs (snapshot.nowMs));
        Assert::AreEqual<int64_t> (5'000 + 1'000 * (int64_t) (suite.GetPlan().size() - 1), snapshot.total.GetElapsedMs (snapshot.nowMs));
    }



    TEST_METHOD (EstimateMsLeft_Quick_HasTheShorterSteps)
    {
        DriveSuiteSettings           settings;
        DriveSuite::Snapshot         snapshot;
        std::vector<DriveSuiteStep>  plan;



        settings.kind            = DriveSuiteKind::Quick;
        settings.passes          = 1;
        settings.isNeighborCheck = false;

        plan = DriveSuite::BuildPlan (settings);

        snapshot.spans.resize (plan.size());

        Assert::AreEqual<int64_t> (DriveSuite::kUsualCheckMs + DriveSuite::kSpeedMs + DriveSuite::kUsualWholeTracksMs + 2 * DriveSuite::kUsualPlainPassMs,
                                   DriveSuite::EstimateMsLeft (plan, settings, snapshot));
    }



    TEST_METHOD (EstimateMsLeft_UsesTheUsualLengths_ThenTheMeasuredOnes)
    {
        const std::vector<DriveSuiteStep>  plan     = { { DriveSuiteStepKind::CheckAndFormat }, { DriveSuiteStepKind::Speed }, { DriveSuiteStepKind::Verify }, { DriveSuiteStepKind::Verify }, { DriveSuiteStepKind::Speed } };
        constexpr int                      kPasses  = 2;
        constexpr int64_t                  kUsualMs = DriveSuite::kUsualPassMs * kPasses;
        DriveSuiteSettings                 settings;
        DriveSuite::Snapshot               snapshot;



        settings.passes = kPasses;

        //  Halfway into the disk check
        snapshot.spans.resize (plan.size());
        snapshot.spans[0].startMs = 0;
        snapshot.nowMs            = DriveSuite::kUsualCheckMs / 2;
        Assert::AreEqual<int64_t> (DriveSuite::kUsualCheckMs / 2 + DriveSuite::kSpeedMs * 2 + kUsualMs * 2, DriveSuite::EstimateMsLeft (plan, settings, snapshot));

        //  The first pattern has run for 20 seconds, and the speed took 12
        snapshot.spans[0].endMs   = 6'000;
        snapshot.spans[1]         = { 6'000, 18'000 };
        snapshot.spans[2].startMs = 18'000;
        snapshot.nowMs            = 38'000;
        Assert::AreEqual<int64_t> (kUsualMs - 20'000 + kUsualMs + 12'000, DriveSuite::EstimateMsLeft (plan, settings, snapshot));

        //  It took 100 seconds, so the next one has that length
        snapshot.spans[2].endMs   = 118'000;
        snapshot.spans[3].startMs = 118'000;
        snapshot.nowMs            = 128'000;
        Assert::AreEqual<int64_t> (90'000 + 12'000, DriveSuite::EstimateMsLeft (plan, settings, snapshot));

        //  A step over its usual length adds nothing
        snapshot.nowMs = 500'000;
        Assert::AreEqual<int64_t> (12'000, DriveSuite::EstimateMsLeft (plan, settings, snapshot));
    }



    TEST_METHOD (HasStoppedEarly_IsTrueForEveryEndButCompleteAndRunning)
    {
        Assert::IsFalse (DriveSuite::HasStoppedEarly (DriveSuiteEnd::Running));
        Assert::IsFalse (DriveSuite::HasStoppedEarly (DriveSuiteEnd::Complete));

        for (DriveSuiteEnd end : { DriveSuiteEnd::Canceled, DriveSuiteEnd::SpeedRed, DriveSuiteEnd::DiskStopped, DriveSuiteEnd::DriveError, DriveSuiteEnd::LinkFailed })
        {
            Assert::IsTrue (DriveSuite::HasStoppedEarly (end));
        }
    }
};
