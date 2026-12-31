#include "Pch.h"

#include "CassoExplorer/Window/DriveTestWindow.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveReportExport.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "resource.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"
#include "Seams/IHostDialogs.h"
#include "Seams/IMessageBoxes.h"
#include "Version.h"





//  Each drive test window by its HWND, for the tick timer's callback.
static std::map<HWND, DriveTestWindow *>  s_windows;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::DriveTestWindow
//
////////////////////////////////////////////////////////////////////////////////

DriveTestWindow::DriveTestWindow (ExplorerContext & context, IFileSystem & fs, const std::wstring & root)
    : m_context      (context),
      m_fs           (fs),
      m_store        (fs, root),
      m_connections  (m_store),
      m_recorder     (m_store, m_connections),
      m_testPage     (context, m_host),
      m_suitePage    (context, m_host),
      m_crossPage    (context, m_host),
      m_readPage     (context, m_host),
      m_recoveryPage (context, m_host),
      m_computerPage (m_host, m_services),
      m_drivePage    (m_host, m_services),
      m_historyPage  (m_host, m_services),
      m_runPage      (m_host, m_services),
      m_causePage    (m_host, m_services),
      m_diskPage     (m_host, m_services),
      m_chooser      (context, m_host, m_services, [this]() { RefreshTree (true); Animate(); }),
      m_imageSaver   (context, m_host, m_services, [this]() { RefreshTree (true); Animate(); }),
      m_editor       (context, *this, m_services,
                      [this] (const std::wstring & nodeId) { SelectNode (nodeId); },
                      [this] (const std::wstring & nodeId) { OnTreeChanged (nodeId); }),
      m_tour         (m_store, m_connections, context.prefs,
                      { [this]() { SetTourAside(); },
                        [this] (const std::wstring & nodeId, DriveTestTourArea area) { ShowTourStep (nodeId, area); },
                        [this] (const std::wstring & nodeId) { EndTour (nodeId); },
                        [this] (DriveTestTourArea area) { return GetTourRect (area); },
                        [this]() { m_context.window.SaveSession(); } })
{
    m_services.store       = &m_store;
    m_services.connections = &m_connections;
    m_services.getRuns     = [this]() -> const DriveRunsByDrive & { return m_runs; };
    m_services.onChanged   = [this] (const std::wstring & nodeId) { OnChanged (nodeId); };
    m_services.exportReport = [this] (const std::string & driveId, const std::string & runId) { ExportReport (driveId, runId); };
    m_services.getRunState = [this] (const std::string & driveId) { return GetRunState (driveId); };
    m_services.isTesting   = [this] (const std::string & driveId) { return IsTesting (driveId); };
    m_services.openVerify  = [this] (const std::string & driveId) { OpenTest (driveId, DriveAction::ReadWrite); };
    m_services.chooseDisk  = [this] (const std::vector<std::string> & runIds) { return m_chooser.Choose (runIds); };
    m_services.setDisk     = [this] (const std::vector<std::string> & runIds, const DiskChoice & choice) { return m_chooser.Apply (runIds, choice); };
    m_services.openReadTest = [this] (const std::string & driveId, const std::string & diskId) { OpenReadTest (driveId, diskId); };
    m_services.saveImage   = [this] (const std::string & runId, const DiskImageSaver::BuildFn & build, const ReadCounts & counts) { m_imageSaver.Save (runId, build, counts); };
    m_services.showImage   = [this] (const std::string & path) { m_imageSaver.ShowInFolder (path); };
    m_services.openCause   = [this] (const CauseTopic & topic) { OpenCause (topic); };
    m_services.getNow      = []()
    {
        SYSTEMTIME  utc = {};



        GetSystemTime (&utc);

        return DriveTestPageModel::FormatTimestamp (utc);
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::~DriveTestWindow
//
//  The backend is torn down first, so no paint or message is sent to the
//  pages while they are destroyed.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestWindow::~DriveTestWindow()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Open
//
//  Null, after a message, when the saved computers and drives can't be read.
//  A new catalog isn't started then, since saving it would replace the file.
//
//  The window has no owner, so it has a taskbar button and either it or the
//  main window can be in front. It opens centered on the main window.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<DriveTestWindow> DriveTestWindow::Open (ExplorerContext & context, HWND owner, IFileSystem & fs, const std::wstring & root)
{
    HRESULT                           hr     = S_OK;
    std::unique_ptr<DriveTestWindow>  window = std::make_unique<DriveTestWindow> (context, fs, root);
    DxuiWindow::CreateParams          params;



    hr = window->m_store.Load();

    if (FAILED (hr))
    {
        context.messageBoxes.Show (owner, context.theme, std::format (L"Casso Drive Test can't read its saved drive tests.\n\n\"{}\" is damaged or can't be opened.", std::filesystem::path (window->m_store.GetCatalogPath()).make_preferred().wstring()), L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
    }

    CHR (hr);

    params.title                    = L"Casso Drive Test";
    params.hInstance                = (owner != nullptr) ? (HINSTANCE) GetWindowLongPtrW (owner, GWLP_HINSTANCE) : GetModuleHandleW (nullptr);
    params.placementAnchorHwnd      = owner;
    params.appIconBig               = LoadIconW (params.hInstance, MAKEINTRESOURCEW (IDI_CASSO_EXPLORER));
    params.appIconSmall             = params.appIconBig;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kMinWidthDip, kHeightDip / 2 };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = window->Create (params);
    CHRA (hr);

    window->SetAppCaptionIcon (params.hInstance);
    window->SetTheme (context.theme);

Error:
    return SUCCEEDED (hr) ? std::move (window) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::SetAppCaptionIcon
//
//  Draws Casso Explorer's icon in the caption bar. On a failure the caption
//  has no icon.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::SetAppCaptionIcon (HINSTANCE instance)
{
    HRESULT        hr   = E_FAIL;
    HICON          icon = (HICON) LoadImageW (instance, MAKEINTRESOURCEW (IDI_CASSO_EXPLORER), IMAGE_ICON, kCaptionIconPx, kCaptionIconPx, LR_DEFAULTCOLOR);
    DxuiIconImage  image;



    if (icon != nullptr)
    {
        hr = DxuiIconImage::FromHicon (icon, kCaptionIconPx, image);
        DestroyIcon (icon);
    }

    if (SUCCEEDED (hr) && GetPopupHost() != nullptr)
    {
        GetPopupHost()->SetCaptionIcon (std::move (image.bgraPremul), image.width, image.height);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnCreate
//
//  The tree, the Back button and title of a test, the Tour and Export report
//  buttons, and the pages, all hidden but the tree and those two buttons. The first computer
//  is selected.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OnCreate()
{
    DriveTestPromptPresenter::ChooseDiskFn  chooseDisk = [this]() { return m_chooser.ChooseForTest(); };



    s_windows[GetHwnd()] = this;

    m_tree = CreateChild<DxuiTreeView>();
    m_tree->SetShowCheckboxes (false);
    m_tree->SetHorizontalScrollEnabled (false);
    m_tree->SetLeftPadDip (kTreeLeftPadDip);
    m_tree->SetOnSelect ([this] (const std::wstring & id) { ShowNode (id); });
    m_tree->SetDotColorFn ([] (int dot, const IDxuiTheme & theme) { return DriveTestTreeModel::GetHealthColor (DriveTestTreeModel::GetDotHealth (dot), theme); });

    m_tree->SetHwnd (GetHwnd());

    m_editor.Create (*m_tree);

    m_back = CreateChild<DxuiButton> (L"Back");
    m_back->SetOnClick ([this]() { GoBack(); });
    m_back->SetVisible (false);

    m_tourButton = CreateChild<DxuiButton> (L"Tour");
    m_tourButton->SetOnClick ([this]() { ShowTour(); });

    m_export = CreateChild<DxuiButton> (L"Export report");
    m_export->SetOnClick ([this]() { ExportSelected(); });
    m_export->SetEnabled (false);

    m_title = CreateChild<DxuiLabel>();
    m_title->SetTextRole    (DxuiTextRole::Heading);
    m_title->SetFontSizeDip (DriveTestFormPane::kHeadingFontDip);
    m_title->SetVisible     (false);

    for (DriveTestFormPane * page : std::initializer_list<DriveTestFormPane *> { &m_testPage, &m_suitePage, &m_crossPage, &m_readPage, &m_recoveryPage, &m_runPage })
    {
        page->SetOnHelp ([this] (const std::string & section) { m_context.cassoLinkManager.ShowHelp (ExplorerHelpTopic::DriveTest, section, GetHwnd()); });
    }

    m_testPage.Create();
    m_suitePage.Create();
    m_crossPage.Create();
    m_readPage.Create();
    m_recoveryPage.Create();
    m_computerPage.Create();
    m_drivePage.Create();
    m_runPage.Create();
    m_diskPage.Create();
    m_historyPage.Create();
    m_causePage.Create();

    m_causePage.SetOnStart    ([this] (const CauseTopic & topic, const CauseStep & step) { StartCauseStep (topic, step); });
    m_testPage.SetOnFindCause ([this]() { FindTestCause(); });

    m_readPage.SetServices     (m_services);
    m_recoveryPage.SetServices (m_services);

    m_drivePage.SetOnAction  ([this] (DriveAction action) { OpenTest    (m_drivePage.GetDriveId(), action); });
    m_drivePage.SetOnHistory ([this] (DriveCheck check)   { OpenHistory (m_drivePage.GetDriveId(), check); });
    m_drivePage.SetOnRetest  ([this] (DriveCheck check)   { Retest      (m_drivePage.GetDriveId(), check); });

    m_computerPage.SetOnTestAll ([this] (const std::string & computerId) { StartTestAll (computerId); });

    m_computerPage.SetOnCrossCheck ([this] (const std::string & computerId) { StartCrossCheck (computerId); });

    m_crossPage.SetOnRunEnded ([this] (const std::string & link, CrossCheckRun & run)
    {
        RecordCrossCheck (link, run);
    });

    m_readPage.SetOnRunEnded     ([this] (const std::string & link, ReadTestRun & run) { return RecordReadTest (link, run); });
    m_readPage.SetGetOtherDrives ([this] (const std::string & driveId) { return ReadTestDrives::ListOthers (m_store.GetCatalog(), m_connections, driveId); });
    m_readPage.SetOnVerify       ([this] (const std::string & driveId) { OpenTest (driveId, DriveAction::ReadWrite); });
    m_readPage.SetOnRecover      ([this] (const std::string & driveId) { OpenRecoveryScan (driveId, m_readPage.FindSavedDisk()); });
    m_readPage.SetOnReadOther    ([this] (const std::string & driveId)
    {
        SelectNode   (DriveTestTreeModel::MakeDriveNodeId (driveId));
        OpenReadTest (driveId);
        m_readPage.Start();
    });

    m_recoveryPage.SetOnRunEnded ([this] (const std::string & link, RecoveryScanRun & run) { return RecordRecovery (link, run); });
    m_recoveryPage.SetIsVerified ([this] (const std::string & driveId)
    {
        auto  found = m_runs.find (driveId);

        return found != m_runs.end() && DriveVerification::IsVerified (found->second, DiskDiagnosis::Build (m_runs, m_store.GetCatalog()));
    });

    m_suitePage.SetOnRunEnded ([this] (const std::string & link, DriveSuiteRun & run)
    {
        RecordSuite (link, run);
    });

    m_testPage.SetOnRunEnded ([this] (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model)
    {
        RecordRun (link, kind, model);
    });

    m_testPage.SetChooseDisk  (chooseDisk);
    m_suitePage.SetChooseDisk (chooseDisk);
    m_crossPage.SetChooseDisk (chooseDisk);

    LoadRuns();
    m_tree->SetNodes (DriveTestTreeModel::Build (m_store.GetCatalog(), m_connections.GetLinkTextsByComputer(), m_runs, m_running));

    if (!m_tree->GetNodes().empty())
    {
        SelectNode (m_tree->GetNodes().front().id);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Sync
//
//  A change in the connections reloads the saved runs and rebuilds the
//  visible page, since a drive's tests are enabled while its computer is
//  connected. A change during the tour is applied when the tour closes.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Sync (const std::vector<DriveTestLinkInfo> & links)
{
    HRESULT  hr        = S_OK;
    bool     isChanged = false;
    bool     isTour    = m_store.IsExample();



    if (isTour)
    {
        m_savedLinks = links;
    }

    BAIL_OUT_IF (isTour, S_OK);

    hr = m_connections.Sync (links, m_services.getNow(), isChanged);
    CHR (hr);

    if (isChanged && m_tree != nullptr)
    {
        RefreshTree (true);

        if (m_view == View::Computer)
        {
            m_computerPage.Refresh();
        }
        else if (m_view == View::Drive)
        {
            m_drivePage.Refresh();
        }
        else if (m_view == View::Run)
        {
            m_runPage.UpdateState();
        }

        m_diskPage.Refresh();
        m_historyPage.Refresh();
        m_causePage.Refresh();

        Animate();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Present
//
//  The tour opens the first time, unless a test is running.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Present()
{
    if (::IsIconic (GetHwnd()))
    {
        ShowWindow (GetHwnd(), SW_RESTORE);
    }

    Show (true);
    SetForegroundWindow (GetHwnd());

    if (m_tour.IsDue() && ListRunning().empty())
    {
        OpenTour();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowTour
//
//  Not while a test is running, since its result couldn't be saved during the
//  tour.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowTour()
{
    Present();

    if (ListRunning().empty())
    {
        OpenTour();
    }
    else
    {
        m_context.messageBoxes.Show (GetHwnd(), m_context.theme, L"The tour can't start while a test is running. Try again when the test ends.", L"Casso Drive Test", MB_OK | MB_ICONINFORMATION, {}, -1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenTour
//
//  With an example that can't be built, the window is as it was before.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenTour()
{
    HRESULT  hr = S_OK;



    hr = m_tour.Open (std::chrono::floor<std::chrono::seconds> (std::chrono::system_clock::now()), m_selectedId);
    IGNORE_RETURN_VALUE (hr, S_OK);

    Animate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::SetTourAside
//
//  Closes the page, which is of a drive or a disk that won't be in the store. The
//  user's tree is put aside, so the same rows are open after the tour.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::SetTourAside()
{
    if (!m_store.IsExample())
    {
        m_savedNodes = m_tree->GetNodes();
    }

    if (m_zone != Zone::Tour)
    {
        SetZone (Zone::Tree);
    }

    HideAllPages();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowTourStep
//
//  The example's tree replaces the user's on the first step.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowTourStep (const std::wstring & nodeId, DriveTestTourArea area)
{
    bool  isTests = area == DriveTestTourArea::Tests || area == DriveTestTourArea::DriveTests;



    LoadRuns();
    m_connections.UpdateDetected();
    m_tree->SetNodes (DriveTestTreeModel::Build (m_store.GetCatalog(), m_connections.GetLinkTextsByComputer(), m_runs, m_running));
    SelectNode (nodeId);

    if (m_view == View::Drive)
    {
        m_drivePage.ShowTests (isTests);
    }

    Animate();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::EndTour
//
//  The user's tree is shown again, then what changed in the connections during
//  the tour is applied.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::EndTour (const std::wstring & nodeId)
{
    std::optional<std::vector<DriveTestLinkInfo>>  links = std::exchange (m_savedLinks, std::nullopt);



    m_tree->SetNodes (std::exchange (m_savedNodes, {}));
    OnTreeChanged (nodeId);

    if (links.has_value())
    {
        Sync (*links);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::GetTourRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveTestWindow::GetTourRect (DriveTestTourArea area) const
{
    RECT  rect = {};



    switch (area)
    {
        case DriveTestTourArea::Tree:        rect = m_tree->GetBounds();                break;
        case DriveTestTourArea::DriveTable:  rect = m_computerPage.GetDriveTableRect(); break;
        case DriveTestTourArea::Summary:     rect = m_drivePage.GetSummaryRect();       break;
        case DriveTestTourArea::Tests:       rect = m_drivePage.GetTestsRect();         break;
        case DriveTestTourArea::DriveTests:  rect = m_drivePage.GetDriveTestsRect();    break;
        case DriveTestTourArea::RunGrid:     rect = m_runPage.GetGridRect();            break;
        case DriveTestTourArea::DiskPicture: rect = m_diskPage.GetPictureRect();        break;
        case DriveTestTourArea::HelpLink:    rect = m_runPage.GetHelpLinkRect();        break;
        case DriveTestTourArea::None:                                                   break;
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowComputer
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowComputer (const std::string & computerId)
{
    m_tour.Close();
    SelectNode (DriveTestTreeModel::MakeComputerNodeId (computerId));
    SetZone (Zone::Tree);
    Present();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowDrive
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowDrive (const std::string & driveId)
{
    m_tour.Close();
    SelectNode (DriveTestTreeModel::MakeDriveNodeId (driveId));
    SetZone (Zone::Tree);
    Present();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowLink
//
//  The connection's computer, or its drive of that number that the Apple
//  reported. A connection with no computer yet does not change the
//  selection.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowLink (const std::string & link, int drive)
{
    std::string  computerId;
    std::string  driveId;



    m_tour.Close();

    computerId = m_connections.FindComputerOfLink (link);

    if (drive > 0)
    {
        for (const Drive & each : m_store.GetCatalog().drives)
        {
            bool  isIt = each.computerId == computerId && each.isDetected && DriveTestConnections::GetDriveNumber (each.position) == drive;



            if (isIt)
            {
                driveId = each.id;
            }
        }
    }

    if (!driveId.empty())
    {
        ShowDrive (driveId);
    }
    else if (!computerId.empty())
    {
        ShowComputer (computerId);
    }
    else
    {
        Present();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Refresh
//
//  The clock timer runs while a test does, so the times count up between the Apple's replies.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Refresh()
{
    m_testPage.Refresh();
    m_suitePage.Refresh();
    m_crossPage.Refresh();
    m_readPage.Refresh();
    m_recoveryPage.Refresh();

    UpdateRunning();

    if (!m_isClockOn && IsTiming() && GetHwnd() != nullptr)
    {
        m_isClockOn = ::SetTimer (GetHwnd(), kClockTimerId, kClockMs, &DriveTestWindow::OnClockTimer) != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::LoadRuns
//
//  The saved runs of every drive, which the tree orders newest first. A
//  drive whose runs cannot be read has no runs listed.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::LoadRuns()
{
    HRESULT                     hr         = S_OK;
    std::vector<DiagnosticRun>  runs;
    size_t                      unreadable = 0;



    m_runs.clear();

    for (const Drive & drive : m_store.GetCatalog().drives)
    {
        runs.clear();

        hr = m_store.ListRuns (drive.id, runs, unreadable);

        if (SUCCEEDED (hr))
        {
            m_runs[drive.id] = runs;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RefreshTree
//
//  The tree's rows are merged with the catalog's, so what is open and the
//  highlight stay. A drive moved to a position its Apple reported is
//  detected there, so its row isn't dimmed.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::RefreshTree (bool reloadRuns)
{
    if (reloadRuns)
    {
        LoadRuns();
    }

    m_connections.UpdateDetected();

    m_tree->ReplaceRoots (DriveTestTreeModel::Build (m_store.GetCatalog(), m_connections.GetLinkTextsByComputer(), m_runs, m_running));

    if (m_onResultsChanged && !m_store.IsExample())
    {
        m_onResultsChanged();
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnChanged
//
//  A page changed the catalog. The tree is refreshed now. A node to select
//  waits for ApplyPending, since the control that requested it is
//  handling input.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OnChanged (const std::wstring & selectNodeId)
{
    RefreshTree (!selectNodeId.empty());

    if (!selectNodeId.empty())
    {
        m_pendingId = selectNodeId;
    }

    Animate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnTreeChanged
//
//  The tree changed the catalog. The runs are loaded again, the tree is
//  rebuilt, and the node is selected, which builds its page. A node that
//  is not in the tree, or none, selects the first node. A tree with no nodes
//  has no page.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OnTreeChanged (const std::wstring & selectNodeId)
{
    std::wstring        nodeId   = selectNodeId;
    DriveTestSelection  selection;
    bool                isInTree = false;



    RefreshTree (true);

    //  A row under a closed one isn't found.
    if (DriveTestTreeModel::TryParseNodeId (nodeId, selection))
    {
        ExpandAncestors (selection);
    }

    isInTree = !nodeId.empty() && m_tree->FindRowById (nodeId) >= 0;

    if (!isInTree && !m_tree->GetNodes().empty())
    {
        nodeId = m_tree->GetNodes().front().id;
    }

    if (isInTree || !m_tree->GetNodes().empty())
    {
        SelectNode (nodeId);
    }
    else
    {
        HideAllPages();

        m_selectedId.clear();
        UpdateExport();
    }

    Animate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RecordRun
//
//  The run is saved under its drive, the tree lists it, and the drive's page
//  is built again when it is showing, so its tiles and last test date have
//  the run. A run that cannot be saved is reported in a message box.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::RecordRun (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model)
{
    HRESULT      hr      = S_OK;
    std::string  driveId;



    hr = m_recorder.Record (link, kind, model, m_services.getNow(), driveId);

    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (GetHwnd(), m_context.theme, L"The drive test's results couldn't be saved.", L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
        return;
    }

    if (m_tree != nullptr)
    {
        RefreshTree    (true);
        HighlightSaved (driveId, DriveTestTreeModel::GetNewestRunId (m_runs[driveId]));
    }

    RefreshPages();

    ShowDiagnosis (link, driveId);

    Animate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowDiagnosis
//
//  The disk and the diagnosis of the drive's newest run, on the test page of
//  the link it ran on.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowDiagnosis (const std::string & link, const std::string & driveId)
{
    const DiagnosticRun  * newest = nullptr;
    RunDiskModel           disk;



    for (const DiagnosticRun & run : m_runs[driveId])
    {
        newest = (newest == nullptr || run.timestamp >= newest->timestamp) ? &run : newest;
    }

    if (newest != nullptr)
    {
        disk.Set (m_store.GetCatalog(), *newest, DiskDiagnosis::Build (m_runs));

        m_testPage.SetDiagnosisText (link, disk.GetSummaryText(), CauseChecklist::FindTopic (m_runs, newest->id, false).has_value());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ApplyPending
//
//  The visible page rebuilds what was requested, and a node that a page
//  requested is selected. Both wait while the mouse button is down, since a
//  rebuild deletes the pressed button and its click is lost.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ApplyPending()
{
    IDriveTestPane             * pane  = GetCurrentPane();
    std::wstring                 id;
    std::optional<CauseTopic>    cause;



    if (m_isPressed)
    {
        return;
    }

    id.swap    (m_pendingId);
    cause.swap (m_pendingCause);

    if (pane != nullptr)
    {
        pane->ApplyPending();
    }

    if (cause.has_value())
    {
        OpenCause (*cause);
        return;
    }

    if (!id.empty())
    {
        SelectNode (id);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::GetCurrentPane
//
////////////////////////////////////////////////////////////////////////////////

IDriveTestPane * DriveTestWindow::GetCurrentPane()
{
    IDriveTestPane  * pane = nullptr;



    switch (m_view)
    {
        case View::Computer:  pane = &m_computerPage; break;
        case View::Drive:     pane = &m_drivePage;    break;
        case View::Run:       pane = &m_runPage;      break;
        case View::Test:      pane = &m_testPage;     break;
        case View::Suite:     pane = &m_suitePage;    break;
        case View::CrossCheck: pane = &m_crossPage;   break;
        case View::ReadTest:  pane = &m_readPage;     break;
        case View::Recovery:  pane = &m_recoveryPage; break;
        case View::Disk:      pane = &m_diskPage;     break;
        case View::History:   pane = &m_historyPage;  break;
        case View::Cause:     pane = &m_causePage;    break;
        case View::None:      break;
    }

    return pane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::HideAllPages
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::HideAllPages()
{
    m_testPage.Hide();
    m_suitePage.Hide();
    m_crossPage.Hide();
    m_readPage.Hide();
    m_recoveryPage.Hide();
    m_computerPage.Hide();
    m_drivePage.Hide();
    m_runPage.Hide();
    m_diskPage.Hide();
    m_historyPage.Hide();
    m_causePage.Hide();

    m_back->SetVisible  (false);
    m_title->SetVisible (false);

    m_view = View::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::SelectNode
//
//  The node's ancestors are expanded, the node is highlighted, and its page
//  is opened, as a click on it would do.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::SelectNode (const std::wstring & nodeId)
{
    DriveTestSelection  selection;
    int                 row      = -1;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (nodeId, selection);



    if (isParsed)
    {
        ExpandAncestors (selection);
    }

    row = m_tree->FindRowById (nodeId);

    if (row >= 0)
    {
        m_tree->HighlightRow (row);
        ShowNode (nodeId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RefreshPages
//
//  Updates the open page after a test starts or ends, or its run is saved.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::RefreshPages()
{
    m_drivePage.Refresh();
    m_runPage.UpdateState();
    m_diskPage.Refresh();
    m_historyPage.Refresh();
    m_causePage.Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ListRunning
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RunningTest> DriveTestWindow::ListRunning()
{
    std::vector<RunningTest>    running;
    DiskReadPage              * read     = GetRunningRead();
    CrossCheckSide              sides[]  = { CrossCheckSide::A, CrossCheckSide::B };
    std::string                 computer = m_connections.FindComputerOfLink (m_crossPage.GetLink());



    if (m_suitePage.IsRunning())
    {
        DriveSuiteKind  kind = m_suitePage.GetRun().GetKind();

        running.push_back ({ m_suiteDriveId, "", (kind == DriveSuiteKind::Surface) ? DriveTestTreeModel::GetTestName (SurfaceTest::kTestId)
                                               : (kind == DriveSuiteKind::ReadWrite) ? DriveTestTreeModel::GetTestName (TrackVerifyTest::kTestId)
                                               : (kind == DriveSuiteKind::Quick)   ? L"quick suite"
                                                                                   : L"full suite" });
    }

    if (read != nullptr)
    {
        running.push_back ({ read->GetDriveId(), read->GetDiskId(), DriveTestTreeModel::GetTestName ((read == &m_readPage) ? ReadTestData::kTestId : DiskRecoveryScan::kTestId) });
    }

    for (const Drive & drive : m_store.GetCatalog().drives)
    {
        for (CrossCheckSide side : sides)
        {
            bool  isIt = m_crossPage.IsRunning() && !computer.empty() && drive.computerId == computer && drive.isDetected
                         && DriveTestConnections::GetDriveNumber (drive.position) == m_crossPage.GetRun().GetDrive (side).number;

            if (isIt)
            {
                running.push_back ({ drive.id, "", DriveTestTreeModel::GetTestName (CrossCheck::kTestId) });
            }
        }
    }

    for (const auto & [link, driveId] : m_testDrives)
    {
        if (m_testPage.IsRunning (link))
        {
            running.push_back ({ driveId, "", DriveTestTreeModel::GetTestName (DriveRunBuilder::GetTestId (m_testPage.GetRunKind (link))) });
        }
    }

    return running;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::UpdateRunning
//
//
//  The row of a test that starts on its page is selected. A row that was
//  selected and is gone is replaced with the one Back returns to.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::UpdateRunning()
{
    std::vector<RunningTest>    running = ListRunning();
    std::wstring                selected;
    const RunningTest         * started = nullptr;



    if (m_tree == nullptr || running == m_running)
    {
        return;
    }

    for (const RunningTest & test : running)
    {
        if (started == nullptr && std::find (m_running.begin(), m_running.end(), test) == m_running.end())
        {
            started = &test;
        }
    }

    selected  = m_tree->GetHighlightedId();
    m_running = running;

    RefreshTree (false);

    if (started != nullptr && IsTestView())
    {
        HighlightNode (started->diskId.empty() ? DriveTestTreeModel::MakeRunningId (started->driveId) : DiskTreeNodes::MakeRunningId (started->diskId, started->driveId));
    }
    else if (m_tree->FindRowById (selected) < 0)
    {
        HighlightNode (m_selectedId);
    }

    if (!m_running.empty() && GetHwnd() != nullptr)
    {
        ::SetTimer (GetHwnd(), kPulseTimerId, kPulseFrameMs, &DriveTestWindow::OnPulseTimer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnPulseTimer
//
//  Runs while a test does. The dot is at full brightness when animations are off
//  in Windows.
//
////////////////////////////////////////////////////////////////////////////////

void CALLBACK DriveTestWindow::OnPulseTimer (HWND hwnd, UINT, UINT_PTR timerId, DWORD)
{
    DriveTestWindow  * window     = s_windows.contains (hwnd) ? s_windows[hwnd] : nullptr;
    bool               isAnimated = DxuiSystemSettings::Instance().AreAnimationsEnabled();
    int                frame      = (int) ((GetTickCount64() / kPulseFrameMs) % (kPulseFrames * 2));
    int                fromPeak   = std::abs (frame - kPulseFrames);



    if (window != nullptr)
    {
        window->UpdateRunning();
    }

    if (window == nullptr || window->m_running.empty())
    {
        ::KillTimer (hwnd, timerId);
        return;
    }

    window->m_tree->SetActivityPulse (isAnimated ? (float) fromPeak / kPulseFrames : 1.0f);
    window->Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::HighlightNode
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::HighlightNode (const std::wstring & nodeId)
{
    DriveTestSelection  selection;
    int                 row       = -1;
    bool                isParsed  = DriveTestTreeModel::TryParseNodeId (nodeId, selection);



    if (isParsed)
    {
        ExpandAncestors (selection);
    }

    row = m_tree->FindRowById (nodeId);

    if (row >= 0)
    {
        m_tree->HighlightRow (row);
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::HighlightSaved
//
//
//  The run's row is under the drive, or under the disk when the test's row was
//  there. Nothing is done when another drive's page or row is selected.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::HighlightSaved (const std::string & driveId, const std::string & runId)
{
    const DiagnosticRun  * run      = DiskAssignment::FindRun (m_runs, runId);
    DriveTestSelection     selected;
    bool                   isParsed = DriveTestTreeModel::TryParseNodeId (m_tree->GetHighlightedId(), selected);
    bool                   isDisk   = run != nullptr && !selected.diskId.empty() && selected.diskId == run->diskId;



    if (IsTestView() && isParsed && run != nullptr && selected.driveId == driveId)
    {
        HighlightNode (isDisk ? DiskTreeNodes::MakeRunId (run->diskId, driveId, runId) : DriveTestTreeModel::MakeRunNodeId (driveId, runId));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ExpandAncestors
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ExpandAncestors (const DriveTestSelection & selection)
{
    int  row = -1;



    for (const std::wstring & id : DriveTestTreeModel::ListAncestors (m_store.GetCatalog(), selection, m_runs))
    {
        row = m_tree->FindRowById (id);

        if (row >= 0)
        {
            m_tree->SetRowExpanded (row, true);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowNode
//
//  The page of the node, and no page for the Not attached or Disks group. A drive whose
//  test is running has the test's page, with Back to the drive's page. When
//  the keyboard is in a page, it moves to the new page, and the focus rectangle
//  is hidden until a key moves the focus.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowNode (const std::wstring & nodeId)
{
    DriveTestSelection  selection;
    bool                isParsed   = DriveTestTreeModel::TryParseNodeId (nodeId, selection);
    bool                inPage     = m_zone != Zone::Tree;
    bool                isCueShown = IsFocusCueVisible() && (!inPage || nodeId == m_selectedId);



    m_selectedId = nodeId;

    if (!m_suitePage.IsRunning() && !m_readPage.IsRunning())
    {
        m_startedCause.reset();
    }

    SetFocusCueVisible (isCueShown);

    //  Back from a running test's page is to its drive or its disk, whose row
    //  is there after the test ends.
    if (isParsed && (selection.kind == DriveTestNodeKind::Running || selection.kind == DriveTestNodeKind::DriveDisks))
    {
        m_selectedId = selection.diskId.empty() ? DriveTestTreeModel::MakeDriveNodeId (selection.driveId) : DiskTreeNodes::MakeSideId (selection.diskId);
    }

    if (isParsed && (selection.kind == DriveTestNodeKind::Drive || selection.kind == DriveTestNodeKind::Running) && ShowRunningTest (selection.driveId))
    {
        SetFocusCueVisible (isCueShown);
        SetZone            (inPage ? Zone::Page : Zone::Tree);
        UpdateExport();
        return;
    }

    HideAllPages();

    if (isParsed)
    {
        switch (selection.kind)
        {
            case DriveTestNodeKind::Computer:
                m_computerPage.Open (selection.computerId);
                m_view = View::Computer;
                break;

            case DriveTestNodeKind::Drive:
            case DriveTestNodeKind::DriveDisks:
            case DriveTestNodeKind::Running:
                m_drivePage.Open (selection.driveId);
                m_view = View::Drive;
                break;

            case DriveTestNodeKind::Run:
                m_runPage.Open (selection.driveId, selection.runId, !selection.diskId.empty());
                m_view = View::Run;
                break;

            case DriveTestNodeKind::Disk:
            case DriveTestNodeKind::DiskSide:
            case DriveTestNodeKind::DiskComputer:
            case DriveTestNodeKind::DiskDrive:
                m_diskPage.Open (selection);
                m_view = View::Disk;
                break;

            default:
                break;
        }
    }

    if (inPage)
    {
        EnterPage (true);
    }

    UpdateExport();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenTest
//
//  The DriveTestPage for the drive's connection, with its drive picker
//  hidden and scrolled to the test's section. A drive that cannot be
//  tested now opens nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenTest (const std::string & driveId, DriveAction action)
{
    const Drive            * drive   = m_store.FindDrive (driveId);
    std::string              link;
    DriveTestKind            kind    = DriveTestKind::Speed;
    bool                     isRead  = action == DriveAction::ReadTest || action == DriveAction::RecoveryScan;
    const DiskReadPage     * chosen  = (action == DriveAction::ReadTest) ? (const DiskReadPage *) &m_readPage : &m_recoveryPage;
    const DiskReadPage     * running = nullptr;
    bool                     isBusy  = false;



    if (action == DriveAction::FullSuite || action == DriveAction::QuickSuite || action == DriveAction::SurfaceTest)
    {
        OpenSuite (driveId, (action == DriveAction::SurfaceTest) ? DriveSuiteKind::Surface
                          : (action == DriveAction::QuickSuite)  ? DriveSuiteKind::Quick
                                                                 : DriveSuiteKind::Full);
        return;
    }

    if (drive == nullptr)
    {
        return;
    }

    link = m_connections.FindLinkOfComputer (drive->computerId);

    if (link.empty() || !drive->isDetected)
    {
        return;
    }

    //  One test at a time runs on a link, and its page is the one on screen.
    running = GetRunningRead();
    isBusy  = m_testPage.IsRunning (link) || (isRead ? (running != nullptr && running != chosen) : running != nullptr);

    if (isBusy)
    {
        ShowRunningTest (driveId);
        return;
    }

    if (action == DriveAction::ReadTest)
    {
        OpenReadTest (driveId);
        return;
    }

    if (action == DriveAction::RecoveryScan)
    {
        OpenRecoveryScan (driveId);
        return;
    }

    switch (action)
    {
        case DriveAction::Speed:            kind = DriveTestKind::Speed;     break;
        case DriveAction::ReadWrite:  kind = DriveTestKind::Verify;    break;
        case DriveAction::CaptureTrack:     kind = DriveTestKind::Capture;   break;
        case DriveAction::Stepper:          kind = DriveTestKind::Stepper;   break;
        case DriveAction::Alignment:        kind = DriveTestKind::Alignment; break;
        default:                            break;
    }

    OpenTestPage (*drive, link, kind);

    FocusNewPage();
    Layout (m_boundsPx, *GetScaler());
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenTestPage
//
//  The single tests' page for the drive, under the Back button. The drive is
//  remembered for its link, so a test that runs is found from its drive. With
//  no kind, the page is the running test's.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenTestPage (const Drive & drive, const std::string & link, std::optional<DriveTestKind> kind)
{
    int           number = DriveTestConnections::GetDriveNumber (drive.position);
    std::wstring  linkId = TreeModel::MakeLinkDriveId (TextEncoding::NarrowToWide (link), DriveTestConnections::kDiskSlot, number);



    HideAllPages();

    m_testDrives[link] = drive.id;
    m_view             = View::Test;

    m_testPage.Update      (linkId, true);
    m_testPage.SelectDrive (number);

    if (kind.has_value())
    {
        m_testPage.ShowTest (*kind);
    }

    ShowPageTitle (DriveTestPage::GetTitle (m_testPage.GetKind()), TextEncoding::Utf8ToWide (drive.label));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenHistory
//
//
//  Every run of the check on the drive, under the Back button.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenHistory (const std::string & driveId, DriveCheck check)
{
    const Drive  * drive = m_store.FindDrive (driveId);



    if (drive == nullptr)
    {
        return;
    }

    HideAllPages();

    m_view = View::History;

    m_historyPage.Open (driveId, check);

    ShowPageTitle (DriveHistoryPage::GetTitle (check), TextEncoding::Utf8ToWide (drive->label));

    SetFocusCueVisible (false);
    EnterPage          (true);
    Layout (m_boundsPx, *GetScaler());

    m_historyPage.ShowTop();

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Retest
//
//
//  The prompt for the disk that the check needs, then the test's page with the
//  test started. A test that erases the disk has the disk check's messages
//  after that.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Retest (const std::string & driveId, DriveCheck check)
{
    const Drive   * drive  = m_store.FindDrive (driveId);
    std::wstring    text;
    int             answer = IDCANCEL;



    if (drive == nullptr)
    {
        return;
    }

    text   = DrivePageModel::GetRetestText (check, TextEncoding::Utf8ToWide (drive->label));
    answer = m_context.messageBoxes.Show (GetHwnd(), m_context.theme, text, m_drivePage.GetModel().HasResult (check) ? DrivePageModel::GetRetestTitle (check) : DrivePageModel::GetRunTitle (check),
                                          MB_OKCANCEL | (DrivePageModel::IsErasing (check) ? MB_ICONWARNING : MB_ICONINFORMATION), { L"Start", L"Cancel" }, -1);

    //  Another test may have started while the prompt was open.
    if (answer != IDOK || GetRunState (driveId) != DriveRunState::Idle)
    {
        return;
    }

    OpenTest (driveId, DrivePageModel::GetAction (check));

    if (m_view == View::Test)
    {
        m_testPage.Start();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowPageTitle
//
//
//  The title of a page under Back, such as "Speed test: Apple 5.25".
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowPageTitle (const std::wstring & test, const std::wstring & drive)
{
    m_title->SetText    (test + L": " + drive);
    m_title->SetVisible (true);
    m_back->SetVisible  (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::IsTiming
//
//  Whether a page has a time that counts up.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::IsTiming()
{
    return m_suitePage.IsRunning() || m_crossPage.IsRunning() || m_readPage.IsRunning() || m_recoveryPage.IsRunning() || m_testPage.IsTiming();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::GetRunState
//
//  A suite runs on one drive at a time. A single test uses its computer's
//  link, so another computer's drives can still be tested.
//
////////////////////////////////////////////////////////////////////////////////

DriveRunState DriveTestWindow::GetRunState (const std::string & driveId)
{
    const Drive    * drive = m_store.FindDrive (driveId);
    std::string      link  = (drive != nullptr) ? m_connections.FindLinkOfComputer (drive->computerId) : std::string();
    auto             found = m_testDrives.find (link);
    DriveRunState    state = DriveRunState::Idle;
    DiskReadPage   * read  = GetRunningRead();



    if (m_suitePage.IsRunning())
    {
        DriveSuiteKind  kind = m_suitePage.GetRun().GetKind();



        state = (driveId != m_suiteDriveId)       ? DriveRunState::Busy
              : (kind == DriveSuiteKind::Surface) ? DriveRunState::SurfaceHere
              : (kind == DriveSuiteKind::Quick)   ? DriveRunState::QuickHere
              : (kind == DriveSuiteKind::ReadWrite) ? DriveRunState::TestHere
                                                  : DriveRunState::SuiteHere;
    }
    else if (read != nullptr)
    {
        state = (driveId == read->GetDriveId()) ? DriveRunState::TestHere : DriveRunState::Busy;
    }
    else if (found != m_testDrives.end() && m_testPage.IsRunning (link))
    {
        state = (found->second == driveId) ? DriveRunState::TestHere : DriveRunState::Busy;
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::IsTesting
//
//  Whether a test runs on the drive. A cross-check uses two drives of its
//  computer, so it counts for each of the computer's drives.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::IsTesting (const std::string & driveId)
{
    const Drive    * drive   = m_store.FindDrive (driveId);
    std::string      link    = (drive != nullptr) ? m_connections.FindLinkOfComputer (drive->computerId) : std::string();
    DriveRunState    state   = GetRunState (driveId);
    bool             isCross = m_crossPage.IsRunning() && !link.empty() && link == m_crossPage.GetLink();



    return isCross || (state != DriveRunState::Idle && state != DriveRunState::Busy);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::GetRunningRead
//
////////////////////////////////////////////////////////////////////////////////

DiskReadPage * DriveTestWindow::GetRunningRead()
{
    return m_readPage.IsRunning() ? (DiskReadPage *) &m_readPage : m_recoveryPage.IsRunning() ? &m_recoveryPage : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowRunningTest
//
//  The page of the test that runs on the drive. Returns false when none
//  does, and nothing changes.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::ShowRunningTest (const std::string & driveId)
{
    const Drive    * drive   = m_store.FindDrive (driveId);
    DriveRunState    state   = GetRunState (driveId);
    bool             isShown = false;



    if (drive == nullptr)
    {
        return false;
    }

    if (m_crossPage.IsRunning() && m_crossPage.GetLink() == m_connections.FindLinkOfComputer (drive->computerId))
    {
        StartCrossCheck (drive->computerId);
        isShown = true;
    }
    else if (m_suitePage.IsRunning() && driveId == m_suiteDriveId)
    {
        isShown = OpenSuite (driveId);
    }
    else if (state == DriveRunState::TestHere && m_readPage.IsRunning())
    {
        OpenReadTest (driveId);
        isShown = true;
    }
    else if (state == DriveRunState::TestHere && m_recoveryPage.IsRunning())
    {
        OpenRecoveryScan (driveId);
        isShown = true;
    }
    else if (state == DriveRunState::TestHere)
    {
        OpenTestPage (*drive, m_connections.FindLinkOfComputer (drive->computerId));
        Layout (m_boundsPx, *GetScaler());
        Invalidate();

        isShown = true;
    }

    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenSuite
//
//  The suite's page for the drive's connection, under the Back button. A
//  drive that cannot be tested now opens nothing, and neither does one other
//  than the drive whose suite runs. Returns whether the page opened.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::OpenSuite (const std::string & driveId, DriveSuiteKind kind)
{
    const Drive                   * drive   = m_store.FindDrive (driveId);
    std::string                     link;
    int                             number  = 0;
    std::wstring                    linkId;
    DriveSuitePage::DriveHistory    history;
    bool                            isOpen  = false;



    if (drive == nullptr)
    {
        return false;
    }

    link   = m_connections.FindLinkOfComputer (drive->computerId);
    number = DriveTestConnections::GetDriveNumber (drive->position);

    if (link.empty() || !drive->isDetected || (m_suitePage.IsRunning() && m_suiteDriveId != driveId))
    {
        return false;
    }

    HideAllPages();

    m_suiteDriveId = drive->id;
    m_view         = View::Suite;

    linkId = TreeModel::MakeLinkDriveId (TextEncoding::NarrowToWide (link), DriveTestConnections::kDiskSlot, number);

    history.lastGoodRpm = DriveVerification::GetLastGoodRpm (m_runs[driveId]);
    history.isVerified  = DriveVerification::IsVerified     (m_runs[driveId], DiskDiagnosis::Build (m_runs, m_store.GetCatalog()));

    m_suitePage.Open (linkId, kind, history);

    ShowPageTitle (DriveSuitePage::GetTitle (m_suitePage.GetRun().GetKind()), TextEncoding::Utf8ToWide (drive->label));

    FocusNewPage();
    Layout (m_boundsPx, *GetScaler());
    Invalidate();

    isOpen = true;

    return isOpen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::StartTestAll
//
//  The computer's testable drives that it detected, as a queue. A computer
//  with none has nothing to run.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::StartTestAll (const std::string & computerId)
{
    bool  isConnected = m_connections.GetConnectedComputerIds().contains (computerId);



    m_queue.Start (DriveSuiteQueue::ListDrives (m_store.GetCatalog(), computerId, isConnected));

    RunQueuedDrive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RunQueuedDrive
//
//  The prompt for a scratch disk, then the suite on the drive. A user who
//  declines the prompt, or a suite that can't start, ends the queue.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::RunQueuedDrive()
{
    const Drive  * drive    = m_store.FindDrive (m_queue.GetCurrentId());
    std::wstring   text;
    int            answer   = IDCANCEL;
    bool           isOpened = false;



    if (!m_queue.IsActive() || drive == nullptr)
    {
        m_queue.Clear();
        return;
    }

    text   = DriveSuiteQueue::GetPromptText (TextEncoding::Utf8ToWide (drive->label), m_queue.GetIndex(), m_queue.GetCount());
    answer = m_context.messageBoxes.Show (GetHwnd(), m_context.theme, text, L"Test all drives",
                                          MB_OKCANCEL | MB_ICONINFORMATION, { L"Start", L"Stop testing" }, 0);

    isOpened = answer == IDOK && OpenSuite (drive->id);

    if (!isOpened || !m_suitePage.Start())
    {
        m_queue.Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::StartCrossCheck
//
//  The cross-check's page for the computer's first two drives that it
//  detected, under the Back button. A computer with fewer than two has
//  nothing to run. The user starts it on its page.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::StartCrossCheck (const std::string & computerId)
{
    bool                       isConnected = m_connections.GetConnectedComputerIds().contains (computerId);
    std::vector<std::string>   ids         = DriveSuiteQueue::ListDrives (m_store.GetCatalog(), computerId, isConnected);
    const Drive              * driveA      = (ids.size() >= 2) ? m_store.FindDrive (ids[0]) : nullptr;
    const Drive              * driveB      = (ids.size() >= 2) ? m_store.FindDrive (ids[1]) : nullptr;
    std::string                link        = m_connections.FindLinkOfComputer (computerId);
    CrossCheckRun::Drive       first;
    CrossCheckRun::Drive       second;



    if (driveA == nullptr || driveB == nullptr || link.empty())
    {
        return;
    }

    first.number  = DriveTestConnections::GetDriveNumber (driveA->position);
    first.label   = TextEncoding::Utf8ToWide (driveA->label);
    second.number = DriveTestConnections::GetDriveNumber (driveB->position);
    second.label  = TextEncoding::Utf8ToWide (driveB->label);

    HideAllPages();

    m_view = View::CrossCheck;

    ShowPageTitle (L"Cross-check", first.label + L" and " + second.label);

    m_crossPage.Open (link, DriveTestConnections::GetSlotNumber (driveA->position), first, second);

    FocusNewPage();
    Layout (m_boundsPx, *GetScaler());
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenReadTest
//
//  The read test's page for a drive, or the page of the read test that runs on
//  it. Back returns to the page that opened it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenReadTest (const std::string & driveId, const std::string & diskId)
{
    OpenReadPage (m_readPage, View::ReadTest, driveId, diskId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenRecoveryScan
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenRecoveryScan (const std::string & driveId, const std::string & diskId)
{
    OpenReadPage (m_recoveryPage, View::Recovery, driveId, diskId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenReadPage
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenReadPage (DiskReadPage & page, View view, const std::string & driveId, const std::string & diskId)
{
    ReadTestDrives::DriveRef  drive;
    CassoLinkSession        * session = nullptr;



    if (!ReadTestDrives::TryFind (m_store.GetCatalog(), m_connections, driveId, drive))
    {
        return;
    }

    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (drive.link) : nullptr;

    if (session != nullptr)
    {
        drive.drive.controller = DriveTestPageModel::GetControllerType (session->GetClient(), drive.drive.slot);
    }

    HideAllPages();

    m_view = view;

    ShowPageTitle (view == View::ReadTest ? ReadTestPage::kTitle : RecoveryScanPage::kTitle, drive.drive.label);

    page.Open (drive, diskId);

    FocusNewPage();
    Layout (m_boundsPx, *GetScaler());
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RecordReadTest
//
//  A test that was started from a checklist opens it again, except when the
//  user has to choose the disk on the test's page first.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestWindow::RecordReadTest (const std::string & link, ReadTestRun & run)
{
    DiagnosticRun  saved;
    HRESULT        hr    = run.BuildRun (m_services.getNow(), saved);
    std::string    id;



    id = RecordDiskRun (link, m_readPage, run.GetDrive().number, hr, saved, L"The read test's results couldn't be saved.");

    if (m_startedCause.has_value() && m_view == View::ReadTest && !saved.diskId.empty())
    {
        m_pendingCause = m_startedCause;
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RecordRecovery
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestWindow::RecordRecovery (const std::string & link, RecoveryScanRun & run)
{
    DiagnosticRun  saved;
    HRESULT        hr    = run.BuildRun (m_services.getNow(), saved);



    return RecordDiskRun (link, m_recoveryPage, run.GetDrive().number, hr, saved, L"The recovery scan's results couldn't be saved.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RecordDiskRun
//
//  A read test or a recovery scan that ended is saved under its drive, and the
//  tree lists it. A disk with no ID on it is the one the test was opened for, if
//  any, after a prompt when its data isn't the same. Returns the saved run's id. A run that can't be built or saved is reported
//  in a message box.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestWindow::RecordDiskRun (const std::string & link, const DiskReadPage & page, int drive, HRESULT hrBuild, DiagnosticRun & run, const wchar_t * failure)
{
    HRESULT      hr      = hrBuild;
    std::string  driveId;



    CHR (hr);

    m_chooser.SetPlannedDisk (run, page.GetDiskId());

    hr = m_recorder.RecordRun (link, drive, run, driveId);
    CHR (hr);

    RefreshTree    (true);
    HighlightSaved (driveId, run.id);
    RefreshPages();
    Animate();

    m_chooser.ReportOtherDisk (run, page.GetDiskId());

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (GetHwnd(), m_context.theme, failure, L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
    }

    return run.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RecordSuite
//
//  A suite that ended is saved as one run under its drive, the tree lists it,
//  and the drive's page is built again, so its tiles have the suite's results.
//  The suite's page opens the run's results when it is showing. A suite that
//  was run from Test all drives goes on to the next drive, unless the user
//  stopped it. A run that cannot be saved is reported in a message box.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::RecordSuite (const std::string & link, DriveSuiteRun & run)
{
    HRESULT        hr      = S_OK;
    std::string    driveId;
    DiagnosticRun  saved;
    bool           isShown = m_view == View::Suite;



    hr = run.BuildRun (m_services.getNow(), saved);

    if (SUCCEEDED (hr))
    {
        hr = m_recorder.RecordRun (link, run.GetDrive(), saved, driveId);
    }

    if (FAILED (hr))
    {
        m_queue.Clear();

        m_context.messageBoxes.Show (GetHwnd(), m_context.theme, (run.GetKind() == DriveSuiteKind::Surface)   ? L"The surface test's results couldn't be saved."
                                                                       : (run.GetKind() == DriveSuiteKind::ReadWrite) ? L"The read/write test's results couldn't be saved."
                                                                                                                      : L"The suite's results couldn't be saved.", L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
        return;
    }

    RefreshTree (true);

    RefreshPages();

    if (m_queue.IsActive())
    {
        if (run.GetEnd() != DriveSuiteEnd::Canceled && m_queue.Advance())
        {
            RunQueuedDrive();
            return;
        }

        m_queue.Clear();
    }

    if (isShown && run.GetKind() == DriveSuiteKind::ReadWrite && m_startedCause.has_value())
    {
        m_pendingCause = m_startedCause;
    }
    else if (isShown)
    {
        OnChanged (DriveTestTreeModel::MakeRunNodeId (driveId, saved.id));
    }

    Animate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OpenCause
//
//  The checklist of a drive or a disk, under the Back button. The row that is
//  selected is the one Back returns to.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OpenCause (const CauseTopic & topic)
{
    const DiagnosticCatalogData  & catalog = m_store.GetCatalog();
    std::string                    label   = (topic.subject == CauseSubject::Drive) ? DiskDiagnosisText::GetUniqueDriveLabel (catalog, topic.driveId)
                                                                                    : DiskDiagnosisText::GetDiskLabel        (catalog, topic.diskId);



    HideAllPages();
    HighlightNode (m_selectedId);

    m_view = View::Cause;

    m_causePage.Open (topic);

    ShowPageTitle (CauseChecklist::GetOpenText (m_runs, topic), TextEncoding::Utf8ToWide (label));

    SetFocusCueVisible (false);
    EnterPage          (true);
    Layout (m_boundsPx, *GetScaler());
    UpdateExport();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::StartCauseStep
//
//  A prompt for the disk and the drive, and then the step's test: a read test,
//  or a read/write test with every pattern.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::StartCauseStep (const CauseTopic & topic, const CauseStep & step)
{
    const wchar_t  * title  = topic.isReadOnly ? ReadTestPage::kTitle : DriveSuitePage::GetTitle (DriveSuiteKind::ReadWrite);
    int              answer = m_context.messageBoxes.Show (GetHwnd(), m_context.theme, step.promptText, title,
                                                           MB_OKCANCEL | (topic.isReadOnly ? MB_ICONINFORMATION : MB_ICONWARNING), { L"Start", L"Cancel" }, -1);



    //  Another test may have started while the prompt was open.
    if (answer != IDOK || GetRunState (step.driveId) != DriveRunState::Idle)
    {
        return;
    }

    m_startedCause = topic;

    if (topic.isReadOnly)
    {
        OpenReadTest (step.driveId, step.diskId);

        if (m_view == View::ReadTest)
        {
            m_readPage.Start();
        }
    }
    else if (OpenSuite (step.driveId, DriveSuiteKind::ReadWrite))
    {
        m_suitePage.Start();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::FindTestCause
//
//  The checklist of the drive whose read/write test ended on the test's page.
//  It is opened at ApplyPending, since the change deletes the button.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::FindTestCause()
{
    auto  found = m_testDrives.find (m_testPage.GetLink());



    if (found != m_testDrives.end())
    {
        m_pendingCause = CauseChecklist::FindTopic (m_runs, DriveTestTreeModel::GetNewestRunId (m_runs[found->second]), false);

        Animate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::RecordCrossCheck
//
//  A cross-check that ended is saved as one run under each of its drives,
//  and the tree lists them. The page keeps showing the outcome. A run that
//  cannot be saved is reported in a message box.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::RecordCrossCheck (const std::string & link, CrossCheckRun & run)
{
    HRESULT                                           hr      = S_OK;
    std::string                                       driveId;
    DiagnosticRun                                     saved;
    CrossCheckSide                                    sides[] = { CrossCheckSide::A, CrossCheckSide::B };
    std::vector<std::pair<std::string, std::string>>  added;



    for (CrossCheckSide side : sides)
    {
        hr = run.BuildRun (m_services.getNow(), side, saved);

        if (SUCCEEDED (hr))
        {
            hr = m_recorder.RecordRun (link, run.GetDrive (side).number, saved, driveId);
        }

        CHR (hr);

        added.push_back ({ driveId, saved.id });
    }

    RefreshTree (true);

    for (const auto & [id, runId] : added)
    {
        HighlightSaved (id, runId);
    }

    RefreshPages();

    Animate();

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (GetHwnd(), m_context.theme, L"The cross-check's results couldn't be saved.", L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::GoBack
//
//  From a test or the suite to its drive's page. A suite that runs goes on.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::GoBack()
{
    DriveTestSelection  selection;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (m_selectedId, selection);
    bool                isDrive  = isParsed && selection.kind == DriveTestNodeKind::Drive;



    if (!HasBack())
    {
        return;
    }

    if (m_startedCause.has_value() && (m_view == View::Suite || m_view == View::ReadTest))
    {
        OpenCause (*m_startedCause);
        return;
    }

    m_zone = Zone::Page;

    HideAllPages();
    HighlightNode (m_selectedId);

    if (isDrive)
    {
        m_drivePage.Open (selection.driveId);
        m_view = View::Drive;

        UpdateExport();
        Invalidate();
    }
    else
    {
        ShowNode (m_selectedId);
    }

    FocusNewPage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::FocusNewPage
//
//  The keyboard moves to a page that has just opened. Its focus rectangle is
//  hidden until a key moves the focus.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::FocusNewPage()
{
    SetFocusCueVisible (false);
    SetZone            (Zone::Page);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::SetZone
//
//  The tree, one of the buttons above the page, or the page has the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::SetZone (Zone zone)
{
    IDriveTestPane  * pane = GetCurrentPane();



    m_zone = zone;

    m_tree->SetFocused       (zone == Zone::Tree);
    m_back->SetFocused       (zone == Zone::Back && HasBack());
    m_tourButton->SetFocused (zone == Zone::Tour);
    m_export->SetFocused     (zone == Zone::Export && m_export->IsEnabled());

    if (zone != Zone::Page && pane != nullptr)
    {
        pane->ClearFocus();
    }

    if (zone == Zone::Page && pane != nullptr && pane->GetFocusedControl() == nullptr)
    {
        pane->FocusOnOpen();
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::EnterPage
//
//  The keyboard moves into the visible page, at its first control or its
//  last. For a node with no page, the keyboard stays in the tree.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::EnterPage (bool forward)
{
    IDriveTestPane  * pane = GetCurrentPane();



    if (pane == nullptr)
    {
        SetZone (Zone::Tree);
        return;
    }

    SetZone (Zone::Page);
    pane->ClearFocus();
    pane->HandleFocusEntered (forward);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Layout
//
//  The tree at the left, and the page in the rest, under a strip. The strip has
//  the Back button and the drive's label of a test at its left and the Export
//  report button at its right.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int   treeW   = scaler.ToPx (kTreeWidthDip);
    int   headerH = scaler.ToPx (kHeaderHeightDip);
    int   gap     = scaler.ToPx (kHeaderGapDip);
    int   backW   = scaler.ToPx (kBackWidthDip);
    int   exportW = scaler.ToPx (kExportWidthDip);
    int   tourW   = scaler.ToPx (kTourWidthDip);
    RECT  tree    = { boundsPx.left, boundsPx.top, boundsPx.left + treeW, boundsPx.bottom };
    RECT  page    = { tree.right, boundsPx.top, boundsPx.right, boundsPx.bottom };
    RECT  below   = { page.left, page.top + headerH, page.right, page.bottom };
    RECT  back    = { page.left + gap, page.top + gap, page.left + gap + backW, page.top + headerH - gap };
    RECT  report  = { page.right - gap - exportW, page.top + gap, page.right - gap, page.top + headerH - gap };
    RECT  tour    = { report.left - gap - tourW, report.top, report.left - gap, report.bottom };
    RECT  title   = { back.right + gap, back.top, tour.left - gap, back.bottom };



    DxuiWindow::Layout (boundsPx, scaler);

    m_boundsPx  = boundsPx;
    m_pageRect  = page;
    m_belowRect = below;

    if (m_tree != nullptr)
    {
        m_tree->Layout (tree, scaler);
        m_back->Layout (back, scaler);
        m_tourButton->Layout (tour, scaler);
        m_export->Layout (report, scaler);
        m_title->Layout (title, scaler);
    }

    m_editor.Layout();

    m_computerPage.Layout (below);
    m_drivePage.Layout (below);
    m_runPage.Layout (below);
    m_diskPage.Layout (below);
    m_historyPage.Layout (below);
    m_causePage.Layout (below);
    m_testPage.Layout (below);
    m_suitePage.Layout (below);
    m_crossPage.Layout (below);
    m_readPage.Layout (below);
    m_recoveryPage.Layout (below);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Paint
//
//  The tree is a content surface, as Explorer's navigation pane is, and the
//  page beside it is the panel color tinted toward the text color, so the
//  cards on it, which use the control fill, read as raised in light and dark
//  themes. A line in the content edge color runs down the page's left edge.
//  Both fills are drawn before the children, which draw over them. A line in
//  the same color runs under the strip. The tour is drawn last, over the rest.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   page  = m_pageRect;
    RECT   tree  = (m_tree != nullptr) ? m_tree->GetBounds() : RECT {};
    float  lineW = (float) (std::max) (1, GetScaler()->ToPx (1));



    painter.FillRect ((float) tree.left, (float) tree.top, (float) (tree.right - tree.left), (float) (tree.bottom - tree.top), theme.ContentBackground());
    painter.FillRect ((float) page.left, (float) page.top, (float) (page.right - page.left), (float) (page.bottom - page.top),
                      DxuiColor::Mix (theme.Background(), theme.Foreground(), kPageTint));
    painter.FillRect ((float) page.left, (float) page.top, lineW, (float) (page.bottom - page.top), theme.ContentEdge());
    painter.FillRect ((float) page.left, (float) m_belowRect.top - lineW, (float) (page.right - page.left), lineW, theme.ContentEdge());

    DxuiWindow::Paint (painter, text, theme);

    m_tour.GetWalkthrough().Paint (painter, text, theme, *GetScaler(), m_boundsPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::HandleTab
//
//  The walk is the tree, the Back button of a test, the Tour button, the Export
//  report button while it is enabled, and the page's controls, and it wraps from the last
//  to the first. DriveTestWalk has the rules.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::HandleTab (const DxuiKeyEvent & ev)
{
    DriveTestWalk::Parts  parts;



    parts.hasBack   = HasBack();
    parts.hasTour   = true;
    parts.hasExport = m_export->IsEnabled();
    parts.page      = GetCurrentPane();

    SetZone (DriveTestWalk::Move (m_zone, ev, parts));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::HandleTreeKey
//
//  Enter moves into the node's page. Delete and the menu keys are the
//  editor's. The other keys move in the tree, which selects as it moves.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::HandleTreeKey (const DxuiKeyEvent & ev)
{
    bool  isEnter = ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_RETURN;



    if (isEnter)
    {
        SetFocusCueVisible (true);
        EnterPage          (true);
        return true;
    }

    if (m_editor.HandleKey (ev))
    {
        return true;
    }

    return m_tree->OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnKey
//
//  The tour has every key, then a rename in the tree or a drag. Escape hides the window, or
//  ends a rename or closes a drop-down's list in the page. F2 starts a rename of the selected node in the
//  tree, or of the page's label. F6 moves between the tree and the page, and
//  Alt+Left goes back from a test. Ctrl+Shift+E exports the report. Tab walks
//  the controls. The rest go to the part with the keyboard, and to no other
//  control, so Enter doesn't open a tile that isn't focused.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::OnKey (const DxuiKeyEvent & ev)
{
    IDriveTestPane  * pane      = nullptr;
    bool              isDown    = ev.kind == DxuiKeyEventKind::Down;
    bool              isHandled = false;



    Animate();

    if (m_tour.GetWalkthrough().OnKey (ev))
    {
        Invalidate();
        return true;
    }

    pane = GetCurrentPane();

    if (m_editor.IsRenaming() || m_editor.IsDragging())
    {
        return m_editor.HandleKey (ev);
    }

    if (isDown && ev.vk == VK_ESCAPE && !(m_zone == Zone::Page && pane != nullptr && pane->IsEditing()))
    {
        Hide();
        return true;
    }

    if (isDown && ev.vk == VK_F2 && m_zone == Zone::Tree && m_editor.HandleKey (ev))
    {
        return true;
    }

    if (isDown && ev.vk == VK_F2 && pane != nullptr && pane->BeginRename())
    {
        SetZone (Zone::Page);
        return true;
    }

    if (isDown && ev.vk == VK_LEFT && ev.alt && HasBack())
    {
        GoBack();
        return true;
    }

    if (isDown && ev.vk == VK_F6)
    {
        if (m_zone == Zone::Tree)
        {
            EnterPage (!ev.shift);
        }
        else
        {
            SetZone (Zone::Tree);
        }

        return true;
    }

    if (isDown && ev.vk == VK_TAB && !ev.ctrl && !ev.alt)
    {
        return HandleTab (ev);
    }

    if (isDown && ev.vk == kExportKey && ev.ctrl && ev.shift && !ev.alt && m_export->IsEnabled())
    {
        ExportSelected();
        return true;
    }

    switch (m_zone)
    {
        case Zone::Tree:
            isHandled = HandleTreeKey (ev);
            break;

        case Zone::Back:
            if (isDown && (ev.vk == VK_RETURN || ev.vk == VK_SPACE))
            {
                m_back->Click();
                isHandled = true;
            }

            break;

        case Zone::Tour:
            if (isDown && (ev.vk == VK_RETURN || ev.vk == VK_SPACE))
            {
                m_tourButton->Click();
                isHandled = true;
            }

            break;

        case Zone::Export:
            if (isDown && (ev.vk == VK_RETURN || ev.vk == VK_SPACE))
            {
                m_export->Click();
                isHandled = true;
            }

            break;

        case Zone::Page:
            pane = GetCurrentPane();

            if (pane != nullptr)
            {
                isHandled = pane->HandleKey (ev);
            }

            break;
    }

    ApplyPending();

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnMouse
//
//  A press in the tree or in the page moves the keyboard there. A press in the
//  strip above the page does not. The tour has every event while it is open.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::OnMouse (const DxuiMouseEvent & ev)
{
    POINT             point     = ev.positionDip;
    RECT              page      = m_belowRect;
    RECT              tree      = (m_tree != nullptr) ? m_tree->GetBounds() : RECT {};
    bool              isPress   = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left;
    bool              isRight   = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Right;
    IDriveTestPane  * pane      = GetCurrentPane();
    bool              isHandled = false;



    Animate();

    if (ev.button == DxuiMouseButton::Left && (isPress || ev.kind == DxuiMouseEventKind::Up))
    {
        m_isPressed = isPress;
    }

    if (m_tour.GetWalkthrough().OnMouse (ev))
    {
        Invalidate();
        return true;
    }

    //  A dragged row has every event, wherever the pointer is, so a page
    //  under it cannot take the release.
    if (m_tree != nullptr && m_tree->IsDragging())
    {
        isHandled = m_tree->OnMouse (ev);
        Invalidate();

        return isHandled;
    }

    if ((isPress || isRight) && PtInRect (&tree, point) && !m_editor.IsRenaming())
    {
        SetZone (Zone::Tree);
    }

    if (m_editor.HandleMouse (ev))
    {
        return true;
    }

    isHandled = DxuiWindow::OnMouse (ev);

    if (isPress && PtInRect (&page, point) && pane != nullptr)
    {
        if (m_zone != Zone::Page)
        {
            m_zone = Zone::Page;
            m_tree->SetFocused       (false);
            m_back->SetFocused       (false);
            m_tourButton->SetFocused (false);
            m_export->SetFocused     (false);
        }

        pane->FocusAtPoint (point);
    }

    ApplyPending();

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::GetKeyboardControl
//
//  The tree while it has the keyboard, for its menu on the Menu key and
//  Shift+F10. A text box being typed in, such as a rename's, is first. There is
//  none during the tour.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestWindow::GetKeyboardControl() const
{
    IDxuiControl  * textBox = DxuiTextInput::FindFocusedIn (*this);



    if (m_tour.IsOpen())
    {
        return nullptr;
    }

    if (textBox != nullptr)
    {
        return textBox;
    }

    return (m_zone == Zone::Tree && m_tree != nullptr) ? m_tree : DxuiWindow::GetKeyboardControl();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnCaptureChanged
//
//  A drag or a press ends when another window takes the mouse, as the release
//  would never arrive. A release of the mouse is not one: the window releases it
//  just before it routes the button's release.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DriveTestWindow::OnCaptureChanged (HWND newCapture)
{
    if (newCapture != nullptr && newCapture != GetHwnd())
    {
        m_isPressed = false;
    }

    if (newCapture != nullptr && newCapture != GetHwnd() && m_tree != nullptr && m_tree->IsDragging())
    {
        m_tree->CancelDrag();
        Invalidate();
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Animate
//
//  The tick timer is started, or its end moved, to kAnimateMs from now.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Animate()
{
    m_animateUntilMs = GetTickCount64() + kAnimateMs;

    if (!m_isTicking && GetHwnd() != nullptr)
    {
        m_isTicking = ::SetTimer (GetHwnd(), kTickTimerId, kFrameMs, &DriveTestWindow::OnTickTimer) != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnTickTimer
//
//  The window is found from its HWND among the drive test windows, which
//  are the timer's only users.
//
////////////////////////////////////////////////////////////////////////////////

void CALLBACK DriveTestWindow::OnTickTimer (HWND hwnd, UINT, UINT_PTR timerId, DWORD)
{
    DriveTestWindow  * window = s_windows.contains (hwnd) ? s_windows[hwnd] : nullptr;
    uint64_t           now    = GetTickCount64();



    if (window == nullptr)
    {
        ::KillTimer (hwnd, timerId);
        return;
    }

    if (window->GetCurrentPane() != nullptr)
    {
        window->GetCurrentPane()->Tick ((int64_t) now);
    }

    window->ApplyPending();
    window->UpdateRunning();
    window->Invalidate();

    if (now >= window->m_animateUntilMs)
    {
        ::KillTimer (hwnd, timerId);
        window->m_isTicking = false;
    }

    if (!window->m_isMoving && window->HasMotion())
    {
        window->m_isMoving = ::SetTimer (hwnd, kMotionTimerId, kMotionFrameMs, &DriveTestWindow::OnMotionTimer) != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::HasMotion
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::HasMotion()
{
    return GetCurrentPane() != nullptr && GetCurrentPane()->HasMotion();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnMotionTimer
//
//  Runs while the page has something that moves. A minimized window isn't
//  painted.
//
////////////////////////////////////////////////////////////////////////////////

void CALLBACK DriveTestWindow::OnMotionTimer (HWND hwnd, UINT, UINT_PTR timerId, DWORD)
{
    DriveTestWindow  * window = s_windows.contains (hwnd) ? s_windows[hwnd] : nullptr;



    if (window == nullptr || !window->HasMotion())
    {
        ::KillTimer (hwnd, timerId);

        if (window != nullptr)
        {
            window->m_isMoving = false;
        }

        return;
    }

    if (!::IsIconic (hwnd))
    {
        window->Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnClockTimer
//
//  Once a second while a test runs.
//
////////////////////////////////////////////////////////////////////////////////

void CALLBACK DriveTestWindow::OnClockTimer (HWND hwnd, UINT, UINT_PTR timerId, DWORD)
{
    DriveTestWindow  * window    = s_windows.contains (hwnd) ? s_windows[hwnd] : nullptr;
    bool               isRunning = window != nullptr && window->IsTiming();



    if (isRunning)
    {
        window->m_suitePage.UpdateTimes();
        window->m_crossPage.UpdateTimes();
        window->m_testPage.UpdateTimes();
        window->m_readPage.UpdateTimes();
        window->m_recoveryPage.UpdateTimes();
        return;
    }

    ::KillTimer (hwnd, timerId);

    if (window != nullptr)
    {
        window->m_isClockOn = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::UpdateExport
//
//  The Export report button is enabled for a drive and for a run. When it is
//  disabled with the keyboard on it, the keyboard returns to the tree.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::UpdateExport()
{
    DriveTestSelection  selection;
    bool                isParsed  = DriveTestTreeModel::TryParseNodeId (m_selectedId, selection);
    bool                canExport = isParsed && DriveReportExport::CanExport (selection);



    m_export->SetEnabled (canExport);

    if (!canExport && m_zone == Zone::Export)
    {
        SetZone (Zone::Tree);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ExportSelected
//
//  The health report of the selected drive, or of the selected run alone.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ExportSelected()
{
    DriveTestSelection  selection;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (m_selectedId, selection);
    std::string         driveId  = isParsed ? DriveReportExport::GetDriveId (selection) : std::string();



    if (!driveId.empty())
    {
        ExportReport (driveId, selection.runId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ExportReport
//
//  The Save dialog and the file are DriveReportExport's. A report that cannot
//  be written is reported in a message box over this window.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ExportReport (const std::string & driveId, const std::string & runId)
{
    std::wstring        path;
    DriveReportOutcome  outcome = DriveReportOutcome::Failed;



    outcome = DriveReportExport::Export (m_store, m_context.dialogs, m_fs, GetHwnd(), driveId, runId, m_services.getNow(), VERSION_STRING, path);

    if (outcome == DriveReportOutcome::Failed)
    {
        m_context.messageBoxes.Show (GetHwnd(), m_context.theme, L"The report couldn't be saved.", L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnWindowClose
//
//  The tour closes with the window, so the user's drives are in it the next time.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OnWindowClose()
{
    m_tour.Close();

    DxuiWindow::OnWindowClose();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnWindowDestroy
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OnWindowDestroy()
{
    ::KillTimer (GetHwnd(), kTickTimerId);
    ::KillTimer (GetHwnd(), kClockTimerId);
    ::KillTimer (GetHwnd(), kMotionTimerId);
    s_windows.erase (GetHwnd());
    m_isTicking = false;
    m_isMoving  = false;
}





