#include "Pch.h"

#include "EhmTestHelper.h"
#include "CassoExplorer/Model/CrossCheckRun.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/SteppedByteStream.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckScenarioTests
//
//  The cross-check run in an emulated //c over the link through the real
//  host, with a blank disk in each of the two drives. No disk is moved
//  between the drives, so each drive reads the disk it formatted; the run
//  checks that every step goes through the real formats, speed
//  measurements, and alignment reads, and that each disk check and each
//  prompt to move the disk is confirmed and counted.
//  Each format covers all 35 tracks, which the cross-check has no option to
//  limit, so the run takes longer than a machine test may.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CrossCheckScenarioTests)
{
public:

    static constexpr uint64_t  kRunCycles = 2'400'000'000;    // about forty minutes of the //c's time
    static constexpr int       kDriveA    = 1;
    static constexpr int       kDriveB    = 2;


    TEST_METHOD (TwoCleanDrives_RunEveryStep_AndEndComplete)
    {
        ProgramRig             rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        CrossCheckRun          run;
        CrossCheckRun::Drive   a;
        CrossCheckRun::Drive   b;
        CrossCheckRun::WorkFn  work;
        DriveTestPrompt      * prompt = nullptr;
        int                    moves  = 0;
        int                    others = 0;
        HRESULT                hr     = S_OK;
        DiagnosticRun          onA;
        DiagnosticRun          onB;



        a.number = kDriveA;
        a.label  = L"Drive 1";
        b.number = kDriveB;
        b.label  = L"Drive 2";

        run.SetDrives (a, b, ProgramRig::kSlot, DriveController::Iwm);
        run.Start();

        prompt = run.GetPrompt();

        rig.stream->CloseAfter (rig.stream->GetCycles() + kRunCycles);

        work = run.GetWork();

        hr = work (*rig.host, [&] (int)
        {
            DriveTestPrompt::Request  request;



            while (prompt->TryTakeRequest (request))
            {
                moves  += (request.kind == DriveTestPrompt::Kind::Move) ? 1 : 0;
                others += (request.kind != DriveTestPrompt::Kind::Move) ? 1 : 0;

                prompt->Answer (true);
            }
        }, []() { return false; });

        AssertSucceeded (hr);

        Assert::IsTrue (run.Refresh(), L"the cross-check has ended");
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Complete, TextEncoding::Utf8ToWide (std::format ("the end is {}", (int) run.GetEnd())).c_str());
        Assert::AreEqual (2, moves, L"a prompt to move the disk each way");

        for (const CrossCheckRun::StepView & step : run.GetSteps())
        {
            Assert::IsTrue (step.state != DriveSuiteStepState::Waiting && step.state != DriveSuiteStepState::Skipped,
                            (L"the step ran: " + step.name).c_str());
        }

        Assert::IsTrue (run.GetData().hasReadOnA && run.GetData().hasReadOnB, L"each drive's read");
        Assert::IsTrue (run.GetData().hasSpeedA && run.GetData().hasSpeedB, L"each drive's speed");

        Logger::WriteMessage (std::format ("outcome {}, {} disk check prompts\n", TextEncoding::WideToUtf8 (run.GetOutcomeText()), others).c_str());

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", CrossCheckSide::A, onA));
        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", CrossCheckSide::B, onB));

        Assert::AreEqual<int> (kDriveA, onA.reports[0].drive.drive);
        Assert::AreEqual<int> (kDriveB, onB.reports[0].drive.drive);
    }
};
