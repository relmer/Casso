#include "Pch.h"

#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/CassoLinkClient.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/FailureDiagnosis.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetDriveMap
//
//  A pick whose drive left the map goes to the first drive, and to none
//  with no drives.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetDriveMap (Byte driveMap)
{
    int   picked = GetSelectedDrive();
    auto  found  = m_drives.end();



    m_drives.clear();

    for (int drive = 1; drive <= kDriveCount; drive++)
    {
        if ((driveMap & (1 << (drive - 1))) != 0)
        {
            m_drives.push_back (drive);
        }
    }

    found      = std::find (m_drives.begin(), m_drives.end(), picked);
    m_selected = (found != m_drives.end()) ? (int) (found - m_drives.begin())
               : m_drives.empty()          ? -1
                                           : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetSelectedDrive
//
//  The drive's number, 1 or 2, or 0 with none picked.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPageModel::GetSelectedDrive() const
{
    return (m_selected >= 0 && m_selected < (int) m_drives.size()) ? m_drives[(size_t) m_selected] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectIndex
//
//  The pick changes only while no test runs. The results on the page are of
//  one drive, so a pick of another drive clears them, except for a run that
//  is not saved yet.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectIndex (int index)
{
    if (IsActive() || index < 0 || index >= (int) m_drives.size())
    {
        return;
    }

    if (index != m_selected && !m_isEndUnsaved)
    {
        ClearResults();
    }

    m_selected = index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::ClearResults
//
//  The state of a page before its first test. The options, and the last
//  results read back from the Apple, are not part of it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::ClearResults()
{
    m_run.Clear();
    m_sectors.clear();
    m_diagnosisText.clear();

    m_hasCause = false;
    m_samples.assign ((size_t) QuarterTrackScan::kPositionCount, QuarterTrackSample {});

    m_stepper       = StepperRun {};
    m_alignment     = AlignmentRun {};
    m_reread        = QuarterTrackSample {};
    m_capture       = TrackCaptureResult {};
    m_runLeave      = VerifyFindings {};
    m_pass          = 0;
    m_track         = -1;
    m_phaseTrack    = -1;
    m_leaveTally    = LeavePassTally {};
    m_writtenTracks = 0;
    m_otherTracks   = 0;
    m_hasSecondHalf = false;
    m_isLeaving     = false;

    m_passResults.clear();
    m_halves.fill (PassResults {});
    m_failure.clear();
    m_speedArea.clear();
    m_verifyArea.clear();
    m_scanArea.clear();
    m_stepperArea.clear();
    m_alignArea.clear();

    SetState (DriveTestState::Idle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::Start
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::Start()
{
    if (!CanStart())
    {
        return;
    }

    m_run.Clear();
    m_failure.clear();
    m_kind       = DriveTestKind::Speed;
    m_runDrive   = GetSelectedDrive();
    SetState (DriveTestState::LoadingModule);
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::RequestStop
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::RequestStop()
{
    if (IsActive())
    {
        m_isStopping = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddReading
//
//  A reading that arrives after the run ended is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddReading (int64_t timeMs, double rpm)
{
    if (!IsActive())
    {
        return;
    }

    m_run.Add (timeMs, rpm);
    SetState (DriveTestState::Running);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::Finish
//
//  The speed test ends with no error after Cancel, and after the Apple stops
//  for want of the PC's keepalive. Its Status's count tells a drive that
//  returned no nibble, as with no disk in it, from one whose disk has no
//  address field for sector 0.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::Finish (HRESULT hr, const CassoLinkStatus & status)
{
    bool  canceled = hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED);



    if (!IsActive())
    {
        return;
    }

    if (canceled || (m_isStopping && SUCCEEDED (hr)))
    {
        SetState (DriveTestState::Canceled);
        m_endStatus = DiagnosticStatus::Canceled;
    }
    else if (FAILED (hr))
    {
        Fail (L"The test stopped because the connection was lost.");
    }
    else if (status.error == CassoLinkHost::kErrorNone)
    {
        SetState (DriveTestState::Complete);
        m_endStatus = DiagnosticStatus::Complete;
    }
    else if (status.error == CassoLinkHost::kErrorNotFound && status.done == 0)
    {
        Fail (GetNoDiskText (m_kind), DiagnosticStatus::NoDisk);
    }
    else if (status.error == CassoLinkHost::kErrorNotFound)
    {
        Fail (L"The disk isn't formatted.");
    }
    else if (status.error == CassoLinkHost::kErrorWriteProtected)
    {
        Fail (L"The disk is write-protected, so nothing was written. Remove the write-protect tab or use a different disk.", DiagnosticStatus::WriteProtected);
    }
    else if (status.error == CassoLinkHost::kErrorDrive)
    {
        Fail (L"No 5.25-inch drive controller was found.", DiagnosticStatus::NoDrive);
    }
    else
    {
        Fail (L"The drive test failed.");
    }

    m_isStopping   = false;
    m_isEndUnsaved = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetState
//
//  A run is timed from its start to its end. Results read back from the
//  Apple end with no start, so they have no time.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetState (DriveTestState state)
{
    bool  wasActive = IsActive();



    m_state = state;

    if (!wasActive && IsActive())
    {
        m_clock.Start();
    }
    else if (!wasActive)
    {
        m_clock.Clear();
    }
    else if (!IsActive())
    {
        m_clock.End();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetTimeText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetTimeText (DriveTestKind kind) const
{
    return (kind == m_kind && m_state != DriveTestState::Idle) ? m_clock.GetText() : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetIntroText
//
//  What the test does, or that the computer has no drive for it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetIntroText (DriveTestKind kind) const
{
    std::wstring  text;



    if (m_drives.empty())
    {
        return GetNoDriveText();
    }

    switch (kind)
    {
        case DriveTestKind::Speed:
            text = std::format (L"Put a formatted disk in the drive, then choose Start. Adjust the speed until the reading stays between {:.1f} and {:.1f} RPM.", kTargetLowRpm, kTargetHighRpm);
            break;

        case DriveTestKind::Verify:
            text = L"Formats every track of the disk and reads every sector back. Use a scratch disk.";
            break;

        case DriveTestKind::Stepper:
            text = L"Checks that the head stops on each track. Use a scratch disk.";
            break;

        case DriveTestKind::Alignment:
            text = GetAlignmentInstructionText();
            break;

        case DriveTestKind::Capture:
            text = L"Saves the raw data from one track or quarter track as a WOZ image.";
            break;

        case DriveTestKind::Scan:
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetStatusText
//
//  The state of the last run, which is empty when it was of another test.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetStatusText (DriveTestKind kind) const
{
    std::wstring  text;



    if (kind != m_kind)
    {
        return text;
    }

    if (m_clock.IsPaused())
    {
        return TestClock::kPausedText;
    }

    switch (m_state)
    {
        case DriveTestState::Idle:
            break;

        case DriveTestState::LoadingModule:
            text = m_isStopping ? L"Stopping..." : L"Loading the test...";
            break;

        case DriveTestState::Running:
            text = m_isStopping ? std::wstring (L"Stopping...") : GetRunningText();
            break;

        case DriveTestState::Complete:
            text = GetEndedText();
            break;

        case DriveTestState::Canceled:
            text = (m_kind == DriveTestKind::Speed) ? GetEndedText() : std::wstring (L"Stopped");
            break;

        case DriveTestState::Failed:
            text = m_failure;
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetRunningText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetRunningText() const
{
    std::wstring  text;
    int           tracks    = 0;
    int           positions = 0;



    if (m_isLeaving)
    {
        return std::format (L"Formatting the disk as {}, track {} of {}", GetLeaveFormatName (m_runLeave.leaveFormat), m_track, kLastTrack);
    }

    switch (m_kind)
    {
        case DriveTestKind::Speed:
            text = GetMeasuringText();
            break;

        case DriveTestKind::Verify:
            text = std::format (L"{} track {}, pass {} of {}", m_isPhaseWriting ? L"Writing" : L"Reading", (std::max) (m_phaseTrack, (std::max) (m_track, 0)), (std::max) (m_pass, 1), GetPasses());
            break;

        case DriveTestKind::Stepper:
            tracks    = StepperTest::CountTested (m_stepper.tracks);
            positions = StepperTest::CountTested (m_stepper.positions);
            text      = positions == 0 ? std::format (L"Whole tracks read: {} of {}",   tracks,    StepperTest::kTrackCount)
                                       : std::format (L"Quarter tracks read: {} of {}", positions, StepperTest::kPositionCount);
            break;

        case DriveTestKind::Alignment:
            for (const AlignTrack & track : m_alignment.tracks)
            {
                tracks += track.isTested ? 1 : 0;
            }

            text = std::format (L"Tracks read: {} of {}", tracks, AlignmentTest::kTrackCount);
            break;

        case DriveTestKind::Capture:
            text = std::format (L"Capturing track {}...", GetPositionText (GetCapturePosition()));
            break;

        case DriveTestKind::Scan:
            text = GetScanStateText();
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetMeasuringText
//
//  The countdown to a speed test's result, then that it has one.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetMeasuringText() const
{
    static constexpr int64_t  kMsPerSecond = 1000;



    int64_t       seconds = (m_run.GetRemainingMs() + kMsPerSecond - 1) / kMsPerSecond;
    std::wstring  text    = L"Test complete";

    if (!HasReading())
    {
        text = L"Waiting for the first reading...";
    }
    else if (seconds > 0)
    {
        text = std::format (L"Measuring the speed: {} {} left", seconds, seconds == 1 ? L"second" : L"seconds");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetEndedText
//
//  The result of a test that ended. A speed test ends when it is stopped, and
//  has a result once it has measured for long enough.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetEndedText() const
{
    std::wstring  text = L"Test complete";
    double        rpm  = 0.0;



    if (m_kind == DriveTestKind::Speed)
    {
        return m_run.TryGetResult (rpm) ? std::format (L"Test complete: {:.1f} RPM (average over the last 10 seconds)", rpm) : L"Stopped";
    }

    if (m_kind == DriveTestKind::Capture)
    {
        return FormatCaptureStatus (m_capture);
    }

    switch (GetHealth (m_kind))
    {
        case DriveHealth::Good:     text = L"Passed";                break;
        case DriveHealth::Warning:  text = L"Passed with a warning"; break;
        case DriveHealth::Bad:      text = L"Failed";                break;
        case DriveHealth::Untested:                                  break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestPageModel::GetHealth (DriveTestKind kind) const
{
    DriveHealth  health  = DriveHealth::Untested;
    double       rpm     = 0.0;
    bool         isSpeed = m_kind == DriveTestKind::Speed;
    bool         isEnded = m_state == DriveTestState::Complete || (isSpeed && m_state == DriveTestState::Canceled);



    if (kind != m_kind || !isEnded)
    {
        return health;
    }

    switch (m_kind)
    {
        case DriveTestKind::Speed:
            health = m_run.TryGetResult (rpm) ? DriveTestTreeModel::GetSpeedHealth (rpm) : DriveHealth::Untested;
            break;

        case DriveTestKind::Verify:
            health = DriveTestTreeModel::GetVerifyHealth (m_sectors);
            break;

        case DriveTestKind::Stepper:
            health = DriveTestTreeModel::GetStepperHealth (m_stepper);
            break;

        case DriveTestKind::Alignment:
            health = DriveTestTreeModel::GetAlignmentHealth (m_alignment);
            break;

        case DriveTestKind::Capture:
        case DriveTestKind::Scan:
            break;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::Fail
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::Fail (const std::wstring & message, DiagnosticStatus status)
{
    m_failure    = message;
    SetState (DriveTestState::Failed);
    m_endStatus  = status;
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetNoDiskText
//
//  An empty drive and an unformatted disk both return noise to the alignment
//  test, so that test's message has both.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetNoDiskText (DriveTestKind kind)
{
    return (kind == DriveTestKind::Alignment) ? L"No disk in the drive, or the disk is unformatted." : L"No disk in the drive.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FailStart
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::FailStart (const std::wstring & message)
{
    Fail (message);

    m_isEndUnsaved = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::TryTakeEndedRun
//
//  True once for a run that ended. The page saves the run it takes.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::TryTakeEndedRun (DriveTestKind & outKind)
{
    bool  hasEnded = m_isEndUnsaved;



    if (hasEnded)
    {
        outKind        = m_kind;
        m_isEndUnsaved = false;
    }

    return hasEnded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLatest
//
////////////////////////////////////////////////////////////////////////////////

double DriveTestPageModel::GetLatest() const
{
    DriveSpeedRun::Summary  summary;



    return m_run.TryGetSummary (summary) ? summary.latest : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::IsOnTarget
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::IsOnTarget() const
{
    double  latest = GetLatest();



    return HasReading() && latest >= kTargetLowRpm && latest <= kTargetHighRpm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetNoDriveText
//
//  The model without its ROM's version. An unknown model is "this computer".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetNoDriveText() const
{
    std::wstring  model = m_computerModel.substr (0, m_computerModel.find (L" ("));



    return std::format (L"This {} has no 5.25-inch drive to test.", model.empty() ? L"computer" : model);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetSpeedNotice
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetSpeedNotice() const
{
    bool  hasResult = CanStopSpeed() && HasReading() && m_run.GetRemainingMs() <= 0;



    return hasResult ? L"You can stop at any time, or keep adjusting the speed. The result is the average of the last 10 seconds." : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetStopLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetStopLabel() const
{
    bool  isMeasuring = IsActive() && m_kind == DriveTestKind::Speed && m_run.GetRemainingMs() > 0;



    return isMeasuring ? L"Cancel" : L"Stop";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetRpmText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetRpmText() const
{
    return HasReading() ? FormatRpm (GetLatest()) : std::wstring (L"-- RPM");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatRpm
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatRpm (double rpm)
{
    return std::format (L"{:.1f} RPM", rpm);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetSummaryText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetSummaryText() const
{
    DriveSpeedRun::Summary  summary;



    if (!m_run.TryGetSummary (summary))
    {
        return std::wstring();
    }

    return FormatSpeedSummary (summary, m_run.GetRange());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatSpeedSummary
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatSpeedSummary (const DriveSpeedRun::Summary & summary, const SpeedRange & range)
{
    return range.IsRecorded() ? std::format (L"Lowest {:.1f} and highest {:.1f} RPM over the whole test. Average {:.1f} RPM over the last minute.", range.lowest, range.highest, summary.mean)
                              : std::format (L"Lowest {:.1f}, highest {:.1f}, average {:.1f} RPM over the last minute", summary.min, summary.max, summary.mean);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::HasAlignmentReads
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::HasAlignmentReads() const
{
    bool  hasReads = false;



    for (const AlignTrack & track : m_alignment.tracks)
    {
        for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
        {
            hasReads = hasReads || track.fromAbove[offset].isMade || track.fromBelow[offset].isMade;
        }
    }

    return hasReads;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectPassIndex
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectPassIndex (int index)
{
    if (CanSetOptions() && index >= 0 && index < (int) kPassChoices.size())
    {
        m_passIndex = index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectPattern
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectPattern (int pattern)
{
    if (CanSetOptions() && pattern >= 0 && pattern < kPatternCount)
    {
        m_pattern = pattern;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetNeighborCheck
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetNeighborCheck (bool isOn)
{
    if (CanSetOptions())
    {
        m_isNeighborCheck = isOn;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetPatternByte
//
////////////////////////////////////////////////////////////////////////////////

Byte DriveTestPageModel::GetPatternByte() const
{
    return (Byte) (m_pattern | (m_isNeighborCheck ? TrackVerifyTest::kNeighborCheckBit : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetPassLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveTestPageModel::GetPassLabels()
{
    std::vector<std::wstring>  labels;



    for (int passes : kPassChoices)
    {
        labels.push_back (std::format (L"{}", passes));
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetPatternLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveTestPageModel::GetPatternLabels()
{
    return { L"Track identity", L"Dense", L"Sparse", L"Random", L"Alternating" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveIndex
//
//  m_leave's options for the verify or the stepper test.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveTestPageModel::GetLeaveIndex (DriveTestKind kind)
{
    return kind == DriveTestKind::Stepper ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectLeaveFormat
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectLeaveFormat (DriveTestKind kind, int index)
{
    if (CanSetOptions() && index >= 0 && index <= (int) VerifyLeaveFormat::Dos33)
    {
        m_leave[GetLeaveIndex (kind)].format = (VerifyLeaveFormat) index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetLeaveText
//
//  The text of the field the format has: the volume name for ProDOS, the
//  volume number for DOS 3.3.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetLeaveText (DriveTestKind kind, const std::wstring & text)
{
    LeaveOptions  & options = m_leave[GetLeaveIndex (kind)];



    if (!CanSetOptions())
    {
        return;
    }

    if (options.format == VerifyLeaveFormat::Dos33)
    {
        options.volumeNumber = text;
    }
    else
    {
        options.volumeName = text;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveOptions
//
////////////////////////////////////////////////////////////////////////////////

const DriveTestPageModel::LeaveOptions & DriveTestPageModel::GetLeaveOptions (DriveTestKind kind) const
{
    return m_leave[GetLeaveIndex (kind)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetLeaveText (DriveTestKind kind) const
{
    const LeaveOptions  & options = GetLeaveOptions (kind);



    return options.format == VerifyLeaveFormat::Dos33 ? options.volumeNumber : options.volumeName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveFieldLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetLeaveFieldLabel (DriveTestKind kind) const
{
    return GetLeaveOptions (kind).format == VerifyLeaveFormat::Dos33 ? L"Volume number" : L"Volume name";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveError
//
//  Empty for Don't format, a name ProDOS accepts, or a number from 1 to
//  254.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetLeaveError (DriveTestKind kind) const
{
    const LeaveOptions  & options = GetLeaveOptions (kind);
    std::wstring          error;
    int                   number  = 0;
    bool                  isDigit = !options.volumeNumber.empty() && options.volumeNumber.size() <= kVolumeDigits &&
                                    std::all_of (options.volumeNumber.begin(), options.volumeNumber.end(), [] (wchar_t ch) { return ch >= L'0' && ch <= L'9'; });



    if (options.format == VerifyLeaveFormat::ProDos && !TrackVerifyTest::IsVolumeNameValid (TextEncoding::WideToUtf8 (options.volumeName)))
    {
        error = L"A ProDOS volume name is 1 to 15 letters, digits, and periods, and starts with a letter.";
    }
    else if (options.format == VerifyLeaveFormat::Dos33)
    {
        number = isDigit ? std::stoi (options.volumeNumber) : 0;

        if (number < TrackVerifyTest::kMinVolumeNumber || number > TrackVerifyTest::kMaxVolumeNumber)
        {
            error = std::format (L"A DOS 3.3 volume number is {} to {}.", TrackVerifyTest::kMinVolumeNumber, TrackVerifyTest::kMaxVolumeNumber);
        }
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeave
//
////////////////////////////////////////////////////////////////////////////////

VerifyFindings DriveTestPageModel::GetLeave (DriveTestKind kind) const
{
    const LeaveOptions  & options = GetLeaveOptions (kind);
    VerifyFindings        leave;



    if (!IsLeaveValid (kind))
    {
        return leave;
    }

    leave.leaveFormat = options.format;

    if (options.format == VerifyLeaveFormat::ProDos)
    {
        leave.volumeName = TextEncoding::WideToUtf8 (options.volumeName);
    }
    else if (options.format == VerifyLeaveFormat::Dos33)
    {
        leave.volumeNumber = std::stoi (options.volumeNumber);
    }

    return leave;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveTestPageModel::GetLeaveLabels()
{
    return { L"Don't format", GetLeaveFormatName (VerifyLeaveFormat::ProDos), GetLeaveFormatName (VerifyLeaveFormat::Dos33) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLeaveFormatName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetLeaveFormatName (VerifyLeaveFormat format)
{
    std::wstring  text;



    switch (format)
    {
        case VerifyLeaveFormat::None:   text = L"not formatted"; break;
        case VerifyLeaveFormat::ProDos: text = L"ProDOS";        break;
        case VerifyLeaveFormat::Dos33:  text = L"DOS 3.3";       break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetHalfSectors
//
//  GetSectors' sectors, each with half `half`'s latest result, 1 or 2. A
//  verify the page didn't run, as one applied from stored results, has its
//  sectors as the first half.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<VerifySector> DriveTestPageModel::GetHalfSectors (int half) const
{
    std::vector<VerifySector>  sectors = m_sectors;
    const PassResults        & results = m_halves[half == 2 ? 1 : 0];



    if (half != 2 && results.empty())
    {
        return sectors;
    }

    for (size_t at = 0; at < sectors.size(); at++)
    {
        sectors[at].result = at < results.size() ? results[at] : VerifyResult::NotTested;
    }

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetVerifyFindings
//
//  The format pass's outcome is from LeavePassTally. The oxide rule and the
//  cause of the failures are the verify's.
//
////////////////////////////////////////////////////////////////////////////////

VerifyFindings DriveTestPageModel::GetVerifyFindings (DriveTestKind kind) const
{
    VerifyFindings          findings = (m_kind == kind) ? m_runLeave : VerifyFindings {};
    FailureDiagnosisResult  diagnosis;



    if (m_kind != kind)
    {
        return findings;
    }

    findings.isOxideShedding = kind == DriveTestKind::Verify && TrackVerifyTest::IsOxideShedding (m_passResults);

    if (kind == DriveTestKind::Verify)
    {
        diagnosis = FailureDiagnosis::Classify (m_passResults, TrackVerifyTest::GetMidpointPass (GetPasses()), false);

        findings.cause      = diagnosis.cause;
        findings.spotCount  = (int) diagnosis.spots.size();
        findings.spotTrack  = diagnosis.spots.empty() ? 0 : diagnosis.spots.front().track;
        findings.spotSector = diagnosis.spots.empty() ? 0 : diagnosis.spots.front().sector;
    }

    if (findings.leaveFormat != VerifyLeaveFormat::None)
    {
        findings.formatOutcome = m_leaveTally.GetOutcome();
    }

    return findings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatFailureCause
//
//  The diagnosis line, or empty for a run with no failures. The run to do
//  next is in DiskDiagnosisText, since it depends on the runs on other disks.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatFailureCause (const VerifyFindings & findings)
{
    std::wstring  text;



    switch (findings.cause)
    {
        case FailureCause::BadSpot:
            text = findings.spotCount > 1
                 ? std::format (L"Likely cause: bad spots on the disk (track {}, sector {}, and {} more).", findings.spotTrack, findings.spotSector, findings.spotCount - 1)
                 : std::format (L"Likely cause: a bad spot on the disk (track {}, sector {}).", findings.spotTrack, findings.spotSector);
            break;

        case FailureCause::Drive:
            text = L"Likely cause: the drive.";
            break;

        case FailureCause::OffCenterDisk:
            text = L"Likely cause: the disk sat off center. The errors cleared after it was put back.";
            break;

        case FailureCause::Undetermined:
            text = kUndeterminedText;
            break;

        case FailureCause::None:
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatVerifyFindings
//
//  A line for the cause of the failures, a line for the oxide warning, and
//  a line for how the disk was left. Empty when the run has no finding.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatVerifyFindings (const VerifyFindings & findings)
{
    std::wstring  text   = FormatFailureCause (findings);
    std::wstring  format = GetLeaveFormatName (findings.leaveFormat);
    std::wstring  volume = findings.leaveFormat == VerifyLeaveFormat::ProDos
                         ? L"/" + TextEncoding::Utf8ToWide (findings.volumeName)
                         : std::format (L"{}", findings.volumeNumber);



    if (findings.isOxideShedding)
    {
        text = JoinLines (text, L"More sectors failed on each of the last passes, on tracks that passed at first. The disk's coating may be wearing off.");
    }

    if (findings.leaveFormat == VerifyLeaveFormat::None || findings.formatOutcome == VerifyFormatOutcome::NotRun)
    {
        return text;
    }

    if (!text.empty())
    {
        text += L"\n";
    }

    text += findings.formatOutcome == VerifyFormatOutcome::Ready
          ? std::format (L"The disk was left formatted as {}, volume {}.", format, volume)
          : std::format (L"Formatting the disk as {} failed, so it may not open.", format);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::ResetSectors
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::ResetSectors()
{
    m_sectors.assign (TrackVerifyTest::kSectorCount, VerifySector {});

    for (int index = 0; index < TrackVerifyTest::kSectorCount; index++)
    {
        m_sectors[(size_t) index].track  = index / TrackVerifyTest::kSectorsPerTrack;
        m_sectors[(size_t) index].sector = index % TrackVerifyTest::kSectorsPerTrack;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::StartVerify
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::StartVerify()
{
    if (!CanStart())
    {
        return;
    }

    ResetSectors();
    m_failure.clear();
    m_kind       = DriveTestKind::Verify;
    m_runDrive   = GetSelectedDrive();
    SetState (DriveTestState::LoadingModule);
    m_pass          = 0;
    m_track         = -1;
    m_phaseTrack    = -1;
    m_writtenTracks = 0;
    m_otherTracks   = 0;
    m_isStopping    = false;

    ResetLeave (DriveTestKind::Verify);
    m_passResults.assign ((size_t) GetPasses(), PassResults ((size_t) TrackVerifyTest::kSectorCount, VerifyResult::NotTested));
    m_halves.fill (PassResults ((size_t) TrackVerifyTest::kSectorCount, VerifyResult::NotTested));
    m_hasSecondHalf = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddTrackResults
//
//  Results that arrive after the run ended, or for a track out of range, are
//  dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddTrackResults (int pass, int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results)
{
    VerifySector  * sector   = nullptr;
    size_t          at       = (size_t) (track * TrackVerifyTest::kSectorsPerTrack);
    int             midpoint = TrackVerifyTest::GetMidpointPass (GetPasses());
    size_t          half     = (midpoint > 0 && pass >= midpoint) ? 1 : 0;



    if (!IsActive() || track < 0 || track >= TrackVerifyTest::kTrackCount)
    {
        return;
    }

    if (pass == kLeavePass)
    {
        AddLeaveTrack (track, results);
        return;
    }

    if (m_kind != DriveTestKind::Verify)
    {
        return;
    }

    m_writtenTracks &= ~(1ull << track);

    for (int index = 0; index < TrackVerifyTest::kSectorsPerTrack; index++)
    {
        if (pass >= 1 && pass <= (int) m_passResults.size())
        {
            m_passResults[(size_t) pass - 1][at + (size_t) index] = results[(size_t) index];
        }

        m_halves[half][at + (size_t) index] = results[(size_t) index];
    }

    m_hasSecondHalf = m_hasSecondHalf || half == 1;

    for (int index = 0; index < TrackVerifyTest::kSectorsPerTrack; index++)
    {
        sector         = &m_sectors[(size_t) (track * TrackVerifyTest::kSectorsPerTrack + index)];
        sector->result = results[(size_t) index];

        if (TrackVerifyTest::IsFailure (sector->result))
        {
            sector->failures     = (std::min) (sector->failures + 1, TrackVerifyTest::kMaxFailureCount);
            sector->failedResult = sector->result;
        }
    }

    m_pass  = pass;
    m_track = track;
    SetState (DriveTestState::Running);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddTrackReread
//
//  The failure counts have one failure for a pass, however many of its reads
//  fail.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddTrackReread (int pass, int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results)
{
    int     midpoint = TrackVerifyTest::GetMidpointPass (GetPasses());
    size_t  half     = (midpoint > 0 && pass >= midpoint) ? 1 : 0;
    bool    isKnown  = IsActive() && m_kind == DriveTestKind::Verify && track >= 0 && track < TrackVerifyTest::kTrackCount && pass >= 1 && pass <= (int) m_passResults.size();



    if (!isKnown)
    {
        return;
    }

    for (size_t index = 0; index < results.size(); index++)
    {
        size_t          at     = (size_t) (track * TrackVerifyTest::kSectorsPerTrack) + index;
        VerifyResult  & result = m_passResults[(size_t) pass - 1][at];



        if (TrackVerifyTest::IsFailure (result) || !TrackVerifyTest::IsFailure (results[index]))
        {
            continue;
        }

        result                     = results[index];
        m_halves[half][at]         = results[index];
        m_sectors[at].result       = results[index];
        m_sectors[at].failures     = (std::min) (m_sectors[at].failures + 1, TrackVerifyTest::kMaxFailureCount);
        m_sectors[at].failedResult = results[index];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddLeaveTrack
//
//  A track of the pass that leaves the disk formatted, in a verify or a
//  stepper test that has one.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddLeaveTrack (int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results)
{
    if ((m_kind != DriveTestKind::Verify && m_kind != DriveTestKind::Stepper) || m_runLeave.leaveFormat == VerifyLeaveFormat::None)
    {
        return;
    }

    m_leaveTally.AddTrack (track, results);

    m_isLeaving = true;
    m_track     = track;
    SetState (DriveTestState::Running);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::ResetLeave
//
//  The run takes its options from the test's "Leave the disk formatted
//  as".
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::ResetLeave (DriveTestKind kind)
{
    m_runLeave   = GetLeave (kind);
    m_leaveTally = LeavePassTally {};
    m_isLeaving  = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetTrackPhase
//
//  A data request, phase TrackVerifyTest::kPhaseData, is part of the write.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetTrackPhase (int track, int phase)
{
    if (!IsActive() || m_kind != DriveTestKind::Verify || track < 0 || track >= TrackVerifyTest::kTrackCount)
    {
        return;
    }

    m_phaseTrack     = track;
    m_isPhaseWriting = phase == TrackVerifyTest::kPhaseWrite || phase == TrackVerifyTest::kPhaseData;

    if (m_isPhaseWriting)
    {
        m_writtenTracks |= 1ull << track;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetActiveTrack
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPageModel::GetActiveTrack() const
{
    return (IsActive() && m_kind == DriveTestKind::Verify) ? m_phaseTrack : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetResultText
//
//  A failure after the neighboring track was written has the kind of the
//  failed read in parentheses. A run saved before the retries were added
//  doesn't have it, so it can't be called damage.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetResultText (VerifyResult result)
{
    VerifyResult  readError    = TrackVerifyTest::GetReadError (result);
    bool          hasReadError = readError != VerifyResult::Pass;
    std::wstring  text;



    switch (TrackVerifyTest::GetKind (result))
    {
        case VerifyResult::Pass:               text = L"passed";                                                                                     break;
        case VerifyResult::Missing:            text = L"missing";                                                                                    break;
        case VerifyResult::BadAddressChecksum: text = L"bad address checksum";                                                                       break;
        case VerifyResult::BadDataChecksum:    text = L"bad data checksum";                                                                          break;
        case VerifyResult::NoDataField:        text = L"no data field";                                                                              break;
        case VerifyResult::DataMismatch:       text = L"data mismatch";                                                                              break;
        case VerifyResult::NeighborDamage:     text = hasReadError ? L"damaged when the next track was written" : L"failed after the next track was written"; break;
        case VerifyResult::NeighborMisread:    text = L"misread once after the next track was written";                                              break;
        case VerifyResult::NotTested:          text = L"not tested";                                                                                 break;
    }

    if (hasReadError)
    {
        text += L" (" + GetResultText (readError) + L")";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatFailure
//
//  A failed sector's line. One that passed on a later pass has the failure
//  and that it was on an earlier pass.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatFailure (const VerifySector & sector)
{
    bool          isFailing = TrackVerifyTest::IsFailure (sector.result);
    bool          isKnown   = isFailing || TrackVerifyTest::IsFailure (sector.failedResult);
    std::wstring  text      = isKnown ? GetResultText (isFailing ? sector.result : sector.failedResult) : std::wstring (L"failed");



    return std::format (L"Track {}, sector {}: {}{}", sector.track, sector.sector, text, isFailing ? L"" : L", on an earlier pass");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetConfirmText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetConfirmText() const
{
    return std::format (L"The read/write test erases every track of the disk in drive {}. Everything on it will be lost.\n\nErase the disk and test it?", GetSelectedDrive());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetVerifySummaryText
//
//  Empty until a sector is tested.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetVerifySummaryText() const
{
    std::wstring  text = FormatVerifySummary (m_sectors);



    if (m_kind != DriveTestKind::Verify)
    {
        return text;
    }

    if (m_hasSecondHalf)
    {
        text = JoinLines (text, FormatHalvesSummary (GetHalfSectors (1), GetHalfSectors (2)));
    }

    if (!IsActive())
    {
        text = JoinLines (text, FormatVerifyFindings (GetVerifyFindings (DriveTestKind::Verify)));
        text = JoinLines (text, m_diagnosisText);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatHalvesSummary
//
//  The sectors passed in each half: the passes before the midpoint, and
//  the passes from it, with every sector half a sector later.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatHalvesSummary (const std::vector<VerifySector> & firstHalf, const std::vector<VerifySector> & secondHalf)
{
    VerifyTotals  first;
    VerifyTotals  second;



    TrackVerifyTest::ComputeTotals (firstHalf,  first);
    TrackVerifyTest::ComputeTotals (secondHalf, second);

    return std::format (L"In their original places, {} of {} sectors passed. With each sector half a sector later, {} of {} passed.",
                        first.sectorsPassed, first.sectorsTested, second.sectorsPassed, second.sectorsTested);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::JoinLines
//
//  `first` and `second` on lines of their own, either of which may be
//  empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::JoinLines (const std::wstring & first, const std::wstring & second)
{
    return (first.empty() || second.empty()) ? first + second : first + L"\n" + second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatVerifySummary
//
//  A sector that failed on any pass isn't counted as passed. Empty until a
//  sector is tested.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatVerifySummary (const std::vector<VerifySector> & sectors)
{
    VerifyTotals  totals;



    TrackVerifyTest::ComputeTotals (sectors, totals);

    if (totals.sectorsTested == 0)
    {
        return std::wstring();
    }

    return std::format (L"{} of {} sectors passed. {} {} across all passes.", totals.sectorsTested - totals.sectorsFailed, totals.sectorsTested, totals.totalFailures, totals.totalFailures == 1 ? L"failure" : L"failures");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetFailureListText
//
//  A line for each sector that failed on any pass, by track then sector.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetFailureListText() const
{
    return FormatFailureList (m_sectors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatFailureList
//
//  A line for each sector that failed on any pass, by track then sector.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatFailureList (const std::vector<VerifySector> & sectors)
{
    std::wstring  text;
    int           listed = 0;
    int           rest   = 0;



    for (const VerifySector & sector : sectors)
    {
        if (!TrackVerifyTest::HasFailure (sector))
        {
            continue;
        }

        if (listed == kMaxFailureLines)
        {
            rest++;
            continue;
        }

        if (!text.empty())
        {
            text += L"\n";
        }

        text += FormatFailure (sector);
        listed++;
    }

    if (rest > 0)
    {
        text += std::format (L"\nand {} more", rest);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::StartScan
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::StartScan()
{
    if (!CanStart())
    {
        return;
    }

    m_samples.assign ((size_t) QuarterTrackScan::kPositionCount, QuarterTrackSample {});
    m_reread = QuarterTrackSample {};
    m_failure.clear();
    m_kind       = DriveTestKind::Scan;
    m_runDrive   = GetSelectedDrive();
    SetState (DriveTestState::LoadingModule);
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddScanSamples
//
//  Samples that arrive after the run ended, or for a position out of range,
//  are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddScanSamples (const std::vector<QuarterTrackSample> & samples)
{
    if (!IsActive() || m_kind != DriveTestKind::Scan)
    {
        return;
    }

    for (const QuarterTrackSample & sample : samples)
    {
        if (sample.position == QuarterTrackScan::kRereadPosition)
        {
            m_reread = sample;
        }
        else if (sample.position >= 0 && sample.position < QuarterTrackScan::kPositionCount)
        {
            m_samples[(size_t) sample.position] = sample;
        }
    }

    SetState (DriveTestState::Running);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectPosition
//
//  The selection moves while a scan runs as well. It changes only the
//  position in the readout.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectPosition (int position)
{
    if (position >= 0 && position < QuarterTrackScan::kPositionCount)
    {
        m_selectedPosition = position;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetFindings
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::GetFindings (std::vector<QuarterTrackFinding> & outFindings) const
{
    QuarterTrackScan::FindFindings (m_samples, m_reread, outFindings);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetScannedCount
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPageModel::GetScannedCount() const
{
    return (int) std::count_if (m_samples.begin(), m_samples.end(), [] (const QuarterTrackSample & sample) { return sample.isScanned; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetPositionText
//
//  A position as a track with its quarter, such as "17.25".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetPositionText (int position)
{
    return std::format (L"{}", (double) position / QuarterTrackScan::kPositionsPerTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetScanStateText
//
//  Once every position is read, the Apple reads track 0 again before the
//  scan ends.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetScanStateText() const
{
    std::wstring  text;
    int           scanned = GetScannedCount();



    if (m_kind != DriveTestKind::Scan || m_state == DriveTestState::Idle)
    {
        return m_drives.empty() ? std::wstring() : std::wstring (L"The scan reads every quarter track and writes nothing to the disk.");
    }

    switch (m_state)
    {
        case DriveTestState::Idle:
            break;

        case DriveTestState::LoadingModule:
            text = m_isStopping ? L"Stopping..." : L"Loading the test...";
            break;

        case DriveTestState::Running:
            text = m_isStopping                                 ? std::wstring (L"Stopping...")
                 : scanned == QuarterTrackScan::kPositionCount ? std::wstring (L"Reading track 0 again...")
                                                                : std::format (L"{} of {} positions read.", scanned, QuarterTrackScan::kPositionCount);
            break;

        case DriveTestState::Complete:
            text = L"The scan ended.";
            break;

        case DriveTestState::Canceled:
            text = L"Stopped.";
            break;

        case DriveTestState::Failed:
            text = m_failure;
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetScanText
//
//  A position's counts and strength.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetScanText (int position) const
{
    const QuarterTrackSample  & sample   = m_samples[(size_t) position];
    std::wstring                track    = GetPositionText (position);
    int                         percent  = (int) std::lround (sample.strength * 100.0f);



    if (!sample.isScanned)
    {
        return std::format (L"Track {}: not scanned", track);
    }

    if (sample.hasNoSync)
    {
        return std::format (L"Track {}: no address fields found", track);
    }

    return std::format (L"Track {}: {}% strength, {} address fields, {} with a good checksum", track, percent, sample.prologues, sample.goodFields);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetFindingsText
//
//  Empty until a scan ends; then a line for each finding, or one line when
//  there are none.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetFindingsText() const
{
    std::vector<QuarterTrackFinding>  findings;
    std::wstring                      text;
    int                               listed = 0;



    if (m_kind != DriveTestKind::Scan || m_state != DriveTestState::Complete)
    {
        return std::wstring();
    }

    GetFindings (findings);

    if (findings.empty())
    {
        return L"Every track is centered, and track 0 read the same at the end.";
    }

    for (const QuarterTrackFinding & finding : findings)
    {
        if (listed == kMaxFindingLines)
        {
            text += std::format (L"\nand {} more", findings.size() - (size_t) listed);
            break;
        }

        if (!text.empty())
        {
            text += L"\n";
        }

        text += TextEncoding::NarrowToWide (QuarterTrackScan::GetFindingText (finding));
        listed++;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::StartStepper
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::StartStepper()
{
    if (!CanStart())
    {
        return;
    }

    StepperTest::InitRun (m_stepper);
    ResetLeave (DriveTestKind::Stepper);
    m_failure.clear();
    m_kind       = DriveTestKind::Stepper;
    m_runDrive   = GetSelectedDrive();
    SetState (DriveTestState::LoadingModule);
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddStepReplies
//
//  The replies of a stepper test or an alignment test, by the kind of run.
//  Replies that arrive after the run ended are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddStepReplies (const std::vector<std::vector<Byte>> & payloads)
{
    HRESULT  hr          = S_OK;
    bool     isAlignment = m_kind == DriveTestKind::Alignment;



    if (!IsActive() || (m_kind != DriveTestKind::Stepper && !isAlignment) || payloads.empty())
    {
        return;
    }

    for (const std::vector<Byte> & payload : payloads)
    {
        hr = isAlignment ? AlignmentTest::DecodeReply (payload, m_alignment) : StepperTest::DecodeReply (payload, m_stepper);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    SetState (DriveTestState::Running);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetStepperFindingsText
//
//  Empty until a stepper test ends.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetStepperFindingsText() const
{
    if (m_kind != DriveTestKind::Stepper || m_state != DriveTestState::Complete)
    {
        return std::wstring();
    }

    return JoinLines (FormatStepperFindings (m_stepper), FormatVerifyFindings (GetVerifyFindings (DriveTestKind::Stepper)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatStepperFindings
//
//  A line for each finding, up to kMaxFindingLines and a count of the rest,
//  or the healthy text when there are none. Empty for a run with nothing
//  tested.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatStepperFindings (const StepperRun & run)
{
    std::vector<StepFinding>  findings;
    std::wstring              text;
    int                       listed = 0;



    if (!StepperTest::HasTested (run))
    {
        return std::wstring();
    }

    StepperTest::FindFindings (run, findings);

    if (findings.empty())
    {
        return TextEncoding::NarrowToWide (StepperTest::GetHealthyText()) + L".";
    }

    for (const StepFinding & finding : findings)
    {
        if (listed == kMaxFindingLines)
        {
            text += std::format (L"\nand {} more", findings.size() - (size_t) listed);
            break;
        }

        if (!text.empty())
        {
            text += L"\n";
        }

        text += TextEncoding::NarrowToWide (StepperTest::GetFindingText (finding));
        listed++;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatStepperSummary
//
//  The tracks and positions tested, such as "35 tracks and 140 positions
//  tested.", or the tracks alone when no quarter track was.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatStepperSummary (const StepperRun & run)
{
    int  tracks    = StepperTest::CountTested (run.tracks);
    int  positions = StepperTest::CountTested (run.positions);



    if (tracks > 0 && positions == 0)
    {
        return std::format (L"{} {} tested.", tracks, tracks == 1 ? L"track" : L"tracks");
    }

    return std::format (L"{} {} and {} {} tested.", tracks, tracks == 1 ? L"track" : L"tracks", positions, positions == 1 ? L"position" : L"positions");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::StartAlignment
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::StartAlignment()
{
    if (!CanStart())
    {
        return;
    }

    AlignmentTest::InitRun (m_alignment);
    m_failure.clear();
    m_kind       = DriveTestKind::Alignment;
    m_runDrive   = GetSelectedDrive();
    SetState (DriveTestState::LoadingModule);
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetAlignmentInstructionText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetAlignmentInstructionText()
{
    return L"Use a commercial disk without copy protection. The alignment test only reads it.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetAlignmentLines
//
//  No line is shown until an alignment test ends.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPageModel::AlignmentLines DriveTestPageModel::GetAlignmentLines() const
{
    AlignmentLines  lines;



    if (m_kind == DriveTestKind::Alignment && m_state == DriveTestState::Complete)
    {
        lines = GetAlignmentLines (m_alignment);
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetAlignmentLines
//
//  The lines of a run's findings. A disk that can't be used has one line,
//  in red.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPageModel::AlignmentLines DriveTestPageModel::GetAlignmentLines (const AlignmentRun & run)
{
    AlignmentLines   lines;
    AlignmentResult  result;



    AlignmentTest::Evaluate (run, result);

    if (!result.isUsable)
    {
        lines[0].text    = TextEncoding::Utf8ToWide (AlignmentTest::GetUnusableText());
        lines[0].level   = AlignLevel::Red;
        lines[0].isShown = true;

        return lines;
    }

    for (size_t index = 0; index < result.findings.size(); index++)
    {
        lines[index].text    = TextEncoding::Utf8ToWide (AlignmentTest::GetFindingText (result.findings[index]));
        lines[index].level   = result.findings[index].level;
        lines[index].isShown = true;
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetPromptTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetPromptTitle() const
{
    std::wstring  title = L"Read/write test";



    if (m_kind == DriveTestKind::Stepper)
    {
        title = L"Stepper test";
    }
    else if (m_kind == DriveTestKind::Alignment)
    {
        title = L"Alignment test";
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectCaptureTrack
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectCaptureTrack (int track)
{
    if (CanSetOptions() && track >= 0 && track < QuarterTrackScan::kTrackCount)
    {
        m_captureTrack = track;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectCaptureQuarter
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectCaptureQuarter (int quarter)
{
    if (CanSetOptions() && quarter >= 0 && quarter < QuarterTrackScan::kPositionsPerTrack)
    {
        m_captureQuarter = quarter;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::StartCapture
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::StartCapture()
{
    if (!CanStart())
    {
        return;
    }

    m_capture = TrackCaptureResult {};
    m_failure.clear();
    m_kind       = DriveTestKind::Capture;
    m_runDrive   = GetSelectedDrive();
    SetState (DriveTestState::LoadingModule);
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FinishCapture
//
//  ERROR_INVALID_DATA is a read in which no revolution repeats, as an
//  unformatted track or an empty drive reads.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::FinishCapture (HRESULT hr, const TrackCaptureResult & result)
{
    if (!IsActive() || m_kind != DriveTestKind::Capture)
    {
        return;
    }

    if (hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED))
    {
        SetState (DriveTestState::Canceled);
        m_endStatus = DiagnosticStatus::Canceled;
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
    {
        Fail (L"Nothing was found to capture. The track may be unformatted, or the drive may be empty.");
    }
    else if (FAILED (hr))
    {
        Fail (L"The capture failed.");
    }
    else
    {
        m_capture   = result;
        SetState (DriveTestState::Complete);
        m_endStatus = DiagnosticStatus::Complete;
    }

    m_isStopping   = false;
    m_isEndUnsaved = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetTrackLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveTestPageModel::GetTrackLabels()
{
    std::vector<std::wstring>  labels;



    for (int track = 0; track < QuarterTrackScan::kTrackCount; track++)
    {
        labels.push_back (std::format (L"Track {}", track));
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetQuarterLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveTestPageModel::GetQuarterLabels()
{
    return { L"+ 0", L"+ 0.25", L"+ 0.5", L"+ 0.75" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetCaptureFileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetCaptureFileName() const
{
    return std::format (L"Track {}.woz", GetPositionText (m_capture.position));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatCaptureSummary
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatCaptureSummary (const TrackCaptureResult & capture)
{
    std::wstring  text = FormatCaptureStatus (capture) + L": " + FormatCaptureDetail (capture);



    if (capture.seconds > 0)
    {
        text += std::format (L"\nThe capture took {} {}.", capture.seconds, capture.seconds == 1 ? L"second" : L"seconds");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatCaptureStatus
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatCaptureStatus (const TrackCaptureResult & capture)
{
    return std::format (L"Track {} captured", GetPositionText (capture.position));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatCaptureDetail
//
//  A line each for the size of the track, how many reads match, and the sectors
//  that pass. A capture saved with no reads has the size only.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::FormatCaptureDetail (const TrackCaptureResult & capture)
{
    constexpr int  kSectors = TrackVerifyTest::kSectorsPerTrack;
    int            errors   = kSectors - capture.goodSectors;
    std::wstring   text     = std::format (L"{} nibbles, {} bits.", capture.nibbleCount, capture.bitCount);



    if (capture.readCount == 0)
    {
        return text;
    }

    if (capture.matchCount == capture.readCount)
    {
        text += std::format (L"\nAll {} reads of the track match.", capture.readCount);
    }
    else if (capture.matchCount > 1)
    {
        text += std::format (L"\n{} of the {} reads of the track match.", capture.matchCount, capture.readCount);
    }
    else
    {
        text += std::format (L"\nThe {} reads of the track are all different, so the capture may have errors.", capture.readCount);
    }

    if (!capture.hasSectors)
    {
        text += L"\nThe track has no standard sectors to check for errors.";
    }
    else if (errors == 0)
    {
        text += std::format (L"\nAll {} sectors were read with no errors.", kSectors);
    }
    else
    {
        text += std::format (L"\n{} of {} sectors {} errors.", errors, kSectors, errors == 1 ? L"has" : L"have");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FindArea
//
//  The stored area for a test id, or null for an id that isn't a drive test's.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> * DriveTestPageModel::FindArea (Byte testId)
{
    std::vector<Byte>  * area = nullptr;



    switch (testId)
    {
        case DriveSpeedTest::kTestId:   area = &m_speedArea;  break;
        case TrackVerifyTest::kTestId:  area = &m_verifyArea; break;
        case QuarterTrackScan::kTestId: area = &m_scanArea;    break;
        case StepperTest::kTestId:      area = &m_stepperArea; break;
        case AlignmentTest::kTestId:    area = &m_alignArea;   break;
        default:                        area = nullptr;        break;
    }

    return area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetArea
//
//  A capture's area is empty.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<Byte> & DriveTestPageModel::GetArea (DriveTestKind kind) const
{
    static const std::vector<Byte>  kNone;



    switch (kind)
    {
        case DriveTestKind::Speed:   return m_speedArea;
        case DriveTestKind::Verify:  return m_verifyArea;
        case DriveTestKind::Scan:    return m_scanArea;
        case DriveTestKind::Stepper:   return m_stepperArea;
        case DriveTestKind::Alignment: return m_alignArea;
        default:                       return kNone;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetResultsArea
//
//  An area for a test id that isn't a drive test's is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetResultsArea (const std::vector<Byte> & area)
{
    std::vector<Byte>  * kept = area.empty() ? nullptr : FindArea (area[0]);



    if (kept != nullptr)
    {
        *kept = area;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::ApplyStoredResults
//
//  The Apple finishes a verify, a scan, or a stepper test when the link drops, and stores its
//  results. The area read on connect replaces the section's results, and
//  the run ends with the area's status. A speed test's area has no
//  readings, so it is stored for the report and the page displays nothing
//  new. An area with the status Running is from a test the Apple didn't
//  finish, and is dropped. The session stores the area it read until the
//  next connect, so each area is applied once: the same area again is
//  dropped, and a run that ended since then isn't replaced by it.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::ApplyStoredResults (const std::vector<Byte> & area)
{
    HRESULT                          hr       = S_OK;
    std::vector<Byte>              * kept     = nullptr;
    std::vector<VerifySector>        sectors;
    std::vector<QuarterTrackSample>  samples;
    QuarterTrackSample               reread;
    StepperRun                       stepper;
    AlignmentRun                     alignment;
    bool                             isActive = IsActive();
    bool                             hasEnd   = area.size() >= DriveSpeedTest::kResultsHeaderSize;
    bool                             isNew    = false;
    bool                             isSpeed  = false;
    bool                             isShown  = false;
    DiagnosticStatus                 status   = DiagnosticStatus::Running;



    CBR (!isActive);
    CBR (hasEnd);

    isNew = area != m_lastStored;
    CBR (isNew);

    m_lastStored = area;

    kept   = FindArea (area[0]);
    status = (DiagnosticStatus) area[1];
    hasEnd = status != DiagnosticStatus::Running && status <= DiagnosticStatus::NoDrive;
    CBR (kept != nullptr);
    CBR (hasEnd);

    isNew = *kept != area;
    CBR (isNew);

    isSpeed = kept == &m_speedArea;

    if (isSpeed)
    {
        *kept = area;
    }

    CBR (!isSpeed);

    if (kept == &m_verifyArea)
    {
        hr = TrackVerifyTest::DecodeLatest (area, sectors);
        CHR (hr);

        m_sectors = std::move (sectors);
        m_kind    = DriveTestKind::Verify;
    }
    else if (kept == &m_stepperArea)
    {
        hr = StepperTest::DecodeResults (area, stepper);
        CHR (hr);

        m_stepper = std::move (stepper);
        m_kind    = DriveTestKind::Stepper;
    }
    else if (kept == &m_alignArea)
    {
        hr = AlignmentTest::DecodeResults (area, alignment);
        CHR (hr);

        m_alignment = std::move (alignment);
        m_kind      = DriveTestKind::Alignment;
    }
    else
    {
        hr = QuarterTrackScan::DecodeSamples (area, samples, reread);
        CHR (hr);

        m_samples = std::move (samples);
        m_reread  = reread;
        m_kind    = DriveTestKind::Scan;
    }

    *kept = area;
    m_failure.clear();
    m_isStopping = false;

    switch (status)
    {
        case DiagnosticStatus::Complete:
            SetState (DriveTestState::Complete);
            m_endStatus = DiagnosticStatus::Complete;
            break;

        case DiagnosticStatus::Canceled:
            SetState (DriveTestState::Canceled);
            m_endStatus = DiagnosticStatus::Canceled;
            break;

        case DiagnosticStatus::WriteProtected:
            Fail (L"The disk is write-protected, so nothing was written. Remove the write-protect tab or use a different disk.", DiagnosticStatus::WriteProtected);
            break;

        case DiagnosticStatus::NoDisk:
            Fail (GetNoDiskText (m_kind), DiagnosticStatus::NoDisk);
            break;

        default:
            Fail (L"No 5.25-inch drive controller was found.", DiagnosticStatus::NoDrive);
            break;
    }

    isShown = true;

Error:
    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetControllerType
//
//  The module finds an IWM the same way: slot 6, on a //c by $06 at $FBB3
//  and $00 at $FBC0, or on a IIgs.
//
////////////////////////////////////////////////////////////////////////////////

DriveController DriveTestPageModel::GetControllerType (const CassoLinkClient & client, Byte slot)
{
    static constexpr Byte    kDiskSlot   = 6;
    static constexpr size_t  kFbb3       = 0;
    static constexpr size_t  kFbc0       = 1;
    static constexpr size_t  kIIgsFlag   = 4;
    static constexpr Byte    kIIcFbb3    = 0x06;
    static constexpr Byte    kIIcFbc0    = 0x00;



    bool  isIIc  = client.hasRomId && client.romId[kFbb3] == kIIcFbb3 && client.romId[kFbc0] == kIIcFbc0;
    bool  isIIgs = client.hasRomId && client.romId[kIIgsFlag] != 0;



    return (slot == kDiskSlot && (isIIc || isIIgs)) ? DriveController::Iwm : DriveController::DiskII;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::CanSaveReport
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::CanSaveReport (DriveTestKind kind) const
{
    return !IsActive() && GetArea (kind).size() >= DriveSpeedTest::kResultsHeaderSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::BuildReport
//
//  The test's decoder reads the area's header and data; the speed test's
//  area has only the header, so its summary is the readings' lowest,
//  highest, and mean.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPageModel::BuildReport (DriveTestKind kind, const std::string & timestamp, DiagnosticReport & outReport) const
{
    HRESULT                    hr      = S_OK;
    const std::vector<Byte>  & area    = GetArea (kind);
    bool                       hasArea = area.size() >= DriveSpeedTest::kResultsHeaderSize;



    outReport = DiagnosticReport {};

    CBREx (hasArea, HRESULT_FROM_WIN32 (ERROR_NO_DATA));

    switch (kind)
    {
        case DriveTestKind::Speed:   hr = DriveSpeedTest().Decode   (area, outReport); break;
        case DriveTestKind::Verify:  hr = TrackVerifyTest().Decode  (area, outReport); break;
        case DriveTestKind::Stepper: hr = StepperTest().Decode      (area, outReport); break;
        case DriveTestKind::Alignment: hr = AlignmentTest().Decode  (area, outReport); break;
        default:                     hr = QuarterTrackScan().Decode (area, outReport); break;
    }

    CHR (hr);

    outReport.timestamp        = timestamp;
    outReport.drive.controller = m_controller;

    if (kind == DriveTestKind::Speed)
    {
        outReport.summary = TextEncoding::WideToUtf8 (GetSummaryText());
    }

    hr = outReport.Validate();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SaveReport
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPageModel::SaveReport (DriveTestKind kind, const std::string & timestamp, IFileSystem & fs, const std::wstring & path) const
{
    HRESULT           hr = S_OK;
    DiagnosticReport  report;



    hr = BuildReport (kind, timestamp, report);
    CHR (hr);

    hr = report.Save (fs, path);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetReportFileName
//
//  The drive from the area's header, such as "Drive 1 verify.cassodiag".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetReportFileName (DriveTestKind kind) const
{
    static constexpr size_t  kOffsetDrive = 3;



    const std::vector<Byte>  & area  = GetArea (kind);
    int                        drive = area.size() > kOffsetDrive ? area[kOffsetDrive] : GetSelectedDrive();
    const wchar_t            * test  = kind == DriveTestKind::Speed   ? L"speed"
                                     : kind == DriveTestKind::Verify  ? L"verify"
                                     : kind == DriveTestKind::Stepper ? L"stepper"
                                     : kind == DriveTestKind::Alignment ? L"alignment"
                                                                      : L"scan";



    return std::format (L"Drive {} {}{}", drive, test, TextEncoding::Utf8ToWide (DiagnosticReport::kExtension));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::FormatTimestamp
//
//  ISO 8601 in UTC, the form DiagnosticReport uses: YYYY-MM-DDTHH:MM:SSZ.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestPageModel::FormatTimestamp (const SYSTEMTIME & utc)
{
    return std::format ("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z", utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond);
}





