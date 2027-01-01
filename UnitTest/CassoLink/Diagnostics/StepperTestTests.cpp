#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/StepperTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestTests
//
//  The stepper test's results area and CMDSTSTEPR payloads, and the findings
//  from them: a healthy drive, a short step, backlash, a position read in one
//  direction only, a missed step, an unreadable position, track 0 not found
//  again, and malformed input.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StepperTestTests)
{
public:
    static constexpr Byte  kStatusComplete = 1;
    static constexpr Byte  kSlot6          = 6;
    static constexpr Byte  kDrive1         = 1;
    static constexpr Byte  kFullFields     = 16;
    static constexpr Byte  kNoPosition     = 0xFF;


    static std::vector<Byte>  MakeArea()
    {
        std::vector<Byte>  area (StepperTest::kResultsAreaSize, StepperTest::kNotRead);



        area[0] = StepperTest::kTestId;
        area[1] = kStatusComplete;
        area[2] = kSlot6;
        area[3] = kDrive1;
        area[4] = 2;
        area[5] = 0;
        area[6] = 0;
        area[7] = 0;

        return area;
    }


    static void  SetRead (std::vector<Byte> & area, size_t at, Byte fields, Byte position)
    {
        area[at]     = fields;
        area[at + 1] = position;
    }


    //  Each read of the positions from first to last good, each finding its
    //  position.
    static void  SetHealthyPositions (std::vector<Byte> & area, int first, int last)
    {
        for (int position = first; position <= last; position++)
        {
            for (size_t read = 0; read < 6; read++)
            {
                SetRead (area, StepperTest::kOffsetPositions + (size_t) position * StepperTest::kPositionSize + read * StepperTest::kReadSize, kFullFields, (Byte) position);
            }
        }
    }


    //  A read of a position that found no fields, as at an erased one.
    static void  SetFailed (std::vector<Byte> & area, int position, size_t read)
    {
        SetRead (area, StepperTest::kOffsetPositions + (size_t) position * StepperTest::kPositionSize + read * StepperTest::kReadSize, 0, kNoPosition);
    }


    static std::vector<StepFinding>  FindIn (const std::vector<Byte> & area)
    {
        StepperRun                run;
        std::vector<StepFinding>  findings;



        AssertSucceeded (StepperTest::DecodeResults (area, run));
        StepperTest::FindFindings (run, findings);

        return findings;
    }


    static bool  HasFinding (const std::vector<StepFinding> & findings, StepFindingKind kind, int position)
    {
        return std::any_of (findings.begin(), findings.end(), [kind, position] (const StepFinding & each) { return each.kind == kind && each.position == position; });
    }


    TEST_METHOD (HealthyRun_HasNoFindings)
    {
        std::vector<Byte>  area = MakeArea();
        DiagnosticReport   report;



        SetHealthyPositions (area, 0, StepperTest::kPositionCount - 1);
        SetRead (area, StepperTest::kOffsetTrack0, kFullFields, 0);
        SetRead (area, StepperTest::kOffsetTrack0 + StepperTest::kReadSize, kFullFields, 0);

        Assert::IsTrue (FindIn (area).empty());

        AssertSucceeded (StepperTest().Decode (area, report));
        Assert::AreEqual<int> (StepperTest::kTestId, report.testId);
        Assert::AreEqual (std::string ("Every step lands correctly"), report.summary);
        Assert::IsTrue (report.status == DiagnosticStatus::Complete);
        Assert::AreEqual<int> (kSlot6,  report.drive.slot);
        Assert::AreEqual<int> (kDrive1, report.drive.drive);
    }


    TEST_METHOD (UntestedArea_HasNothingTested)
    {
        StepperRun  run;



        AssertSucceeded (StepperTest::DecodeResults (MakeArea(), run));

        Assert::IsFalse (StepperTest::HasTested (run));
        Assert::AreEqual (68, run.tracks[17].position);
        Assert::AreEqual (69, run.positions[69].position);
    }


    //  A side read failing from above and from below is a short step; the
    //  positions beside it, which fail one way, are direction-dependent.
    TEST_METHOD (SideFailingBothWays_IsAShortStep)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 60, 72);
        SetFailed (area, 66, 0);
        SetFailed (area, 66, 3);
        SetFailed (area, 66, 4);
        SetFailed (area, 65, 2);
        SetFailed (area, 67, 3);

        findings = FindIn (area);

        Assert::IsTrue (HasFinding (findings, StepFindingKind::ShortStep, 66));
        Assert::IsTrue (HasFinding (findings, StepFindingKind::DirectionDependent, 65));
        Assert::IsTrue (HasFinding (findings, StepFindingKind::DirectionDependent, 67));
        Assert::AreEqual<size_t> (3, findings.size());
        Assert::AreEqual (std::string ("Short step at track 16.5"), StepperTest::GetFindingText (findings[0]));
    }


    //  Every position failing above from above and below from below is one
    //  backlash finding, not a finding at each.
    TEST_METHOD (EveryPositionDirectionDependent_IsBacklash)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 10, 20);

        for (int position = 10; position <= 20; position++)
        {
            SetFailed (area, position, 2);
            SetFailed (area, position, 3);
        }

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].kind == StepFindingKind::Backlash);
        Assert::AreEqual (std::string ("The head undershoots: it stops short after changing direction"), StepperTest::GetFindingText (findings[0]));
    }


    //  The arm stopped a quarter step short from each direction: from below,
    //  the center and the side below it find nothing.
    TEST_METHOD (CenterFailingOneWay_IsAShortStep)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 60, 72);
        SetFailed (area, 66, 3);
        SetFailed (area, 66, 4);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (HasFinding (findings, StepFindingKind::ShortStep, 66));
        Assert::AreEqual (std::string ("The head undershoots track 16.5: it stops short after changing direction"), StepperTest::GetFindingText (findings[0]));
    }


    //  After it moves inward, the head reads a position from its outward side
    //  and not from its inward side.
    TEST_METHOD (InwardSideFailingAfterMovingInward_IsAnOvershoot)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 60, 72);
        SetFailed (area, 66, 5);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].miss == StepMiss::Overshoot);
        Assert::AreEqual (std::string ("The head overshoots track 16.5: it goes too far after changing direction"), StepperTest::GetFindingText (findings[0]));
    }


    //  As many positions missed each way have no miss in common.
    TEST_METHOD (Backlash_WithMixedMisses_HasTheDirectionsText)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 10, 19);

        for (int position = 10; position <= 19; position++)
        {
            SetFailed (area, position, (position % 2 == 0) ? 3 : 5);
        }

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::AreEqual (std::string ("The head stops in a different place moving inward than moving outward"), StepperTest::GetFindingText (findings[0]));
    }


    //  With half a track of slack the centers fail one way too, at
    //  every position.
    TEST_METHOD (EveryCenterFailingOneWay_IsBacklash)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 10, 20);

        for (int position = 10; position <= 20; position++)
        {
            SetFailed (area, position, 3);
            SetFailed (area, position, 4);
        }

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].kind == StepFindingKind::Backlash);
    }


    //  Fewer direction-dependent positions than the backlash share are a
    //  finding each.
    TEST_METHOD (FewDirectionDependent_AreEachAFinding)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 10, 19);
        SetFailed (area, 12, 2);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (HasFinding (findings, StepFindingKind::DirectionDependent, 12));
        Assert::AreEqual (std::string ("Track 3 reads differently after moving inward than after moving outward"), StepperTest::GetFindingText (findings[0]));
    }


    TEST_METHOD (CenterFindingAnotherPosition_IsAMissedStep)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 40, 44);
        SetRead (area, StepperTest::kOffsetPositions + 42 * StepperTest::kPositionSize + 4 * StepperTest::kReadSize, kFullFields, 43);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].kind == StepFindingKind::MissedStep);
        Assert::AreEqual (43, findings[0].foundPosition);
        Assert::AreEqual (std::string ("Track 10.5 reads as track 10.75"), StepperTest::GetFindingText (findings[0]));
    }


    TEST_METHOD (CenterFailingBothWays_IsUnreadable)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetHealthyPositions (area, 40, 44);
        SetFailed (area, 41, 1);
        SetFailed (area, 41, 4);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (HasFinding (findings, StepFindingKind::Unreadable, 41));
        Assert::AreEqual (std::string ("Track 10.25 can't be read"), StepperTest::GetFindingText (findings[0]));
    }


    //  Fewer than the minimum fields fails a read even at the right position.
    TEST_METHOD (TooFewFields_FailsTheRead)
    {
        StepRead  read;



        read.isMade     = true;
        read.position   = 8;
        read.goodFields = StepperTest::kMinGoodFields - 1;

        Assert::IsFalse (StepperTest::IsGoodRead (read, 8));

        read.goodFields = StepperTest::kMinGoodFields;

        Assert::IsTrue  (StepperTest::IsGoodRead (read, 8));
        Assert::IsFalse (StepperTest::IsGoodRead (read, 9));
    }


    TEST_METHOD (Track0NotFoundAgain_IsATrackZeroFault)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;



        SetRead (area, StepperTest::kOffsetTrack0, kFullFields, 0);
        SetRead (area, StepperTest::kOffsetTrack0 + StepperTest::kReadSize, kFullFields, 4);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].kind == StepFindingKind::TrackZero);
        Assert::AreEqual (std::string ("Track 0 wasn't found again at the end of the test"), StepperTest::GetFindingText (findings[0]));
    }


    //  Stage 0 judges each track at its center; a track whose center finds
    //  another track's fields is a missed step.
    TEST_METHOD (Stage0_TrackReadingAnotherTrack_IsAMissedStep)
    {
        std::vector<Byte>          area     = MakeArea();
        std::vector<StepFinding>   findings;
        size_t                     at       = StepperTest::kOffsetTracks + 5 * StepperTest::kTrackSize;



        SetRead (area, at,                               kFullFields, 20);
        SetRead (area, at + StepperTest::kReadSize,      kFullFields, 24);
        SetRead (area, at + 2 * StepperTest::kReadSize,  kFullFields, 20);

        findings = FindIn (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (HasFinding (findings, StepFindingKind::MissedStep, 20));
        Assert::AreEqual (std::string ("Track 5 reads as track 6"), StepperTest::GetFindingText (findings[0]));
    }


    TEST_METHOD (Replies_FillTheRun)
    {
        StepperRun               run;
        const std::vector<Byte>  first    = { StepperTest::kTrack0First, kFullFields, 0 };
        const std::vector<Byte>  track    = { 3, kFullFields, 12, kFullFields, 12, 0, kNoPosition };
        std::vector<Byte>        position = { 50, kFullFields, 50, kFullFields, 50, kFullFields, 50, kFullFields, 50, kFullFields, 50, kFullFields, 50 };



        StepperTest::InitRun (run);

        AssertSucceeded (StepperTest::DecodeReply (first,    run));
        AssertSucceeded (StepperTest::DecodeReply (track,    run));
        AssertSucceeded (StepperTest::DecodeReply (position, run));

        Assert::IsTrue  (run.track0First.isMade);
        Assert::IsFalse (run.track0Last.isMade);
        Assert::IsTrue  (run.tracks[3].isTested);
        Assert::AreEqual (StepRead::kNoPosition, run.tracks[3].fromAbove[StepResult::kAbove].position);
        Assert::IsTrue  (run.positions[50].isTested);
        Assert::AreEqual (50, run.positions[50].fromBelow[StepResult::kAt].position);

        position[0] = (Byte) StepperTest::kPositionCount;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), StepperTest::DecodeReply (position, run));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), StepperTest::DecodeReply (std::vector<Byte> { 1, 2 }, run));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), StepperTest::DecodeReply (std::vector<Byte> { 3, kFullFields, 0 }, run));
    }


    TEST_METHOD (ShortArea_IsInvalid)
    {
        StepperRun  run;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), StepperTest::DecodeResults (std::vector<Byte> (StepperTest::kResultsAreaSize - 1, 0), run));
    }
};
