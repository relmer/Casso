#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSuiteRunRig.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "EmuTests/TextScreenScraper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteScenarioTests
//
//  The full suite on a clean drive over two tracks, the same with a short step
//  over one track, and the suite with its default settings, every track and
//  two passes of each pattern, in under twenty minutes of the //c's time. The
//  suite with every step, and the stepper test's step alone, take longer than
//  a machine test may.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteScenarioTests), public DriveSuiteRunRig
{
public:

    static constexpr uint64_t  kFullRunCycles     = 3'600'000'000;    // about an hour of the //c's time
    static constexpr double    kSuiteLimitMinutes = 20.0;


    TEST_METHOD (CleanDrive_EveryStepAfterSpeedPasses_AndTheRunHasEverySection)
    {
        ProgramRig     rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        SuiteScope     scope;
        SuiteOutcome   outcome;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        scope.firstTrack = 16;
        scope.lastTrack  = 17;

        RunSuite (rig, scope, outcome);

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


    TEST_METHOD (FullSuite_WithDefaultSettings_FinishesInUnderTwentyMinutes)
    {
        ProgramRig     rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        SuiteScope     scope;
        SuiteOutcome   outcome;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        scope.cycles = kFullRunCycles;

        RunSuite (rig, scope, outcome);

        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite finishes");
        Assert::IsTrue (GetState (outcome, kStepper) == DriveSuiteStepState::Passed, L"the stepper test finds nothing wrong with a clean drive");
        Assert::IsTrue (GetMinutes (outcome.totalCycles) < kSuiteLimitMinutes, std::format (L"the suite took {:.1f} minutes", GetMinutes (outcome.totalCycles)).c_str());
    }


    //  The disk check, the stepper test, and the first pattern run on the
    //  Apple; the speed step and the other patterns are passed without it.
    TEST_METHOD (ShortStep_FailsTheStepperTest_AndTheSuiteContinues)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteScope       scope;
        SuiteOutcome     outcome;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        faults.SetShortStep (kShortStepAt);
        SetFaults (rig, faults);

        scope.firstTrack = kShortStepAt / StepperTest::kPositionsPerTrack;
        scope.lastTrack  = scope.firstTrack;
        scope.passIndex  = kOnePass;
        scope.realSteps  = { kCheck, kStepper, kVerify0 };

        RunSuite (rig, scope, outcome);

        Assert::IsTrue (GetState (outcome, kStepper) != DriveSuiteStepState::Passed, L"the short step is found");
        Assert::IsTrue (GetState (outcome, kVerify0) == DriveSuiteStepState::Passed, L"the verifies run after the stepper test");
        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite goes on");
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
};
