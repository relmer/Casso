#include "Pch.h"

#include "../HResultAssert.h"
#include "CassoExplorer/Model/CrossCheckRun.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "../CassoLink/Diagnostics/AlignmentFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRunTests
//
//  The cross-check's state on the window's thread, with the steps faked: the
//  states it goes through, the text of its steps and outcome, and the run
//  saved for each of its drives.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CrossCheckRunTests)
{
public:

    static constexpr int   kDriveA = 1;
    static constexpr int   kDriveB = 2;
    static constexpr Byte  kSlot   = 6;


    //  Steps that pass, with a speed of 300 RPM and reads that are centered.
    class PassingSteps : public ICrossCheckSteps
    {
    public:
        HRESULT  RunStep (size_t, const CrossCheckStep & step, CrossCheckStepResult & outResult) override
        {
            outResult = {};

            if (step.kind == CrossCheckStepKind::Speed)
            {
                outResult.hasSpeed = true;
                outResult.meanRpm  = 300.0;
            }

            if (step.kind == CrossCheckStepKind::Read)
            {
                outResult.hasAlignment = true;
                outResult.alignment    = AlignmentFixtures::MakeRun (0.0, 0.0);
            }

            return S_OK;
        }
    };


    static CrossCheckRun  MakeRun()
    {
        CrossCheckRun        run;
        CrossCheckRun::Drive a;
        CrossCheckRun::Drive b;



        a.number = kDriveA;
        a.label  = L"Doug";
        b.number = kDriveB;
        b.label  = L"Dee";

        run.SetDrives (a, b, kSlot, DriveController::DiskII);

        return run;
    }


    TEST_METHOD (Setup_HasEveryStepWaiting_AndCanStart)
    {
        CrossCheckRun                         run   = MakeRun();
        std::vector<CrossCheckRun::StepView>  steps = run.GetSteps();



        Assert::IsTrue (run.GetState() == CrossCheckRun::State::Setup);
        Assert::IsTrue (run.CanStart());
        Assert::IsFalse (run.CanStop());
        Assert::AreEqual<size_t> (CrossCheck::kStepCount, steps.size());
        Assert::AreEqual (std::wstring (L"Format a disk in Doug"), steps[0].name);
        Assert::AreEqual (std::wstring (L"Read the disk in Dee"), steps[3].name);

        for (const CrossCheckRun::StepView & step : steps)
        {
            Assert::IsTrue (step.state == DriveSuiteStepState::Waiting);
        }
    }


    TEST_METHOD (Start_TheSameDriveTwice_CannotStart)
    {
        CrossCheckRun         run;
        CrossCheckRun::Drive  a;



        a.number = kDriveA;
        a.label  = L"Doug";

        run.SetDrives (a, a, kSlot, DriveController::DiskII);

        Assert::IsFalse (run.CanStart());

        run.Start();

        Assert::IsTrue (run.GetState() == CrossCheckRun::State::Setup);
    }


    TEST_METHOD (Start_Running_CanStop_AndStopIsOnce)
    {
        CrossCheckRun  run = MakeRun();



        run.Start();

        Assert::IsTrue (run.GetState() == CrossCheckRun::State::Running);
        Assert::IsTrue (run.CanStop());
        Assert::IsFalse (run.CanStart());
        Assert::IsFalse (run.Refresh(), L"not ended");

        run.RequestStop();

        Assert::IsFalse (run.CanStop());
    }


    TEST_METHOD (Run_Complete_EndsOnce_WithTheOutcomeAndTheStepStates)
    {
        CrossCheckRun     run = MakeRun();
        PassingSteps      steps;
        CrossCheckResult  result;



        run.Start();

        AssertSucceeded (run.RunSteps (steps, nullptr));

        Assert::IsTrue (run.Refresh(), L"the end is reported once");
        Assert::IsFalse (run.Refresh());
        Assert::IsTrue (run.GetState() == CrossCheckRun::State::Ended);
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Complete);

        for (const CrossCheckRun::StepView & step : run.GetSteps())
        {
            Assert::IsTrue (step.state == DriveSuiteStepState::Passed);
        }

        result = run.GetResult();

        Assert::IsTrue (result.outcome == CrossCheckOutcome::Agree);
        Assert::IsTrue (run.GetOutcomeText().find (L"read each other") != std::wstring::npos);
        Assert::AreEqual (std::wstring (L"The cross-check finished."), run.GetStateText());
    }


    TEST_METHOD (Run_Canceled_HasTheEndTextAsItsOutcome)
    {
        CrossCheckRun  run = MakeRun();
        PassingSteps   steps;



        run.Start();

        AssertSucceeded (run.RunSteps (steps, [] () { return true; }));

        Assert::IsTrue (run.Refresh());
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Canceled);
        Assert::IsTrue (run.GetResult().outcome == CrossCheckOutcome::Incomplete);
        Assert::AreEqual (std::wstring (L"Stopped."), run.GetOutcomeText());
    }


    TEST_METHOD (Reset_AfterTheEnd_ReturnsToSetup_AndWhileRunningDoesNothing)
    {
        CrossCheckRun  run = MakeRun();
        PassingSteps   steps;



        run.Start();
        run.Reset();

        Assert::IsTrue (run.GetState() == CrossCheckRun::State::Running);

        AssertSucceeded (run.RunSteps (steps, nullptr));
        run.Refresh();
        run.Reset();

        Assert::IsTrue (run.GetState() == CrossCheckRun::State::Setup);
        Assert::IsNull (run.GetPrompt());
    }


    TEST_METHOD (BuildRun_ForEachSide_HasOneReportWithThatSidesDriveAndTheData)
    {
        CrossCheckRun   run  = MakeRun();
        PassingSteps    steps;
        DiagnosticRun   onA;
        DiagnosticRun   onB;
        CrossCheckData  data;
        CrossCheckSide  side = CrossCheckSide::A;



        run.Start();

        AssertSucceeded (run.RunSteps (steps, nullptr));

        run.Refresh();

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", CrossCheckSide::A, onA));
        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", CrossCheckSide::B, onB));

        Assert::IsTrue (onA.kind == DiagnosticRunKind::Test);
        Assert::IsTrue (onA.status == DiagnosticStatus::Complete);
        Assert::AreEqual<size_t> (1, onA.reports.size());
        Assert::AreEqual (CrossCheck::kTestId, onA.reports[0].testId);
        Assert::AreEqual<int> (kDriveA, onA.reports[0].drive.drive);
        Assert::AreEqual<int> (kDriveB, onB.reports[0].drive.drive);
        Assert::AreEqual (kSlot, onA.reports[0].drive.slot);
        Assert::IsFalse (onA.reports[0].summary.empty());

        AssertSucceeded (CrossCheck::DecodeResults (onB.reports[0].results, data, side));

        Assert::IsTrue (side == CrossCheckSide::B);
        Assert::AreEqual (std::string ("Doug"), data.labelA);
        Assert::AreEqual (std::string ("Dee"),  data.labelB);
        Assert::IsTrue (data.hasReadOnA && data.hasReadOnB);
    }


    TEST_METHOD (BuildRun_BeforeTheEnd_IsBusy)
    {
        CrossCheckRun  run = MakeRun();
        DiagnosticRun  saved;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), run.BuildRun ("2026-12-14T10:00:00Z", CrossCheckSide::A, saved));

        run.Start();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), run.BuildRun ("2026-12-14T10:00:00Z", CrossCheckSide::A, saved));
        Assert::IsTrue (saved.reports.empty());
    }


    TEST_METHOD (GetRunStatus_IsTheStatusOfEachEnd)
    {
        Assert::IsTrue (CrossCheckRun::GetRunStatus (DriveSuiteEnd::Complete)    == DiagnosticStatus::Complete);
        Assert::IsTrue (CrossCheckRun::GetRunStatus (DriveSuiteEnd::Canceled)    == DiagnosticStatus::Canceled);
        Assert::IsTrue (CrossCheckRun::GetRunStatus (DriveSuiteEnd::DriveError)  == DiagnosticStatus::NoDisk);
        Assert::IsTrue (CrossCheckRun::GetRunStatus (DriveSuiteEnd::DiskStopped) == DiagnosticStatus::Failed);
        Assert::IsTrue (CrossCheckRun::GetRunStatus (DriveSuiteEnd::LinkFailed)  == DiagnosticStatus::Failed);
    }
};
