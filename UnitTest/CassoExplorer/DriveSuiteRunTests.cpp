#include "Pch.h"

#include "../HResultAssert.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRunTests
//
//  The full suite's state on the window's thread, with steps that add to the
//  feeds as the Apple's would: the step list, the options, the feeds taken
//  into each step's model, and the one saved run an ended suite is.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteRunTests)
{
public:

    static constexpr size_t  kSpeed        = 1;
    static constexpr int     kPassesIndex3 = 2;


    //  Steps that end each step's feed. The speed step has two readings.
    class FeedingSteps : public IDriveSuiteSteps
    {
    public:
        explicit FeedingSteps (DriveSuiteRun & run, double meanRpm = 300.0) : m_run (run), m_meanRpm (meanRpm) {}


        HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) override
        {
            DriveSpeedFeed  * feed = m_run.GetFeed (index);
            CassoLinkStatus   status;



            outResult = {};

            if (step.kind == DriveSuiteStepKind::Speed)
            {
                feed->AddReading (1000, m_meanRpm);
                feed->AddReading (2000, m_meanRpm);

                outResult.hasSpeed = true;
                outResult.meanRpm  = m_meanRpm;
            }

            feed->Finish (S_OK, status);

            return S_OK;
        }

    private:
        DriveSuiteRun  & m_run;
        double           m_meanRpm;
    };


    static std::vector<Byte>  GetTestIds (const DiagnosticRun & run)
    {
        std::vector<Byte>  ids;



        for (const DiagnosticReport & report : run.reports)
        {
            ids.push_back (report.testId);
        }

        return ids;
    }



    TEST_METHOD (Steps_BeforeTheSuiteStarts_AreTheDefaultPlanAndWaiting)
    {
        DriveSuiteRun                         run;
        std::vector<DriveSuiteRun::StepView>  steps = run.GetSteps();



        Assert::IsTrue (run.GetState() == DriveSuiteRun::State::Setup);
        Assert::AreEqual ((size_t) 9, steps.size());
        Assert::AreEqual (std::wstring (L"Disk check and format of track 0"), steps[0].name);
        Assert::AreEqual (std::wstring (L"Speed, 10 seconds"), steps[1].name);
        Assert::AreEqual (std::wstring (L"Stepper test"), steps[2].name);
        Assert::AreEqual (std::wstring (L"Alignment test, commercial disk"), steps.back().name);
        Assert::AreEqual (std::wstring (L"Waiting"), steps[0].stateText);
    }



    TEST_METHOD (Steps_VerifyHasAStepForEachPattern_NamedByThePattern)
    {
        DriveSuiteRun                         run;
        std::vector<DriveSuiteRun::StepView>  steps    = run.GetSteps();
        std::vector<std::wstring>             patterns = DriveTestPageModel::GetPatternLabels();



        Assert::AreEqual (4 + patterns.size(), steps.size());

        for (size_t index = 0; index < patterns.size(); index++)
        {
            Assert::AreEqual (L"Read/write test, " + patterns[index], steps[3 + index].name);
        }
    }



    TEST_METHOD (Steps_WithALeaveFormat_HaveTheLeaveStepLast)
    {
        DriveSuiteRun                         run;
        std::vector<DriveSuiteRun::StepView>  steps;



        run.GetOptions().SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::ProDos);

        steps = run.GetSteps();

        Assert::AreEqual ((size_t) 10, steps.size());
        Assert::AreEqual (std::wstring (L"Leave the disk formatted as ProDOS"), steps[steps.size() - 2].name);
        Assert::AreEqual (std::wstring (L"Alignment test, commercial disk"), steps.back().name);

        run.SetKind (DriveSuiteKind::Quick);

        Assert::AreNotEqual (std::wstring (L"Alignment test, commercial disk"), run.GetSteps().back().name, L"the quick suite has no alignment test");
    }



    TEST_METHOD (StateText_OfEachState_IsAWord)
    {
        Assert::AreEqual (std::wstring (L"Waiting"), DriveSuiteRun::GetStepStateText (DriveSuiteStepState::Waiting));
        Assert::AreEqual (std::wstring (L"Running"), DriveSuiteRun::GetStepStateText (DriveSuiteStepState::Running));
        Assert::AreEqual (std::wstring (L"Passed"),  DriveSuiteRun::GetStepStateText (DriveSuiteStepState::Passed));
        Assert::AreEqual (std::wstring (L"Warning"), DriveSuiteRun::GetStepStateText (DriveSuiteStepState::Warning));
        Assert::AreEqual (std::wstring (L"Failed"),  DriveSuiteRun::GetStepStateText (DriveSuiteStepState::Failed));
        Assert::AreEqual (std::wstring (L"Skipped"), DriveSuiteRun::GetStepStateText (DriveSuiteStepState::Skipped));
    }



    TEST_METHOD (Options_Default_AreTwoPassesAndTheNeighborCheck)
    {
        DriveSuiteRun  run;



        Assert::AreEqual (2, run.GetOptions().GetPasses());
        Assert::IsTrue (run.GetOptions().IsNeighborCheck());
        Assert::IsFalse (run.GetOptions().HasLeaveField (DriveTestKind::Verify));
    }



    TEST_METHOD (Start_WithAnInvalidLeaveVolume_DoesNotStart)
    {
        DriveSuiteRun  run;



        run.GetOptions().SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::Dos33);
        run.GetOptions().SetLeaveText (DriveTestKind::Verify, L"999");

        Assert::IsFalse (run.CanStart());

        run.Start();

        Assert::IsTrue (run.GetState() == DriveSuiteRun::State::Setup);
    }



    TEST_METHOD (Start_UsesThePassesAndTheOptions)
    {
        DriveSuiteRun  run;



        run.GetOptions().SelectPassIndex (kPassesIndex3);
        run.GetOptions().SetNeighborCheck (false);
        run.Start();

        Assert::IsTrue (run.GetState() == DriveSuiteRun::State::Running);
        Assert::AreEqual (3, run.GetSettings().passes);
        Assert::IsFalse (run.GetSettings().isNeighborCheck);
        Assert::IsTrue (run.CanStop());
    }



    TEST_METHOD (Run_Clean_EndsComplete_AndIsOneSuiteRunWithEverySection)
    {
        DriveSuiteRun   run;
        FeedingSteps    steps (run);
        DiagnosticRun   saved;
        bool            isEnded = false;



        run.SetAlignment (false);
        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        AssertSucceeded (run.RunSteps (steps, nullptr));

        isEnded = run.Refresh();

        Assert::IsTrue (isEnded);
        Assert::IsFalse (run.Refresh(), L"The end is reported once");
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Complete);
        Assert::IsTrue (run.GetState() == DriveSuiteRun::State::Ended);

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", saved));

        Assert::IsTrue (saved.kind == DiagnosticRunKind::Suite);
        Assert::IsTrue (saved.status == DiagnosticStatus::Complete);
        Assert::IsTrue (GetTestIds (saved) == std::vector<Byte> { DriveSuite::kCheckTestId, 1, 5, 2, 2, 2, 2, 2, DriveSuite::kResultTestId });
    }



    //  Each read of the clock is a second after the last one.
    TEST_METHOD (Run_WithTheAlignmentTest_SavesItsReport_AndASkippedOneHasNone)
    {
        static constexpr size_t  kOffsets = AlignTrack::kOffsetCount;

        //  Steps that end every feed but the alignment test's, which has a
        //  read of each test track, or nothing when the step is skipped.
        class AligningSteps : public IDriveSuiteSteps
        {
        public:
            AligningSteps (DriveSuiteRun & run, bool isSkipped) : m_run (run), m_isSkipped (isSkipped) {}

            HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) override
            {
                DriveSpeedFeed     * feed = m_run.GetFeed (index);
                CassoLinkStatus      status;
                AlignmentRun         aligned;
                std::vector<Byte>    area;



                outResult = {};

                if (step.kind == DriveSuiteStepKind::Speed)
                {
                    feed->AddReading (1000, 300.0);
                    outResult.hasSpeed = true;
                    outResult.meanRpm  = 300.0;
                }

                if (step.kind == DriveSuiteStepKind::Alignment && m_isSkipped)
                {
                    outResult.end = DriveSuiteStepEnd::Skipped;
                    return S_OK;
                }

                if (step.kind == DriveSuiteStepKind::Alignment)
                {
                    AlignmentTest::InitRun (aligned);
                    AlignmentTest::BuildResults (aligned, 0, 6, 1, area);
                    feed->SetResults (area);
                }

                feed->Finish (S_OK, status);

                return S_OK;
            }

        private:
            DriveSuiteRun  & m_run;
            bool             m_isSkipped;
        };

        for (bool isSkipped : { false, true })
        {
            DriveSuiteRun      run;
            AligningSteps      steps (run, isSkipped);
            DiagnosticRun      saved;
            std::vector<Byte>  ids;



            run.SetDrive (1, 6, DriveController::DiskII);
            run.Start();

            AssertSucceeded (run.RunSteps (steps, nullptr));

            Assert::IsTrue (run.Refresh());
            Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Complete, L"a skipped alignment test doesn't stop the suite");

            AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", saved));

            ids = GetTestIds (saved);

            Assert::AreEqual (isSkipped ? (size_t) 0 : (size_t) 1, (size_t) std::count (ids.begin(), ids.end(), AlignmentTest::kTestId));
            Assert::AreEqual (DriveSuite::kResultTestId, ids.back(), L"the suite's result is last");
            Assert::AreEqual (isSkipped, run.GetSummaryText().find (L"1 skipped") != std::wstring::npos);
        }
    }



    TEST_METHOD (Run_EachStepAndTheSuite_HaveTheirTimes)
    {
        DriveSuiteRun                         run;
        FeedingSteps                          steps (run);
        std::vector<DriveSuiteRun::StepView>  views;
        DiagnosticRun                         saved;
        std::shared_ptr<int64_t>              now = std::make_shared<int64_t> (0);



        run.SetNow ([now] () { return *now += 1000; });
        run.SetAlignment (false);
        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        AssertSucceeded (run.RunSteps (steps, nullptr));
        run.Refresh();

        views = run.GetSteps();

        Assert::AreEqual (std::wstring (L"0:01"), views[kSpeed].timeText);
        Assert::AreEqual (DriveTestPageModel::FormatRpm (300.0), views[kSpeed].detailText);
        Assert::AreEqual (std::wstring (L"Took 0:16"), run.GetClockText());

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", saved));
        Assert::IsTrue (saved.reports.back().summary.find ("Stepper test: Passed, 0:01") != std::string::npos, L"the saved run has each step's time");
    }



    TEST_METHOD (FormatElapsed_HasHoursOnlyFromAnHour)
    {
        Assert::AreEqual (std::wstring (L"0:00"),    DriveSuiteRun::FormatElapsed (-5));
        Assert::AreEqual (std::wstring (L"0:59"),    DriveSuiteRun::FormatElapsed (59999));
        Assert::AreEqual (std::wstring (L"59:59"),   DriveSuiteRun::FormatElapsed (3599000));
        Assert::AreEqual (std::wstring (L"1:00:05"), DriveSuiteRun::FormatElapsed (3605000));
    }



    TEST_METHOD (Run_SpeedInTheRedBand_SavesOnlyTheCheckTheSpeedAndTheResult)
    {
        DriveSuiteRun   run;
        FeedingSteps    steps (run, 285.0);
        DiagnosticRun   saved;



        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        AssertSucceeded (run.RunSteps (steps, nullptr));

        Assert::IsTrue (run.Refresh());
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::SpeedRed);

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", saved));

        Assert::IsTrue (saved.status == DiagnosticStatus::Failed);
        Assert::IsTrue (GetTestIds (saved) == std::vector<Byte> { DriveSuite::kCheckTestId, 1, DriveSuite::kResultTestId });
        Assert::IsTrue (saved.reports.back().summary.find ("Adjust the drive's speed") != std::string::npos);
    }



    TEST_METHOD (Run_Canceled_SavesAsCanceled)
    {
        DriveSuiteRun   run;
        FeedingSteps    steps (run);
        DiagnosticRun   saved;



        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();
        run.RequestStop();

        AssertSucceeded (run.RunSteps (steps, [&run]() { return !run.CanStop(); }));

        Assert::IsTrue (run.Refresh());
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Canceled);

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", saved));

        Assert::IsTrue (saved.status == DiagnosticStatus::Canceled);
        Assert::AreEqual (std::wstring (L"Stopped."), run.GetStateText());
    }



    TEST_METHOD (BuildRun_BeforeTheSuiteEnds_IsBusy)
    {
        DriveSuiteRun   run;
        DiagnosticRun   saved;



        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), run.BuildRun ("2026-12-14T10:00:00Z", saved));
    }



    TEST_METHOD (Refresh_SpeedReadings_GoToTheSpeedStepsModel)
    {
        DriveSuiteRun   run;
        CassoLinkStatus status;



        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        run.GetFeed (kSpeed)->AddReading (1000, 299.5);

        run.Refresh();

        Assert::IsNotNull (run.GetStepModel (kSpeed));
        Assert::IsTrue (run.GetStepModel (kSpeed)->HasReading());
        Assert::IsTrue (run.GetStepModel (kSpeed)->IsActive());
    }



    TEST_METHOD (Refresh_TheLastPatternWithALeaveStep_EndsWhenTheLeaveFeedDoes)
    {
        DriveSuiteRun    run;
        CassoLinkStatus  status;
        size_t           lastVerify = 0;
        size_t           leave      = 0;



        run.GetOptions().SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::ProDos);
        run.SetAlignment (false);
        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        leave      = run.GetPlan().size() - 1;
        lastVerify = leave - 1;

        run.GetFeed (lastVerify)->Finish (S_OK, status);
        run.Refresh();

        Assert::IsTrue (run.GetStepModel (lastVerify)->IsActive(), L"The model waits for the pass that leaves the disk formatted");

        run.GetFeed (leave)->Finish (S_OK, status);
        run.Refresh();

        Assert::IsFalse (run.GetStepModel (lastVerify)->IsActive());
        Assert::IsTrue (run.GetStepModel (lastVerify)->GetState() == DriveTestState::Complete);
    }



    TEST_METHOD (Reset_AfterTheSuiteEnds_ReturnsToTheOptionsAndKeepsThem)
    {
        DriveSuiteRun   run;
        FeedingSteps    steps (run);



        run.GetOptions().SelectPassIndex (kPassesIndex3);
        run.SetDrive (1, 6, DriveController::DiskII);
        run.Start();

        AssertSucceeded (run.RunSteps (steps, nullptr));
        run.Refresh();
        run.Reset();

        Assert::IsTrue (run.GetState() == DriveSuiteRun::State::Setup);
        Assert::AreEqual (3, run.GetOptions().GetPasses());
        Assert::IsTrue (run.CanStart());
    }
};
