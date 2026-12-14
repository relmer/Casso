#include "Pch.h"

#include "EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestScenarioTests
//
//  The alignment test run in an emulated //c over the link through the real
//  host, on a formatted 16-sector disk, with the emulated drive reading
//  half tracks: a head a quarter step high, a quarter step low, and
//  centered. The test writes nothing, so each run checks that the disk's
//  sectors are the same afterward and the image has no writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AlignmentTestScenarioTests)
{
public:

    static constexpr uint64_t  kRunCycles   = 150'000'000;    // about two and a half minutes of the //c's time
    static constexpr Byte      kStatusOk    = 1;
    static constexpr int       kQuarterStep = 1;


    //  Runs the alignment test on drive 1 with the head `headOffset` quarter
    //  steps off center, and returns what it found.
    static void  RunAlignment (int headOffset, AlignmentResult & outResult)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        Disk2Controller  * controller = rig.machine.GetRefs().diskController;
        const Byte         request[]  = { 1 };
        DriveFaultModel    faults;
        AlignmentRun       live;
        AlignmentRun       stored;
        CassoLinkStatus    status;
        CassoLinkStatus    resultsStatus;
        std::vector<Byte>  results;
        std::vector<Byte>  before;
        size_t             replies    = 0;
        HRESULT            decoded    = S_OK;
        uint64_t           start      = 0;
        double             elapsedMs  = 0.0;



        Assert::IsNotNull (controller, L"the //c's disk controller");

        faults.SetHalfTracks (true);
        faults.SetHeadOffset (headOffset);
        controller->SetDriveFaults (0, faults);

        before = rig.Sectors();
        AlignmentTest::InitRun (live);
        rig.stream->CloseAfter (rig.stream->GetCycles() + kRunCycles);
        start = rig.stream->GetCycles();

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kStepTestAlign, request, [&] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kStepTestAlignReading)
            {
                replies++;
                decoded = SUCCEEDED (decoded) ? AlignmentTest::DecodeReply (packet.payload, live) : decoded;
            }
        }, status));

        elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;

        AssertSucceeded (decoded);
        AssertSucceeded (rig.host->ReadDriveTestResults (results, resultsStatus));
        AssertSucceeded (AlignmentTest::DecodeResults (results, stored));
        AlignmentTest::Evaluate (stored, outResult);

        Logger::WriteMessage (std::format ("head offset {}: {} replies, {:.0f} ms of the //c's time, estimate {:.2f} quarter steps, {}\n",
                                           headOffset, replies, elapsedMs, outResult.findings[(size_t) AlignFindingKind::Centering].quarterSteps, AlignmentTest::GetSummaryText (outResult)).c_str());

        Assert::AreEqual<int> (0, status.error, L"the Status");
        Assert::AreEqual<int> (AlignmentTest::kTestId, results.at (0), L"the test id");
        Assert::AreEqual<int> (kStatusOk,              results.at (1), L"the test status");
        Assert::AreEqual<size_t> (AlignmentTest::kTrackCount + 1, replies, L"a reply for each track and one for track 0 at the end");
        Assert::AreEqual (stored.track0Last.trackFields, live.track0Last.trackFields, L"the replies match the results");

        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the image has no writes");
        Assert::IsTrue (before == rig.Sectors(), L"the disk's sectors are the same");
    }


    TEST_METHOD (HeadHigh_IsOffCenter_TowardTheHigherTracks)
    {
        AlignmentResult  result;
        AlignFinding     centering;



        RunAlignment (kQuarterStep, result);
        centering = result.findings[(size_t) AlignFindingKind::Centering];

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::IsTrue (centering.isMeasured, L"measured");
        Assert::IsTrue (centering.quarterSteps > 0, L"toward the higher tracks");
        Assert::IsTrue (centering.level != AlignLevel::Green, L"off center");
    }


    TEST_METHOD (HeadLow_IsOffCenter_TowardTheLowerTracks)
    {
        AlignmentResult  result;
        AlignFinding     centering;



        RunAlignment (-kQuarterStep, result);
        centering = result.findings[(size_t) AlignFindingKind::Centering];

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::IsTrue (centering.isMeasured, L"measured");
        Assert::IsTrue (centering.quarterSteps < 0, L"toward the lower tracks");
        Assert::IsTrue (centering.level != AlignLevel::Green, L"off center");
    }


    TEST_METHOD (CenteredHead_IsCentered_AndAlignmentIsGood)
    {
        AlignmentResult  result;



        RunAlignment (0, result);

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::AreEqual (std::string ("Head is centered"), AlignmentTest::GetFindingText (result.findings[(size_t) AlignFindingKind::Centering]));
        Assert::IsTrue (AlignmentTest::GetWorstLevel (result) == AlignLevel::Green, L"every finding green");
    }
};
