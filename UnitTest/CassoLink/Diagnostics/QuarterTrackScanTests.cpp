#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScanTests
//
//  The strength of a position from its counts, the CMDDTSCANR payload, the 140
//  positions and the re-read of track 0 in the results area, the off-center
//  and track 0 findings, positions past the end of an early scan, and input that is
//  malformed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (QuarterTrackScanTests)
{
public:
    static constexpr float   kTolerance      = 0.001f;
    static constexpr Byte    kStatusComplete = 1;
    static constexpr Byte    kSlot6          = 6;
    static constexpr Byte    kDrive2         = 2;
    static constexpr Byte    kNoSync         = 1;
    static constexpr size_t  kData           = 8;


    //  A whole track of 16 sectors as the drive reads it.
    static void  SetStrong (std::vector<Byte> & area, int position)
    {
        SetPosition (area, position, 196, 16, 16, 0);
    }


    //  What a position with no data reads: nibbles from noise, and no sync.
    static void  SetNoise (std::vector<Byte> & area, int position)
    {
        SetPosition (area, position, 60, 0, 0, kNoSync);
    }


    static void  SetPosition (std::vector<Byte> & area, int position, Byte nibbles, Byte prologues, Byte fields, Byte flags)
    {
        size_t  at = kData + (size_t) position * 4;



        area[at + 0] = nibbles;
        area[at + 1] = prologues;
        area[at + 2] = fields;
        area[at + 3] = flags;
    }


    //  The area of a disk with data on whole tracks only, and noise between.
    static std::vector<Byte>  MakeWholeTrackArea (bool hasReread)
    {
        std::vector<Byte>  area (hasReread ? QuarterTrackScan::kResultsAreaFullSize : QuarterTrackScan::kResultsAreaSize, 0);



        area[0] = QuarterTrackScan::kTestId;
        area[1] = kStatusComplete;
        area[2] = kSlot6;
        area[3] = kDrive2;
        area[4] = 1;

        for (int position = 0; position < 140; position++)
        {
            if (position % 4 == 0)
            {
                SetStrong (area, position);
            }
            else
            {
                SetNoise (area, position);
            }
        }

        if (hasReread)
        {
            SetStrong (area, 140);
        }

        return area;
    }


    static std::vector<QuarterTrackFinding>  Find (const std::vector<Byte> & area)
    {
        std::vector<QuarterTrackSample>   samples;
        QuarterTrackSample                reread;
        std::vector<QuarterTrackFinding>  findings;



        Assert::AreEqual (S_OK, QuarterTrackScan::DecodeSamples (area, samples, reread));
        QuarterTrackScan::FindFindings (samples, reread, findings);

        return findings;
    }


    TEST_METHOD (Identity_IsTheScanOnTheDriveTestModuleThatNeverWrites)
    {
        QuarterTrackScan  scan;



        Assert::AreEqual<int> (3, scan.GetTestId());
        Assert::AreEqual<int> (6, scan.GetModuleId());
        Assert::IsFalse (scan.WritesToDisk());
        Assert::IsFalse (scan.GetDisplayName().empty());
    }


    TEST_METHOD (ComputeStrength_IsOneForAFullWholeTrackAndZeroForNothing)
    {
        Assert::AreEqual (1.0f, QuarterTrackScan::ComputeStrength (196, 16, 16, false), kTolerance);
        Assert::AreEqual (1.0f, QuarterTrackScan::ComputeStrength (192, 16, 16, false), kTolerance, L"192 units is a full revolution");
        Assert::AreEqual (0.0f, QuarterTrackScan::ComputeStrength (0,   0,  0,  false), kTolerance);
    }


    TEST_METHOD (ComputeStrength_WeighsTheNibblesProloguesAndGoodFields)
    {
        Assert::AreEqual (0.2f,  QuarterTrackScan::ComputeStrength (192, 0,  0,  false), kTolerance, L"nibbles alone");
        Assert::AreEqual (0.3f,  QuarterTrackScan::ComputeStrength (0,   16, 0,  false), kTolerance, L"prologues alone");
        Assert::AreEqual (0.5f,  QuarterTrackScan::ComputeStrength (0,   0,  16, false), kTolerance, L"good fields alone");
        Assert::AreEqual (0.75f, QuarterTrackScan::ComputeStrength (192, 16, 8,  false), kTolerance, L"half the good fields");
        Assert::AreEqual (0.1f,  QuarterTrackScan::ComputeStrength (96,  0,  0,  false), kTolerance, L"half the nibbles");
    }


    TEST_METHOD (ComputeStrength_CapsEachRatioAtOne)
    {
        Assert::AreEqual (1.0f, QuarterTrackScan::ComputeStrength (255, 255, 255, false), kTolerance);
        Assert::AreEqual (0.2f, QuarterTrackScan::ComputeStrength (255, 0,   0,   false), kTolerance);
    }


    TEST_METHOD (ComputeStrength_IsZeroWhenNoSyncWasFound)
    {
        Assert::AreEqual (0.0f, QuarterTrackScan::ComputeStrength (196, 16, 16, true), kTolerance);
    }


    TEST_METHOD (ComputeStrength_NoiseIsBelowTheDataStrength)
    {
        Assert::IsTrue (QuarterTrackScan::ComputeStrength (255, 1, 0, false) < QuarterTrackScan::kDataStrength, L"nibbles and a stray prologue are not data");
    }


    TEST_METHOD (DecodePositions_ReturnsTheFirstPositionAndEachGroupSample)
    {
        std::vector<Byte>                payload = { 8,  10, 1, 2, 0,  20, 3, 4, 1,  30, 5, 6, 0,  192, 16, 16, 0 };
        std::vector<QuarterTrackSample>  samples;
        int                              first   = -1;



        Assert::AreEqual (S_OK, QuarterTrackScan::DecodePositions (payload, first, samples));
        Assert::AreEqual (8, first);
        Assert::AreEqual<size_t> (4, samples.size());

        Assert::AreEqual (8, samples[0].position);
        Assert::AreEqual (10, samples[0].nibbleUnits);
        Assert::AreEqual (1, samples[0].prologues);
        Assert::AreEqual (2, samples[0].goodFields);
        Assert::IsFalse (samples[0].hasNoSync);

        Assert::AreEqual (9, samples[1].position);
        Assert::IsTrue (samples[1].hasNoSync);
        Assert::AreEqual (0.0f, samples[1].strength, kTolerance);

        Assert::AreEqual (11, samples[3].position);
        Assert::AreEqual (1.0f, samples[3].strength, kTolerance);
    }


    TEST_METHOD (DecodePositions_AcceptsTheReReadOfTrack0AsPosition140)
    {
        std::vector<Byte>                payload = { 140, 192, 16, 16, 0 };
        std::vector<QuarterTrackSample>  samples;
        int                              first   = -1;



        Assert::AreEqual (S_OK, QuarterTrackScan::DecodePositions (payload, first, samples));
        Assert::AreEqual (140, first);
        Assert::AreEqual<size_t> (1, samples.size());
        Assert::AreEqual (140, samples[0].position);
    }


    TEST_METHOD (DecodePositions_ReturnsInvalidDataForAnEmptyOrPartialOrOutOfRangeOrUndefinedFlags)
    {
        std::vector<Byte>                empty;
        std::vector<Byte>                firstOnly = { 0 };
        std::vector<Byte>                partial   = { 0, 1, 2, 3 };
        std::vector<Byte>                pastEnd   = { 140, 1, 2, 3, 0, 1, 2, 3, 0 };
        std::vector<Byte>                firstPast = { 141, 1, 2, 3, 0 };
        std::vector<Byte>                badFlags  = { 0, 1, 2, 3, 2 };
        std::vector<QuarterTrackSample>  samples;
        int                              first     = 99;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodePositions (empty, first, samples));
        Assert::AreEqual (0, first, L"the first position is cleared on failure");
        Assert::IsTrue (samples.empty(), L"the samples are cleared on failure");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodePositions (firstOnly, first, samples));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodePositions (partial,   first, samples));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodePositions (pastEnd,   first, samples));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodePositions (firstPast, first, samples));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodePositions (badFlags,  first, samples));
    }


    TEST_METHOD (DecodeSamples_ReturnsEveryPositionInOrder)
    {
        std::vector<Byte>                area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackSample>  samples;
        QuarterTrackSample               reread;



        Assert::AreEqual (S_OK, QuarterTrackScan::DecodeSamples (area, samples, reread));
        Assert::AreEqual<size_t> (140, samples.size());

        Assert::AreEqual (0,   samples[0].position);
        Assert::AreEqual (139, samples[139].position);
        Assert::AreEqual (1.0f, samples[68].strength, kTolerance, L"position 68 is track 17");
        Assert::IsTrue (samples[69].hasNoSync);
        Assert::AreEqual (0.0f, samples[69].strength, kTolerance);

        Assert::IsTrue (reread.isScanned);
        Assert::AreEqual (140, reread.position);
        Assert::AreEqual (1.0f, reread.strength, kTolerance);
    }


    TEST_METHOD (DecodeSamples_WithNoReReadLeavesItNotScanned)
    {
        std::vector<Byte>                area = MakeWholeTrackArea (false);
        std::vector<QuarterTrackSample>  samples;
        QuarterTrackSample               reread;



        Assert::AreEqual (S_OK, QuarterTrackScan::DecodeSamples (area, samples, reread));
        Assert::AreEqual<size_t> (140, samples.size());
        Assert::IsFalse (reread.isScanned);
        Assert::AreEqual (0.0f, reread.strength, kTolerance);
    }


    TEST_METHOD (DecodeSamples_MarksPositionsOfZeroBytesNotScanned)
    {
        std::vector<Byte>                area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackSample>  samples;
        QuarterTrackSample               reread;



        SetPosition (area, 100, 0, 0, 0, 0);

        Assert::AreEqual (S_OK, QuarterTrackScan::DecodeSamples (area, samples, reread));
        Assert::IsFalse (samples[100].isScanned);
        Assert::IsTrue  (samples[99].isScanned);
    }


    TEST_METHOD (DecodeSamples_ReturnsInvalidDataForAShortAreaAnotherTestAnUnknownStatusOrUndefinedFlags)
    {
        std::vector<Byte>                good       = MakeWholeTrackArea (true);
        std::vector<Byte>                tooShort   (QuarterTrackScan::kResultsAreaSize - 1, 0);
        std::vector<Byte>                otherTest  = good;
        std::vector<Byte>                badStatus  = good;
        std::vector<Byte>                badFlags   = good;
        std::vector<Byte>                badReread  = good;
        std::vector<QuarterTrackSample>  samples;
        QuarterTrackSample               reread;



        otherTest[0] = 2;
        badStatus[1] = 6;
        SetPosition (badFlags,  50,  1, 2, 3, 4);
        SetPosition (badReread, 140, 1, 2, 3, 4);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodeSamples (tooShort,  samples, reread));
        Assert::IsTrue (samples.empty(), L"the samples are cleared on failure");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodeSamples (otherTest, samples, reread));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodeSamples (badStatus, samples, reread));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodeSamples (badFlags,  samples, reread));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), QuarterTrackScan::DecodeSamples (badReread, samples, reread));
    }


    TEST_METHOD (FindFindings_WholeTracksOnly_HasNoFindings)
    {
        Assert::AreEqual<size_t> (0, Find (MakeWholeTrackArea (true)).size());
        Assert::AreEqual<size_t> (0, Find (MakeWholeTrackArea (false)).size());
    }


    TEST_METHOD (FindFindings_ATrackAtAQuarterStepFlagsThatTrack)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise  (area, 68);
        SetStrong (area, 69);

        findings = Find (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].kind == QuarterTrackFindingKind::OffCenterTrack);
        Assert::AreEqual (17, findings[0].track);
        Assert::AreEqual (1,  findings[0].offsetQuarters);
        Assert::AreEqual (0.0f, findings[0].expectedStrength, kTolerance);
        Assert::AreEqual (1.0f, findings[0].foundStrength,    kTolerance);
    }


    //  A blank track after one with data, as on a disk with data on its
    //  first tracks only: the reads a quarter and a half step past the track
    //  with data are that track's, and the blank track isn't off center.
    TEST_METHOD (FindFindings_ABlankTrackBesideOneWithData_HasNoFinding)
    {
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        for (int position = 16; position < 140; position++)
        {
            SetNoise (area, position);
        }

        SetStrong (area, 13);
        SetStrong (area, 14);

        Assert::AreEqual<size_t> (0, Find (area).size());
    }


    TEST_METHOD (FindFindings_ATrackAtAQuarterStepBelowReportsANegativeOffset)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise  (area, 68);
        SetStrong (area, 67);

        findings = Find (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::AreEqual (17, findings[0].track);
        Assert::AreEqual (-1, findings[0].offsetQuarters);
    }


    TEST_METHOD (FindFindings_ATrackAtAHalfStepIsFlaggedAndNotFromTheFarSide)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise  (area, 68);
        SetStrong (area, 70);

        findings = Find (area);

        Assert::AreEqual<size_t> (1, findings.size(), L"position 70 is two quarters from track 17 and two from track 18, whose whole-track position is strong");
        Assert::AreEqual (17, findings[0].track);
        Assert::AreEqual (2,  findings[0].offsetQuarters);
    }


    TEST_METHOD (FindFindings_ATieGoesToTheNearerPosition)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise  (area, 68);
        SetStrong (area, 66);
        SetStrong (area, 67);

        findings = Find (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::AreEqual (-1, findings[0].offsetQuarters);
    }


    TEST_METHOD (FindFindings_AWeakNeighborIsNotAFinding)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);



        SetNoise    (area, 68);
        SetPosition (area, 69, 196, 8, 4, 0);

        Assert::IsTrue (QuarterTrackScan::ComputeStrength (196, 8, 4, false) < QuarterTrackScan::kDataStrength);
        Assert::AreEqual<size_t> (0, Find (area).size(), L"a neighbor below the data strength is noise");
    }


    TEST_METHOD (FindFindings_ANeighborWithinTheMarginIsNotAFinding)
    {
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        SetPosition (area, 68, 196, 16, 12, 0);
        SetPosition (area, 69, 196, 16, 14, 0);

        Assert::AreEqual<size_t> (0, Find (area).size(), L"the whole track reads 0.875 and the neighbor 0.94");
    }


    TEST_METHOD (FindFindings_ANeighborPastTheMarginIsAFinding)
    {
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        SetPosition (area, 68, 196, 16, 4, 0);
        SetStrong   (area, 69);

        Assert::AreEqual<size_t> (1, Find (area).size());
    }


    TEST_METHOD (FindFindings_TheFirstAndLastTracksAreChecked)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (false);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise  (area, 0);
        SetStrong (area, 1);
        SetNoise  (area, 136);
        SetStrong (area, 138);

        findings = Find (area);

        Assert::AreEqual<size_t> (2, findings.size());
        Assert::AreEqual (0,  findings[0].track);
        Assert::AreEqual (1,  findings[0].offsetQuarters);
        Assert::AreEqual (34, findings[1].track);
        Assert::AreEqual (2,  findings[1].offsetQuarters);
    }


    TEST_METHOD (FindFindings_ATrackThatWasNotReachedIsNotFlagged)
    {
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        SetPosition (area, 68, 0, 0, 0, 0);
        SetStrong   (area, 67);

        Assert::AreEqual<size_t> (0, Find (area).size(), L"a canceled scan has zeros at later positions");
    }


    TEST_METHOD (FindFindings_TheReReadOfTrack0MatchingTheFirstIsNotAFinding)
    {
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        SetPosition (area, 140, 196, 16, 15, 0);

        Assert::AreEqual<size_t> (0, Find (area).size(), L"the strengths differ by under the delta");
    }


    TEST_METHOD (FindFindings_TheReReadOfTrack0DifferingFromTheFirstIsAFinding)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise (area, 140);

        findings = Find (area);

        Assert::AreEqual<size_t> (1, findings.size());
        Assert::IsTrue (findings[0].kind == QuarterTrackFindingKind::Track0Mismatch);
        Assert::AreEqual (0, findings[0].track);
        Assert::AreEqual (1.0f, findings[0].expectedStrength, kTolerance);
        Assert::AreEqual (0.0f, findings[0].foundStrength,    kTolerance);
    }


    TEST_METHOD (FindFindings_WithNoReReadThereIsNoTrack0Finding)
    {
        std::vector<Byte>  area = MakeWholeTrackArea (false);



        Assert::AreEqual<size_t> (0, Find (area).size());
    }


    TEST_METHOD (FindFindings_ListsTrackFindingsInOrderThenTheMismatch)
    {
        std::vector<Byte>                 area = MakeWholeTrackArea (true);
        std::vector<QuarterTrackFinding>  findings;



        SetNoise  (area, 140);
        SetNoise  (area, 100);
        SetStrong (area, 101);
        SetNoise  (area, 20);
        SetStrong (area, 19);

        findings = Find (area);

        Assert::AreEqual<size_t> (3, findings.size());
        Assert::AreEqual (5,  findings[0].track);
        Assert::AreEqual (25, findings[1].track);
        Assert::IsTrue (findings[2].kind == QuarterTrackFindingKind::Track0Mismatch);
    }


    TEST_METHOD (GetFindingText_DescribesEachKind)
    {
        QuarterTrackFinding  offCenter;
        QuarterTrackFinding  mismatch;



        offCenter.track          = 17;
        offCenter.offsetQuarters = 1;
        mismatch.kind            = QuarterTrackFindingKind::Track0Mismatch;

        Assert::AreEqual<std::string> ("Track 17 is centered at track 17.25", QuarterTrackScan::GetFindingText (offCenter));

        offCenter.offsetQuarters = -2;

        Assert::AreEqual<std::string> ("Track 17 is centered at track 16.50", QuarterTrackScan::GetFindingText (offCenter));
        Assert::IsFalse (QuarterTrackScan::GetFindingText (mismatch).empty());
    }


    TEST_METHOD (Decode_FillsTheReportAndCountsTheFindings)
    {
        QuarterTrackScan   scan;
        DiagnosticReport   report;
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        Assert::AreEqual (S_OK, scan.Decode (area, report));
        Assert::AreEqual<int> (3, report.testId);
        Assert::IsTrue (report.status == DiagnosticStatus::Complete);
        Assert::AreEqual<int> (6, report.drive.slot);
        Assert::AreEqual<int> (2, report.drive.drive);
        Assert::AreEqual<std::string> ("No findings", report.summary);
        Assert::IsTrue (report.results == area, L"the report has the whole results area");

        SetNoise  (area, 68);
        SetStrong (area, 69);

        Assert::AreEqual (S_OK, scan.Decode (area, report));
        Assert::AreEqual<std::string> ("1 finding", report.summary);

        SetNoise  (area, 140);

        Assert::AreEqual (S_OK, scan.Decode (area, report));
        Assert::AreEqual<std::string> ("2 findings", report.summary);
    }


    TEST_METHOD (Decode_ReturnsInvalidDataForAMalformedArea)
    {
        QuarterTrackScan   scan;
        DiagnosticReport   report;
        std::vector<Byte>  area = MakeWholeTrackArea (true);



        area[0] = 2;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), scan.Decode (area, report));
    }


    TEST_METHOD (Decode_AReportRoundTripsThroughItsText)
    {
        QuarterTrackScan   scan;
        DiagnosticReport   report;
        DiagnosticReport   loaded;
        std::string        text;



        Assert::AreEqual (S_OK, scan.Decode (MakeWholeTrackArea (true), report));

        report.timestamp = "2026-12-11T10:00:00Z";

        Assert::AreEqual (S_OK, report.ToText (text));
        Assert::AreEqual (S_OK, loaded.FromText (text));
        Assert::IsTrue (loaded.results == report.results);
    }
};
