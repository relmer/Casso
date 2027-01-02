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
        Assert::IsTrue (GetState (outcome, kSpeed) == DriveSuiteStepState::Passed, L"the track is one turn long, so the speed is 300 RPM");
    }


    //  The disk check formats track 0 with the suite's disk ID, and the
    //  alignment step is the only other step on the Apple. The suite's disk is
    //  in the drive after Continue, so the request is made again, and the
    //  answer to that is Skip.
    TEST_METHOD (AlignmentStep_WithTheSuitesDiskInTheDrive_AsksAgain_AndSkipEndsTheSuiteComplete)
    {
        ProgramRig          rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        SuiteScope          scope;
        SuiteOutcome        outcome;
        DriveSuiteSettings  settings;
        size_t              last = 0;



        settings.hasAlignment = true;
        last                  = DriveSuite::BuildPlan (settings).size() - 1;

        scope.hasAlignment = true;
        scope.swapAnswers  = { true };
        scope.realSteps    = { kCheck, last };

        RunSuite (rig, scope, outcome);

        Assert::AreEqual ((size_t) 2, outcome.swapTexts.size(), L"the request, and the one for the suite's disk");
        Assert::AreEqual (std::string (DriveSuiteSteps::kSwapText),     outcome.swapTexts[0]);
        Assert::AreEqual (std::string (DriveSuiteSteps::kSameDiskText), outcome.swapTexts[1]);
        Assert::IsTrue (GetState (outcome, last) == DriveSuiteStepState::Skipped);
        Assert::IsTrue (outcome.run.GetEnd() == DriveSuiteEnd::Complete, L"a skipped alignment test doesn't stop the suite");
    }
};
