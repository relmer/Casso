#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun
//
//  The full suite's state for one drive, on the window's thread: the options
//  before it starts (the passes, the neighbor-track check, and "Leave the
//  disk formatted as", in a DriveTestPageModel so they are validated as the
//  single tests' are), the step list with a state for each step, and a
//  DriveTestPageModel for the speed, the stepper test, and each pattern's
//  format and verify, which the steps' feeds fill. The sequence runs on the
//  link's thread (GetWork), and the shared part has the DriveSuite, the feeds,
//  and the prompt.
//
//  The full suite's last step is the alignment test, on a commercial disk the
//  user inserts when prompted. A step the user skipped has no report in the
//  saved run.
//
//  The pass that leaves the disk formatted adds its tracks to the last
//  pattern's model, which ends once that pass has, or once the suite has when
//  that pass doesn't run.
//
//  A suite that has ended is one saved run (BuildRun): the disk check, the
//  speed, the stepper test, a format and verify for each pattern, and the
//  result of the suite. A surface test is a suite of the kind Surface, and its
//  saved run is a test whose first report is the surface test's result.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuiteRun
{
public:
    enum class State { Setup, Running, Ended };

    using WorkFn = std::function<HRESULT (CassoLinkHost & host, const DriveTestRuns::ReportFn & report, const DriveTestRuns::CanceledFn & isCanceled)>;

    struct StepView
    {
        std::wstring         name;
        std::wstring         stateText;
        std::wstring         timeText;
        std::wstring         detailText;
        DriveSuiteStepState  state = DriveSuiteStepState::Waiting;
    };

    DriveSuiteRun();

    //  The options, which change only in Setup, and the drive. The range
    //  is the tracks the stepper test and the verifies cover, which only a
    //  test sets.
    DriveTestPageModel       & GetOptions ()       { return m_options; }
    const DriveTestPageModel & GetOptions () const { return m_options; }

    void   SetDrive  (int drive, Byte slot, DriveController controller);
    void   SetRange  (int firstTrack, int lastTrack);
    int    GetDrive  () const { return m_drive; }

    //  The full suite, the quick suite, or the surface test, set before the
    //  start.
    void            SetKind (DriveSuiteKind kind) { m_settings.kind = kind; }

    //  Whether the full suite ends with the alignment test, which it does
    //  unless a test turns it off.
    void            SetAlignment (bool hasAlignment) { m_settings.hasAlignment = hasAlignment; }
    DriveSuiteKind  GetKind      () const { return m_settings.kind; }

    //  The surface test always has two passes of each pattern, one on each side
    //  of the half-sector move, and the quick suite one.
    int  GetPassIndex () const;

    //  The drive's last good speed, 0 for none, and whether it is verified,
    //  which the surface test's result depends on.
    void  SetDriveHistory (double lastGoodRpm, bool isVerified) { m_lastGoodRpm = lastGoodRpm; m_isVerified = isVerified; }
    bool  IsDriveVerified () const { return m_isVerified; }

    //  The result of a surface test that ended.
    SurfaceData  GetSurfaceData () const;

    State  GetState  () const { return m_state; }
    bool   CanStart  () const;
    bool   CanStop   () const;

    //  Start builds the plan and the feeds; GetWork is the sequence for
    //  the link's thread. RequestStop is the user's Stop; the page also
    //  cancels the session.
    void    Start        ();
    WorkFn  GetWork      () const;
    void    RequestStop  ();
    void    Reset        ();

    //  The sequence on the calling thread with the steps given, for a caller
    //  that has no link, and the feed of a step.
    HRESULT          RunSteps (IDriveSuiteSteps & steps, const DriveTestRuns::CanceledFn & isCanceled);
    DriveSpeedFeed * GetFeed  (size_t index) const;

    //  Drains the feeds into the step models. Returns true once, when the
    //  suite has ended and every model has.
    bool    Refresh      ();

    //  The text of the page.
    const std::vector<DriveSuiteStep>  & GetPlan          () const { return m_plan; }
    const DriveTestPageModel           * GetStepModel     (size_t index) const;
    std::vector<StepView>                GetSteps         () const;
    size_t                               GetCurrentStep   () const;
    DriveSuiteEnd                        GetEnd           () const { return m_end; }
    std::wstring                         GetStateText     () const;
    std::wstring                         GetSummaryText   () const;
    std::wstring                         GetClockText     () const;

    //  Each step that ran with its state, its time, and its result, a step
    //  a line.
    std::wstring                         GetTimesText     () const;

    DriveTestPrompt                    * GetPrompt        () const;
    DriveSuiteSettings                   GetSettings      () const;

    //  The saved run of an ended suite.
    HRESULT  BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const;

    static std::wstring  GetStepName       (const DriveSuiteStep & step, const DriveSuiteSettings & settings);
    static std::wstring  GetStepStateText  (DriveSuiteStepState state);

    //  A step from its line of GetTimesText, as a saved suite has it. False
    //  for any other line.
    static bool          TryParseStepLine  (const std::wstring & line, StepView & outStep);

    static std::wstring  GetEndText        (DriveSuiteEnd end, DriveSuiteKind kind = DriveSuiteKind::Full);

    //  Minutes and seconds, with hours for an hour or more.
    static std::wstring  FormatElapsed     (int64_t elapsedMs);

    //  The clock in place of the system's, for a test, set before Start.
    void  SetNow (DriveSuite::NowFn fn) { m_now = std::move (fn); }

    //  The suite's stop text for a suite that ended before its last step.
    static std::string   GetResultSummary  (DriveSuiteEnd end, DriveSuiteKind kind = DriveSuiteKind::Full);

private:
    static constexpr int  kSurfacePassIndex   = 1;
    static constexpr int  kQuickPassIndex     = 0;
    static constexpr int  kReadWritePassIndex = 1;

    struct Shared
    {
        explicit Shared (const DriveSuiteSettings & settings) : suite (settings) {}

        DriveSuite                                    suite;
        std::vector<std::shared_ptr<DriveSpeedFeed>>  feeds;
        DriveTestPrompt                               prompt;
        std::atomic<bool>                             isCanceled { false };
        DriveSpeedFeed                                disk;   // the ID of the suite's disk
    };

    struct Pending
    {
        bool               isEnded = false;
        HRESULT            hr      = S_OK;
        CassoLinkStatus    status;
        std::vector<Byte>  area;
    };

    size_t        GetModelIndex (size_t step) const;
    bool          HasLeaveAfter (size_t step) const;
    std::wstring  GetDetailText (size_t step) const;
    void          StartModel    (size_t model);
    void          DrainStep     (size_t step);
    void          FinishModel   (size_t model);
    void          FinishPending ();

    DiagnosticReport  BuildCheckReport   (const std::string & timestamp) const;
    DiagnosticReport  BuildResultReport  (const std::string & timestamp, DiagnosticStatus status) const;
    DiagnosticReport  BuildSurfaceReport (const std::string & timestamp) const;
    DiagnosticStatus  GetRunStatus       () const;

    static DiagnosticRunKind  GetRunKind (DriveSuiteKind kind);

    DriveTestPageModel                m_options;
    std::vector<DriveSuiteStep>       m_plan;
    std::vector<DriveTestPageModel>   m_models;
    std::vector<bool>                 m_isStarted;
    std::vector<Pending>              m_pending;
    std::shared_ptr<Shared>           m_shared;
    DriveSuiteSettings                m_settings;
    DriveSuite::NowFn                 m_now;
    State                             m_state       = State::Setup;
    DriveSuiteEnd                     m_end         = DriveSuiteEnd::Running;
    double                            m_lastGoodRpm = 0.0;
    bool                              m_isVerified  = false;
    DriveController                   m_controller  = DriveController::DiskII;
    HRESULT                           m_hr          = S_OK;
    int                               m_drive       = 1;
    int                               m_firstTrack  = DriveTestPageModel::kFirstTrack;
    int                               m_lastTrack   = DriveTestPageModel::kLastTrack;
    Byte                              m_slot        = DriveTestPageModel::kDefaultSlot;
};
