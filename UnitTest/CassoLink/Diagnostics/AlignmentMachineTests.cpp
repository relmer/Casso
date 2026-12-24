#include "Pch.h"

#include "AlignmentRunRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentMachineTests
//
//  The alignment test with a head a quarter step high, a quarter step low,
//  and centered, each canceled after three test tracks, and on a track without
//  its address fields. A whole run is in ScenarioTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AlignmentMachineTests), public AlignmentRunRig
{
public:

    TEST_METHOD (HeadHigh_IsOffCenter_TowardTheHigherTracks)
    {
        AlignmentResult  result;
        AlignFinding     centering;



        RunAlignment (kQuarterStep, result, kPartialReplies);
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



        RunAlignment (-kQuarterStep, result, kPartialReplies);
        centering = result.findings[(size_t) AlignFindingKind::Centering];

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::IsTrue (centering.isMeasured, L"measured");
        Assert::IsTrue (centering.quarterSteps < 0, L"toward the lower tracks");
        Assert::IsTrue (centering.level != AlignLevel::Green, L"off center");
    }


    TEST_METHOD (CenteredHead_IsCentered)
    {
        AlignmentResult  result;



        RunAlignment (0, result, kPartialReplies);

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::AreEqual (std::string ("Head is centered"), AlignmentTest::GetFindingText (result.findings[(size_t) AlignFindingKind::Centering]));
    }


    //  A disk with good tracks and then a track without its address fields,
    //  such as a disk the stepper test wrote or a protected disk. The test
    //  ends at that track with its reads, so the run is a disk that can't be
    //  used and not a drive without a disk.
    TEST_METHOD (TrackWithoutItsFields_EndsTheTest_AsAnUnusableDisk)
    {
        constexpr int      kBadTrack   = 16;
        constexpr int      kBadQuarter = kBadTrack * 4;
        constexpr double   kFlipHalf   = 0.5;
        constexpr size_t   kReplies    = 4;                    // tracks 0, 1, 2, and 16
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte         request[]   = { 1 };
        DriveFaultModel    faults;
        AlignmentRun       stored;
        AlignmentResult    result;
        CassoLinkStatus    status;
        CassoLinkStatus    resultsStatus;
        std::vector<Byte>  results;
        size_t             replies     = 0;



        faults.SetHalfTracks (true);
        faults.SetReadFault  (kBadQuarter - 2, kBadQuarter + 2, kFlipHalf);
        rig.machine.GetRefs().diskController->SetDriveFaults (0, faults);
        rig.stream->CloseAfter (rig.stream->GetCycles() + kRunCycles);

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kStepTestAlign, request, [&] (const CassoLinkPacket & packet)
        {
            replies += (packet.command == CassoLinkCodec::kStepTestAlignReading) ? 1 : 0;
        }, status));

        AssertSucceeded (rig.host->ReadDriveTestResults (results, resultsStatus));
        AssertSucceeded (AlignmentTest::DecodeResults (results, stored));
        AlignmentTest::Evaluate (stored, result);

        Assert::AreEqual<int> (0, status.error, L"not an error of the drive");
        Assert::AreEqual<int> (kStatusOk, results.at (1), L"the test status");
        Assert::AreEqual<size_t> (kReplies, replies, L"nothing after the bad track");
        Assert::IsTrue (stored.tracks[0].isTested, L"track 0 was read");
        Assert::IsFalse (result.isUsable, L"unusable");
        Assert::AreEqual (AlignmentTest::GetUnusableText(), AlignmentTest::GetSummaryText (result));
    }
};
