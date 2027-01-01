#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Window/DriveTestAreaPane.h"
#include "CassoExplorer/Window/DriveTestPromptPresenter.h"
#include "CassoExplorer/Window/LeaveFormatView.h"

class DriveAlignmentChart;
class DriveStepperMap;
class DriveSuiteSegments;
class DriveVerifyGrid;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage
//
//  The page of the full suite or the quick suite for one drive, and of the
//  surface test for the disk in it, which has no passes to set. The settings
//  are the passes of each pattern, the neighbor-track check, and "Leave the disk
//  formatted as". Before the suite starts, the results have the steps it will
//  run. While it runs, they have a segment for each step in the color of its
//  result, tiles for the speed, the current track, and the failed sectors, and
//  the steps in a column beside the live results of the step that runs. When it
//  ends, the window saves the run and opens its results.
//
//  A change of state creates the controls again, at the next ApplyPending.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuitePage : public DriveTestAreaPane
{
public:
    DriveSuitePage (ExplorerContext & context, IDriveTestHost & host);
    ~DriveSuitePage() override;

    static constexpr int    kStateWidthDip     = 72;
    static constexpr int    kTimeWidthDip      = 64;
    static constexpr int    kDetailWidthDip    = 144;
    static constexpr int    kCheckboxWidthDip  = 320;
    static constexpr int    kProgressHeightDip = 8;
    static constexpr int    kGridHeightDip     = 280;
    static constexpr int    kMapHeightDip      = 160;
    static constexpr int    kStepsWidthDip     = 284;
    static constexpr int    kDotGapDip         = 8;
    static constexpr int    kStepStateDip      = 64;
    static constexpr int    kTileHeightDip     = 56;
    static constexpr int    kTileCaptionDip    = 20;
    static constexpr float  kTileFontDip       = 20.0f;
    static constexpr int    kTileCount         = 3;
    static constexpr int    kRpmHeightDip      = 40;
    static constexpr float  kRpmFontDip        = 28.0f;

    //  A suite that ended is passed to this function once, with the link
    //  it ran on. The window saves it.
    using RunEndedFn = std::function<void (const std::string & link, DriveSuiteRun & run)>;

    void  SetOnRunEnded  (RunEndedFn fn) { m_onRunEnded  = std::move (fn); }
    void  SetChooseDisk  (DriveTestPromptPresenter::ChooseDiskFn fn) { m_presenter.SetChooseDisk (std::move (fn)); }

    //  What the surface test compares the drive with: its last good speed, 0
    //  for none, and whether it is verified.
    struct DriveHistory
    {
        double  lastGoodRpm = 0.0;
        bool    isVerified  = false;
    };

    //  The page for the drive on the link whose root id is `linkId`. A suite
    //  that has ended is cleared, and one that runs is shown as it is.
    void  Open (const std::wstring & linkId, DriveSuiteKind kind, const DriveHistory & history);

    //  The title of a kind of suite, such as "Full suite".
    static const wchar_t  * GetTitle (DriveSuiteKind kind) { return GetKindText (kind).title; }

    //  Starts the suite with the options, as Start does. Returns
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
    bool  HasSettings    () const override { return true; }
    void  CreateSettings () override;
    int   PlaceSettings  (int left, int right, int top) override;
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    //  The page's text for each kind of suite.
    struct KindText
    {
        const wchar_t  * title;
        const wchar_t  * description;
        const wchar_t  * startError;
    };

    struct StepRow
    {
        DxuiStatusDot  * dot    = nullptr;
        DxuiLabel      * name   = nullptr;
        DxuiLabel      * detail = nullptr;
        DxuiLabel      * time   = nullptr;
        DxuiLabel      * state  = nullptr;
    };

    static const KindText &  GetKindText    (DriveSuiteKind kind);
    static std::string       GetHelpSection (DriveSuiteKind kind);

    bool  IsSurface        () const { return m_suite.GetKind() == DriveSuiteKind::Surface; }
    bool  HasSpeed         () const { return m_suite.GetKind() != DriveSuiteKind::ReadWrite; }
    bool  HasPasses        () const { return m_suite.GetKind() == DriveSuiteKind::Full; }
    bool  HasNeighborCheck () const { return m_suite.GetKind() != DriveSuiteKind::Quick; }
    void  ClearControls    ();
    void  CreateLive       ();
    void  ApplyModel       ();
    void  ApplyOptions     ();
    void  ApplyLive        ();
    void  ApplyTiles       ();
    void  Stop             ();
    int   PlaceHeader      (int left, int right, int top);
    int   PlaceTiles       (int left, int right, int top);
    void  PlaceLive        (int left, int right, int top);

    ExplorerContext            & m_context;
    DriveSuiteRun                m_suite;
    LinkCompletionGuard          m_guard;
    DriveTestPromptPresenter     m_presenter;
    RunEndedFn                   m_onRunEnded;
    std::string                  m_link;
    std::wstring                 m_failure;
    DriveSuiteRun::State         m_builtState    = DriveSuiteRun::State::Setup;
    size_t                       m_builtSteps    = 0;
    std::vector<StepRow>         m_rows;
    DxuiLabel                  * m_description   = nullptr;
    DxuiLabel                  * m_warning       = nullptr;
    DxuiLabel                  * m_summary       = nullptr;
    DxuiLabel                  * m_stepsHeading  = nullptr;
    DxuiLabel                  * m_passesLabel   = nullptr;
    DxuiSegmentedControl       * m_passes        = nullptr;
    DxuiCheckbox               * m_neighbor      = nullptr;
    LeaveFormatView              m_leave;
    DriveSuiteSegments         * m_segments      = nullptr;
    std::array<DxuiLabel *, 3>   m_tileCaptions  = {};
    std::array<DxuiLabel *, 3>   m_tileValues    = {};
    DxuiLabel                  * m_rpm           = nullptr;
    DriveVerifyGrid            * m_grid          = nullptr;
    DriveStepperMap            * m_stepperMap    = nullptr;
    DriveAlignmentChart        * m_alignChart    = nullptr;
};
