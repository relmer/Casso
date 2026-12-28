#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSuiteRunRig.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "EmuTests/TextScreenScraper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteScenarioTests
//
//  The full suite on a clean drive over two tracks, and the same with a short
//  step over one track. The suite with every step, and the stepper test's step
//  alone, take longer than a machine test may.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteScenarioTests), public DriveSuiteRunRig
{
public:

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


    //  The quick suite on two tracks. Its stepper test has the whole tracks and
    //  no quarter tracks.
    TEST_METHOD (QuickSuite_CleanDrive_Passes_WithNoQuarterTracks)
    {
        ProgramRig          rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        SuiteScope          scope;
        SuiteOutcome        outcome;
        const StepperRun  * stepper = nullptr;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        scope.kind       = DriveSuiteKind::Quick;
        scope.firstTrack = 16;
        scope.lastTrack  = 17;

        RunSuite (rig, scope, outcome);

        stepper = &outcome.run.GetStepModel (kStepper)->GetStepperRun();

        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite finishes");
        Assert::IsTrue (GetState (outcome, kStepper)     == DriveSuiteStepState::Passed);
        Assert::IsTrue (GetState (outcome, kVerify0)     == DriveSuiteStepState::Passed);
        Assert::IsTrue (GetState (outcome, kVerify0 + 1) == DriveSuiteStepState::Passed);
        Assert::AreEqual (2, StepperTest::CountTested (stepper->tracks));
        Assert::AreEqual (0, StepperTest::CountTested (stepper->positions));
        Assert::AreEqual (std::wstring (L"2 tracks tested."), DriveTestPageModel::FormatStepperSummary (*stepper));
        Assert::IsTrue (outcome.saved.kind == DiagnosticRunKind::Quick);
        Assert::IsTrue (GetTestIds (outcome.saved) == std::vector<Byte> { DriveSuite::kCheckTestId, 1, 5, 2, 2, DriveSuite::kResultTestId });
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


    //  The damaged spot is on one track. Every format reports it, and no other
    //  track is listed.
    TEST_METHOD (SurfaceTest_OneBadSpot_IsTheOnlyPlaceListed)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteScope       scope;
        SuiteOutcome     outcome;
        SurfaceData      data;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        faults.AddBadSpot (DriveBadSpot { kBadSpotTrack * StepperTest::kPositionsPerTrack, kBadSpotBit, kBadSpotCount });
        SetFaults (rig, faults);

        scope.kind       = DriveSuiteKind::Surface;
        scope.firstTrack = kBadSpotTrack - 1;
        scope.lastTrack  = kBadSpotTrack;

        RunSuite (rig, scope, outcome);

        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the surface test finishes");
        Assert::IsTrue (outcome.saved.kind == DiagnosticRunKind::Test);

        data = outcome.run.GetSurfaceData();

        for (const SurfaceTest::Row & row : SurfaceTest::GetRows (data))
        {
            Logger::WriteMessage ((row.name + L": " + row.value + L"\n").c_str());
        }

        Assert::IsTrue (data.verdict == SurfaceVerdict::BadSpots, SurfaceTest::GetHeading (data).c_str());
        Assert::AreEqual (1, data.GetSpotTracks());
        Assert::AreEqual (0, data.onceTracks);
        Assert::AreEqual (0, data.otherTracks);
        Assert::IsTrue (data.spots[kBadSpotTrack] != 0, L"the track with the spot");
        Assert::IsTrue (data.GetSpotSectors() <= 2, L"the spot is shorter than a sector, so it is in one or two");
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
