#include "Pch.h"

#include "DriveSuiteRunRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteMachineTests
//
//  The full suite with one injected fault each for speed and a bad sector,
//  over one or two tracks. A clean drive's whole suite, and the fault in a
//  step, are in ScenarioTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteMachineTests), public DriveSuiteRunRig
{
public:

    TEST_METHOD (SpeedInTheRedBand_StopsTheSuiteAfterTheSpeed)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteScope       scope;
        SuiteOutcome     outcome;



        scope.firstTrack = 16;
        scope.lastTrack  = 17;

        faults.SetSpeedRpm (kSpeedRedRpm);
        SetFaults (rig, faults);

        RunSuite (rig, scope, outcome);

        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::SpeedRed, L"the suite stops");
        Assert::IsTrue (GetState (outcome, kSpeed) == DriveSuiteStepState::Failed);
        Assert::IsTrue (GetState (outcome, kStepper) == DriveSuiteStepState::Skipped);
        Assert::IsTrue (GetState (outcome, kVerify0) == DriveSuiteStepState::Skipped);
        Assert::IsTrue (GetTestIds (outcome.saved) == std::vector<Byte> { DriveSuite::kCheckTestId, 1, DriveSuite::kResultTestId });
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


    //  The disk check, the speed, and two patterns run on the Apple; the
    //  stepper test and the other patterns are passed without it.
    TEST_METHOD (BadSpotOnATrack_FailsAVerify_AndTheSuiteContinues)
    {
        ProgramRig       rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel  faults;
        SuiteScope       scope;
        SuiteOutcome     outcome;



        rig.machine.GetRefs().diskController->SetDriveLag (false);

        faults.AddBadSpot ({ kBadSpotTrack * 4, kBadSpotBit, kBadSpotCount });
        SetFaults (rig, faults);

        scope.firstTrack = kBadSpotTrack;
        scope.lastTrack  = kBadSpotTrack;
        scope.passIndex  = kOnePass;
        scope.realSteps  = { kCheck, kSpeed, kVerify0, kVerify0 + 1 };

        RunSuite (rig, scope, outcome);

        Assert::IsTrue (GetState (outcome, kVerify0)     != DriveSuiteStepState::Passed, L"a verify finds the bad spot");
        Assert::IsTrue (GetState (outcome, kVerify0 + 1) != DriveSuiteStepState::Passed, L"the next pattern runs and finds it too");
        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"the suite goes on");
        Assert::IsTrue (GetState (outcome, kSpeed) == DriveSuiteStepState::Warning);
    }
};
