#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTestTests
//
//  The CMDDTTRACK payload, the 35 by 16 results and failure counts of the
//  results area, the totals, the cap of 255, sectors not yet tested, and
//  input that is malformed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackVerifyTestTests)
{
public:
    static constexpr Byte  kNotTested      = 0xFF;
    static constexpr Byte  kStatusComplete = 1;
    static constexpr Byte  kSlot6          = 6;
    static constexpr Byte  kDrive2         = 2;
    static constexpr Byte  kPatternRandom  = 3;
    static constexpr Byte  kNeighborBit    = 0x80;
    static constexpr int   kResultsOffset  = 8;
    static constexpr int   kCountsOffset   = 8 + 560;


    static std::vector<Byte>  MakeArea (Byte fill)
    {
        std::vector<Byte>  area (TrackVerifyTest::kResultsAreaSize, 0);



        area[0] = TrackVerifyTest::kTestId;
        area[1] = kStatusComplete;
        area[2] = kSlot6;
        area[3] = kDrive2;
        area[4] = 1;

        std::fill (area.begin() + kResultsOffset, area.begin() + kCountsOffset, fill);

        return area;
    }


    static void  SetSector (std::vector<Byte> & area, int track, int sector, Byte result, Byte failures)
    {
        area[(size_t) (kResultsOffset + track * 16 + sector)] = result;
        area[(size_t) (kCountsOffset  + track * 16 + sector)] = failures;
    }


    static std::vector<Byte>  MakeTrackPayload (Byte track, Byte fill)
    {
        std::vector<Byte>  payload (TrackVerifyTest::kTrackPayloadSize, fill);



        payload[0] = track;

        return payload;
    }


    TEST_METHOD (Identity_IsTheVerifyTestOnTheDriveTestModule)
    {
        TrackVerifyTest  test;



        Assert::AreEqual<int> (2, test.GetTestId());
        Assert::AreEqual<int> (6, test.GetModuleId());
        Assert::IsTrue (test.WritesToDisk());
        Assert::IsFalse (test.GetDisplayName().empty());
    }


    TEST_METHOD (DecodeTrack_ReturnsTheTrackAndEachSectorsResult)
    {
        std::vector<Byte>                                payload = MakeTrackPayload (12, 0);
        int                                              track   = -1;
        std::array<VerifyResult, 16>                     results;



        for (size_t at = 0; at <= TrackVerifyTest::kMaxResult; at++)
        {
            payload[1 + at] = (Byte) at;
        }

        payload[16] = kNotTested;
        payload[17] = 3;

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeTrack (payload, track, results));
        Assert::AreEqual (12, track);
        Assert::IsTrue (results[0]  == VerifyResult::Pass);
        Assert::IsTrue (results[1]  == VerifyResult::Missing);
        Assert::IsTrue (results[2]  == VerifyResult::BadAddressChecksum);
        Assert::IsTrue (results[3]  == VerifyResult::BadDataChecksum);
        Assert::IsTrue (results[4]  == VerifyResult::DataMismatch);
        Assert::IsTrue (results[5]  == VerifyResult::NeighborDamage);
        Assert::IsTrue (results[6]  == VerifyResult::NoDataField);
        Assert::IsTrue (results[7]  == VerifyResult::NeighborMisread);
        Assert::IsTrue (results[8]  == VerifyResult::Pass);
        Assert::IsTrue (results[15] == VerifyResult::NotTested);
        Assert::AreEqual (3, TrackVerifyTest::GetOtherTrackFields (payload));
    }


    TEST_METHOD (DecodeTrack_AcceptsTheFirstAndLastTrack)
    {
        std::vector<Byte>             first   = MakeTrackPayload (0,  0);
        std::vector<Byte>             last    = MakeTrackPayload (34, 0);
        int                           track   = -1;
        std::array<VerifyResult, 16>  results;



        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeTrack (first, track, results));
        Assert::AreEqual (0, track);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeTrack (last, track, results));
        Assert::AreEqual (34, track);
    }


    TEST_METHOD (DecodeTrack_ReturnsInvalidDataForTheWrongSizeAnUnknownResultOrATrackPastTheLast)
    {
        std::vector<Byte>             empty;
        std::vector<Byte>             tooShort   = std::vector<Byte> (TrackVerifyTest::kTrackPayloadSize - 1, 0);
        std::vector<Byte>             tooLong    = std::vector<Byte> (TrackVerifyTest::kTrackPayloadSize + 1, 0);
        std::vector<Byte>             badResult  = MakeTrackPayload (3, 0);
        std::vector<Byte>             pastLast   = MakeTrackPayload (35, 0);
        int                           track      = 99;
        std::array<VerifyResult, 16>  results;



        badResult[9] = TrackVerifyTest::kMaxResult + 1;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackVerifyTest::DecodeTrack (empty,     track, results));
        Assert::AreEqual (0, track, L"the track is cleared on failure");
        Assert::IsTrue (results[0] == VerifyResult::NotTested, L"the results are cleared on failure");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackVerifyTest::DecodeTrack (tooShort,  track, results));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackVerifyTest::DecodeTrack (tooLong,   track, results));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackVerifyTest::DecodeTrack (badResult, track, results));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackVerifyTest::DecodeTrack (pastLast,  track, results));
    }


    TEST_METHOD (DecodeSectors_ReturnsEveryTrackAndSectorInOrder)
    {
        std::vector<Byte>          area = MakeArea (0);
        std::vector<VerifySector>  sectors;



        SetSector (area, 5,  3,  1, 2);
        SetSector (area, 12, 7,  2, 3);
        SetSector (area, 20, 11, 3, 4);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));
        Assert::AreEqual<size_t> (560, sectors.size());

        Assert::AreEqual (0, sectors[0].track);
        Assert::AreEqual (0, sectors[0].sector);
        Assert::AreEqual (34, sectors[559].track);
        Assert::AreEqual (15, sectors[559].sector);

        Assert::AreEqual (5, sectors[5 * 16 + 3].track);
        Assert::AreEqual (3, sectors[5 * 16 + 3].sector);
        Assert::IsTrue (sectors[5 * 16 + 3].result == VerifyResult::Missing);
        Assert::AreEqual (2, sectors[5 * 16 + 3].failures);

        Assert::IsTrue (sectors[12 * 16 + 7].result == VerifyResult::BadAddressChecksum);
        Assert::AreEqual (3, sectors[12 * 16 + 7].failures);

        Assert::IsTrue (sectors[20 * 16 + 11].result == VerifyResult::BadDataChecksum);
        Assert::AreEqual (4, sectors[20 * 16 + 11].failures);
    }


    TEST_METHOD (DecodeSectors_ReadsEachKindOfResult)
    {
        std::vector<Byte>          area = MakeArea (0);
        std::vector<VerifySector>  sectors;



        for (Byte kind = 0; kind <= TrackVerifyTest::kMaxResult; kind++)
        {
            SetSector (area, 0, kind, kind, 0);
        }

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));
        Assert::IsTrue (sectors[0].result == VerifyResult::Pass);
        Assert::IsTrue (sectors[1].result == VerifyResult::Missing);
        Assert::IsTrue (sectors[2].result == VerifyResult::BadAddressChecksum);
        Assert::IsTrue (sectors[3].result == VerifyResult::BadDataChecksum);
        Assert::IsTrue (sectors[4].result == VerifyResult::DataMismatch);
        Assert::IsTrue (sectors[5].result == VerifyResult::NeighborDamage);
        Assert::IsTrue (sectors[6].result == VerifyResult::NoDataField);
    }


    TEST_METHOD (UntestedSectors_AreNotPassesOrFailures)
    {
        std::vector<Byte>          area = MakeArea (kNotTested);
        std::vector<VerifySector>  sectors;
        VerifyTotals               totals;



        SetSector (area, 0, 0, 0, 0);
        SetSector (area, 0, 1, 0, 0);
        SetSector (area, 0, 2, 1, 1);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));
        Assert::IsTrue (sectors[3].result == VerifyResult::NotTested);
        Assert::IsFalse (TrackVerifyTest::IsFailure (sectors[3].result));

        TrackVerifyTest::ComputeTotals (sectors, totals);

        Assert::AreEqual (2,   totals.sectorsPassed);
        Assert::AreEqual (3,   totals.sectorsTested);
        Assert::AreEqual (557, totals.sectorsNotTested);
        Assert::AreEqual (1,   totals.missing);
        Assert::AreEqual (1,   totals.totalFailures);
    }


    TEST_METHOD (Totals_CountEachKindOnceByItsLatestResult)
    {
        std::vector<Byte>          area = MakeArea (0);
        std::vector<VerifySector>  sectors;
        VerifyTotals               totals;



        SetSector (area, 1, 0, 1, 1);
        SetSector (area, 1, 1, 2, 1);
        SetSector (area, 1, 2, 2, 1);
        SetSector (area, 1, 3, 3, 1);
        SetSector (area, 1, 4, 3, 1);
        SetSector (area, 1, 5, 3, 1);
        SetSector (area, 1, 6, 4, 1);
        SetSector (area, 1, 7, 5, 1);
        SetSector (area, 1, 8, 6, 1);
        SetSector (area, 1, 9, 6, 1);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));

        TrackVerifyTest::ComputeTotals (sectors, totals);

        Assert::AreEqual (550, totals.sectorsPassed);
        Assert::AreEqual (560, totals.sectorsTested);
        Assert::AreEqual (0,   totals.sectorsNotTested);
        Assert::AreEqual (1,   totals.missing);
        Assert::AreEqual (2,   totals.badAddressChecksum);
        Assert::AreEqual (3,   totals.badDataChecksum);
        Assert::AreEqual (1,   totals.dataMismatch);
        Assert::AreEqual (1,   totals.neighborDamage);
        Assert::AreEqual (2,   totals.noDataField);
        Assert::AreEqual (10,  totals.totalFailures);
    }


    TEST_METHOD (Totals_AddFailuresAcrossPassesEvenForASectorThatNowPasses)
    {
        std::vector<Byte>          area = MakeArea (0);
        std::vector<VerifySector>  sectors;
        VerifyTotals               totals;



        SetSector (area, 7, 2, 0, 3);
        SetSector (area, 7, 3, 1, 5);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));

        TrackVerifyTest::ComputeTotals (sectors, totals);

        Assert::AreEqual (559, totals.sectorsPassed, L"the sector with earlier failures passes now");
        Assert::AreEqual (8,   totals.totalFailures);
    }


    TEST_METHOD (FailureCount_Of255IsTheCapAndTotalsAddItAsIs)
    {
        std::vector<Byte>          area = MakeArea (0);
        std::vector<VerifySector>  sectors;
        VerifyTotals               totals;



        SetSector (area, 0, 0, 1, 255);
        SetSector (area, 0, 1, 1, 255);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));
        Assert::AreEqual (255, sectors[0].failures);

        TrackVerifyTest::ComputeTotals (sectors, totals);

        Assert::AreEqual (510, totals.totalFailures);
    }


    TEST_METHOD (Totals_ClampACountPastTheCap)
    {
        std::vector<VerifySector>  sectors (1);
        VerifyTotals               totals;



        sectors[0].result   = VerifyResult::Missing;
        sectors[0].failures = 1000;

        TrackVerifyTest::ComputeTotals (sectors, totals);

        Assert::AreEqual (255, totals.totalFailures);
    }


    TEST_METHOD (Totals_OfNoSectorsAreZero)
    {
        std::vector<VerifySector>  sectors;
        VerifyTotals               totals;



        totals.sectorsPassed = 9;

        TrackVerifyTest::ComputeTotals (sectors, totals);

        Assert::AreEqual (0, totals.sectorsPassed);
        Assert::AreEqual (0, totals.sectorsTested);
        Assert::AreEqual (0, totals.totalFailures);
    }


    TEST_METHOD (IsFailure_IsTrueForEveryResultButPassAndNotTested)
    {
        Assert::IsFalse (TrackVerifyTest::IsFailure (VerifyResult::Pass));
        Assert::IsFalse (TrackVerifyTest::IsFailure (VerifyResult::NotTested));
        Assert::IsTrue  (TrackVerifyTest::IsFailure (VerifyResult::Missing));
        Assert::IsTrue  (TrackVerifyTest::IsFailure (VerifyResult::BadAddressChecksum));
        Assert::IsTrue  (TrackVerifyTest::IsFailure (VerifyResult::BadDataChecksum));
        Assert::IsTrue  (TrackVerifyTest::IsFailure (VerifyResult::DataMismatch));
        Assert::IsTrue  (TrackVerifyTest::IsFailure (VerifyResult::NeighborDamage));
        Assert::IsTrue  (TrackVerifyTest::IsFailure (VerifyResult::NoDataField));
    }


    TEST_METHOD (Decode_FillsTheReportAndItsSummary)
    {
        TrackVerifyTest    test;
        DiagnosticReport   report;
        std::vector<Byte>  area = MakeArea (0);



        SetSector (area, 5, 3, 1, 1);

        Assert::AreEqual (S_OK, test.Decode (area, report));
        Assert::AreEqual<int> (2,       report.testId);
        Assert::AreEqual<int> (kSlot6,  report.drive.slot);
        Assert::AreEqual<int> (kDrive2, report.drive.drive);
        Assert::IsTrue (report.status == DiagnosticStatus::Complete);
        Assert::IsTrue (report.results == area, L"the results are the whole area");
        Assert::AreEqual<std::string> ("559 of 560 sectors passed", report.summary);
    }


    TEST_METHOD (Decode_AcceptsEachPatternAndTheNeighborCheckBit)
    {
        TrackVerifyTest    test;
        DiagnosticReport   report;
        std::vector<Byte>  area = MakeArea (0);



        for (Byte pattern = 0; pattern <= kPatternRandom; pattern++)
        {
            area[5] = pattern;
            Assert::AreEqual (S_OK, test.Decode (area, report));

            area[5] = (Byte) (pattern | kNeighborBit);
            Assert::AreEqual (S_OK, test.Decode (area, report));
        }
    }


    TEST_METHOD (Decode_ReturnsInvalidDataForMalformedAreas)
    {
        TrackVerifyTest    test;
        DiagnosticReport   report;
        std::vector<Byte>  good         = MakeArea (0);
        std::vector<Byte>  empty;
        std::vector<Byte>  headerOnly   (good.begin(), good.begin() + 8);
        std::vector<Byte>  oneByteShort (good.begin(), good.end() - 1);
        std::vector<Byte>  speedId      = good;
        std::vector<Byte>  badStatus    = good;
        std::vector<Byte>  badPattern   = good;
        std::vector<Byte>  badResult    = good;



        speedId[0]   = 1;
        badStatus[1] = 7;
        badPattern[5] = 5;
        badResult[kResultsOffset + 100] = TrackVerifyTest::kMaxResult + 1;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (empty,        report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (headerOnly,   report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (oneByteShort, report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (speedId,      report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (badStatus,    report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (badPattern,   report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (badResult,    report));
        Assert::AreEqual<int> (0, report.testId, L"a malformed area doesn't change the report");
    }


    TEST_METHOD (NeighborResults_HaveTheirKindAndTheFailedRead)
    {
        static constexpr Byte  kDamaged   = 0x35;
        static constexpr Byte  kMisread   = 0x67;
        static constexpr Byte  kInvalid[] = { 0x55, 0x77, 0x31, 0x95 };

        VerifyResult  damaged = (VerifyResult) kDamaged;
        VerifyResult  misread = (VerifyResult) kMisread;



        Assert::IsTrue (TrackVerifyTest::IsResultValid (kDamaged));
        Assert::IsTrue (TrackVerifyTest::IsResultValid (kMisread));

        for (Byte value : kInvalid)
        {
            Assert::IsFalse (TrackVerifyTest::IsResultValid (value), std::format (L"{:02X}", value).c_str());
        }

        Assert::IsTrue (TrackVerifyTest::GetKind      (damaged) == VerifyResult::NeighborDamage);
        Assert::IsTrue (TrackVerifyTest::GetReadError (damaged) == VerifyResult::BadDataChecksum);
        Assert::IsTrue (TrackVerifyTest::GetKind      (misread) == VerifyResult::NeighborMisread);
        Assert::IsTrue (TrackVerifyTest::GetReadError (misread) == VerifyResult::NoDataField);
        Assert::IsTrue (TrackVerifyTest::IsFailure    (misread), L"a misread is a failure");
        Assert::IsTrue (TrackVerifyTest::GetKind      (VerifyResult::NotTested) == VerifyResult::NotTested);
        Assert::IsTrue (TrackVerifyTest::GetReadError (VerifyResult::NotTested) == VerifyResult::Pass);
    }


    //  The same failure in either half counts the same.
    TEST_METHOD (DecodeLatest_CountsAFailureInEitherHalf)
    {
        static constexpr size_t  kFailedAt = 22;

        for (int half = 0; half < 2; half++)
        {
            std::vector<VerifySector>  first;
            std::vector<VerifySector>  second;
            std::vector<VerifySector>  latest;
            std::vector<Byte>          area;
            VerifyTotals               totals;



            AssertSucceeded (TrackVerifyTest::DecodeSectors (MakeArea (0), first));

            first[kFailedAt].failures = 1;
            second                    = first;

            (half == 0 ? first : second)[kFailedAt].result = (VerifyResult) 0x35;

            TrackVerifyTest::BuildSavedResults (first, second, true, VerifyFindings {}, 1, 6, 1, 3, area);
            AssertSucceeded (TrackVerifyTest::DecodeLatest (area, latest));
            TrackVerifyTest::ComputeTotals (latest, totals);

            Assert::AreEqual (1, totals.sectorsFailed);
            Assert::AreEqual (1, totals.neighborDamage);
            Assert::AreEqual (1, totals.totalFailures);
            Assert::AreEqual (half == 0 ? 560 : 559, totals.sectorsPassed, L"the latest pass");
            Assert::IsTrue   (latest[kFailedAt].failedResult == (VerifyResult) 0x35);
        }
    }


    TEST_METHOD (SplitFailures_PutsAFailureInTheHalfThatHadIt)
    {
        std::vector<VerifySector>  first;
        std::vector<VerifySector>  second;



        AssertSucceeded (TrackVerifyTest::DecodeSectors (MakeArea (0), first));

        first[0].failures = 1;
        first[1].failures = 1;
        first[2].failures = 2;
        first[3].failures = 2;
        second            = first;
        first[0].result   = VerifyResult::BadDataChecksum;
        second[1].result  = VerifyResult::BadDataChecksum;
        first[2].result   = VerifyResult::BadDataChecksum;
        second[2].result  = VerifyResult::BadDataChecksum;
        first[3].result   = VerifyResult::BadDataChecksum;

        TrackVerifyTest::SplitFailures (first, second);

        Assert::AreEqual (1, first[0].failures);
        Assert::AreEqual (0, second[0].failures);
        Assert::AreEqual (0, first[1].failures);
        Assert::AreEqual (1, second[1].failures);
        Assert::AreEqual (1, first[2].failures);
        Assert::AreEqual (1, second[2].failures);
        Assert::AreEqual (2, second[3].failures, L"a failure that neither half's result accounts for stays in both");
    }


    TEST_METHOD (DecodeSectors_IgnoresBytesAfterTheArrays)
    {
        std::vector<Byte>          area = MakeArea (0);
        std::vector<VerifySector>  sectors;



        area.push_back (0xEE);

        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (area, sectors));
        Assert::AreEqual<size_t> (560, sectors.size());
    }


    static std::vector<VerifyResult>  MakePass (int failingOnTrack1)
    {
        std::vector<VerifyResult>  pass ((size_t) TrackVerifyTest::kSectorCount, VerifyResult::Pass);



        for (int sector = 0; sector < failingOnTrack1; sector++)
        {
            pass[(size_t) (TrackVerifyTest::kSectorsPerTrack + sector)] = VerifyResult::DataMismatch;
        }

        return pass;
    }


    static DiskId  MakeDiskId()
    {
        DiskId  id;



        for (size_t at = 0; at < id.size(); at++)
        {
            id[at] = (Byte) (at * 7 + 1);
        }

        return id;
    }


    TEST_METHOD (SavedResults_KeepEachHalf_AndTheFindings)
    {
        std::vector<VerifySector>  first;
        std::vector<VerifySector>  second;
        std::vector<VerifySector>  decoded;
        std::vector<Byte>          area;
        VerifyFindings             findings;
        VerifyFindings             read;
        bool                       hasSecond = false;



        AssertSucceeded (TrackVerifyTest::DecodeSectors (MakeArea (0), first));
        second = first;
        second[17].result = VerifyResult::BadDataChecksum;

        findings.isOxideShedding = true;
        findings.leaveFormat     = VerifyLeaveFormat::ProDos;
        findings.formatOutcome   = VerifyFormatOutcome::Ready;
        findings.volumeName      = "SCRATCH";
        findings.cause           = FailureCause::BadSpot;
        findings.spotCount       = 2;
        findings.spotTrack       = 12;
        findings.spotSector      = 5;

        TrackVerifyTest::BuildSavedResults (first, second, true, findings, kStatusComplete, kSlot6, kDrive2, kPatternRandom, area);

        AssertSucceeded (TrackVerifyTest::DecodeSectors (area, decoded));
        Assert::IsTrue (decoded[17].result == VerifyResult::Pass, L"the first half's result");

        AssertSucceeded (TrackVerifyTest::DecodeSecondHalf (area, decoded, hasSecond));
        Assert::IsTrue (hasSecond);
        Assert::IsTrue (decoded[17].result == VerifyResult::BadDataChecksum, L"the second half's result");

        TrackVerifyTest::DecodeFindings (area, read);
        Assert::IsTrue (read.isOxideShedding);
        Assert::IsTrue (read.leaveFormat == VerifyLeaveFormat::ProDos);
        Assert::IsTrue (read.formatOutcome == VerifyFormatOutcome::Ready);
        Assert::AreEqual (std::string ("SCRATCH"), read.volumeName);
        Assert::IsTrue (read.cause == FailureCause::BadSpot);
        Assert::AreEqual (2,  read.spotCount);
        Assert::AreEqual (12, read.spotTrack);
        Assert::AreEqual (5,  read.spotSector);

        area.resize (TrackVerifyTest::kOffsetCause);
        TrackVerifyTest::DecodeFindings (area, read);
        Assert::IsTrue (read.isOxideShedding, L"a run saved before the cause was added");
        Assert::IsTrue (read.cause == FailureCause::None);
    }


    TEST_METHOD (SecondHalf_OfAnAreaWithoutIt_IsAbsent)
    {
        std::vector<VerifySector>  decoded;
        VerifyFindings             read;
        bool                       hasSecond = true;



        AssertSucceeded (TrackVerifyTest::DecodeSecondHalf (MakeArea (0), decoded, hasSecond));
        Assert::IsFalse (hasSecond);
        Assert::IsTrue (decoded.empty());

        TrackVerifyTest::DecodeFindings (MakeArea (0), read);
        Assert::IsFalse (read.isOxideShedding);
        Assert::IsTrue (read.leaveFormat == VerifyLeaveFormat::None);
    }


    TEST_METHOD (PassFlags_FormatFirst_MoveAtTheMidpoint_AndRewriteTheRest)
    {
        Assert::AreEqual<int> (0, TrackVerifyTest::GetPassFlags (1, 1));
        Assert::AreEqual<int> (0, TrackVerifyTest::GetMidpointPass (1));
        Assert::AreEqual<int> (2, TrackVerifyTest::GetMidpointPass (2));
        Assert::AreEqual<int> (3, TrackVerifyTest::GetMidpointPass (5));
        Assert::AreEqual<int> (TrackVerifyTest::kFlagInPlace,  TrackVerifyTest::GetPassFlags (2, 5));
        Assert::AreEqual<int> (TrackVerifyTest::kFlagMidpoint, TrackVerifyTest::GetPassFlags (3, 5));
        Assert::AreEqual<int> (TrackVerifyTest::kFlagInPlace,  TrackVerifyTest::GetPassFlags (5, 5));
    }


    TEST_METHOD (Oxide_FailuresRisingOnCleanTracks_AreShedding)
    {
        std::vector<std::vector<VerifyResult>>  passes = { MakePass (0), MakePass (1), MakePass (3) };



        Assert::IsTrue (TrackVerifyTest::IsOxideShedding (passes));
    }


    TEST_METHOD (Oxide_FailuresThatDontRise_OrStayFew_AreNotShedding)
    {
        std::vector<std::vector<VerifyResult>>  level    = { MakePass (0), MakePass (3), MakePass (3) };
        std::vector<std::vector<VerifyResult>>  few      = { MakePass (0), MakePass (1), MakePass (2) };
        std::vector<std::vector<VerifyResult>>  bad      = { MakePass (1), MakePass (2), MakePass (4) };
        std::vector<std::vector<VerifyResult>>  tooShort = { MakePass (0), MakePass (5) };



        Assert::IsFalse (TrackVerifyTest::IsOxideShedding (level),    L"a count that doesn't rise");
        Assert::IsFalse (TrackVerifyTest::IsOxideShedding (few),      L"fewer failures than the threshold");
        Assert::IsFalse (TrackVerifyTest::IsOxideShedding (bad),      L"a track that failed on the first pass");
        Assert::IsFalse (TrackVerifyTest::IsOxideShedding (tooShort), L"too few passes");
    }


    TEST_METHOD (VolumeName_FollowsProDosRules)
    {
        Assert::IsTrue  (TrackVerifyTest::IsVolumeNameValid ("BLANK"));
        Assert::IsTrue  (TrackVerifyTest::IsVolumeNameValid ("A.B1"));
        Assert::IsFalse (TrackVerifyTest::IsVolumeNameValid (""));
        Assert::IsFalse (TrackVerifyTest::IsVolumeNameValid ("1DISK"));
        Assert::IsFalse (TrackVerifyTest::IsVolumeNameValid ("SIXTEEN.LETTERS1"));
        Assert::IsFalse (TrackVerifyTest::IsVolumeNameValid ("HAS SPACE"));
    }


    TEST_METHOD (EmptyProDosVolume_HasCassosBlockZero_TheVolumeName_AndTheId)
    {
        constexpr int   kKeyBlockSector = 8;
        constexpr Byte  kVolumeHeader   = 0xF0;

        std::vector<Byte>                               image;
        std::array<Byte, DiskCheckReply::kSectorBytes>  sector;
        DiskId                                          read;



        AssertSucceeded (TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat::ProDos, "SCRATCH", 0, MakeDiskId(), image));

        TrackVerifyTest::GetImageSector (image, 0, 0, sector);
        Assert::IsTrue (std::any_of (sector.begin(), sector.end(), [] (Byte value) { return value != 0; }), L"block 0 has a loader");

        TrackVerifyTest::GetImageSector (image, 0, kKeyBlockSector, sector);
        Assert::AreEqual<int> (kVolumeHeader | 7, sector[4], L"the volume header and the name's length");
        Assert::AreEqual (std::string ("SCRATCH"), std::string ((const char *) &sector[5], 7));

        TrackVerifyTest::GetImageSector (image, TrackVerifyTest::kDiskIdTrack, TrackVerifyTest::kDiskIdSector, sector);
        Assert::IsTrue (TrackVerifyTest::TryReadDiskId (sector, read));
        Assert::IsTrue (read == MakeDiskId());
    }


    TEST_METHOD (EmptyDos33Volume_HasTheVolumeNumber_AnEmptyCatalog_AndTheId)
    {
        constexpr int     kVtocTrack     = 17;
        constexpr size_t  kVolumeAt      = 6;
        constexpr size_t  kFirstEntryAt  = 0x0B;

        std::vector<Byte>                               image;
        std::array<Byte, DiskCheckReply::kSectorBytes>  sector;
        DiskId                                          read;



        AssertSucceeded (TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat::Dos33, "", 200, MakeDiskId(), image));

        TrackVerifyTest::GetImageSector (image, kVtocTrack, 0, sector);
        Assert::AreEqual<int> (200, sector[kVolumeAt], L"the VTOC's volume number");

        TrackVerifyTest::GetImageSector (image, sector[1], 0, sector);
        Assert::AreEqual<int> (0, sector[kFirstEntryAt], L"the catalog's first entry is empty");

        TrackVerifyTest::GetImageSector (image, TrackVerifyTest::kDiskIdTrack, TrackVerifyTest::kDiskIdSector, sector);
        Assert::IsTrue (TrackVerifyTest::TryReadDiskId (sector, read));
        Assert::IsTrue (read == MakeDiskId());
    }


    TEST_METHOD (DiskId_WithoutTheSignature_OrAllZeros_IsAbsent)
    {
        std::array<Byte, DiskCheckReply::kSectorBytes>  sector {};
        DiskId                                          read;



        Assert::IsFalse (TrackVerifyTest::TryReadDiskId (sector, read), L"no signature");

        TrackVerifyTest::BuildDiskIdSector (DiskId {}, sector);
        Assert::IsFalse (TrackVerifyTest::TryReadDiskId (sector, read), L"an ID of zeros");
    }
};
