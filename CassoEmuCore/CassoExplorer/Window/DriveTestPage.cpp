#include "Pch.h"

#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestHelp.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Seams/IHostDialogs.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::DriveTestPage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::DriveTestPage (ExplorerContext & context, IDriveTestHost & host)
    : DriveTestAreaPane (host),
      m_context         (context)
{
    SetKind (DriveTestKind::Speed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::~DriveTestPage
//
//  Any wait for the user's answer to a disk check ends unconfirmed, so
//  nothing is written once the page is gone.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::~DriveTestPage()
{
    for (auto & [name, run] : m_runs)
    {
        if (run.prompt != nullptr)
        {
            run.prompt->Abandon();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPage::GetTitle (DriveTestKind kind)
{
    std::wstring  title;



    switch (kind)
    {
        case DriveTestKind::Speed:     title = L"Speed test";         break;
        case DriveTestKind::Verify:    title = L"Read/write test";  break;
        case DriveTestKind::Stepper:   title = L"Stepper test";       break;
        case DriveTestKind::Alignment: title = L"Alignment test";     break;
        case DriveTestKind::Capture:   title = L"Raw track capture";  break;
        case DriveTestKind::Scan:      title = L"Quarter-track scan"; break;
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SetKind
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SetKind (DriveTestKind kind)
{
    DriveTestView::Source  source;



    source.getModel      = [this]() -> DriveTestPageModel & { return GetRun().model; };
    source.onChanged     = [this]() { ApplyModel(); };
    source.onSaveCapture = [this]() { SaveCapture(); };

    m_kind = kind;
    m_view = DriveTestView::Make (kind, *this, source);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetRun
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::Run & DriveTestPage::GetRun()
{
    return m_runs[m_link];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetRunKind
//
////////////////////////////////////////////////////////////////////////////////

DriveTestKind DriveTestPage::GetRunKind (const std::string & link) const
{
    auto  found = m_runs.find (link);



    return (found != m_runs.end()) ? found->second.model.GetKind() : m_kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::IsRunning
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::IsRunning (const std::string & link) const
{
    auto  found = m_runs.find (link);



    return found != m_runs.end() && found->second.model.IsActive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Update
//
//  The drive map is read again each time, so a drive that appears or goes
//  away while the page is visible is picked up.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Update (const std::wstring & linkId, bool visible)
{
    std::wstring         link;
    int                  slot    = 0;
    int                  drive   = 0;
    CassoLinkSession   * session = nullptr;



    if (visible && TreeModel::TryParseLinkId (linkId, link, slot, drive))
    {
        m_link  = TextEncoding::WideToNarrow (link);
        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

        GetRun().model.SetDriveMap (session != nullptr ? session->GetDriveMap() : (Byte) 0);
        GetRun().model.SetSlot     ((Byte) slot);

        if (session != nullptr)
        {
            GetRun().model.SetController    (DriveTestPageModel::GetControllerType (session->GetClient(), (Byte) slot));
            GetRun().model.SetComputerModel (session->GetClient().GetModelName());
        }
    }

    if (visible && !m_link.empty())
    {
        ShowTest (GetRun().model.IsActive() ? GetRun().model.GetKind() : m_kind);
        ClearFocus();
    }
    else
    {
        Hide();
    }

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ShowTest
//
//  The controls refer to their view, so the last view is deleted only after
//  Rebuild removes them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ShowTest (DriveTestKind kind)
{
    std::unique_ptr<DriveTestView>  last = std::move (m_view);



    SetKind (kind);
    Rebuild();
    FocusOnOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SelectDrive
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SelectDrive (int drive)
{
    DriveTestPageModel        & model  = GetRun().model;
    const std::vector<int>    & drives = model.GetDrives();
    auto                        found  = std::find (drives.begin(), drives.end(), drive);



    if (found != drives.end() && !model.IsActive())
    {
        model.SelectIndex ((int) (found - drives.begin()));
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SelectLeaveFormat
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SelectLeaveFormat (DriveTestKind kind, VerifyLeaveFormat format)
{
    GetRun().model.SelectLeaveFormat (kind, (int) format);
    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SetDiagnosisText
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SetDiagnosisText (const std::string & link, const std::wstring & text)
{
    auto  found = m_runs.find (link);



    if (found != m_runs.end())
    {
        found->second.model.SetDiagnosisText (text);
    }

    if (link == m_link && m_isVisible)
    {
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::UpdateTimes
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::UpdateTimes()
{
    if (IsTiming())
    {
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::CreateSettings
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::CreateSettings()
{
    m_intro = CreateLabel (GetRun().model.GetIntroText (m_kind), DxuiTextRole::Muted);
    CreateHelpLink (DriveTestHelp::GetTestSection (DriveRunBuilder::GetTestId (m_kind)));

    m_view->CreateSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::PlaceSettings (int left, int right, int top)
{
    int  introB   = PlaceText (*m_intro, left, right, top);
    int  extraGap = ToPx (kIntroGapDip) - ToPx (kRowGapDip);
    int  bottom   = m_view->PlaceSettings (left, right, introB + extraGap);



    return (bottom > introB + extraGap) ? bottom : introB;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::CreateControls()
{
    m_view->CreateResults();

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::PlaceControls (int left, int right, int top)
{
    m_view->PlaceResults (left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ApplyModel
//
//  The controls set from the shown computer's model. While a test stops, the
//  button is disabled and the focus stays on it, since it then becomes Start.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ApplyModel()
{
    const DriveTestPageModel  & model     = GetRun().model;
    bool                        isActive  = model.IsActive() && model.GetKind() == m_kind;
    bool                        canStop   = model.CanStop() && m_kind != DriveTestKind::Capture;
    bool                        isChanged = false;



    if (GetActionButton() == nullptr)
    {
        return;
    }

    isChanged = m_view->Apply (model);
    isChanged = m_intro->GetText() != model.GetIntroText (m_kind) || isChanged;

    m_intro->SetText (model.GetIntroText (m_kind));

    if (isActive)
    {
        SetAction (model.GetStopLabel(), false, canStop, [this]() { StopTest(); });
    }
    else
    {
        SetAction (L"Start", true, m_view->CanStart (model), [this]() { StartTest(); });
    }

    SetNote   (m_view->IsErasing() ? kErasesNote : L"");
    SetStatus (model.GetStatusText (m_kind), model.IsFailed (m_kind), model.GetTimeText (m_kind), model.GetHealth (m_kind));

    if (isChanged)
    {
        LayoutAgain();
    }

    if (!model.IsActive())
    {
        LeaveUnusableStop();
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Refresh
//
//  Every computer's run takes its feed, so a run ends while another computer's
//  page is shown. The results the session read on connect go to each run with no
//  feed, so the page displays a verify the computer finished while the link was
//  down, as it ended.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Refresh()
{
    HRESULT             hr      = S_OK;
    CassoLinkStatus     status;
    CassoLinkSession  * session = nullptr;
    std::vector<Byte>   stored;



    for (auto & [name, run] : m_runs)
    {
        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (name) : nullptr;

        if (run.feed == nullptr && session != nullptr && session->TryGetDriveTestResults (stored))
        {
            run.model.ApplyStoredResults (stored);
        }

        if (run.prompt != nullptr)
        {
            ShowPrompts (run);
        }

        if (run.feed == nullptr)
        {
            continue;
        }

        TakeFeed (run);

        if (!run.feed->TryTakeEnd (hr, status))
        {
            continue;
        }

        if (run.model.GetKind() == DriveTestKind::Capture)
        {
            run.model.FinishCapture (hr, run.feed->TakeCapture());
        }
        else
        {
            run.model.Finish (hr, status);
            run.model.SetResultsArea (run.feed->TakeResults());
        }

        run.model.SetDiskId (run.feed->GetDiskId());
        run.feed.reset();

        SaveEndedRun (name, run);
    }

    if (m_isVisible)
    {
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::TakeFeed
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::TakeFeed (Run & run)
{
    for (const VerifyTrack & track : run.feed->TakeTracks())
    {
        if (track.isPhase)
        {
            run.model.SetTrackPhase (track.track, track.phase);
        }
        else
        {
            run.model.AddTrackResults (track.pass, track.track, track.results);
        }
    }

    run.model.AddStepReplies (run.feed->TakeSteps());

    for (const SpeedReading & reading : run.feed->TakeReadings())
    {
        run.model.AddReading (reading.timeMs, reading.rpm);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SaveEndedRun
//
//  A run that ended is passed to the window's function once, for the link it
//  ran on. A page with no function passes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SaveEndedRun (const std::string & link, Run & run)
{
    DriveTestKind  kind = DriveTestKind::Speed;



    if (m_onRunEnded && run.model.TryTakeEndedRun (kind))
    {
        m_onRunEnded (link, kind, run.model);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ShowPrompts
//
//  A disk check's messages, owned by the drive test window. The test's time
//  stops while one is open.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ShowPrompts (Run & run)
{
    std::shared_ptr<DriveTestPrompt>  prompt = run.prompt;



    m_presenter.Show (m_context, m_host.GetHwnd(), *prompt, run.model.GetPromptTitle(), [&run] (bool isOpen)
    {
        if (isOpen)
        {
            run.model.PauseClock();
        }
        else
        {
            run.model.ResumeClock();
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StartTest
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StartTest()
{
    Run     & run  = GetRun();
    WorkFn    work;



    if (!m_view->CanStart (run.model) || m_context.app.links == nullptr)
    {
        return;
    }

    if (run.prompt != nullptr)
    {
        run.prompt->Abandon();
        run.prompt.reset();
    }

    work = BeginRun (run);

    SubmitRun (work);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::BeginRun
//
//  Starts the page's test in the model, and returns its work for the link's
//  thread. A test that erases the disk has a prompt, for the disk check's messages
//  (ShowPrompts).
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::WorkFn DriveTestPage::BeginRun (Run & run)
{
    std::shared_ptr<DriveSpeedFeed>   feed     = std::make_shared<DriveSpeedFeed>();
    std::shared_ptr<DriveTestPrompt>  prompt   = m_view->IsErasing() ? std::make_shared<DriveTestPrompt>() : nullptr;
    int                               drive    = run.model.GetSelectedDrive();
    int                               passes   = run.model.GetPasses();
    Byte                              pattern  = run.model.GetPatternByte();
    int                               position = run.model.GetCapturePosition();
    VerifyFindings                    leave    = run.model.GetLeave (m_kind);
    KnownDisk                         last     = m_getLastDisk ? m_getLastDisk (m_link, drive) : KnownDisk();
    WorkFn                            work;



    run.feed   = feed;
    run.prompt = prompt;

    switch (m_kind)
    {
        case DriveTestKind::Speed:
            run.model.Start();
            work = [drive, feed] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> &)
            {
                return DriveTestRuns::RunSpeedTest (host, drive, *feed, report);
            };
            break;

        case DriveTestKind::Verify:
            run.model.StartVerify();
            work = [drive, passes, pattern, leave, last, feed, prompt] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
            {
                return DriveTestRuns::RunVerifyTest (host, drive, passes, pattern, leave, last, *prompt, *feed, report, isCanceled);
            };
            break;

        case DriveTestKind::Stepper:
            run.model.StartStepper();
            work = [drive, leave, last, feed, prompt] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
            {
                return DriveTestRuns::RunStepperTest (host, drive, leave, last, *prompt, *feed, report, isCanceled);
            };
            break;

        case DriveTestKind::Alignment:
            run.model.StartAlignment();
            work = [drive, feed] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> &)
            {
                return DriveTestRuns::RunAlignmentTest (host, drive, *feed, report);
            };
            break;

        case DriveTestKind::Capture:
            run.model.StartCapture();
            work = [drive, position, feed] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> &)
            {
                return DriveTestRuns::RunCaptureTest (host, drive, position, *feed, report);
            };
            break;

        case DriveTestKind::Scan:
            break;
    }

    return work;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SubmitRun
//
//  The run's work goes to the link's thread through the session's queue, for
//  the drive picked. Its completion has no message: the page's state has how the
//  run ended.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SubmitRun (const WorkFn & work)
{
    HRESULT   hr    = S_OK;
    Run     & run   = GetRun();
    int       drive = run.model.GetSelectedDrive();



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
        run.model.FailStart (L"The drive test couldn't be started.");
        run.model.SetDiskId (std::string());
        run.feed.reset();

        SaveEndedRun (m_link, run);
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StopTest
//
//  The session's Cancel is sent to the computer between readings.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StopTest()
{
    CassoLinkSession  * session = nullptr;



    if (!GetRun().model.CanStop())
    {
        return;
    }

    GetRun().model.RequestStop();
    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SaveCapture
//
//  The image goes where the user picks, through the image picker, as the
//  link's disk images do.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SaveCapture()
{
    HRESULT                  hr     = S_OK;
    Run                    & run    = GetRun();
    FileDialogSpec           spec;
    std::filesystem::path    picked;
    bool                     chosen = false;



    BAIL_OUT_IF (!run.model.CanSave(), S_OK);

    spec.filters          = { FileDialogFilter { L"WOZ disk images", L"*.woz" } };
    spec.defaultExtension = L"woz";
    spec.defaultFileName  = run.model.GetCaptureFileName();
    spec.title            = L"Save captured track";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (m_host.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    hr = m_context.browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (picked.wstring()), run.model.GetCapture().woz);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The captured track couldn't be saved.", L"Save captured track", MB_OK | MB_ICONERROR, {}, -1);
    }

    return;
}
