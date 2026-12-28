#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"
#include "CassoLink/Session/TrackMeasures.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::DecodeReading
//
//  RPM = revolutions * 60000 * kCyclesPerMs / cycles. A payload that isn't
//  4 bytes, or has no revolutions or no cycles, is ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSpeedTest::DecodeReading (std::span<const Byte> payload, double & outRpm)
{
    HRESULT   hr          = S_OK;
    bool      isWholeSize = payload.size() == kReadingPayloadSize;
    uint32_t  cycles      = 0;
    Byte      revolutions = 0;



    outRpm = 0.0;

    CBREx (isWholeSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    revolutions = payload[0];

    for (int at = kCycleByteCount - 1; at >= 0; at--)
    {
        cycles = (cycles << kBitsPerByte) | payload[kOffsetCycles + (size_t) at];
    }

    CBREx (revolutions != 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (cycles      != 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outRpm = (double) revolutions * kMsPerMinute * TrackMeasures::kCyclesPerMs / (double) cycles;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::DecodeDuration
//
//  The reading's cycles divided by the Apple's cycles in a millisecond.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSpeedTest::DecodeDuration (std::span<const Byte> payload, double & outMs)
{
    HRESULT   hr          = S_OK;
    bool      isWholeSize = payload.size() == kReadingPayloadSize;
    uint32_t  cycles      = 0;



    outMs = 0.0;

    CBREx (isWholeSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (int at = kCycleByteCount - 1; at >= 0; at--)
    {
        cycles = (cycles << kBitsPerByte) | payload[kOffsetCycles + (size_t) at];
    }

    outMs = (double) cycles / TrackMeasures::kCyclesPerMs;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::Decode
//
//  The results header only. ERROR_INVALID_DATA for a header that is short,
//  has another test's id, or has a status that isn't defined. The slot and
//  drive are copied when they are in range.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSpeedTest::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT  hr          = S_OK;
    bool     hasHeader   = results.size() >= kResultsHeaderSize;
    bool     isSpeed     = false;
    bool     statusKnown = false;
    bool     slotValid   = false;
    bool     driveValid  = false;



    CBREx (hasHeader, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isSpeed     = results[kOffsetTestId] == kTestId;
    statusKnown = results[kOffsetStatus] <= kMaxStatus;
    slotValid   = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid  = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    CBREx (isSpeed,     HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (statusKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outReport.testId = kTestId;
    outReport.status = (DiagnosticStatus) results[kOffsetStatus];
    outReport.results.assign (results.begin(), results.end());

    if (slotValid)
    {
        outReport.drive.slot = results[kOffsetSlot];
    }

    if (driveValid)
    {
        outReport.drive.drive = results[kOffsetDrive];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::BuildResults
//
//  The header with the test's id, the status, slot, and drive, then a record
//  for each reading. A reading's time is stored as the milliseconds after the
//  first, and its speed as thousandths of an RPM. The range is rounded to tenths,
//  the precision on screen, so its numbers are the same in a saved run and a
//  live one. An empty range is stored as zeros.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedTest::BuildResults (const std::deque<SpeedReading> & readings, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults, const SpeedRange & range)
{
    int64_t  first   = readings.empty() ? 0 : readings.front().timeMs;
    Word     lowest  = (Word) std::clamp<long> (std::lround (range.lowest  * kRangeRounding) * kRangeUnits, 0, (std::numeric_limits<Word>::max) ());
    Word     highest = (Word) std::clamp<long> (std::lround (range.highest * kRangeRounding) * kRangeUnits, 0, (std::numeric_limits<Word>::max) ());



    outResults.assign (kResultsHeaderSize, 0);

    outResults[kOffsetTestId]      = kTestId;
    outResults[kOffsetStatus]      = status;
    outResults[kOffsetSlot]        = slot;
    outResults[kOffsetDrive]       = drive;
    outResults[kOffsetLowest]      = (Byte) lowest;
    outResults[kOffsetLowest  + 1] = (Byte) (lowest  >> kBitsPerByte);
    outResults[kOffsetHighest]     = (Byte) highest;
    outResults[kOffsetHighest + 1] = (Byte) (highest >> kBitsPerByte);

    for (const SpeedReading & reading : readings)
    {
        ResultsBytes::AppendWord (outResults, (uint32_t) std::clamp<int64_t> (reading.timeMs - first, 0, (std::numeric_limits<uint32_t>::max) ()));
        ResultsBytes::AppendWord (outResults, (uint32_t) std::llround (reading.rpm * kRpmScale));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::DecodeRange
//
//  Zeros for an area that has no header or is another test's.
//
////////////////////////////////////////////////////////////////////////////////

SpeedRange DriveSpeedTest::DecodeRange (std::span<const Byte> results)
{
    SpeedRange  range;
    bool        isSpeed = results.size() >= kResultsHeaderSize && results[kOffsetTestId] == kTestId;



    if (isSpeed)
    {
        range.lowest  = (double) (results[kOffsetLowest]  | (results[kOffsetLowest  + 1] << kBitsPerByte)) / kRangeScale;
        range.highest = (double) (results[kOffsetHighest] | (results[kOffsetHighest + 1] << kBitsPerByte)) / kRangeScale;
    }

    return range;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::DecodeReadings
//
//  The readings after the header. ERROR_INVALID_DATA for an area that has
//  no header, is another test's, or ends in part of a record. A header-only
//  area has no readings.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSpeedTest::DecodeReadings (std::span<const Byte> results, std::vector<SpeedReading> & outReadings)
{
    HRESULT       hr         = S_OK;
    bool          hasHeader  = results.size() >= kResultsHeaderSize;
    bool          isSpeed    = hasHeader && results[kOffsetTestId] == kTestId;
    bool          isWhole    = hasHeader && (results.size() - kResultsHeaderSize) % kReadingRecordSize == 0;
    size_t        offset     = kResultsHeaderSize;
    SpeedReading  reading;



    outReadings.clear();

    CBREx (isSpeed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (; offset < results.size(); offset += kReadingRecordSize)
    {
        reading.timeMs = (int64_t) ResultsBytes::ReadWord (results, offset);
        reading.rpm    = (double) ResultsBytes::ReadWord (results, offset + ResultsBytes::kWordSize) / kRpmScale;

        outReadings.push_back (reading);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest::TryGetResultRpm
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSpeedTest::TryGetResultRpm (const DiagnosticReport & report, double & outRpm)
{
    HRESULT                    hr        = S_OK;
    bool                       hasResult = false;
    bool                       isJudged  = report.testId == kTestId && (report.status == DiagnosticStatus::Complete || report.status == DiagnosticStatus::Canceled);
    std::vector<SpeedReading>  readings;
    DriveSpeedRun              run;
    DriveSpeedRun::Summary     summary;



    outRpm = 0.0;

    BAIL_OUT_IF (!isJudged, S_OK);

    hr = DecodeReadings (report.results, readings);
    CHR (hr);

    for (const SpeedReading & reading : readings)
    {
        run.Add (reading.timeMs, reading.rpm);
    }

    if (report.status == DiagnosticStatus::Canceled)
    {
        hasResult = run.TryGetResult (outRpm);
    }
    else
    {
        hasResult = run.TryGetSummary (summary);
        outRpm    = summary.mean;
    }

Error:
    return hasResult;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedRun::Add
//
//  Appends the reading, then drops each reading more than kWindowMs older
//  than it. A time earlier than the latest reading's is treated as equal to
//  it, so the readings never run backward.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedRun::Add (int64_t timeMs, double rpm)
{
    if (!m_readings.empty() && timeMs < m_readings.back().timeMs)
    {
        timeMs = m_readings.back().timeMs;
    }

    m_readings.push_back (SpeedReading { timeMs, rpm });

    m_range.lowest  = m_range.IsRecorded() ? std::min (m_range.lowest, rpm) : rpm;
    m_range.highest = std::max (m_range.highest, rpm);

    while (m_readings.front().timeMs < timeMs - kWindowMs)
    {
        m_readings.pop_front();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedRun::Clear
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedRun::Clear()
{
    m_readings.clear();
    m_range = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedRun::TryGetSummary
//
//  False, with the summary zeroed, when there are no readings.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSpeedRun::TryGetSummary (Summary & outSummary) const
{
    bool    hasReadings = !m_readings.empty();
    double  total       = 0.0;



    outSummary = Summary {};

    if (hasReadings)
    {
        outSummary.latest = m_readings.back().rpm;
        outSummary.min    = m_readings.front().rpm;
        outSummary.max    = m_readings.front().rpm;

        for (const SpeedReading & reading : m_readings)
        {
            outSummary.min = std::min (outSummary.min, reading.rpm);
            outSummary.max = std::max (outSummary.max, reading.rpm);
            total         += reading.rpm;
        }

        outSummary.mean = total / (double) m_readings.size();
    }

    return hasReadings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedRun::GetRemainingMs
//
////////////////////////////////////////////////////////////////////////////////

int64_t DriveSpeedRun::GetRemainingMs() const
{
    int64_t  covered = m_readings.empty() ? 0 : m_readings.back().timeMs - m_readings.front().timeMs;



    return std::max<int64_t> (kResultMs - covered, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedRun::TryGetResult
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSpeedRun::TryGetResult (double & outRpm) const
{
    bool    hasResult = GetRemainingMs() == 0;
    double  total     = 0.0;
    int     count     = 0;



    outRpm = 0.0;

    if (hasResult)
    {
        for (const SpeedReading & reading : m_readings)
        {
            if (reading.timeMs > m_readings.back().timeMs - kResultMs)
            {
                total += reading.rpm;
                count++;
            }
        }

        outRpm = total / (double) count;
    }

    return hasResult;
}
