#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/CrossCheckRun.h"
#include "CassoExplorer/Window/DriveTestAreaPane.h"
#include "CassoExplorer/Window/DriveTestPromptPresenter.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage
//
//  The cross-check of a computer's two drives, with a row for each step and the
//  state it has. Before the cross-check starts, the settings area has what it
//  does. The prompt to move the disk is a message box of the window. After the
//  cross-check ends, the page has the outcome under its health, and the window
//  saves the run for each drive.
//
//  A change of state creates the controls again, at the next ApplyPending.
//
////////////////////////////////////////////////////////////////////////////////

class CrossCheckPage : public DriveTestAreaPane
{
public:
    CrossCheckPage (ExplorerContext & context, IDriveTestHost & host);
    ~CrossCheckPage() override;

    static constexpr int  kStateWidthDip = 96;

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
    bool  HasSettings    () const override { return m_run.GetState() == CrossCheckRun::State::Setup; }
    void  CreateSettings () override;
    int   PlaceSettings  (int left, int right, int top) override;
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
    DxuiLabel                  * m_description  = nullptr;
    DxuiLabel                  * m_stepsHeading = nullptr;
    DxuiLabel                  * m_outcome      = nullptr;
};
