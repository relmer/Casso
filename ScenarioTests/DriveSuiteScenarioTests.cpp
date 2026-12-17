#include "Pch.h"

#include "EhmTestHelper.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/SteppedByteStream.h"
#include "EmuTests/TextScreenScraper.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteScenarioTests
//
//  The full suite run in an emulated //c over the link through the real
//  host, on a blank disk: a clean drive, a drive whose speed is in the red
//  band, a drive with a short step, and a drive with a bad spot on a track.
//  The faults are set on the emulated drive. The speed step is the full ten
//  seconds. The stepper test and the verifies cover only a few tracks, so
//  each run ends in minutes of the //c's time, and each is limited in the
//  //c's cycles. The time each step takes is logged with what a full-size
//  step takes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteScenarioTests)
{
public:

    static constexpr uint64_t  kRunCycles    = 900'000'000;    // about fifteen minutes of the //c's time
    static constexpr int       kFirstTrack   = 16;
    static constexpr int       kLastTrack    = 17;
    static constexpr int       kShortStepAt  = 66;
    static constexpr int       kBadSpotTrack = 17;
    static constexpr size_t    kBadSpotBit   = 20'000;
    static constexpr size_t    kBadSpotCount = 3'000;
    static constexpr double    kMsPerMinute  = 60'000.0;
    static constexpr double    kSpeedRedRpm  = 285.0;

    //  What a step of the whole disk takes of the //c's time, from the
    //  stepper test's and the verify's measured rates, for the log.
    static constexpr double    kFullStepperMinutes = 17.0;
    static constexpr double    kFullVerifyMinutes  = 4.8;


    struct SuiteOutcome
    {
        DriveSuiteRun             run;
        DiagnosticRun             saved;
        std::vector<uint64_t>     startCycles;
        std::vector<uint64_t>     endCycles;
        uint64_t                  totalCycles = 0;
        HRESULT                   hr          = S_OK;
    };


    static void  SetFaults (ProgramRig & rig, const DriveFaultModel & faults)
    {
        Disk2Controller  * controller = rig.machine.GetRefs().diskController;



        Assert::IsNotNull (controller, L"the //c's disk controller");
        controller->SetDriveFaults (0, faults);
    }


    static double  GetMinutes (uint64_t cycles)
    {
        return (double) cycles / CassoLinkHost::kCpuCyclesPerMs / kMsPerMinute;
    }


    //  Runs the suite on drive 1 of the rig with the reduced track range,
    //  and logs the //c's time each step took.
    static void  RunSuite (ProgramRig & rig, SuiteOutcome & outcome)
    {
        DriveSuiteRun::WorkFn  work;
        uint64_t               start  = rig.stream->GetCycles();
        size_t                 steps  = 0;
        DriveTestPrompt      * prompt = nullptr;



        outcome.run.SetDrive (1, ProgramRig::kSlot, DriveController::Iwm);
        outcome.run.SetRange (kFirstTrack, kLastTrack);
        outcome.run.Start();

        prompt = outcome.run.GetPrompt();

        steps = outcome.run.GetPlan().size();

        outcome.startCycles.assign (steps, 0);
        outcome.endCycles.assign (steps, 0);

        rig.stream->CloseAfter (start + kRunCycles);

        work = outcome.run.GetWork();

        outcome.hr = work (*rig.host, [&] (int)
        {
            std::vector<DriveSuiteRun::StepView>  views = outcome.run.GetSteps();
            uint64_t                              now   = rig.stream->GetCycles();
            DriveTestPrompt::Request              request;



            //  Each confirmation request from the disk check is confirmed, as the user would.
            while (prompt->TryTakeRequest (request))
            {
                prompt->Answer (true);
            }

            for (size_t index = 0; index < views.size(); index++)
            {
                bool  isStarted = views[index].state != DriveSuiteStepState::Waiting;
                bool  isEnded   = isStarted && views[index].state != DriveSuiteStepState::Running;



                outcome.startCycles[index] = (isStarted && outcome.startCycles[index] == 0) ? now : outcome.startCycles[index];
                outcome.endCycles[index]   = (isEnded   && outcome.endCycles[index]   == 0) ? now : outcome.endCycles[index];
            }
        }, []() { return false; });

        outcome.totalCycles = rig.stream->GetCycles() - start;

        Assert::IsTrue (outcome.run.Refresh(), L"the suite has ended");
        AssertSucceeded (outcome.hr);
        AssertSucceeded (outcome.run.BuildRun ("2026-12-14T10:00:00Z", outcome.saved));

        LogTimes (outcome);
    }


    static void  LogTimes (const SuiteOutcome & outcome)
    {
        std::vector<DriveSuiteRun::StepView>  views = outcome.run.GetSteps();
        double                                full  = 0.0;



        for (size_t index = 0; index < views.size(); index++)
        {
            double  minutes = (outcome.endCycles[index] > outcome.startCycles[index]) ? GetMinutes (outcome.endCycles[index] - outcome.startCycles[index]) : 0.0;



            Logger::WriteMessage (std::format ("step {} ({}): state {}, {:.2f} min of the //c's time\n", index, TextEncoding::WideToUtf8 (views[index].name),
                                               (int) views[index].state, minutes).c_str());
        }

        full = kFullStepperMinutes + kFullVerifyMinutes * (double) DriveSuite::kPatternCount;

        Logger::WriteMessage (std::format ("suite: {:.2f} min of the //c's time over tracks {} to {}, end {}\n",
                                           GetMinutes (outcome.totalCycles), kFirstTrack, kLastTrack, (int) outcome.run.GetEnd()).c_str());
        Logger::WriteMessage (std::format ("projected for all 35 tracks with 2 passes: the stepper test {:.1f} min, each pattern {:.1f} min, the stepper test and 5 patterns {:.1f} min, plus the 10 second speed step\n",
                                           kFullStepperMinutes, kFullVerifyMinutes, full).c_str());
    }


    static DriveSuiteStepState  GetState (const SuiteOutcome & outcome, size_t index)
    {
        return outcome.run.GetSteps()[index].state;
    }


    static std::vector<Byte>  GetTestIds (const DiagnosticRun & run)
    {
        std::vector<Byte>  ids;



        for (const DiagnosticReport & report : run.reports)
        {
            ids.push_back (report.testId);
        }

        return ids;
    }


    static constexpr size_t  kSpeed   = 1;
    static constexpr size_t  kStepper = 2;
    static constexpr size_t  kVerify0 = 3;


    TEST_METHOD (CleanDrive_EveryStepAfterSpeedPasses_AndTheRunHasEverySection)
    {
        ProgramRig     rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        SuiteOutcome   outcome;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        RunSuite (rig, outcome);

        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite finishes");

        //  A sector image's track is 400 bits short of a revolution, so the
        //  emulated drive turns at about 302.4 RPM, in the yellow band.
        Assert::IsTrue (GetState (outcome, kSpeed) == DriveSuiteStepState::Warning, L"the speed is in the yellow band");

        for (size_t index = 0; index < outcome.run.GetPlan().size(); index++)
        {
            Assert::IsTrue (index == kSpeed || GetState (outcome, index) == DriveSuiteStepState::Passed, std::format (L"step {} passed", index).c_str());
        }

        Assert::IsTrue (outcome.saved.kind == DiagnosticRunKind::Suite);
        Assert::IsTrue (GetTestIds (outcome.saved) == std::vector<Byte> { DriveSuite::kCheckTestId, 1, 5, 2, 2, 2, 2, 2, DriveSuite::kResultTestId });

        AssertAppleScreen (rig);
    }


    //  The Apple's screen at the end of a suite: the last step's label and
    //  test, and a history line for an earlier step.
    static void  AssertAppleScreen (ProgramRig & rig)
    {
        std::string  screen;



        for (const std::string & row : TextScreenScraper::Scrape40 (rig.machine.GetMemoryBus(), 0x0400))
        {
            screen += row + "\n";
        }

        Logger::WriteMessage (screen.c_str());

        Assert::IsTrue (screen.find ("Full drive test: step 8 of 8")                != std::string::npos, L"the step");
        Assert::IsTrue (screen.find ("D1: Format and verify, Alternating")          != std::string::npos, L"the test");
        Assert::IsTrue (screen.find ("Passed: stepper test")                        != std::string::npos, L"the history");
    }


    TEST_METHOD (SpeedInTheRedBand_StopsTheSuiteAfterTheSpeed)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteOutcome     outcome;



        faults.SetSpeedRpm (kSpeedRedRpm);
        SetFaults (rig, faults);

        RunSuite (rig, outcome);

        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::SpeedRed, L"the suite stops");
        Assert::IsTrue (GetState (outcome, kSpeed) == DriveSuiteStepState::Failed);
        Assert::IsTrue (GetState (outcome, kStepper) == DriveSuiteStepState::Skipped);
        Assert::IsTrue (GetState (outcome, kVerify0) == DriveSuiteStepState::Skipped);
        Assert::IsTrue (GetTestIds (outcome.saved) == std::vector<Byte> { DriveSuite::kCheckTestId, 1, DriveSuite::kResultTestId });
    }


    TEST_METHOD (ShortStep_FailsTheStepperTest_AndTheSuiteContinues)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteOutcome     outcome;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        faults.SetShortStep (kShortStepAt);
        SetFaults (rig, faults);

        RunSuite (rig, outcome);

        Assert::IsTrue (GetState (outcome, kStepper) != DriveSuiteStepState::Passed, L"the short step is found");
        Assert::IsTrue (GetState (outcome, kVerify0) == DriveSuiteStepState::Passed, L"the verifies run after the stepper test");
        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite goes on");
    }


    TEST_METHOD (BadSpotOnATrack_FailsAVerify_AndTheSuiteContinues)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteOutcome     outcome;
        bool             isAnyBad = false;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        faults.AddBadSpot ({ kBadSpotTrack * 4, kBadSpotBit, kBadSpotCount });
        SetFaults (rig, faults);

        RunSuite (rig, outcome);

        for (size_t index = kVerify0; index < outcome.run.GetPlan().size(); index++)
        {
            isAnyBad = isAnyBad || GetState (outcome, index) != DriveSuiteStepState::Passed;
        }

        Assert::IsTrue (isAnyBad, L"a verify finds the bad spot");
        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite goes on");
        Assert::IsTrue (GetState (outcome, kSpeed) == DriveSuiteStepState::Warning);
    }
};
