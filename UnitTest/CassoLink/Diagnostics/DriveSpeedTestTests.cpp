#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Session/TrackMeasures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTestTests
//
//  The RPM math from a CMDDTSPEEDR payload, payloads with the wrong size or values, the
//  results header, and the 60-second window of readings.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSpeedTestTests)
{
public:
    static constexpr double  kRpmTolerance   = 0.000001;
    static constexpr int     kCyclesPerRev   = 204100;
    static constexpr double  kRpmAt204100    = 299.9952964;    // 60000 * 1020.484 / 204100
    static constexpr double  kMsPerMinute    = 60000.0;
    static constexpr int     kBitsAt52243    = 52243;
    static constexpr int     kBitsAt51024    = 51024;
    static constexpr int     kStatusComplete = 1;
    static constexpr Byte    kSlot6          = 6;
    static constexpr Byte    kDrive2         = 2;


    static double  GetExpectedRpm (int revolutions, int cycles)
    {
        return (double) revolutions * kMsPerMinute * TrackMeasures::kCyclesPerMs / (double) cycles;
    }


    static std::vector<Byte>  MakePayload (Byte revolutions, uint32_t cycles)
    {
        return { revolutions, (Byte) (cycles & 0xFF), (Byte) ((cycles >> 8) & 0xFF), (Byte) ((cycles >> 16) & 0xFF) };
    }


    static std::vector<Byte>  MakeHeader (Byte testId, Byte status, Byte slot, Byte drive)
    {
        return { testId, status, slot, drive, 1, 0, 0, 0 };
    }


    TEST_METHOD (OneRevolutionAt204100Cycles_IsAbout300Rpm)
    {
        std::vector<Byte>  payload = { 1, 0x44, 0x1D, 0x03 };
        double             rpm     = 0.0;



        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (payload, rpm));
        Assert::AreEqual (kRpmAt204100, rpm, kRpmTolerance);
        Assert::AreEqual (GetExpectedRpm (1, kCyclesPerRev), rpm, kRpmTolerance);
    }


    TEST_METHOD (SeveralRevolutions_AreAveraged)
    {
        std::vector<Byte>  payload = MakePayload (5, 5 * kCyclesPerRev);
        double             rpm     = 0.0;



        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (payload, rpm));
        Assert::AreEqual (kRpmAt204100, rpm, kRpmTolerance);
    }


    TEST_METHOD (CycleBytes_AreLowByteFirst)
    {
        std::vector<Byte>  low    = { 1, 0x01, 0x00, 0x00 };
        std::vector<Byte>  middle = { 1, 0x00, 0x01, 0x00 };
        std::vector<Byte>  high   = { 1, 0x00, 0x00, 0x01 };
        double             rpm    = 0.0;



        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (low, rpm));
        Assert::AreEqual (GetExpectedRpm (1, 1), rpm, kRpmTolerance);

        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (middle, rpm));
        Assert::AreEqual (GetExpectedRpm (1, 0x100), rpm, kRpmTolerance);

        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (high, rpm));
        Assert::AreEqual (GetExpectedRpm (1, 0x10000), rpm, kRpmTolerance);
    }


    TEST_METHOD (TracksOf52243And51024Bits_ReadAtTheirRevolutionTimes)
    {
        std::vector<Byte>  slow  = MakePayload (1, kBitsAt52243 * TrackMeasures::kCyclesPerBit);
        std::vector<Byte>  fast  = MakePayload (1, kBitsAt51024 * TrackMeasures::kCyclesPerBit);
        double             rpm   = 0.0;



        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (slow, rpm));
        Assert::AreEqual (293.0012, rpm, 0.0001, L"52,243 bits is 208,972 cycles");

        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReading (fast, rpm));
        Assert::AreEqual (300.0012, rpm, 0.0001, L"51,024 bits is 204,096 cycles");
    }


    TEST_METHOD (WrongSizedPayloads_ReturnInvalidData)
    {
        std::vector<Byte>  empty;
        std::vector<Byte>  threeBytes = { 1, 0x44, 0x1D };
        std::vector<Byte>  fiveBytes  = { 1, 0x44, 0x1D, 0x03, 0 };
        double             rpm        = 123.0;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DriveSpeedTest::DecodeReading (empty, rpm));
        Assert::AreEqual (0.0, rpm, L"the output is cleared on failure");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DriveSpeedTest::DecodeReading (threeBytes, rpm));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DriveSpeedTest::DecodeReading (fiveBytes,  rpm));
    }


    TEST_METHOD (NoRevolutionsOrNoCycles_ReturnInvalidData)
    {
        std::vector<Byte>  noRevolutions = MakePayload (0, kCyclesPerRev);
        std::vector<Byte>  noCycles      = MakePayload (1, 0);
        double             rpm           = 0.0;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DriveSpeedTest::DecodeReading (noRevolutions, rpm));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DriveSpeedTest::DecodeReading (noCycles,      rpm));
    }


    TEST_METHOD (Identity_IsTheSpeedTestOnTheDriveTestModule)
    {
        DriveSpeedTest  test;



        Assert::AreEqual<int> (1, test.GetTestId());
        Assert::AreEqual<int> (6, test.GetModuleId());
        Assert::IsFalse (test.WritesToDisk());
        Assert::IsFalse (test.GetDisplayName().empty());
    }


    TEST_METHOD (Decode_ReadsTheResultsHeader)
    {
        DriveSpeedTest     test;
        DiagnosticReport   report;
        std::vector<Byte>  header = MakeHeader (1, kStatusComplete, kSlot6, kDrive2);



        Assert::AreEqual (S_OK, test.Decode (header, report));
        Assert::AreEqual<int> (1,       report.testId);
        Assert::AreEqual<int> (kSlot6,  report.drive.slot);
        Assert::AreEqual<int> (kDrive2, report.drive.drive);
        Assert::IsTrue (report.status == DiagnosticStatus::Complete);
        Assert::IsTrue (report.results == header, L"the results are the header bytes");
    }


    TEST_METHOD (Decode_ReturnsInvalidDataForAShortHeaderAnotherTestsIdOrAnUnknownStatus)
    {
        DriveSpeedTest     test;
        DiagnosticReport   report;
        std::vector<Byte>  shortHeader = { 1, 1, 6 };
        std::vector<Byte>  verifyId    = MakeHeader (2, 1, kSlot6, kDrive2);
        std::vector<Byte>  badStatus   = MakeHeader (1, 7, kSlot6, kDrive2);



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (shortHeader, report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (verifyId,    report));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), test.Decode (badStatus,   report));
        Assert::AreEqual<int> (0, report.testId, L"a bad header doesn't change the report");
    }


    TEST_METHOD (Run_StartsEmpty)
    {
        DriveSpeedRun            run;
        DriveSpeedRun::Summary   summary;



        Assert::IsTrue  (run.IsEmpty());
        Assert::IsFalse (run.TryGetSummary (summary));
        Assert::AreEqual (0.0, summary.mean);
    }


    TEST_METHOD (Run_SummarizesLatestMinMaxAndMean)
    {
        DriveSpeedRun            run;
        DriveSpeedRun::Summary   summary;



        run.Add (1000, 299.5);
        run.Add (2000, 301.0);
        run.Add (3000, 300.0);

        Assert::IsTrue (run.TryGetSummary (summary));
        Assert::AreEqual (300.0,  summary.latest, kRpmTolerance);
        Assert::AreEqual (299.5,  summary.min,    kRpmTolerance);
        Assert::AreEqual (301.0,  summary.max,    kRpmTolerance);
        Assert::AreEqual (300.1666666667, summary.mean, kRpmTolerance);
    }


    TEST_METHOD (Run_KeepsOnlyTheLast60Seconds)
    {
        DriveSpeedRun            run;
        DriveSpeedRun::Summary   summary;



        run.Add (0,     290.0);
        run.Add (30000, 300.0);
        run.Add (60000, 301.0);

        Assert::AreEqual<size_t> (3, run.GetReadings().size(), L"a reading exactly 60 seconds old stays");

        run.Add (60001, 302.0);

        Assert::AreEqual<size_t> (3, run.GetReadings().size(), L"the reading at 0 is now older than 60 seconds");
        Assert::AreEqual<int64_t> (30000, run.GetReadings().front().timeMs);

        run.Add (95000, 303.0);

        Assert::AreEqual<size_t> (3, run.GetReadings().size(), L"the reading at 30 seconds is now older than 60 seconds");
        Assert::IsTrue (run.TryGetSummary (summary));
        Assert::AreEqual (301.0, summary.min, kRpmTolerance, L"290 and 300 left the window with the readings");
    }


    TEST_METHOD (Run_ADistantReading_ClearsEverythingBeforeIt)
    {
        DriveSpeedRun  run;



        run.Add (0,     300.0);
        run.Add (1000,  300.0);
        run.Add (500000, 299.0);

        Assert::AreEqual<size_t> (1, run.GetReadings().size());
    }


    TEST_METHOD (Run_ATimeBeforeTheLatest_IsTreatedAsTheLatest)
    {
        DriveSpeedRun  run;



        run.Add (5000, 300.0);
        run.Add (4000, 301.0);

        Assert::AreEqual<size_t> (2, run.GetReadings().size());
        Assert::AreEqual<int64_t> (5000, run.GetReadings().back().timeMs);
    }


    TEST_METHOD (Run_Range_HasTheReadingsThatWereDropped)
    {
        DriveSpeedRun            run;
        DriveSpeedRun::Summary   summary;



        Assert::IsFalse (run.GetRange().IsRecorded());

        run.Add (0,      292.0);
        run.Add (1000,   304.0);
        run.Add (100000, 300.0);

        Assert::IsTrue (run.TryGetSummary (summary));
        Assert::AreEqual (300.0, summary.min, kRpmTolerance);
        Assert::AreEqual (292.0, run.GetRange().lowest,  kRpmTolerance);
        Assert::AreEqual (304.0, run.GetRange().highest, kRpmTolerance);

        run.Clear();

        Assert::IsFalse (run.GetRange().IsRecorded());
    }


    TEST_METHOD (Run_HasAResult_OnceItsReadingsCover10Seconds)
    {
        DriveSpeedRun  run;
        double         rpm = 0.0;



        Assert::AreEqual<int64_t> (10000, run.GetRemainingMs(), L"no readings");
        Assert::IsFalse (run.TryGetResult (rpm));

        run.Add (5000, 290.0);
        Assert::AreEqual<int64_t> (10000, run.GetRemainingMs(), L"the count starts at the first reading");

        run.Add (14999, 300.0);
        Assert::AreEqual<int64_t> (1, run.GetRemainingMs());
        Assert::IsFalse (run.TryGetResult (rpm));

        run.Add (15000, 301.0);
        Assert::AreEqual<int64_t> (0, run.GetRemainingMs());
        Assert::IsTrue (run.TryGetResult (rpm));
        Assert::AreEqual (300.5, rpm, kRpmTolerance, L"290 is before the last 10 seconds");

        run.Add (90000, 299.0);
        Assert::AreEqual<int64_t> (10000, run.GetRemainingMs(), L"one reading is left after a long gap");
    }


    //  A suite's measurement is every reading, and a stopped test's the last 10
    //  seconds of them.
    TEST_METHOD (TryGetResultRpm_IsByTheStatusOfTheReport)
    {
        DiagnosticReport          report;
        std::deque<SpeedReading>  readings;
        double                    rpm = 0.0;



        for (int second = 0; second <= 20; second++)
        {
            readings.push_back (SpeedReading { second * 1000, second <= 10 ? 280.0 : 300.0 });
        }

        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Canceled, 6, 1, report.results);
        report.testId = DriveSpeedTest::kTestId;
        report.status = DiagnosticStatus::Canceled;

        Assert::IsTrue (DriveSpeedTest::TryGetResultRpm (report, rpm));
        Assert::AreEqual (300.0, rpm, kRpmTolerance);

        report.status = DiagnosticStatus::Complete;

        Assert::IsTrue (DriveSpeedTest::TryGetResultRpm (report, rpm));
        Assert::AreEqual ((11 * 280.0 + 10 * 300.0) / 21.0, rpm, kRpmTolerance);

        report.status = DiagnosticStatus::Failed;

        Assert::IsFalse (DriveSpeedTest::TryGetResultRpm (report, rpm), L"a lost connection has no result");

        report.testId = DriveSpeedTest::kTestId + 1;
        report.status = DiagnosticStatus::Complete;

        Assert::IsFalse (DriveSpeedTest::TryGetResultRpm (report, rpm), L"another test");
    }


    TEST_METHOD (Run_Clear_RemovesTheReadings)
    {
        DriveSpeedRun  run;



        run.Add (0, 300.0);
        run.Clear();

        Assert::IsTrue (run.IsEmpty());
    }
};
