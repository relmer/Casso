#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/LeavePassTally.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

class IFileSystem;
struct CassoLinkClient;
struct CassoLinkStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestState
//
//  Where a drive test run is: not started, the module loading on the Apple,
//  readings arriving, or ended.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestState
{
    Idle,
    LoadingModule,
    Running,
    Complete,
    Canceled,
    Failed,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestKind
//
//  The test a run is: the speed test, format and verify, the quarter-track
//  scan, a raw track capture, the stepper test, or the alignment test.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestKind
{
    Speed,
    Verify,
    Scan,
    Capture,
    Stepper,
    Alignment,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel
//
//  The drive test page's state for one linked Apple: its 5.25-inch drives,
//  the drive picked, the state of the run, the speed test's readings, the
//  verify's options and its grid of sector results, the scan's positions and
//  findings, the stepper test's reads and findings, the capture's position
//  and image, and the text for each. One test runs at a time. The page's
//  controls are the drive picker, the speed test's Start and Stop, the
//  verify's passes, pattern, neighbor check, Verify, and Stop, the stepper
//  test's Start and Stop, the scan's Scan, Stop, and heat map, then the capture's
//  track, quarter, Capture, and Save, in that order; IsStopAvailable is true
//  for those that can take focus.
//
//  A run that ends, fails, or is canceled leaves one ended run to take with
//  TryTakeEndedRun, which the page saves.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPageModel
{
public:
    static constexpr double              kGaugeLowRpm     = 290.0;
    static constexpr double              kGaugeHighRpm    = 310.0;
    static constexpr double              kTargetLowRpm    = DriveSuite::kTargetLowRpm;
    static constexpr double              kTargetHighRpm   = DriveSuite::kTargetHighRpm;
    static constexpr int                 kDriveCount      = 2;
    static constexpr std::array<int, 5>  kPassChoices     = { 1, 2, 3, 5, 10 };
    static constexpr int                 kPatternCount    = 5;
    static constexpr int                 kFirstTrack      = 0;
    static constexpr int                 kLastTrack       = TrackVerifyTest::kTrackCount - 1;
    static constexpr int                 kMaxFailureLines = 12;
    static constexpr int                 kMaxFindingLines = 8;
    static constexpr Byte                kDefaultSlot     = 6;
    static constexpr int                 kLeavePass       = 0;
    static constexpr size_t              kVolumeDigits    = 3;

    enum class Stop { DrivePicker, Start, Stop, SpeedChart, Passes, Pattern, NeighborCheck, VerifyLeave, VerifyVolume, Verify, VerifyStop, VerifyGrid,
                      StepperLeave, StepperVolume, StepperStart, StepperStop, StepperMap, AlignStart, AlignStop, AlignChart, Scan, ScanStop, HeatMap, CaptureTrack, CaptureQuarter, Capture,
                      CaptureSave, Count };

    //  "Leave the disk formatted as" of the verify or the stepper test: the
    //  format, and the text of its volume name or volume number field.
    struct LeaveOptions
    {
        VerifyLeaveFormat  format       = VerifyLeaveFormat::None;
        std::wstring       volumeName   = L"BLANK";
        std::wstring       volumeNumber = L"254";
    };

    //  The drives Ready's drive map reports, bit 0 drive 1 and bit 1 drive 2.
    //  The pick stays on its drive while the drive is in the map.
    void                       SetDriveMap      (Byte driveMap);
    const std::vector<int>  &  GetDrives        () const { return m_drives; }
    int                        GetSelectedIndex () const { return m_selected; }
    int                        GetSelectedDrive () const;

    //  The drive the last run started on, which the pick does not change.
    int                        GetRunDrive      () const { return m_runDrive; }
    void                       SelectIndex      (int index);

    bool  IsActive          () const { return m_state == DriveTestState::LoadingModule || m_state == DriveTestState::Running; }
    bool  CanStart          () const { return !IsActive() && !m_drives.empty(); }
    bool  CanStartVerify    () const { return CanStart() && IsLeaveValid (DriveTestKind::Verify); }
    bool  CanStartStepper   () const { return CanStart() && IsLeaveValid (DriveTestKind::Stepper); }
    bool  CanStop           () const { return IsActive() && !m_isStopping; }
    bool  CanStopSpeed      () const { return CanStop() && m_kind == DriveTestKind::Speed; }
    bool  CanStopVerify     () const { return CanStop() && m_kind == DriveTestKind::Verify; }
    bool  CanStopScan       () const { return CanStop() && m_kind == DriveTestKind::Scan; }
    bool  CanStopStepper    () const { return CanStop() && m_kind == DriveTestKind::Stepper; }
    bool  CanStartAlignment () const { return CanStart(); }
    bool  CanStopAlignment  () const { return CanStop() && m_kind == DriveTestKind::Alignment; }
    bool  CanSave           () const { return !IsActive() && !m_capture.woz.empty(); }
    bool  CanPick           () const { return !IsActive() && m_drives.size() > 1; }
    bool  CanSetOptions     () const { return !IsActive(); }

    //  The verify's options, which change only while no test runs: the
    //  passes, as an index into kPassChoices; the pattern, 0 track identity,
    //  1 dense, 2 sparse, 3 random; and the neighbor-track check.
    void  SelectPassIndex  (int index);
    void  SelectPattern    (int pattern);
    void  SetNeighborCheck (bool isOn);

    int   GetPassIndex     () const { return m_passIndex; }
    int   GetPasses        () const { return kPassChoices[(size_t) m_passIndex]; }
    int   GetPattern       () const { return m_pattern; }
    bool  IsNeighborCheck  () const { return m_isNeighborCheck; }

    //  CMDDTVERIFY's pattern byte: the pattern, with bit 7 for the neighbor
    //  check.
    Byte  GetPatternByte   () const;

    static std::vector<std::wstring>  GetPassLabels    ();
    static std::vector<std::wstring>  GetPatternLabels ();

    //  The verify's or the stepper test's "Leave the disk formatted as",
    //  which changes only while no test runs. The field is the volume name
    //  for ProDOS and the volume number for DOS 3.3. GetLeaveError is empty
    //  for options a run can use. GetLeave returns them as the run passes
    //  them on, with leaveFormat None for options it can't use.
    void                  SelectLeaveFormat  (DriveTestKind kind, int index);
    void                  SetLeaveText       (DriveTestKind kind, const std::wstring & text);
    const LeaveOptions &  GetLeaveOptions    (DriveTestKind kind) const;
    std::wstring          GetLeaveText       (DriveTestKind kind) const;
    std::wstring          GetLeaveFieldLabel (DriveTestKind kind) const;
    std::wstring          GetLeaveError      (DriveTestKind kind) const;
    bool                  IsLeaveValid       (DriveTestKind kind) const { return GetLeaveError (kind).empty(); }
    bool                  HasLeaveField      (DriveTestKind kind) const { return GetLeaveOptions (kind).format != VerifyLeaveFormat::None; }
    VerifyFindings        GetLeave           (DriveTestKind kind) const;

    static std::vector<std::wstring>  GetLeaveLabels     ();
    static std::wstring               GetLeaveFormatName (VerifyLeaveFormat format);

    //  Start clears the readings; a reading moves Loading module to Running.
    //  Finish ends the run with the host's result and the Status that ended
    //  it, as Canceled after Stop, Complete with no error, and Failed with
    //  one.
    void  Start       ();
    void  RequestStop ();
    void  AddReading  (int64_t timeMs, double rpm);
    void  Finish      (HRESULT hr, const CassoLinkStatus & status);
    void  Fail        (const std::wstring & message, DiagnosticStatus status = DiagnosticStatus::Failed);

    //  A run that could not start ends as failed, and is an ended run.
    void  FailStart   (const std::wstring & message);

    //  True once for each run that ended through Finish, FinishCapture, or
    //  FailStart, with the kind of test it was.
    bool  TryTakeEndedRun (DriveTestKind & outKind);

    //  The time since the run of `kind` started, or its total once it ended.
    //  Empty when the last run was another test. SetNow's clock, in
    //  milliseconds, is for the tests.
    std::wstring          GetTimeText    (DriveTestKind kind) const;
    void                  SetNow         (std::function<int64_t()> fn) { m_now = std::move (fn); }

    //  How the last run ended, and for a failed run the text that says why.
    DiagnosticStatus      GetEndStatus   () const { return m_endStatus; }
    const std::wstring  & GetFailureText () const { return m_failure; }

    //  The ID of the last run's disk, set when the run ends, or empty.
    void                  SetDiskId      (const std::string & diskId) { m_diskId = diskId; }
    const std::string   & GetDiskId      () const { return m_diskId; }

    //  The disk's label and the diagnosis of a verify, as lines after its
    //  findings, set once the run is saved and removed when a test starts.
    void                  SetDiagnosisText (const std::wstring & text) { m_diagnosisText = text; }

    //  The failure of a test that found no disk.
    static std::wstring  GetNoDiskText (DriveTestKind kind);

    //  StartVerify sets every sector to not tested; each track's results
    //  move Loading module to Running, set the track's latest results, and
    //  add each failure to its sector's count. The tracks of pass kLeavePass
    //  are the pass that leaves the disk formatted, in a verify or a stepper
    //  test.
    void  StartVerify     ();
    void  AddTrackResults (int pass, int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results);

    //  Another read of a track in the last pass that wrote it. A sector that
    //  passed before and fails now is a failure of the pass.
    void  AddTrackReread (int pass, int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results);

    //  A bit for each track whose reads passed an address field of another
    //  track, and each pass's results, kSectorCount a pass.
    void                                             AddOtherTrack  (int track) { m_otherTracks |= 1ull << track; }
    uint64_t                                         GetOtherTracks () const { return m_otherTracks; }
    const std::vector<std::vector<VerifyResult>>  &  GetPassResults () const { return m_passResults; }

    //  The track a running verify is writing or reading, from its
    //  CMDDTPHASE packets, or -1 when none is; IsActiveTrackWriting is set
    //  while the track is written.
    //  The verify's results of each half, as GetSectors has them with each
    //  half's latest result; HasSecondHalf is set once a pass of the second
    //  half reports. GetVerifyFindings returns the oxide shedding rule over
    //  the pattern passes, and how the pass that leaves the disk formatted
    //  ended, for the verify or the stepper test.
    std::vector<VerifySector>  GetHalfSectors    (int half) const;
    bool                       HasSecondHalf     () const { return m_hasSecondHalf; }
    VerifyFindings             GetVerifyFindings (DriveTestKind kind) const;

    static std::wstring  FormatVerifyFindings (const VerifyFindings & findings);
    static constexpr const wchar_t  * kUndeterminedText = L"Cause not determined.";

    static std::wstring  FormatFailureCause   (const VerifyFindings & findings);
    static std::wstring  FormatHalvesSummary  (const std::vector<VerifySector> & firstHalf, const std::vector<VerifySector> & secondHalf);
    static std::wstring  JoinLines            (const std::wstring & first, const std::wstring & second);

    void  SetTrackPhase        (int track, int phase);
    int   GetActiveTrack       () const;
    bool  IsActiveTrackWriting () const { return m_isPhaseWriting; }

    //  A bit for each track written in this pass whose results haven't
    //  arrived, as a neighbor-track check's write leaves the track after.
    uint64_t  GetWrittenTracks () const { return m_writtenTracks; }

    const std::vector<VerifySector>  &  GetSectors () const { return m_sectors; }

    DriveTestKind           GetKind    () const { return m_kind; }
    DriveTestState          GetState   () const { return m_state; }
    const DriveSpeedRun  &  GetRun     () const { return m_run; }
    bool                    HasReading () const { return !m_run.IsEmpty(); }
    double                  GetLatest  () const;
    bool                    IsOnTarget () const;

    std::wstring  GetStateText   () const;
    std::wstring  GetRpmText     () const;
    std::wstring  GetSummaryText () const;

    //  The countdown to a speed test's result, then the text that the test can
    //  be stopped, and empty when no speed test is running. The button that ends
    //  the test is Cancel until it has a result, and Stop from then on.
    std::wstring  GetSpeedNotice () const;
    std::wstring  GetStopLabel   () const;

    //  The speed's text: the speed, and the lowest and highest of the whole run
    //  with the mean of the last minute. With an empty range, all three are
    //  the last minute's.
    static std::wstring  FormatRpm            (double rpm);
    static std::wstring  FormatSpeedSummary   (const DriveSpeedRun::Summary & summary, const SpeedRange & range);

    //  The verify's text: its state, the confirmation before a run, the
    //  sectors passed, and a line for each failing sector, up to
    //  kMaxFailureLines and a count of the rest.
    std::wstring  GetVerifyStateText   () const;
    std::wstring  GetConfirmText       () const;
    std::wstring  GetVerifySummaryText () const;
    std::wstring  GetFailureListText   () const;

    static std::wstring  GetResultText (VerifyResult result);

    //  The verify's text for sectors: the sectors passed, empty until one is
    //  tested, and a line for each failing sector.
    static std::wstring  FormatVerifySummary (const std::vector<VerifySector> & sectors);
    static std::wstring  FormatFailureList   (const std::vector<VerifySector> & sectors);

    //  StartScan clears every position; each group of positions moves
    //  Loading module to Running and sets them, with position 140 the
    //  re-read of track 0. The heat map's rows are the quarters, its columns
    //  the tracks, and its selected cell is the position in the readout.
    void  StartScan      ();
    void  AddScanSamples (const std::vector<QuarterTrackSample> & samples);
    void  SelectPosition (int position);

    const std::vector<QuarterTrackSample>  &  GetScanSamples      () const { return m_samples; }
    int                                       GetSelectedPosition () const { return m_selectedPosition; }
    void                                      GetFindings         (std::vector<QuarterTrackFinding> & outFindings) const;

    static int  GetPosition       (int row, int col) { return col * QuarterTrackScan::kPositionsPerTrack + row; }
    static int  GetPositionRow    (int position)     { return position % QuarterTrackScan::kPositionsPerTrack; }
    static int  GetPositionColumn (int position)     { return position / QuarterTrackScan::kPositionsPerTrack; }

    //  The scan's text: its state, the selected position's counts, and a
    //  line for each finding, up to kMaxFindingLines.
    std::wstring  GetScanStateText () const;
    std::wstring  GetReadoutText   () const { return GetScanText (m_selectedPosition); }
    std::wstring  GetScanText      (int position) const;
    std::wstring  GetFindingsText  () const;

    static std::wstring  GetPositionText (int position);

    //  StartStepper clears every read; each CMDSTSTEPR payload moves Loading
    //  module to Running and sets its track's, position's, or track 0's
    //  reads. A payload that doesn't decode is dropped.
    void  StartStepper    ();
    void  AddStepReplies  (const std::vector<std::vector<Byte>> & payloads);

    const StepperRun  &  GetStepperRun () const { return m_stepper; }

    //  The stepper test's text: its state, and once it ends, the healthy text
    //  or a line for each finding, up to kMaxFindingLines.
    std::wstring  GetStepperStateText    () const;
    std::wstring  GetStepperFindingsText () const;

    static std::wstring  FormatStepperFindings (const StepperRun & run);
    static std::wstring  FormatStepperSummary  (const StepperRun & run);

    //  The alignment test writes nothing. StartAlignment clears every read;
    //  each CMDSTALIGNR payload, which AddStepReplies decodes while an
    //  alignment test runs, moves Loading module to Running and sets a
    //  track's reads.
    void  StartAlignment ();

    const AlignmentRun  &  GetAlignmentRun   () const { return m_alignment; }
    bool                   HasAlignmentReads () const;

    //  One of the three findings: its text and its level. isShown is false
    //  for a line with no finding.
    struct AlignmentLine
    {
        std::wstring  text;
        AlignLevel    level   = AlignLevel::Green;
        bool          isShown = false;
    };

    using AlignmentLines = std::array<AlignmentLine, AlignmentResult::kFindingCount>;

    //  The alignment test's text: the line of instructions, its state, and
    //  once it ends, a line for each finding, which has no text before then.
    static std::wstring  GetAlignmentInstructionText ();
    std::wstring         GetAlignmentStateText       () const;
    AlignmentLines       GetAlignmentLines           () const;

    static AlignmentLines  GetAlignmentLines (const AlignmentRun & run);

    //  The title of a disk check's messages: the writing test that runs.
    std::wstring  GetPromptTitle () const;

    //  The capture's position, as a track and a quarter, which change only
    //  while no test runs. StartCapture clears the last image; FinishCapture
    //  ends the run with the host's result and the image it built.
    void  SelectCaptureTrack   (int track);
    void  SelectCaptureQuarter (int quarter);
    void  StartCapture         ();
    void  FinishCapture        (HRESULT hr, const TrackCaptureResult & result);

    int                          GetCaptureTrack    () const { return m_captureTrack; }
    int                          GetCaptureQuarter  () const { return m_captureQuarter; }
    int                          GetCapturePosition () const { return m_captureTrack * QuarterTrackScan::kPositionsPerTrack + m_captureQuarter; }
    const TrackCaptureResult  &  GetCapture         () const { return m_capture; }

    static std::vector<std::wstring>  GetTrackLabels   ();
    static std::vector<std::wstring>  GetQuarterLabels ();

    std::wstring  GetCaptureStateText () const;
    std::wstring  GetCaptureFileName  () const;

    static std::wstring  FormatCaptureSummary (const TrackCaptureResult & capture);

    //  The results area of the Apple's last test, as Send results returns
    //  it. SetResultsArea stores the area of a run that ended, for its
    //  report. ApplyStoredResults takes the area read when the link
    //  connects, and displays a verify's or a scan's as a completed run. It
    //  returns false for an area already applied, one for another test, or
    //  while a test runs.
    void  SetResultsArea     (const std::vector<Byte> & area);
    bool  ApplyStoredResults (const std::vector<Byte> & area);

    //  The drive's controller, for the report: an IWM for slot 6 of a //c
    //  or a IIgs, by the ROM bytes in the client's Ready, and a Disk II
    //  otherwise.
    void                    SetController     (DriveController controller) { m_controller = controller; }
    DriveController         GetController     () const { return m_controller; }

    //  The computer's model, for the text of a computer with no drive to test:
    //  "Apple //c (ROM 3)" is "This Apple //c" there.
    void                    SetComputerModel  (const std::wstring & model) { m_computerModel = model; }
    std::wstring            GetNoDriveText    () const;

    //  The slot of the drive's controller, for a saved run.
    void                    SetSlot           (Byte slot) { m_slot = slot; }
    Byte                    GetSlot           () const { return m_slot; }
    static DriveController  GetControllerType (const CassoLinkClient & client, Byte slot);

    //  A report of a test's last run: the date, as ISO 8601 UTC, the slot,
    //  drive, and drive type, the status, a summary, and the results area.
    //  CanSaveReport is true once a run of that test has ended with a
    //  results area and no test runs.
    bool          CanSaveReport     (DriveTestKind kind) const;
    HRESULT       BuildReport       (DriveTestKind kind, const std::string & timestamp, DiagnosticReport & outReport) const;
    HRESULT       SaveReport        (DriveTestKind kind, const std::string & timestamp, IFileSystem & fs, const std::wstring & path) const;
    std::wstring  GetReportFileName (DriveTestKind kind) const;

    static std::string  FormatTimestamp (const SYSTEMTIME & utc);

    //  The stop Tab moves to from `focused` (Stop::Count for none), or
    //  Stop::Count past the first or last; and the first or last stop for a
    //  Tab into the page.
    Stop  GetTabStop      (Stop focused, bool backward) const;
    Stop  GetEntryStop    (bool forward) const;
    bool  IsStopAvailable (Stop stop) const;

    //  Where the focus on `focused` goes after a change: to the running
    //  test's Stop button as a test starts, and to that test's Start button
    //  as it ends, so the page doesn't scroll to another section.
    Stop  GetFocusStop    (Stop focused) const;
    void  SetState        (DriveTestState state);

    //  Whether the scan section and the drive picker are stops. Both are
    //  when a page is the only one of its window; a page driven from a drive
    //  tree has no picker, and none has the scan.
    void  SetScanShown   (bool isShown) { m_isScanShown   = isShown; }
    void  SetPickerShown (bool isShown) { m_isPickerShown = isShown; }

private:
    using PassResults = std::vector<VerifyResult>;

    void          AddLeaveTrack  (int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results);
    void          ResetLeave     (DriveTestKind kind);
    std::wstring  GetLeavingText () const;

    static size_t  GetLeaveIndex (DriveTestKind kind);

    void                       ResetSectors    ();
    void                       ClearResults    ();
    int                        GetScannedCount () const;
    const std::vector<Byte>  & GetArea         (DriveTestKind kind) const;
    std::vector<Byte>        * FindArea        (Byte testId);

    std::vector<int>                 m_drives;
    std::vector<Byte>                m_speedArea;
    std::vector<Byte>                m_verifyArea;
    std::vector<Byte>                m_scanArea;
    std::vector<Byte>                m_stepperArea;
    std::vector<Byte>                m_alignArea;
    std::vector<Byte>                m_lastStored;
    DriveController                  m_controller       = DriveController::DiskII;
    std::wstring                     m_computerModel;
    DiagnosticStatus                 m_endStatus        = DiagnosticStatus::Running;
    Byte                             m_slot             = kDefaultSlot;
    DriveSpeedRun                    m_run;
    std::vector<VerifySector>        m_sectors;
    std::vector<QuarterTrackSample>  m_samples          = std::vector<QuarterTrackSample> ((size_t) QuarterTrackScan::kPositionCount);
    QuarterTrackSample               m_reread;
    StepperRun                       m_stepper;
    AlignmentRun                     m_alignment;
    TrackCaptureResult               m_capture;
    std::wstring                     m_failure;
    std::string                      m_diskId;
    std::wstring                     m_diagnosisText;
    DriveTestState                   m_state            = DriveTestState::Idle;
    std::function<int64_t()>         m_now;
    int64_t                          m_startMs          = -1;
    int64_t                          m_endMs            = 0;
    DriveTestKind                    m_kind             = DriveTestKind::Speed;
    int                              m_selected         = -1;
    int                              m_runDrive         = 0;
    int                              m_passIndex        = 0;
    int                              m_pattern          = 0;
    int                              m_pass             = 0;
    int                              m_track            = -1;
    int                              m_phaseTrack       = -1;
    LeavePassTally                   m_leaveTally;
    bool                             m_hasSecondHalf    = false;
    VerifyFindings                   m_runLeave;
    std::array<LeaveOptions, 2>      m_leave;
    std::vector<PassResults>         m_passResults;
    std::array<PassResults, 2>       m_halves;
    int                              m_selectedPosition = 0;
    int                              m_captureTrack     = 0;
    int                              m_captureQuarter   = 0;
    bool                             m_isNeighborCheck  = false;
    bool                             m_isStopping       = false;
    bool                             m_isPhaseWriting   = false;
    uint64_t                         m_writtenTracks    = 0;
    uint64_t                         m_otherTracks      = 0;
    bool                             m_isLeaving        = false;
    bool                             m_isEndUnsaved     = false;
    bool                             m_isScanShown      = true;
    bool                             m_isPickerShown    = true;
};
