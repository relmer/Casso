#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/CrossCheckRun.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestPromptPresenter.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage
//
//  The page of the cross-check of a computer's two drives. Before it starts,
//  it has what it does and the steps it will run, and Start. While it runs,
//  it has a state for each step and Stop; the prompt to move the disk is a
//  message box of the window. After it ends, it has each step's state, the
//  outcome with its health, and Run again; the window saves the run for each
//  drive.
//
//  Start, Stop, and Run again are stops of the page, so Tab visits the button
//  of the state the page is in. A change of state creates the controls
//  again, at the next ApplyPending.
//
////////////////////////////////////////////////////////////////////////////////

class CrossCheckPage : public DriveTestFormPane
{
public:
    CrossCheckPage (ExplorerContext & context, IDriveTestHost & host);
    ~CrossCheckPage() override;

    static constexpr int  kStateWidthDip     = 96;
    static constexpr int  kDescriptionLines  = 3;
    static constexpr int  kOutcomeLines      = 3;
    static constexpr int  kDotSizeDip        = 12;
    static constexpr int  kDotGapDip         = 8;

    //  A cross-check that ended is passed to this function once, with the
    //  link it ran on. The window saves it.
    using RunEndedFn = std::function<void (const std::string & link, CrossCheckRun & run)>;

    void  SetOnRunEnded  (RunEndedFn fn) { m_onRunEnded  = std::move (fn); }
    void  SetGetLastDisk (LastDiskFn fn) { m_getLastDisk = std::move (fn); }

    //  The page for the two drives on the link with the id, in `slot`. A
    //  cross-check that has ended is cleared, and one that runs is not.
    void  Open (const std::string & link, Byte slot, const CrossCheckRun::Drive & driveA, const CrossCheckRun::Drive & driveB);

    //  Starts the cross-check, as Start does. Returns false when it can't
    //  start.
    bool  Start();

    //  The cross-check's prompt displayed, the controls set from the model,
    //  and the end of a cross-check passed to the window once.
    void  Refresh();

    CrossCheckRun        & GetRun ()       { return m_run; }
    const CrossCheckRun  & GetRun () const { return m_run; }

    const std::string  & GetLink () const { return m_link; }

    bool  IsRunning () const { return m_run.GetState() == CrossCheckRun::State::Running; }

    //  The running time, drawn again between the Apple's replies.
    void  UpdateTimes ();

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct StepRow
    {
        DxuiLabel  * name  = nullptr;
        DxuiLabel  * state = nullptr;
    };

    void  ApplyModel  ();
    void  Stop        ();
    void  Reset       ();

    ExplorerContext            & m_context;
    CrossCheckRun                m_run;
    LinkCompletionGuard          m_guard;
    DriveTestPromptPresenter     m_presenter;
    RunEndedFn                   m_onRunEnded;
    LastDiskFn                   m_getLastDisk;
    std::string                  m_link;
    std::wstring                 m_failure;
    CrossCheckRun::State         m_builtState   = CrossCheckRun::State::Setup;
    std::vector<StepRow>         m_rows;
    DxuiLabel                  * m_title        = nullptr;
    DxuiLabel                  * m_description  = nullptr;
    DxuiLabel                  * m_stateText    = nullptr;
    DxuiLabel                  * m_stepsHeading = nullptr;
    DxuiStatusDot              * m_outcomeDot   = nullptr;
    DxuiLabel                  * m_outcome      = nullptr;
    DxuiButton                 * m_start        = nullptr;
    DxuiButton                 * m_stop         = nullptr;
    DxuiButton                 * m_again        = nullptr;
};
