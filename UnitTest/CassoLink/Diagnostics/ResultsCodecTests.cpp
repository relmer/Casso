#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ResultsCodecTests
//
//  The results areas that the PC builds for a saved run: each is decoded back
//  to the readings, sectors, or capture it was built from, for every status a
//  run ends in.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ResultsCodecTests)
{
public:
    static constexpr Byte  kSlot     = 6;
    static constexpr Byte  kDrive    = 2;
    static constexpr Byte  kPattern  = 0x82;
    static constexpr int   kTrack    = 3;
    static constexpr int   kPosition = 14;

    static constexpr DiagnosticStatus  kStatuses[] = { DiagnosticStatus::Complete, DiagnosticStatus::Canceled, DiagnosticStatus::Failed };



    TEST_METHOD (ResultsBytes_Word_RoundTripsLittleEndian)
    {
        std::vector<Byte>  bytes;



        ResultsBytes::AppendWord (bytes, 0x01020304);

        Assert::AreEqual<size_t> (ResultsBytes::kWordSize, bytes.size());
        Assert::AreEqual<int> (0x04, bytes[0]);
        Assert::AreEqual<int> (0x01, bytes[3]);
        Assert::AreEqual<uint32_t> (0x01020304, ResultsBytes::ReadWord (bytes, 0));
    }



    TEST_METHOD (Speed_Readings_RoundTripForEveryStatus)
    {
        std::deque<SpeedReading>    readings = { { 1000, 299.5 }, { 2000, 300.25 }, { 3500, 301.0 } };
        std::vector<SpeedReading>   decoded;
        std::vector<Byte>           results;



        for (DiagnosticStatus status : kStatuses)
        {
            DriveSpeedTest::BuildResults (readings, (Byte) status, kSlot, kDrive, results);

            Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReadings (results, decoded));
            Assert::AreEqual<size_t> (readings.size(), decoded.size());
            Assert::AreEqual<int64_t> (readings[2].timeMs - readings[0].timeMs, decoded[2].timeMs - decoded[0].timeMs);
            Assert::AreEqual (readings[1].rpm, decoded[1].rpm, 0.001);
            Assert::AreEqual<int> ((int) status, results[1]);
            Assert::AreEqual<int> (kDrive, results[3]);
        }
    }



    TEST_METHOD (Speed_Range_RoundTrips_AndIsNotRecordedWithout)
    {
        std::deque<SpeedReading>   readings = { { 0, 300.0 }, { 1000, 300.0 } };
        std::vector<SpeedReading>  decoded;
        std::vector<Byte>          results;
        SpeedRange                 range;



        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Canceled, kSlot, kDrive, results, SpeedRange { 291.849, 304.351 });
        range = DriveSpeedTest::DecodeRange (results);

        Assert::IsTrue (range.IsRecorded());
        Assert::AreEqual (291.8, range.lowest,  0.001, L"rounded once, to 291.8 and not 291.9");
        Assert::AreEqual (304.4, range.highest, 0.001);
        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReadings (results, decoded));
        Assert::AreEqual<size_t> (2, decoded.size());

        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Canceled, kSlot, kDrive, results);

        Assert::IsFalse (DriveSpeedTest::DecodeRange (results).IsRecorded(), L"a run saved before the range was");
        Assert::IsFalse (DriveSpeedTest::DecodeRange ({}).IsRecorded());
    }



    TEST_METHOD (Speed_NoReadings_DecodesToNone)
    {
        std::vector<SpeedReading>  decoded;
        std::vector<Byte>          results;



        DriveSpeedTest::BuildResults ({}, (Byte) DiagnosticStatus::Failed, kSlot, kDrive, results);

        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReadings (results, decoded));
        Assert::IsTrue (decoded.empty());
    }



    TEST_METHOD (Verify_Sectors_RoundTripWithThePattern)
    {
        std::vector<VerifySector>  sectors;
        std::vector<VerifySector>  decoded;
        std::vector<Byte>          results;



        sectors.push_back ({ kTrack, 0, VerifyResult::Pass,    0 });
        sectors.push_back ({ kTrack, 1, VerifyResult::Missing, 0 });

        for (DiagnosticStatus status : kStatuses)
        {
            TrackVerifyTest::BuildResults (sectors, (Byte) status, kSlot, kDrive, kPattern, results);

            Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (results, decoded));
            Assert::AreEqual<int> (kPattern, results[5]);

            Assert::AreEqual<size_t> ((size_t) TrackVerifyTest::kSectorCount, decoded.size());
            Assert::IsTrue (decoded[kTrack * TrackVerifyTest::kSectorsPerTrack].result     == VerifyResult::Pass);
            Assert::IsTrue (decoded[kTrack * TrackVerifyTest::kSectorsPerTrack + 1].result == VerifyResult::Missing);
            Assert::IsTrue (decoded[kTrack * TrackVerifyTest::kSectorsPerTrack + 2].result == VerifyResult::NotTested);
        }
    }



    TEST_METHOD (Capture_Image_RoundTripsForEveryStatus)
    {
        TrackCaptureResult  capture;
        TrackCaptureResult  decoded;
        std::vector<Byte>   results;



        capture.position    = kPosition;
        capture.woz         = { 1, 2, 3, 4, 5 };
        capture.nibbleCount = 6656;
        capture.bitCount    = 51200;
        capture.readCount   = 3;
        capture.matchCount  = 2;
        capture.seconds     = 9;
        capture.hasSectors  = true;
        capture.goodSectors = 16;

        for (DiagnosticStatus status : kStatuses)
        {
            TrackCaptureTest::BuildResults (capture, (Byte) status, kSlot, kDrive, results);

            Assert::AreEqual (S_OK, TrackCaptureTest::DecodeResults (results, decoded));
            Assert::AreEqual (kPosition, decoded.position);
            Assert::IsTrue (decoded.woz == capture.woz);
            Assert::AreEqual<size_t> (capture.nibbleCount, decoded.nibbleCount);
            Assert::AreEqual<size_t> (capture.bitCount, decoded.bitCount);
            Assert::AreEqual (3,  decoded.readCount);
            Assert::AreEqual (2,  decoded.matchCount);
            Assert::AreEqual (9,  decoded.seconds);
            Assert::AreEqual (16, decoded.goodSectors);
            Assert::IsTrue   (decoded.hasSectors);
        }
    }



    TEST_METHOD (Capture_NoImage_HasThePositionAndNoBytes)
    {
        TrackCaptureResult  capture;
        TrackCaptureResult  decoded;
        std::vector<Byte>   results;



        capture.position = kPosition;

        TrackCaptureTest::BuildResults (capture, (Byte) DiagnosticStatus::Canceled, kSlot, kDrive, results);

        Assert::AreEqual<size_t> (TrackCaptureTest::kResultsHeaderSize, results.size());
        Assert::AreEqual (S_OK, TrackCaptureTest::DecodeResults (results, decoded));
        Assert::AreEqual (kPosition, decoded.position);
        Assert::IsTrue (decoded.woz.empty());
    }
};
