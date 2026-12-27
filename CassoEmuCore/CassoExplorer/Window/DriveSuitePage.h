#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestPromptPresenter.h"

class DriveStepperMap;
class DriveSuiteSegments;
class DriveVerifyGrid;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage
//
//  The page of the full suite for one drive, and of the surface test for the
//  disk in it, which has no passes to set. Before the suite starts, it has
//  the passes of each pattern, the neighbor-track check, "Leave the disk
//  formatted as", the steps the suite will run, and Run full suite. While
//  it runs, a header has the step, the time so far and the time left, and
//  Stop; under it are a segment for each step in the color of its result,
//  tiles for the speed, the current track, and the failed sectors, and the
//  steps in a column beside the live results of the step that runs. After it
//  ends, Run again replaces Stop; the window saves the run and opens its
//  results.
//
//  Every control is a stop of the page, so Tab visits the passes, the check
//  box, the format and its field, and the button of the state the page is in.
//  A change of state creates the controls again, at the next ApplyPending.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuitePage : public DriveTestFormPane
{
public:
    DriveSuitePage (ExplorerContext & context, IDriveTestHost & host);
    ~DriveSuitePage() override;

    static constexpr int    kStateWidthDip     = 72;
    static constexpr int    kTimeWidthDip      = 64;
    static constexpr int    kDetailWidthDip    = 144;
    static constexpr int    kLabelWidthDip     = 200;
    static constexpr int    kComboWidthDip     = 160;
    static constexpr int    kFieldLabelDip     = 112;
    static constexpr int    kFieldWidthDip     = 160;
    static constexpr int    kCheckboxWidthDip  = 320;
    static constexpr int    kPassesWidthDip    = 200;
    static constexpr int    kProgressHeightDip = 8;
    static constexpr int    kGridHeightDip     = 280;
    static constexpr int    kMapHeightDip      = 160;
    static constexpr int    kStepsWidthDip     = 260;
    static constexpr int    kStepStateDip      = 64;
    static constexpr int    kClockWidthDip     = 220;
    static constexpr int    kTileHeightDip     = 56;
    static constexpr int    kTileCaptionDip    = 20;
    static constexpr float  kTileFontDip       = 20.0f;
    static constexpr int    kTileCount         = 3;
    static constexpr int    kRpmHeightDip      = 40;
    static constexpr float  kRpmFontDip        = 28.0f;
    static constexpr float  kFieldFontDip      = 12.0f;

    //  A suite that ended is passed to this function once, with the link
    //  it ran on. The window saves it.
    using RunEndedFn = std::function<void (const std::string & link, DriveSuiteRun & run)>;

    void  SetOnRunEnded  (RunEndedFn fn) { m_onRunEnded  = std::move (fn); }
    void  SetGetLastDisk (LastDiskFn fn) { m_getLastDisk = std::move (fn); }

    //  What the surface test compares the drive with: its last good speed, 0
    //  for none, and whether it is verified.
    struct DriveHistory
    {
        double  lastGoodRpm = 0.0;
        bool    isVerified  = false;
    };

    //  The page for the drive on the link whose root id is `linkId`. A suite
    //  that has ended is cleared, and one that runs is shown as it is.
    void  Open (const std::wstring & linkId, const std::wstring & driveLabel, DriveSuiteKind kind, const DriveHistory & history);

    //  Starts the suite with the options, as Run full suite does. Returns
    //  false when it can't start.
    bool  Start();

    //  The suite's feeds taken from the link's thread, a disk check's
    //  messages displayed, and the controls set from the model; the end of a
    //  suite is passed to the window.
    void  Refresh();

    //  The times of a running suite set again, once a second.
    void  UpdateTimes();

    DriveSuiteRun        & GetRun ()       { return m_suite; }
    const DriveSuiteRun  & GetRun () const { return m_suite; }

    const std::string  & GetLink () const { return m_link; }

    //  Whether the suite is running.
    bool  IsRunning () const { return m_suite.GetState() == DriveSuiteRun::State::Running; }

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    //  The page's text for each kind of suite.
    struct KindText
    {
        const wchar_t  * title;
        const wchar_t  * description;
        const wchar_t  * startLabel;
        const wchar_t  * startError;
    };

    struct StepRow
    {
        DxuiLabel  * name   = nullptr;
        DxuiLabel  * detail = nullptr;
        DxuiLabel  * time   = nullptr;
        DxuiLabel  * state  = nullptr;
    };

    static const KindText &  GetKindText (DriveSuiteKind kind);

    bool  IsSurface        () const { return m_suite.GetKind() == DriveSuiteKind::Surface; }
    bool  HasPasses        () const { return m_suite.GetKind() == DriveSuiteKind::Full; }
    bool  HasNeighborCheck () const { return m_suite.GetKind() != DriveSuiteKind::Quick; }
    void  CreateOptions    ();
    void  CreateLive       ();
    void  ApplyModel       ();
    void  ApplyOptions     ();
    void  ApplyLive        ();
    void  ApplyTiles       ();
    void  Stop             ();
    void  Reset            ();
    int   PlaceOptions     (int left, int right, int top);
    int   PlaceHeader      (int left, int right, int top);
    int   PlaceTiles       (int left, int right, int top);
    void  PlaceLive        (int left, int right, int top);

    ExplorerContext            & m_context;
    DriveSuiteRun                m_suite;
    LinkCompletionGuard          m_guard;
    DriveTestPromptPresenter     m_presenter;
    RunEndedFn                   m_onRunEnded;
    LastDiskFn                   m_getLastDisk;
    std::string                  m_link;
    std::wstring                 m_driveLabel;
    std::wstring                 m_failure;
    DriveSuiteRun::State         m_builtState    = DriveSuiteRun::State::Setup;
    size_t                       m_builtSteps    = 0;
    std::vector<StepRow>         m_rows;
    DxuiLabel                  * m_title         = nullptr;
    DxuiLabel                  * m_description   = nullptr;
    DxuiLabel                  * m_warning       = nullptr;
    DxuiLabel                  * m_stateText     = nullptr;
    DxuiLabel                  * m_summary       = nullptr;
    DxuiLabel                  * m_stepsHeading  = nullptr;
    DxuiLabel                  * m_passesLabel   = nullptr;
    DxuiSegmentedControl       * m_passes        = nullptr;
    DxuiCheckbox               * m_neighbor      = nullptr;
    DxuiLabel                  * m_leaveLabel    = nullptr;
    DxuiComboBox               * m_leave         = nullptr;
    DxuiLabel                  * m_fieldLabel    = nullptr;
    DxuiTextInput              * m_field         = nullptr;
    DxuiLabel                  * m_error         = nullptr;
    DriveSuiteSegments         * m_segments      = nullptr;
    DxuiLabel                  * m_clock         = nullptr;
    std::array<DxuiLabel *, 3>   m_tileCaptions  = {};
    std::array<DxuiLabel *, 3>   m_tileValues    = {};
    DxuiLabel                  * m_rpm           = nullptr;
    DriveVerifyGrid            * m_grid          = nullptr;
    DriveStepperMap            * m_stepperMap    = nullptr;
    DxuiButton                 * m_start         = nullptr;
    DxuiButton                 * m_stop          = nullptr;
    DxuiButton                 * m_again         = nullptr;
};
