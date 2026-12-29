#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoExplorer/Model/TestClock.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun
//
//  The cross-check's state for a computer's two drives, on the window's
//  thread: the drives, the step list with a state for each step, and the
//  prompt to move the disk. The sequence runs on the
//  link's thread (GetWork), and the shared part has the CrossCheck and the
//  prompt.
//
//  A cross-check that has ended is saved as one run for each drive
//  (BuildRun). The two runs have the same data, and each has the side its
//  drive was.
//
////////////////////////////////////////////////////////////////////////////////

class CrossCheckRun
{
public:
    enum class State { Setup, Running, Ended };

    using WorkFn = DriveSuiteRun::WorkFn;

    struct StepView
    {
        std::wstring         name;
        std::wstring         stateText;
        DriveSuiteStepState  state = DriveSuiteStepState::Waiting;
    };

    //  A drive of the cross-check: its number on the Apple, and its label.
    struct Drive
    {
        int          number = 1;
        std::wstring label;
    };

    //  The two drives, which change only in Setup.
    void   SetDrives  (const Drive & driveA, const Drive & driveB, Byte slot, DriveController controller);

    //  The last disk of drive A, for the prompt of a disk whose ID can't be
    //  read.
    void   SetLastDisk (const KnownDisk & disk) { m_lastDisk = disk; }

    State  GetState   () const { return m_state; }
    bool   CanStart   () const;
    bool   CanStop    () const;

    //  Start builds the shared part; GetWork is the sequence for the link's
    //  thread. RequestStop is the user's Stop; the page also cancels the
    //  session.
    void    Start        ();
    WorkFn  GetWork      () const;
    void    RequestStop  ();
    void    Reset        ();

    //  The sequence on the calling thread with the steps given, for a caller
    //  that has no link.
    HRESULT  RunSteps    (ICrossCheckSteps & steps, const DriveTestRuns::CanceledFn & isCanceled);

    //  Returns true once, when the cross-check has ended.
    bool    Refresh      ();

    //  The text of the page.
    std::vector<StepView>  GetSteps        () const;
    std::wstring           GetStateText    () const;
    std::wstring           GetTimeText     () const { return m_clock.GetText(); }
    std::wstring           GetOutcomeText  () const;
    CrossCheckResult       GetResult       () const;
    CrossCheckData         GetData         () const;
    DriveSuiteEnd          GetEnd          () const { return m_end; }
    DriveTestPrompt      * GetPrompt       () const;
    const Drive          & GetDrive        (CrossCheckSide side) const { return (side == CrossCheckSide::A) ? m_driveA : m_driveB; }

    //  The saved run of an ended cross-check, for the drive that was
    //  `side`.
    HRESULT  BuildRun (const std::string & timestamp, CrossCheckSide side, DiagnosticRun & outRun) const;

    static DiagnosticStatus  GetRunStatus (DriveSuiteEnd end);

    //  The clock of the cross-check's time, in milliseconds, for the tests.
    void  SetNow (TestClock::NowFn fn) { m_clock.SetNow (std::move (fn)); }

    //  The time stops while a prompt is open.
    void  PauseClock  () { m_clock.Pause(); }
    void  ResumeClock () { m_clock.Resume(); }

private:
    struct Shared
    {
        Shared (const std::string & labelA, const std::string & labelB) : check (labelA, labelB) {}

        CrossCheck         check;
        DriveTestPrompt    prompt;
        std::atomic<bool>  isCanceled { false };
        DriveSpeedFeed     disk;   // the ID of the cross-check's disk
    };

    Drive                      m_driveA;
    Drive                      m_driveB;
    KnownDisk                  m_lastDisk;
    std::shared_ptr<Shared>    m_shared;
    State                      m_state      = State::Setup;
    DriveSuiteEnd              m_end        = DriveSuiteEnd::Running;
    DriveController            m_controller = DriveController::DiskII;
    Byte                       m_slot       = DriveTestPageModel::kDefaultSlot;
    TestClock                  m_clock;
};
