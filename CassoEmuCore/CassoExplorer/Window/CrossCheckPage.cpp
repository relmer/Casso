#include "Pch.h"

#include "CassoExplorer/Window/CrossCheckPage.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::CrossCheckPage
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckPage::CrossCheckPage (ExplorerContext & context, IDriveTestHost & host)
    : DriveTestFormPane (host),
      m_context         (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::~CrossCheckPage
//
//  A prompt's wait ends unanswered, so the link's thread isn't left waiting.
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckPage::~CrossCheckPage()
{
    if (m_run.GetPrompt() != nullptr)
    {
        m_run.GetPrompt()->Abandon();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::Open
//
//  A cross-check that ended is cleared so the page starts at its steps.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::Open (const std::string & link, Byte slot, const CrossCheckRun::Drive & driveA, const CrossCheckRun::Drive & driveB)
{
    CassoLinkSession  * session    = nullptr;
    DriveController     controller = DriveController::DiskII;



    m_link = link;
    m_failure.clear();

    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        controller = DriveTestPageModel::GetControllerType (session->GetClient(), slot);
    }

    if (!IsRunning())
    {
        m_run.Reset();
        m_run.SetDrives (driveA, driveB, slot, controller);
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::Start
//
//  The cross-check runs on the link's thread, through the session's queue.
//
////////////////////////////////////////////////////////////////////////////////

bool CrossCheckPage::Start()
{
    HRESULT                  hr        = S_OK;
    int                      drive     = m_run.GetDrive (CrossCheckSide::A).number;
    CrossCheckRun::WorkFn    work;
    bool                     isStarted = false;



    if (!m_run.CanStart() || m_context.app.links == nullptr)
    {
        return false;
    }

    m_run.SetLastDisk (m_getLastDisk ? m_getLastDisk (m_link, drive) : KnownDisk());
    m_run.Start();
    BAIL_OUT_IF (!IsRunning(), S_OK);

    work = m_run.GetWork();

    hr = m_context.app.links->Submit (m_link, [drive, work] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [work] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return work (host, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        m_failure = L"The cross-check couldn't be started.";

        m_run.Reset();
    }

    isStarted = SUCCEEDED (hr);

    RequestRebuild();

Error:
    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::Stop
//
//  The session's Cancel is sent to the Apple between readings, and a prompt
//  that is waiting gets the answer Cancel.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::Stop()
{
    CassoLinkSession  * session = nullptr;



    if (!m_run.CanStop())
    {
        return;
    }

    m_run.RequestStop();

    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::Reset
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::Reset()
{
    m_run.Reset();
    RequestRebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::Refresh
//
//  The prompt to move the disk is displayed, and the end of a cross-check is
//  passed to the window once. The controls are rebuilt when the state
//  changed, and set from the model otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::Refresh()
{
    bool  isEnded = false;



    if (m_run.GetPrompt() != nullptr && IsRunning())
    {
        m_presenter.Show (m_context, m_host.GetHwnd(), *m_run.GetPrompt(), L"Cross-check drives");
    }

    isEnded = m_run.Refresh();

    if (m_isVisible)
    {
        if (m_run.GetState() != m_builtState)
        {
            RequestRebuild();
        }
        else
        {
            ApplyModel();
        }
    }

    if (isEnded && m_onRunEnded)
    {
        m_onRunEnded (m_link, m_run);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::CreateControls
//
//  The title, what the cross-check does or its state, a row for each step,
//  and the button of the state the page is in. A cross-check that ended has
//  its outcome with a dot of its health.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::CreateControls()
{
    std::vector<CrossCheckRun::StepView>  steps  = m_run.GetSteps();
    CrossCheckRun::State                  state  = m_run.GetState();
    CrossCheckResult                      result;
    DriveHealth                           health = DriveHealth::Untested;



    m_rows.clear();

    m_title = m_description = m_stateText = m_stepsHeading = m_outcome = nullptr;
    m_outcomeDot = nullptr;
    m_start = m_stop = m_again = nullptr;

    m_builtState = state;

    m_title = CreateHeading (L"Cross-check drives: " + m_run.GetDrive (CrossCheckSide::A).label + L" and " + m_run.GetDrive (CrossCheckSide::B).label);

    if (state == CrossCheckRun::State::Setup)
    {
        m_description = CreateLabel (L"Each drive formats a scratch disk and the other drive reads it, which finds a drive that is off center when neither disk "
                                     L"is a commercial one. The cross-check erases the disk, so use a scratch disk.", DxuiTextRole::Muted);
    }
    else
    {
        m_stateText = CreateLabel (L"");
    }

    m_stepsHeading = CreateSectionHeading (L"Steps");

    for (const CrossCheckRun::StepView & step : steps)
    {
        StepRow  row;



        row.name  = CreateLabel (step.name);
        row.state = CreateLabel (step.stateText, DxuiTextRole::Muted);

        m_rows.push_back (row);
    }

    if (state == CrossCheckRun::State::Setup)
    {
        m_start = m_panel->CreateChild<DxuiButton> (L"Start");
        m_start->SetVariant (DxuiButton::Variant::Primary);
        m_start->SetOnClick ([this]() { Start(); });

        AddStop (*m_start);
    }
    else if (state == CrossCheckRun::State::Running)
    {
        m_stop = m_panel->CreateChild<DxuiButton> (L"Stop");
        m_stop->SetOnClick ([this]() { Stop(); });

        AddStop (*m_stop);
    }
    else
    {
        result = m_run.GetResult();
        health = (result.outcome == CrossCheckOutcome::Incomplete) ? DriveHealth::Untested : DriveTestTreeModel::GetLevelHealth (result.level);

        m_outcomeDot = CreateHealthDot (health);
        m_outcome    = CreateLabel (L"");

        m_again = m_panel->CreateChild<DxuiButton> (L"Run again");
        m_again->SetVariant (DxuiButton::Variant::Primary);
        m_again->SetOnClick ([this]() { Reset(); });

        AddStop (*m_again);
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::UpdateTimes
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::UpdateTimes()
{
    if (IsShowing() && IsRunning())
    {
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::ApplyModel
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::ApplyModel()
{
    std::vector<CrossCheckRun::StepView>  steps = m_run.GetSteps();



    if (m_title == nullptr)
    {
        return;
    }

    if (steps.size() != m_rows.size())
    {
        RequestRebuild();
        return;
    }

    for (size_t index = 0; index < steps.size(); index++)
    {
        m_rows[index].state->SetText (steps[index].stateText);
        m_rows[index].state->SetTextRole ((steps[index].state == DriveSuiteStepState::Failed)  ? DxuiTextRole::Error
                                        : (steps[index].state == DriveSuiteStepState::Waiting ||
                                           steps[index].state == DriveSuiteStepState::Skipped) ? DxuiTextRole::Muted : DxuiTextRole::Body);
    }

    if (m_stateText != nullptr)
    {
        m_stateText->SetText (m_failure.empty() ? m_run.GetStateText() + L" " + m_run.GetTimeText() : m_failure);
    }

    if (m_outcome != nullptr)
    {
        m_outcome->SetText (m_run.GetOutcomeText());
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::PlaceControls
//
//  The title, then the description or the state, the steps in a column with a
//  state at the right, and the outcome and the button. The controls not made
//  yet take no room.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::PlaceControls (int left, int right, int top)
{
    int  gap    = ToPx (kRowGapDip);
    int  rowH   = ToPx (kRowHeightDip);
    int  stateW = ToPx (kStateWidthDip);
    int  dotPx  = ToPx (kDotSizeDip);
    int  dotGap = ToPx (kDotGapDip);



    if (m_title == nullptr)
    {
        return;
    }

    m_panel->PlaceChild (*m_title, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    if (m_description != nullptr)
    {
        m_panel->PlaceChild (*m_description, RECT { left, top, right, top + rowH * kDescriptionLines });
        top += rowH * kDescriptionLines + ToPx (kSectionGapDip);
    }

    if (m_stateText != nullptr)
    {
        m_panel->PlaceChild (*m_stateText, RECT { left, top, right, top + rowH * 2 });
        top += rowH * 2 + ToPx (kSectionGapDip);
    }

    m_panel->PlaceChild (*m_stepsHeading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (const StepRow & row : m_rows)
    {
        m_panel->PlaceChild (*row.name,  RECT { left, top, right - stateW - gap, top + rowH });
        m_panel->PlaceChild (*row.state, RECT { right - stateW, top, right, top + rowH });
        top += rowH;
    }

    top += ToPx (kSectionGapDip) - gap;

    if (m_outcome != nullptr)
    {
        m_panel->PlaceChild (*m_outcomeDot, RECT { left, top + (rowH - dotPx) / 2, left + dotPx, top + (rowH + dotPx) / 2 });
        m_panel->PlaceChild (*m_outcome,    RECT { left + dotPx + dotGap, top, right, top + rowH * kOutcomeLines });
        top += rowH * kOutcomeLines + gap;
    }

    if (m_start != nullptr)
    {
        m_panel->PlaceChild (*m_start, RECT { left, top, left + GetButtonWidthPx (L"Start"), top + rowH });
    }

    if (m_stop != nullptr)
    {
        m_panel->PlaceChild (*m_stop, RECT { left, top, left + GetButtonWidthPx (L"Stop"), top + rowH });
    }

    if (m_again != nullptr)
    {
        m_panel->PlaceChild (*m_again, RECT { left, top, left + GetButtonWidthPx (L"Run again"), top + rowH });
    }
}
