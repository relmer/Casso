#pragma once

#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "../ProgramRig.h"
#include "../SteppedByteStream.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentRunRig
//
//  A run of the alignment test in an emulated //c over the link through the
//  real host, on a formatted 16-sector disk, with the emulated drive reading
//  half tracks. The test writes nothing, so each run checks that the disk's
//  sectors are the same afterward and the image has no writes.
//
////////////////////////////////////////////////////////////////////////////////

struct AlignmentRunRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;


    static constexpr uint64_t  kRunCycles   = 150'000'000;    // about two and a half minutes of the //c's time
    static constexpr Byte      kStatusOk    = 1;
    static constexpr int       kQuarterStep = 1;


    static constexpr size_t  kPartialReplies = 3;               // tracks 0, 1, and 2


    //  Runs the alignment test on drive 1 with the head `headOffset` quarter
    //  steps off center, and returns what it found. With `replyLimit` set, the
    //  run is canceled after that many track replies, and the result is from
    //  the replies.
    static void  RunAlignment (int headOffset, AlignmentResult & outResult, size_t replyLimit = 0)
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
        HRESULT            hr         = S_OK;
        bool               isWhole    = replyLimit == 0;
        double             elapsedMs  = 0.0;



        Assert::IsNotNull (controller, L"the //c's disk controller");

        faults.SetHalfTracks (true);
        faults.SetHeadOffset (headOffset);
        controller->SetDriveFaults (0, faults);

        before = rig.Sectors();
        AlignmentTest::InitRun (live);
        rig.stream->CloseAfter (rig.stream->GetCycles() + kRunCycles);
        start = rig.stream->GetCycles();

        hr = rig.host->RunDriveTest (CassoLinkCodec::kStepTestAlign, request, [&] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kStepTestAlignReading)
            {
                replies++;
                decoded = SUCCEEDED (decoded) ? AlignmentTest::DecodeReply (packet.payload, live) : decoded;

                if (replies == replyLimit)
                {
                    AssertSucceeded (rig.host->Cancel());
                }
            }
        }, status);

        elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;

        AssertSucceeded (decoded);
        Assert::IsTrue (SUCCEEDED (hr) || (!isWhole && hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED)), L"the test ends with a Status");

        if (isWhole)
        {
            AssertSucceeded (rig.host->ReadDriveTestResults (results, resultsStatus));
            AssertSucceeded (AlignmentTest::DecodeResults (results, stored));
            AlignmentTest::Evaluate (stored, outResult);

            Assert::AreEqual<int> (0, status.error, L"the Status");
            Assert::AreEqual<int> (AlignmentTest::kTestId, results.at (0), L"the test id");
            Assert::AreEqual<int> (kStatusOk,              results.at (1), L"the test status");
            Assert::AreEqual<size_t> (AlignmentTest::kTrackCount + 1, replies, L"a reply for each track and one for track 0 at the end");
            Assert::AreEqual (stored.track0Last.trackFields, live.track0Last.trackFields, L"the replies match the results");
        }
        else
        {
            AlignmentTest::Evaluate (live, outResult);

            Assert::IsTrue (replies >= replyLimit, L"the replies before the cancel");
        }

        Logger::WriteMessage (std::format ("head offset {}: {} replies, {:.0f} ms of the //c's time, estimate {:.2f} quarter steps, {}\n",
                                           headOffset, replies, elapsedMs, outResult.findings[(size_t) AlignFindingKind::Centering].quarterSteps, AlignmentTest::GetSummaryText (outResult)).c_str());

        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the image has no writes");
        Assert::IsTrue (before == rig.Sectors(), L"the disk's sectors are the same");
    }
};
