#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IAppleDiagnostic.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"



class DiagnosticReport;





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedReading
//
//  One CMDDTSPEEDR reading: the time since the run started, in
//  milliseconds, and the drive's speed in revolutions a minute.
//
////////////////////////////////////////////////////////////////////////////////

struct SpeedReading
{
    int64_t  timeMs = 0;
    double   rpm    = 0.0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedRange
//
//  The lowest and highest speeds of a whole run, which can be longer than the
//  readings that are saved. A run saved by an earlier version has zeros.
//
////////////////////////////////////////////////////////////////////////////////

struct SpeedRange
{
    double  lowest  = 0.0;
    double  highest = 0.0;

    bool  IsRecorded () const { return highest > 0.0; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedTest
//
//  The drive speed test. The Apple times revolutions in CPU cycles and sends
//  CMDDTSPEEDR about once a second: a byte with the revolutions timed, then
//  3 bytes with their total cycles, low byte first. DecodeReading converts a
//  payload to RPM with TrackMeasures::kCyclesPerMs. The test stores nothing
//  after the results header, and writes nothing to the disk.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedTest : public IAppleDiagnostic
{
public:
    static constexpr Byte    kTestId             = 1;
    static constexpr Byte    kModuleId           = 6;
    static constexpr size_t  kReadingPayloadSize = 4;
    static constexpr size_t  kResultsHeaderSize  = 8;
    static constexpr Byte    kMaxStatus          = 6;
    static constexpr double  kMsPerMinute        = 60000.0;

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Drive speed"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return false; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    static HRESULT  DecodeReading  (std::span<const Byte> payload, double & outRpm);

    //  The time the reading's revolutions took, in milliseconds of the
    //  Apple's clock. ERROR_INVALID_DATA for a payload that isn't 4 bytes.
    static HRESULT  DecodeDuration (std::span<const Byte> payload, double & outMs);

    //  The results area of a saved run. The Apple stores nothing after the
    //  header, so the PC adds a record for each reading: its time in
    //  milliseconds after the first reading, and its speed in thousandths of
    //  an RPM, each as a 32-bit word. The range is in the last four bytes of the
    //  header, in hundredths of an RPM, each as 16 bits.
    static constexpr size_t  kReadingRecordSize = 2 * ResultsBytes::kWordSize;
    static constexpr double  kRpmScale          = 1000.0;
    static constexpr double  kRangeScale        = 100.0;
    static constexpr double  kRangeRounding     = 10.0;
    static constexpr long    kRangeUnits        = 10;

    static void        BuildResults (const std::deque<SpeedReading> & readings, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults, const SpeedRange & range = {});
    static SpeedRange  DecodeRange  (std::span<const Byte> results);

    static HRESULT  DecodeReadings (std::span<const Byte> results, std::vector<SpeedReading> & outReadings);

    //  The speed a saved report is judged by. A suite's completed measurement
    //  is the mean of its readings. A test the user stopped is as
    //  DriveSpeedRun::TryGetResult has it. False for any other report.
    static bool     TryGetResultRpm (const DiagnosticReport & report, double & outRpm);

private:
    static constexpr size_t  kOffsetTestId   = 0;
    static constexpr size_t  kOffsetStatus   = 1;
    static constexpr size_t  kOffsetSlot     = 2;
    static constexpr size_t  kOffsetDrive    = 3;
    static constexpr size_t  kOffsetLowest   = 4;
    static constexpr size_t  kOffsetHighest  = 6;
    static constexpr size_t  kOffsetCycles   = 1;
    static constexpr int     kBitsPerByte    = 8;
    static constexpr int     kCycleByteCount = 3;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedRun
//
//  The readings of one run over the last kWindowMs, with the latest, lowest,
//  highest, and mean RPM among them. The caller passes each reading's time,
//  so no clock is read here. A reading is dropped once a newer one is more
//  than kWindowMs after it. GetRange has the dropped readings too.
//
//  A run has a result once its readings cover kResultMs: the mean of the
//  readings in the last kResultMs. The speed is often adjusted during a run, so
//  the earlier readings aren't part of it.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedRun
{
public:
    static constexpr int64_t  kWindowMs = 60000;
    static constexpr int64_t  kResultMs = 10000;

    struct Summary
    {
        double  latest = 0.0;
        double  min    = 0.0;
        double  max    = 0.0;
        double  mean   = 0.0;
    };

    void  Add   (int64_t timeMs, double rpm);
    void  Clear ();

    bool  IsEmpty       () const { return m_readings.empty(); }
    bool  TryGetSummary (Summary & outSummary) const;

    //  The time the readings have left to cover before the run has a result.
    int64_t  GetRemainingMs () const;
    bool     TryGetResult   (double & outRpm) const;

    const std::deque<SpeedReading> &  GetReadings() const { return m_readings; }
    const SpeedRange               &  GetRange   () const { return m_range; }

private:
    std::deque<SpeedReading>  m_readings;
    SpeedRange                m_range;
};
