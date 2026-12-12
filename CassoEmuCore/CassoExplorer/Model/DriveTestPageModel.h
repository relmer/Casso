#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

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
//  The test a run is: the speed test, or format and verify.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestKind
{
    Speed,
    Verify,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel
//
//  The drive test page's state for one linked Apple: its 5.25-inch drives,
//  the drive picked, the state of the run, the speed test's readings, the
//  verify's options and its grid of sector results, and the text for each.
//  One test runs at a time. The page's controls are the drive picker, the
//  speed test's Start and Stop, then the verify's passes, pattern, neighbor
//  check, Verify, and Stop, in that order; IsStopAvailable is true for those
//  that can take focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPageModel
{
public:
    static constexpr double              kGaugeLowRpm     = 290.0;
    static constexpr double              kGaugeHighRpm    = 310.0;
    static constexpr double              kTargetLowRpm    = 299.0;
    static constexpr double              kTargetHighRpm   = 301.0;
    static constexpr int                 kDriveCount      = 2;
    static constexpr std::array<int, 5>  kPassChoices     = { 1, 2, 3, 5, 10 };
    static constexpr int                 kPatternCount    = 4;
    static constexpr int                 kFirstTrack      = 0;
    static constexpr int                 kLastTrack       = TrackVerifyTest::kTrackCount - 1;
    static constexpr int                 kMaxFailureLines = 12;

    enum class Stop { DrivePicker, Start, Stop, Passes, Pattern, NeighborCheck, Verify, VerifyStop, Count };

    //  The drives Ready's drive map reports, bit 0 drive 1 and bit 1 drive 2.
    //  The pick stays on its drive while the drive is in the map.
    void                       SetDriveMap      (Byte driveMap);
    const std::vector<int>  &  GetDrives        () const { return m_drives; }
    int                        GetSelectedIndex () const { return m_selected; }
    int                        GetSelectedDrive () const;
    void                       SelectIndex      (int index);

    bool  IsActive      () const { return m_state == DriveTestState::LoadingModule || m_state == DriveTestState::Running; }
    bool  CanStart      () const { return !IsActive() && !m_drives.empty(); }
    bool  CanStop       () const { return IsActive() && !m_isStopping; }
    bool  CanStopSpeed  () const { return CanStop() && m_kind == DriveTestKind::Speed; }
    bool  CanStopVerify () const { return CanStop() && m_kind == DriveTestKind::Verify; }
    bool  CanPick       () const { return !IsActive() && m_drives.size() > 1; }
    bool  CanSetOptions () const { return !IsActive(); }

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

    //  Start clears the readings; a reading moves Loading module to Running.
    //  Finish ends the run with the host's result and the Status that ended
    //  it, as Canceled after Stop, Complete with no error, and Failed with
    //  one.
    void  Start       ();
    void  RequestStop ();
    void  AddReading  (int64_t timeMs, double rpm);
    void  Finish      (HRESULT hr, const CassoLinkStatus & status);
    void  Fail        (const std::wstring & message);

    //  StartVerify sets every sector to not tested; each track's results
    //  move Loading module to Running, set the track's latest results, and
    //  add each failure to its sector's count.
    void  StartVerify     ();
    void  AddTrackResults (int pass, int track, const std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack> & results);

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

    //  The verify's text: its state, the confirmation before a run, the
    //  sectors passed, and a line for each failing sector, up to
    //  kMaxFailureLines and a count of the rest.
    std::wstring  GetVerifyStateText   () const;
    std::wstring  GetConfirmText       () const;
    std::wstring  GetVerifySummaryText () const;
    std::wstring  GetFailureListText   () const;

    static std::wstring  GetResultText (VerifyResult result);

    //  The stop Tab moves to from `focused` (Stop::Count for none), or
    //  Stop::Count past the first or last; and the first or last stop for a
    //  Tab into the page.
    Stop  GetTabStop      (Stop focused, bool backward) const;
    Stop  GetEntryStop    (bool forward) const;
    bool  IsStopAvailable (Stop stop) const;

private:
    void  ResetSectors();

    std::vector<int>           m_drives;
    DriveSpeedRun              m_run;
    std::vector<VerifySector>  m_sectors;
    std::wstring               m_failure;
    DriveTestState             m_state           = DriveTestState::Idle;
    DriveTestKind              m_kind            = DriveTestKind::Speed;
    int                        m_selected        = -1;
    int                        m_passIndex       = 0;
    int                        m_pattern         = 0;
    int                        m_pass            = 0;
    int                        m_track           = -1;
    bool                       m_isNeighborCheck = false;
    bool                       m_isStopping      = false;
};
