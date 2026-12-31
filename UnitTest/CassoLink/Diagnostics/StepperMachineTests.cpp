#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "../ProgramRig.h"
#include "../SteppedByteStream.h"
#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "FakeDiskCheck.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StepperMachineTests
//
//  The stepper test run in an emulated //c over the link through the real
//  host, after the disk check, on a blank disk: a healthy drive, a drive with a
//  short step, and a drive with backlash, the faults set on the emulated drive.
//  Each run tests a few tracks or positions and is limited in the //c's cycles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StepperMachineTests)
{
public:

    static constexpr uint64_t  kRunCycles     = 120'000'000;    // about two minutes of the //c's time
    static constexpr int       kShortStepAt   = 66;
    static constexpr Byte      kStatusOk      = 1;


    struct StageRun
    {
        CassoLinkStatus    status;
        DiskCheckOutcome   outcome   = DiskCheckOutcome::CheckFailed;
        size_t             replies   = 0;
        double             elapsedMs = 0.0;
    };


    //  Runs one stage of the stepper test on drive 1 through the disk check,
    //  confirming it, and decodes each CMDSTSTEPR into `ioRun`.
    static void  RunStage (ProgramRig & rig, Byte stage, Byte first, Byte last, StepperRun & ioRun, StageRun & outStage)
    {
        const Byte                request[] = { 1, stage, first, last };
        std::vector<std::string>  log;
        FakeDiskCheckPrompt       prompt (log);
        uint64_t                  start     = 0;
        HRESULT                   hr        = S_OK;
        HRESULT                   decoded   = S_OK;



        prompt.answer = true;
        rig.stream->CloseAfter (rig.stream->GetCycles() + kRunCycles);
        start = rig.stream->GetCycles();

        hr = rig.host->RunCheckedDriveTest (1, CassoLinkCodec::kStepTestStep, request, prompt, false, [&] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kStepTestStepReading)
            {
                outStage.replies++;
                decoded = SUCCEEDED (decoded) ? StepperTest::DecodeReply (packet.payload, ioRun) : decoded;
            }
        }, outStage.status, outStage.outcome);

        outStage.elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;

        Logger::WriteMessage (std::format ("stage {}: hr {:08X}, outcome {}, {} replies, {:.0f} ms of the //c's time, status error {}\n",
                                           (int) stage, (uint32_t) hr, (int) outStage.outcome, outStage.replies, outStage.elapsedMs, outStage.status.error).c_str());

        AssertSucceeded (hr);
        AssertSucceeded (decoded);
        Assert::IsTrue (outStage.outcome == DiskCheckOutcome::Go, L"the check goes ahead");
        Assert::AreEqual<int> (0, outStage.status.error, L"the Status");
    }


    //  The results area after a run, decoded, and its status.
    static void  ReadResults (ProgramRig & rig, StepperRun & outRun)
    {
        std::vector<Byte>  results;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->ReadDriveTestResults (results, status));
        AssertSucceeded (StepperTest::DecodeResults (results, outRun));

        Assert::AreEqual<int> (StepperTest::kTestId, results.at (0), L"the test id");
        Assert::AreEqual<int> (kStatusOk,            results.at (1), L"the test status");
    }


    static void  LogFindings (const std::vector<StepFinding> & findings)
    {
        for (const StepFinding & finding : findings)
        {
            Logger::WriteMessage (std::format ("finding: {}\n", StepperTest::GetFindingText (finding)).c_str());
        }
    }


    static void  LogPositions (const StepperRun & run)
    {
        for (const StepResult & result : run.positions)
        {
            std::string  line;



            if (!result.isTested)
            {
                continue;
            }

            line = std::format ("position {}:", result.position);

            for (const StepRead & read : result.fromAbove)
            {
                line += std::format (" {}/{}", read.goodFields, read.position);
            }

            line += " |";

            for (const StepRead & read : result.fromBelow)
            {
                line += std::format (" {}/{}", read.goodFields, read.position);
            }

            Logger::WriteMessage ((line + "\n").c_str());
        }
    }


    static bool  HasKind (const std::vector<StepFinding> & findings, StepFindingKind kind)
    {
        return std::any_of (findings.begin(), findings.end(), [kind] (const StepFinding & each) { return each.kind == kind; });
    }


    static void  SetFaults (ProgramRig & rig, const DriveFaultModel & faults)
    {
        Disk2Controller  * controller = rig.machine.GetRefs().diskController;



        Assert::IsNotNull (controller, L"the //c's disk controller");
        controller->SetDriveFaults (0, faults);
    }


    //  Runs stage 1 over the positions from first to last and returns its
    //  findings, checking that every reply arrived and matches the results
    //  area.
    static void  RunQuarters (ProgramRig & rig, int first, int last, std::vector<StepFinding> & outFindings)
    {
        StepperRun  live;
        StepperRun  stored;
        StageRun    stage;



        StepperTest::InitRun (live);

        RunStage (rig, StepperTest::kStageQuarters, (Byte) first, (Byte) last, live, stage);
        ReadResults (rig, stored);
        LogPositions (stored);

        Assert::AreEqual<size_t> ((size_t) (last - first + 1), stage.replies, L"a reply for each position");

        for (int position = first; position <= last; position++)
        {
            Assert::IsTrue (stored.positions[(size_t) position].isTested, L"each position is tested");
            Assert::AreEqual (stored.positions[(size_t) position].fromBelow[StepResult::kAt].goodFields, live.positions[(size_t) position].fromBelow[StepResult::kAt].goodFields, L"the reply matches the results");
        }

        StepperTest::FindFindings (stored, outFindings);
        LogFindings (outFindings);
    }


    TEST_METHOD (HealthyDrive_WholeTracksReadGood)
    {
        ProgramRig                rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        StepperRun                live;
        StepperRun                stored;
        StageRun                  stage;



        StepperTest::InitRun (live);

        RunStage (rig, StepperTest::kStageTracks, 15, 18, live, stage);
        ReadResults (rig, stored);

        Assert::AreEqual<size_t> (6, stage.replies, L"track 0 twice, and each track");
        Assert::IsTrue (StepperTest::IsGoodRead (stored.track0First, 0), L"track 0 at the start");
        Assert::IsTrue (StepperTest::IsGoodRead (stored.track0Last,  0), L"track 0 at the end");

        for (int track = 15; track <= 18; track++)
        {
            for (const StepRead & read : stored.tracks[(size_t) track].fromAbove)
            {
                Assert::IsTrue (StepperTest::IsGoodRead (read, track * StepperTest::kPositionsPerTrack), std::format (L"track {}", track).c_str());
            }
        }
    }


    TEST_METHOD (HealthyDrive_QuarterStepsHaveNoFindings)
    {
        ProgramRig                rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        std::vector<StepFinding>  findings;



        RunQuarters (rig, 65, 69, findings);

        Assert::IsTrue (findings.empty(), L"no findings");
    }


    TEST_METHOD (ShortStep_IsFound)
    {
        ProgramRig                rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel           faults;
        std::vector<StepFinding>  findings;



        faults.SetShortStep (kShortStepAt);
        SetFaults (rig, faults);

        RunQuarters (rig, kShortStepAt - 2, kShortStepAt + 2, findings);

        Assert::IsTrue (std::any_of (findings.begin(), findings.end(), [] (const StepFinding & each) { return each.kind == StepFindingKind::ShortStep && each.position == kShortStepAt; }), L"a short step at its position");
        Assert::IsFalse (HasKind (findings, StepFindingKind::Backlash), L"no backlash");
    }


    TEST_METHOD (Backlash_IsFound)
    {
        ProgramRig                rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        DriveFaultModel           faults;
        std::vector<StepFinding>  findings;



        faults.SetBacklash (true);
        SetFaults (rig, faults);

        RunQuarters (rig, 40, 44, findings);

        Assert::IsTrue  (HasKind (findings, StepFindingKind::Backlash),  L"backlash");
        Assert::IsTrue  (findings[0].miss == StepMiss::Undershoot,       L"slack stops the head short");
        Assert::IsFalse (HasKind (findings, StepFindingKind::ShortStep), L"no short step");
    }


    //  Stage 0 writes address fields whose track byte is 4 times the track,
    //  on track 0 and the tracks it tests. A format and verify with the
    //  neighbor check, run on tracks 0 and 1 next, steps to each track
    //  without reading them, so every sector passes.
    TEST_METHOD (Verify_AfterStageZero_PassesEverySector)
    {
        ProgramRig                rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte                request[] = { 1, 0, 1, 1, TrackVerifyTest::kNeighborCheckBit };
        std::vector<std::string>  log;
        FakeDiskCheckPrompt       prompt (log);
        StepperRun                live;
        StageRun                  stage;
        CassoLinkStatus           status;
        DiskCheckOutcome          outcome = DiskCheckOutcome::CheckFailed;
        HRESULT                   decoded = S_OK;
        int                       tracks  = 0;
        int                       failed  = 0;



        StepperTest::InitRun (live);
        RunStage (rig, StepperTest::kStageTracks, 1, 1, live, stage);

        prompt.answer = true;
        rig.stream->CloseAfter (rig.stream->GetCycles() + kRunCycles);

        AssertSucceeded (rig.host->RunCheckedDriveTest (1, CassoLinkCodec::kDriveTestVerify, request, prompt, false, [&] (const CassoLinkPacket & packet)
        {
            int                                                          track = 0;
            std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



            if (packet.command != CassoLinkCodec::kDriveTestTrack)
            {
                return;
            }

            decoded = SUCCEEDED (decoded) ? TrackVerifyTest::DecodeTrack (packet.payload, track, results) : decoded;
            tracks++;

            for (VerifyResult result : results)
            {
                failed += (result != VerifyResult::Pass) ? 1 : 0;
            }
        }, status, outcome));

        AssertSucceeded (decoded);
        Assert::IsTrue (outcome == DiskCheckOutcome::Go, L"the check goes ahead");
        Assert::AreEqual<int> (0, status.error, L"the Status");
        Assert::AreEqual<int> (2, tracks, L"each track is reported");
        Assert::AreEqual<int> (0, failed, L"every sector passes");
    }
};
