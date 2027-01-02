#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTestTests
//
//  The surface test's verdict from the results of each pattern, what the drive
//  watch finds, the saved results, and the text.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SurfaceTestTests)
{
public:
    static constexpr int     kPasses   = 2;
    static constexpr size_t  kPatterns = 5;
    static constexpr double  kGoodRpm  = 300.0;


    static SurfaceInput  MakeInput()
    {
        SurfaceInput  input;



        input.passes          = kPasses;
        input.isFinished      = true;
        input.isDriveVerified = true;
        input.lastGoodRpm     = kGoodRpm;
        input.startRpm        = kGoodRpm;
        input.endRpm          = kGoodRpm;

        input.patterns.assign (kPatterns, std::vector<SurfaceInput::PassResults> ((size_t) kPasses, SurfaceInput::PassResults ((size_t) TrackVerifyTest::kSectorCount, VerifyResult::Pass)));

        return input;
    }


    //  A failure of a sector in one pattern's pass, from 0.
    static void  Fail (SurfaceInput & input, size_t pattern, size_t pass, int track, int sector)
    {
        input.patterns[pattern][pass][(size_t) (track * TrackVerifyTest::kSectorsPerTrack + sector)] = VerifyResult::BadDataChecksum;
    }


    TEST_METHOD (Evaluate_NoFailures_IsGood)
    {
        SurfaceData  data = SurfaceTest::Evaluate (MakeInput());



        Assert::IsTrue (data.verdict == SurfaceVerdict::Good);
        Assert::AreEqual<std::wstring> (L"This disk is good", SurfaceTest::GetHeading (data));
        Assert::IsTrue (SurfaceTest::GetRows (data).empty());
        Assert::IsTrue (SurfaceTest::GetNextText (data, L"").empty());
    }


    //  The spot is in another sector for each format. The last layout's
    //  sectors are the ones listed.
    TEST_METHOD (Evaluate_ARepeatedTrack_IsABadSpot_WithTheLastLayoutsSectors)
    {
        SurfaceInput  input = MakeInput();
        SurfaceData   data;



        Fail (input, 0, 0, 17, 3);
        Fail (input, 1, 1, 17, 9);
        Fail (input, 4, 1, 17, 5);
        Fail (input, 4, 1, 17, 6);

        data = SurfaceTest::Evaluate (input);

        Assert::IsTrue (data.verdict == SurfaceVerdict::BadSpots);
        Assert::AreEqual (1, data.GetSpotTracks());
        Assert::AreEqual<int> ((1 << 5) | (1 << 6), data.spots[17]);
        Assert::AreEqual<std::wstring> (L"This disk has 2 bad sectors", SurfaceTest::GetHeading (data));
        Assert::AreEqual<size_t> (1, SurfaceTest::GetRows (data).size());
        Assert::AreEqual<std::wstring> (L"Track 17", SurfaceTest::GetRows (data)[0].name);
        Assert::IsTrue (SurfaceTest::GetRows (data)[0].value.starts_with (L"Sectors 5"));
    }


    TEST_METHOD (Evaluate_BothHalvesOfOnePattern_AreTwoLayouts)
    {
        SurfaceInput  input = MakeInput();



        Fail (input, 2, 0, 4, 1);
        Fail (input, 2, 1, 4, 1);

        Assert::IsTrue (SurfaceTest::Evaluate (input).verdict == SurfaceVerdict::BadSpots);
    }


    TEST_METHOD (Evaluate_AFailureThatDoesNotRepeat_IsUnclear_AndRequestsTheReferenceDisk)
    {
        SurfaceInput  input = MakeInput();
        SurfaceData   data;



        Fail (input, 2, 0, 4, 1);

        data = SurfaceTest::Evaluate (input);

        Assert::IsTrue (data.verdict == SurfaceVerdict::Unclear);
        Assert::AreEqual (1, data.onceTracks);
        Assert::IsTrue (SurfaceTest::GetRows (data).empty());
        Assert::AreEqual<std::wstring> (L"Next, run the read/write test on your reference disk, \"Ref\".", SurfaceTest::GetNextText (data, L"Ref"));
        Assert::AreEqual<std::wstring> (L"Next, run the read/write test on a disk you know is good.",         SurfaceTest::GetNextText (data, L""));
    }


    TEST_METHOD (Evaluate_ManyRepeatedTracks_FailsAcross)
    {
        SurfaceInput  input = MakeInput();



        for (int track = 0; track < SurfaceTest::kAcrossTracks; track++)
        {
            Fail (input, 0, 0, track, 0);
            Fail (input, 1, 0, track, 0);
        }

        Assert::IsTrue (SurfaceTest::Evaluate (input).verdict == SurfaceVerdict::FailsAcross);

        Fail (input, 0, 0, SurfaceTest::kAcrossTracks, 0);
        input.patterns[0][0][0] = VerifyResult::Pass;

        Assert::IsTrue (SurfaceTest::Evaluate (input).verdict == SurfaceVerdict::BadSpots, L"one track fewer repeats");
    }


    //  The drive's fault comes before the disk's errors.
    TEST_METHOD (Evaluate_ASpeedChangeOverOnePercent_IsADriveFault)
    {
        struct Case
        {
            double  lastGood;
            double  start;
            double  end;
            bool    isFault;
        };

        const Case  cases[] =
        {
            { 300.0, 302.9, 300.0, false },
            { 300.0, 303.1, 303.1, true  },
            { 300.0, 300.0, 296.9, true  },
            {   0.0, 295.0, 295.0, false },
            {   0.0, 299.0, 303.0, true  },
        };



        for (const Case & each : cases)
        {
            SurfaceInput  input = MakeInput();



            input.lastGoodRpm = each.lastGood;
            input.startRpm    = each.start;
            input.endRpm      = each.end;

            Fail (input, 0, 0, 3, 3);
            Fail (input, 1, 0, 3, 3);

            Assert::IsTrue (SurfaceTest::Evaluate (input).verdict == (each.isFault ? SurfaceVerdict::DriveFault : SurfaceVerdict::BadSpots),
                            std::format (L"{} {} {}", each.lastGood, each.start, each.end).c_str());
        }
    }


    TEST_METHOD (Evaluate_AnotherTracksAddressField_IsADriveFault)
    {
        SurfaceInput  input = MakeInput();
        SurfaceData   data;



        input.otherTracks = (1ull << 4) | (1ull << 34);

        data = SurfaceTest::Evaluate (input);

        Assert::IsTrue (data.verdict == SurfaceVerdict::DriveFault);
        Assert::AreEqual (2, data.otherTracks);
        Assert::AreEqual<std::wstring> (L"The head was over the wrong track on 2 tracks.", SurfaceTest::GetDetail (data));
    }


    TEST_METHOD (Evaluate_AStoppedTest_HasNoVerdict_ExceptADriveFault)
    {
        SurfaceInput  input = MakeInput();



        input.isFinished = false;
        input.endRpm     = 0.0;

        Assert::IsTrue (SurfaceTest::Evaluate (input).verdict == SurfaceVerdict::NotFinished);

        input.isSpeedOutside = true;

        Assert::IsTrue (SurfaceTest::Evaluate (input).verdict == SurfaceVerdict::DriveFault);
    }


    TEST_METHOD (Encode_ThenDecode_HasTheSameResult)
    {
        SurfaceInput       input = MakeInput();
        SurfaceData        data;
        SurfaceData        decoded;
        std::vector<Byte>  results;



        Fail (input, 0, 0, 34, 15);
        Fail (input, 1, 0, 34, 15);
        Fail (input, 1, 0, 2,  0);
        input.startRpm = 299.25;

        data = SurfaceTest::Evaluate (input);
        SurfaceTest::Encode (data, results);

        AssertSucceeded (SurfaceTest::Decode (results, decoded));

        Assert::IsTrue (decoded.verdict == data.verdict);
        Assert::IsTrue (decoded.spots == data.spots);
        Assert::IsTrue (decoded.isDriveVerified);
        Assert::AreEqual (1, decoded.onceTracks);
        Assert::AreEqual (299.25, decoded.startRpm, 0.001);

        results.pop_back();
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), SurfaceTest::Decode (results, decoded), L"a short result");
    }


    TEST_METHOD (IsDiskFault_NeedsAVerifiedDrive)
    {
        SurfaceInput      input = MakeInput();
        DiagnosticRun     run;
        DiagnosticReport  report;



        Fail (input, 0, 0, 3, 3);
        Fail (input, 1, 0, 3, 3);

        report.testId = SurfaceTest::kTestId;
        run.reports.push_back (report);

        for (bool isVerified : { true, false })
        {
            input.isDriveVerified = isVerified;
            SurfaceTest::Encode (SurfaceTest::Evaluate (input), run.reports[0].results);

            Assert::AreEqual (isVerified, SurfaceTest::IsDiskFault (run));
            Assert::IsFalse (SurfaceTest::IsDriveFault (run));
        }

        Assert::IsFalse (SurfaceTest::IsDiskFault (DiagnosticRun()), L"a run with no surface test");
    }
};
