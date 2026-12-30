#include "Pch.h"

#include "CassoExplorer/Window/CrossCheckPage.h"
#include "CassoExplorer/Model/DriveTestHelp.h"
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
    : DriveTestAreaPane (host),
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

    m_failure.clear();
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
        m_presenter.Show (m_context, m_host.GetHwnd(), *m_run.GetPrompt(), L"Cross-check drives", [this] (bool isOpen)
        {
            if (isOpen)
            {
                m_run.PauseClock();
            }
            else
            {
                m_run.ResumeClock();
            }
        });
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
//  CrossCheckPage::CreateSettings
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::CreateSettings()
{
    m_description = CreateLabel (L"Each drive formats a scratch disk, and the other drive reads it. Use this to check alignment when you don't have a "
                                 L"commercial disk.", DxuiTextRole::Muted);
    CreateHelpLink (DriveTestHelp::GetTestSection (CrossCheck::kTestId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int CrossCheckPage::PlaceSettings (int left, int right, int top)
{
    return PlaceText (*m_description, left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::CreateControls
//
//  The outcome of a cross-check that ended, and a row for each step.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::CreateControls()
{
    m_rows.clear();

    m_builtState   = m_run.GetState();
    m_outcome      = CreateLabel (L"");
    m_stepsHeading = CreateSectionHeading (L"Steps");

    for (const CrossCheckRun::StepView & step : m_run.GetSteps())
    {
        StepRow  row;

        row.name  = CreateLabel (step.name);
        row.state = CreateLabel (step.stateText, DxuiTextRole::Muted);

        m_rows.push_back (row);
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
    std::vector<CrossCheckRun::StepView>  steps   = m_run.GetSteps();
    CrossCheckResult                      result;
    DriveHealth                           health  = DriveHealth::Untested;
    bool                                  isEnded = m_run.GetState() == CrossCheckRun::State::Ended;



    if (m_stepsHeading == nullptr)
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

    if (isEnded)
    {
        result = m_run.GetResult();
        health = (result.outcome == CrossCheckOutcome::Incomplete) ? DriveHealth::Untested : DriveTestTreeModel::GetLevelHealth (result.level);

        m_outcome->SetText (m_run.GetOutcomeText());
    }

    SetNote   (std::format (L"Erases the disk in the \"{}\" drive", m_run.GetDrive (CrossCheckSide::A).label));
    SetStatus (m_failure.empty() ? m_run.GetStateText() : m_failure, !m_failure.empty(), m_run.GetTimeText(), health);

    if (IsRunning())
    {
        SetAction (L"Stop", false, m_run.CanStop(), [this]() { Stop(); });
    }
    else
    {
        SetAction (L"Start", true, m_run.CanStart(), [this]() { Start(); });
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckPage::PlaceControls (int left, int right, int top)
{
    int  gap    = ToPx (kRowGapDip);
    int  rowH   = ToPx (kRowHeightDip);
    int  stateW = ToPx (kStateWidthDip);



    top = PlaceText (*m_outcome, left, right, top, kSectionGapDip);

    //  The gap between the status and the steps while there is no outcome.
    if (m_run.GetState() != CrossCheckRun::State::Setup && m_outcome->GetText().empty())
    {
        top += ToPx (kSectionGapDip);
    }

    m_panel->PlaceChild (*m_stepsHeading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (const StepRow & row : m_rows)
    {
        m_panel->PlaceChild (*row.name,  RECT { left, top, right - stateW - gap, top + rowH });
        m_panel->PlaceChild (*row.state, RECT { right - stateW, top, right, top + rowH });
        top += rowH;
    }
}
