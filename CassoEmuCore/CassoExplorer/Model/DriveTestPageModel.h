#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSpeedTest.h"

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
//  DriveTestPageModel
//
//  The drive test page's state for one linked Apple: its 5.25-inch drives,
//  the drive picked, the speed test's state and readings, and the text for
//  each. The page's controls are the drive picker, Start, and Stop, in that
//  order; IsStopAvailable is true for those that can take focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPageModel
{
public:
    static constexpr double  kGaugeLowRpm   = 290.0;
    static constexpr double  kGaugeHighRpm  = 310.0;
    static constexpr double  kTargetLowRpm  = 299.0;
    static constexpr double  kTargetHighRpm = 301.0;
    static constexpr int     kDriveCount    = 2;

    enum class Stop { DrivePicker, Start, Stop, Count };

    //  The drives Ready's drive map reports, bit 0 drive 1 and bit 1 drive 2.
    //  The pick stays on its drive while the drive is in the map.
    void                       SetDriveMap      (Byte driveMap);
    const std::vector<int>  &  GetDrives        () const { return m_drives; }
    int                        GetSelectedIndex () const { return m_selected; }
    int                        GetSelectedDrive () const;
    void                       SelectIndex      (int index);

    bool  IsActive  () const { return m_state == DriveTestState::LoadingModule || m_state == DriveTestState::Running; }
    bool  CanStart  () const { return !IsActive() && !m_drives.empty(); }
    bool  CanStop   () const { return IsActive() && !m_isStopping; }
    bool  CanPick   () const { return !IsActive() && m_drives.size() > 1; }

    //  Start clears the readings; a reading moves Loading module to Running.
    //  Finish ends the run with the host's result and the Status that ended
    //  it, as Canceled after Stop, Complete with no error, and Failed with
    //  one.
    void  Start       ();
    void  RequestStop ();
    void  AddReading  (int64_t timeMs, double rpm);
    void  Finish      (HRESULT hr, const CassoLinkStatus & status);
    void  Fail        (const std::wstring & message);

    DriveTestState          GetState   () const { return m_state; }
    const DriveSpeedRun  &  GetRun     () const { return m_run; }
    bool                    HasReading () const { return !m_run.IsEmpty(); }
    double                  GetLatest  () const;
    bool                    IsOnTarget () const;

    std::wstring  GetStateText   () const;
    std::wstring  GetRpmText     () const;
    std::wstring  GetSummaryText () const;

    //  The stop Tab moves to from `focused` (Stop::Count for none), or
    //  Stop::Count past the first or last; and the first or last stop for a
    //  Tab into the page.
    Stop  GetTabStop      (Stop focused, bool backward) const;
    Stop  GetEntryStop    (bool forward) const;
    bool  IsStopAvailable (Stop stop) const;

private:
    std::vector<int>  m_drives;
    DriveSpeedRun     m_run;
    std::wstring      m_failure;
    DriveTestState    m_state      = DriveTestState::Idle;
    int               m_selected   = -1;
    bool              m_isStopping = false;
};
