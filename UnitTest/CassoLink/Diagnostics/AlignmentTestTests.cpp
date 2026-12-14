#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestTests
//
//  The alignment test's results area and CMDSTALIGNR payloads, the
//  centering estimate, the three findings and their levels, and a disk that
//  can't be used. The runs come from a model of a head at an offset, where
//  the share of each of two tracks is linear in the head's distance from it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AlignmentTestTests)
{
public:
    static constexpr Byte    kStatusComplete = 1;
    static constexpr Byte    kSlot6          = 6;
    static constexpr Byte    kDrive1         = 1;
    static constexpr int     kFullFields     = 64;
    static constexpr double  kTolerance      = 0.01;


    //  A read at `head` quarter steps from the track's center: every field
    //  from the track within a quarter step, and beyond it, the share of the
    //  nearer neighbor rising linearly to all of it a whole track away.
    static AlignRead  MakeRead (double head)
    {
        AlignRead  read;
        double     distance = std::fabs (head);
        double     share    = std::clamp (distance / AlignmentTest::kPositionsPerTrack, 0.0, 1.0);
        int        away     = (int) std::lround (share * kFullFields);



        read.isMade      = true;
        read.prologues   = kFullFields;
        read.trackFields = kFullFields - away;

        (head > 0 ? read.higherFields : read.lowerFields) = away;

        return read;
    }


    //  A run of a drive whose head sits `fromBelow` quarter steps off center
    //  when it comes up to a position, and `fromAbove` when it comes down.
    //  Track 0 has no reads below it.
    static void  MakeRun (double fromBelow, double fromAbove, AlignmentRun & outRun)
    {
        AlignmentTest::InitRun (outRun);

        for (AlignTrack & track : outRun.tracks)
        {
            track.isTested = true;

            for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
            {
                int  position = (int) offset - AlignmentTest::kHalfway;



                if (track.track == 0 && position < 0)
                {
                    continue;
                }

                track.fromBelow[offset] = MakeRead (position + fromBelow);
                track.fromAbove[offset] = MakeRead (position + fromAbove);
            }
        }

        outRun.track0Last = MakeRead (0.0);
    }


    static void  Evaluate (double fromBelow, double fromAbove, AlignmentResult & outResult)
    {
        AlignmentRun  run;



        MakeRun (fromBelow, fromAbove, run);
        AlignmentTest::Evaluate (run, outResult);
    }


    static const AlignFinding &  GetFinding (const AlignmentResult & result, AlignFindingKind kind)
    {
        return result.findings[(size_t) kind];
    }


    TEST_METHOD (CenteredHead_IsCentered_AndEveryFindingIsGreen)
    {
        AlignmentResult  result;



        Evaluate (0.0, 0.0, result);

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::AreEqual (0.0, GetFinding (result, AlignFindingKind::Centering).quarterSteps, kTolerance, L"the estimate");
        Assert::IsTrue (AlignmentTest::GetWorstLevel (result) == AlignLevel::Green, L"all green");
        Assert::AreEqual (std::string ("Head is centered"), AlignmentTest::GetFindingText (GetFinding (result, AlignFindingKind::Centering)));
        Assert::AreEqual (std::string ("Alignment is good"), AlignmentTest::GetSummaryText (result));
    }


    TEST_METHOD (HeadAQuarterStepHigh_EstimatesAQuarterStep_TowardTheHigherTracks)
    {
        AlignmentResult  result;
        AlignFinding     centering;



        Evaluate (1.0, 1.0, result);

        centering = GetFinding (result, AlignFindingKind::Centering);

        Assert::AreEqual (1.0, centering.quarterSteps, kTolerance, L"the estimate");
        Assert::IsTrue (centering.level == AlignLevel::Red, L"red");
        Assert::AreEqual (std::string ("Head is off center by about 0.25 of a track, toward the higher tracks"), AlignmentTest::GetFindingText (centering));
    }


    TEST_METHOD (HeadSlightlyLow_IsYellow_TowardTheLowerTracks)
    {
        AlignmentResult  result;
        AlignFinding     centering;



        Evaluate (-0.6, -0.6, result);

        centering = GetFinding (result, AlignFindingKind::Centering);

        Assert::AreEqual (-0.6, centering.quarterSteps, 0.05, L"the estimate");
        Assert::IsTrue (centering.level == AlignLevel::Yellow, L"yellow");
        Assert::IsTrue (AlignmentTest::GetFindingText (centering).ends_with ("toward the lower tracks"), L"the direction");
    }


    TEST_METHOD (HeadLandingDifferentlyEachWay_IsARepeatabilityFinding)
    {
        AlignmentResult  result;
        AlignFinding     repeat;



        Evaluate (0.8, 0.0, result);

        repeat = GetFinding (result, AlignFindingKind::Repeatability);

        Assert::AreEqual (0.8, repeat.quarterSteps, 0.05, L"the difference");
        Assert::IsTrue (repeat.level == AlignLevel::Yellow, L"yellow");
        Assert::IsTrue (GetFinding (result, AlignFindingKind::Centering).level == AlignLevel::Green, L"centered on average");
    }


    TEST_METHOD (TrackZero_NotReadAtTheEnd_IsRed_AndWeak_IsYellow)
    {
        AlignmentRun     run;
        AlignmentResult  result;



        MakeRun (0.0, 0.0, run);
        run.track0Last = AlignRead {};
        AlignmentTest::Evaluate (run, result);
        Assert::IsTrue (GetFinding (result, AlignFindingKind::TrackZero).level == AlignLevel::Red, L"not read");

        run.track0Last.isMade      = true;
        run.track0Last.prologues   = kFullFields;
        run.track0Last.trackFields = kFullFields / 2;
        AlignmentTest::Evaluate (run, result);
        Assert::IsTrue (GetFinding (result, AlignFindingKind::TrackZero).level == AlignLevel::Yellow, L"weak");
    }


    TEST_METHOD (TrackWithoutItsFields_IsAnUnusableDisk)
    {
        AlignmentRun     run;
        AlignmentResult  result;



        MakeRun (0.0, 0.0, run);
        run.tracks[3].fromBelow[AlignmentTest::kAtTrack].trackFields = AlignmentTest::kMinUsableFields - 1;
        AlignmentTest::Evaluate (run, result);

        Assert::IsFalse (result.isUsable, L"unusable");
        Assert::IsTrue (AlignmentTest::GetWorstLevel (result) == AlignLevel::Red, L"red");
        Assert::AreEqual (AlignmentTest::GetUnusableText(), AlignmentTest::GetSummaryText (result));
    }


    TEST_METHOD (HalfwayReadsWithoutFields_CantMeasureCentering)
    {
        AlignmentRun     run;
        AlignmentResult  result;



        MakeRun (0.0, 0.0, run);

        for (AlignTrack & track : run.tracks)
        {
            for (size_t at : { AlignmentTest::kBelowHalfway, AlignmentTest::kAboveHalfway })
            {
                track.fromBelow[at].lowerFields  = 0;
                track.fromBelow[at].trackFields  = 0;
                track.fromBelow[at].higherFields = 0;
                track.fromAbove[at]              = track.fromBelow[at];
            }
        }

        AlignmentTest::Evaluate (run, result);

        Assert::IsFalse (GetFinding (result, AlignFindingKind::Centering).isMeasured, L"not measured");
        Assert::IsTrue (GetFinding (result, AlignFindingKind::Centering).level == AlignLevel::Yellow, L"yellow");
    }


    TEST_METHOD (Results_RoundTrip_AndDecodeIntoAReport)
    {
        AlignmentRun       run;
        AlignmentRun       decoded;
        std::vector<Byte>  area;
        DiagnosticReport   report;
        AlignmentTest      test;



        MakeRun (1.0, 1.0, run);
        AlignmentTest::BuildResults (run, kStatusComplete, kSlot6, kDrive1, area);
        AssertSucceeded (AlignmentTest::DecodeResults (area, decoded));

        Assert::IsFalse (decoded.tracks[0].fromBelow[0].isMade, L"no read below track 0");

        for (size_t index = 0; index < AlignmentTest::kTrackCount; index++)
        {
            for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
            {
                Assert::AreEqual (run.tracks[index].fromAbove[offset].higherFields, decoded.tracks[index].fromAbove[offset].higherFields);
                Assert::AreEqual (run.tracks[index].fromBelow[offset].lowerFields,  decoded.tracks[index].fromBelow[offset].lowerFields);
            }
        }

        AssertSucceeded (test.Decode (area, report));
        Assert::IsTrue (report.status == DiagnosticStatus::Complete, L"the status");
        Assert::IsTrue (report.summary.starts_with ("Head is off center"), L"the summary");
    }


    TEST_METHOD (Reply_OfATrackAndOfTheEnd_IsDecoded_AndOthersAreRejected)
    {
        AlignmentRun       run;
        std::vector<Byte>  track (1 + AlignmentTest::kTrackSize, 0);
        std::vector<Byte>  end   (1 + AlignmentTest::kReadSize, 0);
        std::vector<Byte>  wrong (1 + AlignmentTest::kTrackSize, 0);



        AlignmentTest::InitRun (run);

        track[0]                                    = 17;
        track[1 + 2 * AlignmentTest::kReadSize + 1] = 40;
        AssertSucceeded (AlignmentTest::DecodeReply (track, run));
        Assert::AreEqual (40, run.tracks[4].fromBelow[AlignmentTest::kAtTrack].trackFields, L"track 17's read at the track");

        end[0] = AlignmentTest::kEndTrack;
        end[2] = 50;
        end[5] = 60;
        AssertSucceeded (AlignmentTest::DecodeReply (end, run));
        Assert::AreEqual (50, run.track0Last.trackFields, L"track 0 at the end");

        wrong[0] = 5;
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), AlignmentTest::DecodeReply (wrong, run), L"not a test track");
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), AlignmentTest::DecodeReply (std::span<const Byte> (end).first (3), run), L"a short payload");
    }
};
