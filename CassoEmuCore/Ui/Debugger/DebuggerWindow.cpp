#include "Pch.h"

#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/ProjectLevelText.h"
#include "Ui/Debugger/Cc65NoticeInfobar.h"
#include "Ui/Debugger/PascalNoticeInfobar.h"
#include "Ui/Debugger/TraceSavedInfobar.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/OpenViewsText.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/DroppedFiles.h"
#include "Ui/Debugger/BranchArrow.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/GutterGlyph.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/Source/SourcePathList.h"
#include "Config/WindowPlacementProfile.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/Debugger/FlagsDialog.h"
#include "Ui/Debugger/BreakpointDialog.h"
#include "Debugger/SymbolDescriptions.h"
#include "CassoExplorer/CassoExplorerPromptDialog.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/Panes/TracePaneController.h"
#include "Ui/Debugger/MemoryBarCommands.h"
#include "resource.h"
#include "Ui/Debugger/Panes/MeterBar.h"
#include "Ui/Debugger/MemoryAddressEntry.h"
#include "Ui/Debugger/Panes/BasicProgramController.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/Panes/CodeEditCommands.h"
#include "Ui/Debugger/Panes/ConsolePanes.h"
#include "Ui/Debugger/ViewMenuRows.h"
#include "Ui/Debugger/Panes/DisassemblyGutter.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/FindWidgets.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/OperandTipController.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/HistoryBand.h"
#include "Ui/Debugger/HeatStrip.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"
#include "Ui/Debugger/Panes/ProfileTimeline.h"
#include "Ui/Debugger/Panes/DiagnosticsPane.h"
#include "Ui/Debugger/ColorKeyButton.h"
#include "Ui/Debugger/HeatMapBarCommands.h"
#include "Ui/Debugger/HeatMapRangeBarCommands.h"
#include "Ui/Debugger/ToolbarLabelEntry.h"
#include "Ui/Debugger/ToolbarCheckEntry.h"
#include "Ui/Debugger/UndoBarCommands.h"





static constexpr LPCWSTR  s_kpszClassName   = L"CassoDebuggerWindow";





////////////////////////////////////////////////////////////////////////////////
//
//  Widen
//
////////////////////////////////////////////////////////////////////////////////

static std::wstring Widen (const std::string & text)
{
    return TextEncoding::NarrowToWide (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::DebuggerWindow
//
//  Here, where the panes and bars it owns are complete; the header only
//  declares most of them.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerWindow::DebuggerWindow() :
    m_operandTips (std::make_unique<OperandTipController> (static_cast<IOperandTipHost &> (*this))),
    m_tips        (std::make_unique<TooltipCoordinator> (static_cast<ITooltipSources &> (*this))),
    m_gutter      (std::make_unique<DisassemblyGutter> (m_paneParts, static_cast<const ICodeViews &> (*this),
                                                        [this] (int view) { ApplyCodeView (view); })),
    m_floating    (std::make_unique<FloatingPanes> (static_cast<IFloatingPanesHost &> (*this))),
    m_colorKeys   (std::make_unique<PaneColorKeys> (static_cast<IColorKeysHost &> (*this)))
{
    SetMiddleButtonUsed (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::~DebuggerWindow
//
////////////////////////////////////////////////////////////////////////////////

DebuggerWindow::~DebuggerWindow()
{
    //  The operand tip's popup goes back to its window before the window goes.
    m_operandTips->Hide();
    SetWalkthrough (nullptr);
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::UpdateProjects
//
//  The debug project's levels in effect, from the latest snapshot, in the
//  title, the status bar and the File menu.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::UpdateProjects()
{
    const ProjectData  * projects = (m_latest.Get() != nullptr) ? m_latest.Get()->projects.get() : nullptr;
    ProjectData          now      = (projects != nullptr) ? *projects : ProjectData();
    RECT                 bounds   = {};



    if (now != m_projects)
    {
        m_projects           = std::move (now);
        m_projectLabel       = ProjectLevelText::GetChain (m_projects);
        m_isProjectMenuStale = true;
        SetTitle (DebuggerWindowText::GetCaption (m_titlePrefix, m_projectLabel));

        if (m_statusBar != nullptr)
        {
            bounds = m_statusBar->GetBounds();
            m_statusBar->SetText (kStatusProject, m_projectLabel);
            FitProjectField (bounds.right - bounds.left);
            m_statusBar->Layout (bounds, m_scaler);
        }
    }

    //  An open menu bar's rows are replaced once it closes.
    if (m_isProjectMenuStale && m_menuBar != nullptr && !m_menuBar->IsOpen())
    {
        m_isProjectMenuStale = false;
        SetWindowMenus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::Create
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebuggerWindow::Create (HINSTANCE hInstance, HWND hwndOwner, const CassoTheme * theme, IDebuggerWindowHost * host, bool activate)
{
    HRESULT                   hr     = S_OK;
    DxuiWindow::CreateParams  params;



    BAIL_OUT_IF (IsCreated(), S_OK);

    m_look.SetTheme (theme);
    m_emulatorTheme = theme;
    m_host          = host;
    m_hInstance = hInstance;

    params.title                    = DebuggerWindowText::kpszWindowTitle;
    params.hInstance                = hInstance;
    //  A PEER OF THE EMULATOR WINDOW, NOT AN OWNED ONE. An owned window is
    //  z-locked above its owner forever: the debugger could never be put
    //  behind Casso, which is what a second window on one screen is for. It
    //  still opens beside it, which is what the placement anchor and the
    //  placement together are: the anchor alone does nothing, because every
    //  use of it is gated on the placement not being Default.
    params.ownerHwnd                = nullptr;
    params.placementAnchorHwnd      = hwndOwner;
    params.placement                = DxuiWindowPlacement::BesideOwnerRight;
    params.initialSizeDip           = { kPreferredWidthDip, kPreferredHeightDip };
    params.minSizeDip               = { kMinWidthDip, kMinHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = false;
    params.captionStyle             = DxuiCaptionStyle::Standard;
    params.classNameOverride        = s_kpszClassName;

    hr = DxuiWindow::Create (params);
    CHR (hr);

    SetAppIcon ((HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO), IMAGE_ICON, GetSystemMetrics (SM_CXICON), GetSystemMetrics (SM_CYICON),
                                    LR_DEFAULTCOLOR | LR_SHARED));

    ApplyKeyScheme        (GetSavedKeyScheme());
    ApplySavedPlacement();

    ApplyTheme (m_host != nullptr ? m_host->GetDebuggerTheme() : std::string());
    //  A window opened by the launch, rather than by the user, leaves the
    //  foreground and the keys where Windows put them.
    Show (activate);

    //  Where it opened is the baseline a close compares against, so a window
    //  the user never moved writes nothing and leaves the file to whoever did.
    m_openedRect = DxuiWindowFrame::GetVisibleRect (GetHwnd());
    WindowTrace::LogWindow ("create.actual", "debugger", GetHwnd(), "after Show");
    m_placed = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OnCreate()
{
    m_menuBar           = CreateChild<DxuiMenuBar>   ();
    m_commandBar        = CreateChild<DxuiToolbar>   ();
    m_timelineBar       = CreateChild<DxuiToolbar>   ();
    m_cc65Notice        = std::make_unique<Cc65NoticeInfobar> (*this, [this] { OnInfobarChanged(); });
    m_pascalNotice      = std::make_unique<PascalNoticeInfobar> (*this, [this] { OnInfobarChanged(); });
    m_traceSaved        = std::make_unique<TraceSavedInfobar> (*this, [this] { OnInfobarChanged(); },
                                                               [this] (const std::wstring & path) { if (m_host != nullptr) { m_host->OpenDebuggerFileInApp (path); } },
                                                               [this] (const std::wstring & path) { if (m_host != nullptr) { m_host->OpenDebuggerFile (path); } },
                                                               [this] { (void) TryCancelTraceSave(); });
    m_walkthroughs      = std::make_unique<DebuggerWalkthroughs> (static_cast<IDebuggerWalkthroughHost &> (*this), (m_host != nullptr) ? m_host->GetWalkthroughPrefs() : nullptr);

    SetWalkthrough (&m_walkthroughs->GetWalkthrough());

    m_commandBar->SetKeyboardStops  (true);
    m_timelineBar->SetKeyboardStops (true);

    CreateStatusBar();

    CreatePanes();

    //  Last, so its strips and the drop overlay paint over the panes.
    m_dockSite = CreateChild<DxuiDockSite>();
    m_dockSite->SetPaneGap (DxuiDockSite::kPaneGapDip, DxuiDockSite::kPaneMarginDip);

    //  After even the site, so a box being edited in place, such as a
    //  breakpoint's or a heat map range's name, is drawn over its row.
    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->CreateOverlays();
    }

    ConfigureWidgets();
    ConfigureDockSite();
    m_colorKeys->Create (m_panes);

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->OnDocked();
    }

    //  The text size the user last left, once every pane it sizes exists.
    if (m_host != nullptr)
    {
        ApplyTextZoom ((float) m_host->GetDebuggerTextZoomPercent() / DebuggerStatusText::kPercent);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ConfigureWidgets
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ConfigureWidgets()
{
    ConfigureMenuBar();
    ConfigureCommandBar();


    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->Configure();
    }

    ConfigureTips();
    SetAcceptsDroppedFiles  (true);

    for (DxuiListView * list : GetLists())
    {
        DensePaneList::MakeDense (list);
    }

    //  Every list but the disassemblies and logs is in the proportional face, as
    //  Visual Studio's Breakpoints, Watch and Call Stack windows are. Each
    //  column is aligned on its own, so a column lines up in either face.
    //  The event logs' fitted columns are measured from the labels the panes
    //  note (EventLogPane::NoteFitTexts).
    for (DxuiListView * list : GetTextLists())
    {
        list->SetMonospace (false);
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->ConfigureLists();
    }

    //  A disassembly opens with its glyph margin for the breakpoints and the
    //  PC's arrow, as Visual Studio's does, so its columns start at the list's
    //  left rather than at the pane's text inset.
    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        m_code->GetCodeList (view)->SetPaneTextInset (false);
    }


    //  The console's find widget is made now; a source document's the first
    //  time find opens there. Hidden until find opens.
    (void) m_finds->Activate (DebuggerLayout::kConsole);

    m_focusMgr.Attach    (this);
    m_focusMgr.SetTheme  (m_look.GetTheme());
    m_focusMgr.SetRankFn ([this] (const IDxuiControl * ctl) { return GetTabRank (ctl); });

    //  Each docked group's tabs and title bar buttons are stops ahead of its
    //  pane's controls.
    m_dockSite->SetChromeStops (true);
    m_focusMgr.SetExtraStopsFn ([this] (std::vector<IDxuiControl *> & stops)
    {
        for (size_t i = 0; i < m_dockSite->GetGroupCount(); i++)
        {
            DxuiTabGroup  * group = m_dockSite->GetGroup (i);

            if (group->IsVisible() && group->GetActiveContent() != nullptr)
            {
                stops.push_back (group);
            }
        }
    });
    m_focusMgr.Rebuild();
    m_focusMgr.SetFocused (m_consolePane->GetCommandLine().GetBox());

    //  A list's column widths, once the user sizes one, are saved with the
    //  project; the event logs' are in their own options.
    for (DxuiListView * list : GetLists())
    {
        //  Every pane's fitted columns widen to the rows on screen as they
        //  change, so no cell is cut off.
        list->SetGrowColumnsToVisibleRows (true);

        if (!HasOwnColumnWidths (list))
        {
            list->SetOnColumnResized ([this, list] (int, int)
            {
                m_columnWidths[GetColumnWidthsKey (list)].clear();
                SaveColumnWidths();
            });
        }
    }

    RestoreWindowState (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ConfigureCommandBar
//
//  The strip of commands across the top. Its entries carry the key schemes'
//  own ids, so a click and the key beside it in the tip run the same command.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ConfigureCommandBar()
{
    m_commandBar->SetTextRenderer (GetTextRenderer());
    m_commandBar->SetPopupHost    (GetPopupHost());
    m_tooltip.SetPopupHost        (GetPopupHost());
    m_tooltip.SetTheme            (*m_look.GetTheme());
    m_tooltip.SetMonospace        (false);
    m_tooltip.ApplyVisualStudioLook();
    m_commandBar->SetIconFace     (DxuiToolbar::kMdl2IconFace);
    m_commandBar->SetIconDip      (DebuggerCommands::kBarIconDip);
    m_commandBar->EnableSeeMore   (s_kpszMdl2More, L"See more");
    m_commandBar->SetGrabHandle   (true);
    m_commandBar->SetEntries      (m_runControls.CreateEntries());

    ConfigureCommandBarHost();
    ConfigureTimeline();

    //  The two toolbars lay out together, in bands they can share. The
    //  timeline joins first: places saved before they could share a band
    //  had the timeline against the edge and the command bar inside it.
    m_timelineHost.JoinGroup (m_toolbarDocks);
    m_barHost.JoinGroup      (m_toolbarDocks);

    SetWindowMenus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetMenuState
//
//  What the drop-downs list: the command mode, whether C debug info is
//  loaded, each panel and whether it is open, and each symbol file loaded.
//
////////////////////////////////////////////////////////////////////////////////

std::string DebuggerWindow::GetMenuState() const
{
    std::string  state;



    if (m_latest.Get() == nullptr)
    {
        return state;
    }

    state = CommandModeNames::GetName (m_latest.Get()->mode);

    //  The View menu has rows for the panes that show while llvm-mos debug
    //  info is loaded, and those for a Pascal program in memory.
    state += std::format ("|c={}|p={}", m_latest.Get()->cInfo != nullptr ? 1 : 0, m_latest.Get()->hasPascal ? 1 : 0);

    for (const DebuggerViewSnapshot::PanelInfo & panel : m_latest.Get()->panels)
    {
        state += std::format ("|{}={}", panel.id, panel.open ? 1 : 0);
    }

    for (const DebuggerViewSnapshot::SymbolTableRow & table : GetLoadedSymbolTables())
    {
        state += std::format ("|{}:{}", table.name, table.origins.back());
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::HasSelectedCodeRow
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::HasSelectedCodeRow() const
{
    return m_code->GetCodeList (m_code->GetActive())->GetSelectedRow() >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::StepTextZoom
//
//  Each size is a whole number of ten-percentage-point steps, so a step past
//  either end is lost rather than stored as a clamped fraction, and the same
//  number of steps back always returns to the size they left.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::StepTextZoom (int steps)
{
    ApplyTextZoom (TextZoomLevels::Step (m_textZooms.GetWindowZoom(), steps));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ResetTextZoom
//
//  The status bar's size back to 100%. The panes' sizes are not touched.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ResetTextZoom()
{
    ApplyTextZoom (TextZoomLevels::kDefaultZoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyTextZoom
//
//  The status bar's size, not a zoom of the window: every content pane's
//  text and rows grow or shrink together, floating ones included since they
//  are the same controls. The caption, the command bar and every other Casso
//  window are not resized. Each pane's text is this size times the pane's.
//  The size is saved through the host, so it survives the window.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyTextZoom (float zoom)
{
    m_textZooms.SetWindowZoom (zoom);

    if (m_host != nullptr)
    {
        m_host->SetDebuggerTextZoomPercent ((int) std::lround (m_textZooms.GetWindowZoom() * DebuggerStatusText::kPercent));
    }

    //  The status bar's zoom and its panel follow a change from anywhere, the
    //  panel included.
    UpdateStatusBar();

    ApplyTextSizes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::StepPaneTextZoom
//
//  One pane's text alone, in the same ten-percentage-point steps as the
//  window's. Ctrl+wheel over one pane changes neither the other panes' text
//  nor the status bar's size. Zero steps returns the pane to the window's
//  size.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::StepPaneTextZoom (const std::wstring & pane, int steps)
{
    if (pane.empty() || FindPane (pane) == nullptr)
    {
        return;
    }

    m_textZooms.StepPaneZoom (pane, steps);
    ApplyTextSizes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyTextSizes
//
//  Each pane's lists and text views at the window's size times the pane's.
//  The code pane refits its line count at the next layout.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyTextSizes()
{
    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        float  zoom = m_textZooms.GetEffectiveZoom (pane->GetId());



        for (DxuiListView * list : pane->GetLists())
        {
            list->SetFontSizeDip     (DensePaneList::kFontDip * zoom);
            list->SetRowHeightDip    ((int) std::lround (DensePaneList::kRowDip * zoom));
            list->SetHeaderHeightDip ((int) std::lround (DensePaneList::kHeaderDip * zoom));
            list->ResetAutoFit();
        }

        pane->SetTextZoom (zoom);
    }

    LayoutWidgets();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyUndoHistories
//
//  A different machine clears every memory window's undo and the watch
//  pane's, since the addresses they would restore belonged to the old one,
//  unless the histories were restored for the new machine since the last
//  change.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyUndoHistories()
{
    if (m_latest.Get()->machine != m_machine)
    {
        m_machine = m_latest.Get()->machine;

        if (!m_isHistoryRestored)
        {
            m_memoryGroup->ClearHistories();
            m_watchesPane->GetHistory().Clear();
        }

        m_isHistoryRestored = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetSourceSlotOf
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::GetSourceSlotOf (const std::wstring & pane) const
{
    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        if (pane == DebuggerLayout::GetSourcePaneId (slot))
        {
            return slot;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunToCursor
//
//  Casso's own G, in Casso mode whatever the console's dialect.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RunToCursor (Word address)
{
    RunAction (RunActions::GetRunToCursor (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunAction
//
//  A control's action, which the session runs directly (FR-135).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RunAction (const DebuggerAction & action)
{
    DebuggerAction  placed = action;



    if (m_host == nullptr)
    {
        return;
    }

    //  An action run right after a modal dialog closed, in the same input
    //  event, is the dialog's; any other is the focused pane's.
    placed.isReplyBoxed = placed.isReplyBoxed || m_isAfterDialog;

    if (!placed.isReplyBoxed && placed.replyPane.empty())
    {
        placed.replyPane = GetPaneOfControl (GetFocusedControl());
    }

    m_host->RunDebuggerAction (placed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetSavedKeyScheme
//
//  A name this build does not know reads as the default.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerKeyScheme DebuggerWindow::GetSavedKeyScheme() const
{
    DebuggerKeyScheme  scheme = DebuggerKeySchemes::kDefault;



    if (m_host != nullptr && !DebuggerKeySchemes::TryParse (m_host->GetDebuggerKeyScheme(), scheme))
    {
        scheme = DebuggerKeySchemes::kDefault;
    }

    return scheme;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyKeyScheme
//
//  The menu bar is rebuilt too, since its rows carry the keys of the scheme
//  that was in force when they were built.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyKeyScheme (DebuggerKeyScheme scheme)
{
    const DxuiKeyMap &  map = DebuggerKeySchemes::GetMap (scheme);



    m_keyScheme = scheme;
    GetKeyRouter().SetKeyMap (&map);

    m_floating->ApplyKeyMap (&map);

    if (m_barHost.GetFloatWindow() != nullptr)
    {
        m_barHost.GetFloatWindow()->GetKeyRouter().SetKeyMap (&map);
    }

    if (m_timelineHost.GetFloatWindow() != nullptr)
    {
        m_timelineHost.GetFloatWindow()->GetKeyRouter().SetKeyMap (&map);
    }

    m_runControls.ApplyKeyScheme (scheme);

    if (m_menuBar != nullptr)
    {
        SetWindowMenus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::UpdateTopLayer
//
//  Each open find widget floats over its pane's text. The page's text is
//  drawn after all of the page's fills, so a widget painted with the page
//  would have its pane's text showing through its plate; it goes in the top
//  layer, whose fills cover the page's text. A slid-out pane lies over the
//  others, so then only its own widget joins it, painted after its controls.
//  A reply over a pane is in the layer for the same reason.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::UpdateTopLayer()
{
    std::vector<IDxuiControl *>  layer;



    if (!m_slidPane.empty())
    {
        layer = GetPaneControls (m_slidPane);
    }

    std::ranges::copy (m_finds->GetLayerControls (m_slidPane), std::back_inserter (layer));

    if (m_replyBanner != nullptr && m_replyBanner->IsVisible())
    {
        layer.push_back (m_replyBanner);
    }

    SetTopLayer (std::move (layer));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnWindowClose
//
//  Closing the window closes the debugger: the host closes the channel, so
//  attached clients receive `closing`. The window is hidden rather than
//  destroyed and is shown again when the debugger reopens.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OnWindowClose()
{
    DebuggerAction  traceOff;



    //  The live trace is for the trace pane, and no snapshot comes while
    //  the window is closed to turn it off.
    if (m_latest.Get() != nullptr && m_host != nullptr && m_latest.Get()->history.isRecording && m_latest.Get()->trace.isOn)
    {
        traceOff       = SessionActions::GetTraceToggle (true, GetMode());
        traceOff.quiet = true;
        RunAction (traceOff);
        m_liveTraceRequest.reset();
    }

    m_walkthroughs->OnWindowClosing();
    SavePlacementIfMoved();
    SaveFocusedPane();

    //  The floating windows' places are saved before they are hidden.
    SaveLayout();

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->OnWindowClose();
    }

    Hide();

    m_floating->HideAll();

    m_barHost.Hide();
    m_timelineHost.Hide();

    //  OnMouseLeave clears the hover with the preview; with the hover set,
    //  the next frame's Sync opens the preview again for that cell.
    m_timeline.OnMouseLeave();

    if (m_host != nullptr && m_host->GetHistoryThumbnails() != nullptr)
    {
        m_host->GetHistoryThumbnails()->SetVisible (false);
    }

    if (m_host != nullptr)
    {
        m_host->OnDebuggerWindowClosed();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    m_widthDip  = std::max (1, (int) (boundsDip.right  - boundsDip.left));
    m_heightDip = std::max (1, (int) (boundsDip.bottom - boundsDip.top));
    m_scaler    = scaler;

    if (m_scaler.GetDpi() != m_columnWidthsDpi)
    {
        ApplyColumnWidths();
    }

    LayoutWidgets();

    //  The first layout shows which panes are in front, so the keys can go
    //  to one of them.
    if (m_isOpeningFocusDue)
    {
        m_isOpeningFocusDue = false;
        PlaceOpeningFocus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::LayoutWidgets
//
//  Controls across the top and the memory bar across the bottom stay where
//  they are; the dock site between them arranges every pane.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::LayoutWidgets()
{
    auto  px       = [this] (int dip) { return m_scaler.ToPx (dip); };
    int   boxH     = px (30);
    int   width    = m_widthDip;
    int   height   = m_heightDip;
    int   captionH = GetCaptionHeightPx();
    int   menuH    = DxuiMenuBar::GetStripHeightPx (m_scaler.GetDpi());
    //  FLUSH UNDER THE CAPTION, AND THE PANES FLUSH UNDER IT. The strip
    //  carries its own margin around its buttons; padding it as well put
    //  body color between the caption and the buttons, which reads as a gap
    //  the bottom edge does not have.
    int   rowY     = captionH;
    int   top      = 0;
    int   bottom   = height;
    RECT  area     = {};



    if (m_code == nullptr || m_dockSite == nullptr)
    {
        return;
    }

    //  The strip takes the row, less the room the flags need at its end: it
    //  drops its labels one at a time and finally into See more, so it never
    //  runs off the edge. The renderer it measures and draws its icons with
    //  arrives with the backend, after the window was built.
    //  The menu bar first, under the caption, as Visual Studio's is.
    m_menuBar->SetTextRendererForMeasure (GetTextRenderer());
    m_menuBar->SetHostClientRect         (RECT { 0, 0, width, height });
    m_menuBar->Layout                    (RECT { 0, rowY, width, rowY + menuH }, m_scaler);

    rowY += menuH;

    //  Each infobar that is up takes a band across the top, and everything
    //  below it moves down.
    rowY += m_cc65Notice->Place (RECT { 0, rowY, width, height }, m_scaler);
    rowY += m_pascalNotice->Place (RECT { 0, rowY, width, height }, m_scaler);
    rowY += m_traceSaved->Place (RECT { 0, rowY, width, height }, m_scaler);

    //  The command bar takes a band along the edge it is docked to, sharing
    //  it with the dock site's auto-hide tabs, and the panes fill the rest;
    //  floating, the panes have the whole area.
    m_tooltip.SetDpi          (m_scaler.GetDpi());
    m_tooltip.SetViewportSize (width, height);

    //  The status bar along the bottom edge; everything else ends above it.
    bottom = PlaceStatusBar (width, height);

    //  The history timeline and the command bar take their bands, across the
    //  top under the menu bar by default, the timeline against the menu bar,
    //  and the panes have the rest, sharing the command bar's band for their
    //  auto-hidden tabs when it is the innermost and the timeline is not in it.
    area = m_toolbarDocks.Layout (RECT { 0, rowY, width, bottom }, RECT { 0, 0, width, height }, m_scaler);
    top  = area.top;

    //  The site takes the whole area; its own margin, in the gap color, keeps
    //  the panes off the window's edges and the toolbars' bands.
    m_dockSite->Layout (RECT { area.left, top, area.right, area.bottom }, m_scaler);

    m_code->UpdateLines();
    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->PlaceBar();
    }

    m_colorKeys->Place();
    m_finds->Place();
    ClipPaneControls();

    //  A pane moved or sized under the operand tip moves its cell.
    m_operandTips->Check (m_operandTips->GetCell().view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RenderFrame
//
//  Once per UI frame: take whatever the CPU thread published, then repaint
//  when that brought something, when something is moving, or when the caret
//  of a box being typed in blinks. With none of those, nothing on screen
//  changes, so the window doesn't paint. Painting every frame, and twice when
//  a snapshot came in, cost a fifth of a core in a release build.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RenderFrame()
{
    int64_t  now         = (int64_t) GetTickCount64();
    bool     hasUpdate   = false;
    bool     isAnimating = GetCapture() != nullptr;



    if (!IsCreated() || m_host == nullptr)
    {
        return;
    }

    hasUpdate = TakeHostUpdates (now);
    RefreshFrame (now);
    isAnimating = TickFrame (now) || isAnimating;
    PlaceFrameParts();
    PaintFrameIfDue (hasUpdate, isAnimating);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TakeHostUpdates
//
//  The project state and the snapshot and console lines the CPU thread
//  published since the last frame. Returns true when an update came in.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TakeHostUpdates (int64_t now)
{
    std::shared_ptr<const DebuggerViewSnapshot>  snapshot;
    std::vector<std::string>                     console;
    bool                                         hasUpdate = false;



    SaveUndoHistories();
    UpdateProjects();

    if (std::exchange (m_isCursorRefreshDue, false))
    {
        RefreshCursor();
    }

    if (m_host->TakeDebuggerProjectState())
    {
        ReloadProjectState();
    }

    if (m_host->TakeDebuggerUpdate (snapshot, console))
    {
        hasUpdate = true;

        if (snapshot != nullptr)
        {
            TakeSnapshot (std::move (snapshot));
        }

        AppendConsole (console);
    }

    return hasUpdate;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RefreshFrame
//
//  The parts that follow the snapshot or the clock: the command line's
//  ghost text, the status bar, the reply banner, the lists, the heat map's
//  recording, the focus accent and the code views' line counts.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RefreshFrame (int64_t now)
{
    m_consolePane->GetCommandLine().RefreshGhost();
    UpdateStatusBar();
    PlaceReplyBanner (now);

    for (DxuiListView * list : GetLists())
    {
        list->Tick (now);
    }

    SyncHeatMapRecording();

    //  Focus moves by click, key and command alike, so the group the user is
    //  working in is found once a frame rather than at each of them.
    ShowFocusAccent();

    //  A disassembly view's height changes with a window resize, a sash drag,
    //  a tab brought forward, a pane slid out or floated, a text-size change,
    //  and each of those has been missed in turn. Measured once a frame, the
    //  view fills whatever room it has; only a change is sent.
    m_code->UpdateLines();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TickFrame
//
//  Advances everything that moves: menus, tips, floating panes, the panes,
//  the timeline scrub, the window zoom and a pane pinned or unpinned.
//  Returns true while any of them is moving.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TickFrame (int64_t now)
{
    bool  isAnimating = TickMenuStrips (now);



    //  A menu dismissed by a click outside closes in its popup, so the theme
    //  it previewed is put back here.
    EndThemePreview();

    if (GetPopupHost() != nullptr && GetPopupHost()->GetContextMenu().WantsTick())
    {
        GetPopupHost()->GetContextMenu().Tick (now);
        isAnimating = true;
    }

    isAnimating = TickTooltip (now) || isAnimating;

    m_operandTips->FollowPointer();
    m_floating->Tick (now);

    ApplyLogDeltas();

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        isAnimating = pane->Tick (now) || isAnimating;
    }

    isAnimating = m_timelineScrub.IsScrubbing() || isAnimating;
    isAnimating = IsTraceSaveRunning() || isAnimating;
    isAnimating = m_windowZoom.Tick (now) || isAnimating;
    isAnimating = TickWalkthroughDemo (now) || isAnimating;

    //  A pane pinned or unpinned morphs between its place and its edge tab.
    isAnimating = (m_dockSite != nullptr && m_dockSite->TickAnimation()) || isAnimating;

    return isAnimating;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TickMenuStrips
//
//  A drop-down slides open on ticks its host supplies. Without them the menu
//  stayed at the first frame of its reveal, a sliver under the entry, and
//  Panels, Dialect and Keys looked as if they did nothing. Returns true while
//  a menu on the command bar, a pane's bar or the menu bar is moving.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TickMenuStrips (int64_t now)
{
    std::vector<DxuiToolbar *>  strips      { m_commandBar };
    bool                        isAnimating = false;



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        std::ranges::copy (pane->GetBars(), std::back_inserter (strips));
    }

    for (DxuiToolbar * strip : strips)
    {
        if (strip != nullptr && strip->WantsTick())
        {
            strip->TickMenus (now);
            isAnimating = true;
        }
    }

    if (m_menuBar->WantsTick())
    {
        m_menuBar->TickMenus (now);
        isAnimating = true;
    }

    return isAnimating;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PlaceFrameParts
//
//  The floating panes, the command bar, the timeline, the pane bars and the
//  controls that lie over the panes, placed for this frame. The windows of
//  panes docked this frame are destroyed once the bars point at this window
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::PlaceFrameParts()
{
    m_floating->Sync();
    m_barHost.Sync();
    SyncCommandBarFloatTip();
    SyncTimeline();
    m_floating->CarryTornOff();
    m_floating->ActivateMoved();

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->PlaceBar();
    }

    m_colorKeys->Place();
    m_finds->Place();
    ClipPaneControls();

    //  After the bars are placed in this window again.
    m_floating->ReleaseDocked();

    m_sources->FollowMarkedLines();
    m_floating->PollCaptionDrags();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PaintFrameIfDue
//
//  A caret on screen blinks: the window paints when its phase turns. The
//  history bar's shimmer, while it is all that moves, paints alone over the
//  frame saved under it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::PaintFrameIfDue (bool hasUpdate, bool isAnimating)
{
    const DxuiTextInput  * caret     = GetBlinkingBox();
    bool                   isCaretOn = caret != nullptr && caret->IsCaretOn();



    isAnimating = isAnimating || caret != m_paintedCaret || isCaretOn != m_isPaintedCaretOn;

    if (!IsFramePaintDue (hasUpdate, isAnimating))
    {
        if (IsTimelineShimmering())
        {
            InvalidateAnimationLayer();
        }

        return;
    }

    m_paintedCaret     = caret;
    m_isPaintedCaretOn = isCaretOn;

    m_floating->InvalidateAll();

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsFramePaintDue
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsFramePaintDue (bool hasUpdate, bool isAnimating)
{
    return hasUpdate || isAnimating;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetBlinkingBox
//
//  The box whose caret is on screen: the command line, a pane's box, a find
//  box, or the box of a list cell being edited; null for none.
//
////////////////////////////////////////////////////////////////////////////////

const DxuiTextInput * DebuggerWindow::GetBlinkingBox() const
{
    std::vector<const DxuiTextInput *>  boxes = { m_consolePane->GetCommandLine().GetBox() };



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        std::ranges::copy (pane->GetTextBoxes(), std::back_inserter (boxes));
    }

    for (IDxuiControl * control : m_finds->GetPressTargets())
    {
        boxes.push_back (dynamic_cast<const DxuiTextInput *> (control));
    }

    for (DxuiListView * list : GetLists())
    {
        DxuiEditableGrid  * grid = dynamic_cast<DxuiEditableGrid *> (list);



        boxes.push_back ((grid != nullptr && grid->IsEditing()) ? &grid->GetEditor() : nullptr);
    }

    for (const DxuiTextInput * box : boxes)
    {
        if (box != nullptr && box->IsFocused() && box->IsVisible())
        {
            return box;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RequestPaint
//
//  The window paints once the messages waiting are handled, not now, so
//  input that comes in a burst is all taken before the paint that shows it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RequestPaint()
{
    HWND  hwnd = GetHwnd();



    if (hwnd != nullptr)
    {
        InvalidateRect (hwnd, nullptr, FALSE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TakeSnapshot
//
//  A new snapshot from the machine, applied as each frame applies one.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::TakeSnapshot (std::shared_ptr<const DebuggerViewSnapshot> snapshot)
{
    m_machineSnapshot = std::move (snapshot);
    m_latest.Set (m_samples.Apply (m_machineSnapshot, m_sample));
    UpdateProjects();
    ApplySnapshot();
    m_code->ApplyHistory (m_latest.Get()->history);
    NoteWalkthroughSnapshot();

    PlaceLateFocus();

    //  At a stop, focus moves from the console to the disassembly unless the
    //  console received the last input; at a stop in a running BASIC program,
    //  to the program pane, where the steps are BASIC's.
    if (m_stopFocus.OnSnapshot (m_latest.Get()->isPaused) && IsCommandPane (GetPaneOfFocus()) && !GetStopFocusPane().empty())
    {
        FocusPane (GetStopFocusPane());
    }

    //  The drop-downs carry the mode and the panels they were built with, so
    //  they are rebuilt when either changes.
    if (GetMenuState() != m_menuState)
    {
        m_menuState = GetMenuState();
        SetWindowMenus();
        m_consolePane->GetModeBar().SetMenus();
        m_tracePane->GetModeBar().SetMenus();

        //  A mode with other trace columns has other saved widths.
        ApplyColumnWidths();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SyncHeatMapRecording
//
//  The machine records for the heat map only while its pane is open and on
//  screen, not behind another tab; the host is told when that changes.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SyncHeatMapRecording()
{
    bool  isWanted        = IsPaneShown (DebuggerLayout::kHeatMap) && m_heatMapPane->GetView()->IsVisible();
    bool  isColumnsWanted = IsAnyHeatColumnOn();
    bool  isTraceShown    = m_tracePane != nullptr && IsPaneShown (DebuggerLayout::kTrace) && m_tracePane->GetList()->IsVisible();



    if (m_host == nullptr)
    {
        return;
    }

    //  The trace's rows are read from history for each snapshot only while
    //  its pane is on screen.
    if (!m_isTraceShownSent.has_value() || *m_isTraceShownSent != isTraceShown)
    {
        m_isTraceShownSent = isTraceShown;
        m_host->SetDebuggerTraceShown (isTraceShown);
    }

    if (isColumnsWanted != m_isHeatColumnsRecording)
    {
        m_isHeatColumnsRecording = isColumnsWanted;
        m_host->SetDebuggerHeatColumnsShown (isColumnsWanted);
    }

    if (isWanted == m_isHeatMapRecording)
    {
        return;
    }

    m_isHeatMapRecording = isWanted;
    m_host->SetDebuggerHeatMapShown (isWanted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsAnyHeatColumnOn
//
//  Show heat in the disassembly views, which the source and BASIC views
//  follow, or Heat in a memory window.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsAnyHeatColumnOn() const
{
    return (m_code != nullptr && (m_code->GetOptions().IsOn (DisassemblyOptions::Option::Heat) || m_code->GetOptions().IsOn (DisassemblyOptions::Option::SourceHeat))) ||
           (m_memoryGroup != nullptr && m_memoryGroup->IsAnyHeatOn());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplySnapshot
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplySnapshot()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    bool                                          restoring = IsRestoringViews();
    IDebuggerPane                               * shown     = nullptr;



    m_code->Apply();

    rows.clear();

    m_latest.UpdateStopChanges();

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->Apply (*m_latest.Get());
    }


    ApplyUndoHistories();
    m_sources->Apply();
    ApplyCc65Notice();
    ApplyPascalNotice();
    UpdateLiveTrace();
    KeepOpenViews();
    ShowPendingPane();

    //  CODE, DATA or CONSOLE: the pane comes forward, even from an edge. The
    //  keys stay where they were, so the next command can be typed; CONSOLE
    //  alone brings them to its command line.
    //  A CODE typed before the window opened is not brought forward again.
    if (m_latest.Get()->showPaneSerial != m_shownPaneSerial && restoring)
    {
        m_shownPaneSerial = m_latest.Get()->showPaneSerial;
    }

    if (m_latest.Get()->showPaneSerial != m_shownPaneSerial)
    {
        m_shownPaneSerial = m_latest.Get()->showPaneSerial;
        m_dockSite->ActivatePane (m_latest.Get()->showPane);
        shown = FindPane (m_latest.Get()->showPane);

        if (shown != nullptr && shown->GetMainControl() != nullptr && IsRoutable (shown->GetMainControl()))
        {
            SetFocusedControl (shown->GetMainControl());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::UpdateLiveTrace
//
//  While history recording is on, the trace is rebuilt from history, and
//  the live trace ring, which slows every instruction, runs only while the
//  trace pane is on screen and the machine runs at 1x: the only time anyone
//  watches the trace grow. The change goes to the session once, and
//  quietly, since no one requested it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::UpdateLiveTrace()
{
    IDebuggerPane   * trace    = FindPane (DebuggerLayout::kTrace);
    bool              isShown  = false;
    bool              isWanted = false;
    DebuggerAction    action;



    if (m_latest.Get() == nullptr || m_host == nullptr || !m_latest.Get()->history.isRecording)
    {
        m_liveTraceRequest.reset();
        return;
    }

    for (IDxuiControl * control : (trace != nullptr) ? trace->GetControls() : std::vector<IDxuiControl *>())
    {
        isShown = isShown || (control != nullptr && control->IsVisible());
    }

    isWanted = isShown && m_host->GetEmulatorSpeed() == SpeedMode::Authentic;

    if (m_liveTraceRequest == m_latest.Get()->trace.isOn)
    {
        m_liveTraceRequest.reset();
    }

    if (isWanted == m_latest.Get()->trace.isOn || m_liveTraceRequest == isWanted)
    {
        return;
    }

    m_liveTraceRequest = isWanted;
    action             = SessionActions::GetTraceToggle (m_latest.Get()->trace.isOn, GetMode());
    action.quiet       = true;
    RunAction (action);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::FormatOpenSources
//
//  The source documents open, in the open views' text.
//
////////////////////////////////////////////////////////////////////////////////

std::string DebuggerWindow::FormatOpenSources()
{
    auto  nameOf = [this] (int fileId)
    {
        std::string  name;

        if (m_latest.Get()->source.has_value())
        {
            for (const DebugSourceFile & record : m_latest.Get()->source->files)
            {
                name = (record.id == fileId) ? record.name : name;
            }
        }

        return name;
    };



    return m_sources->FormatOpen (nameOf);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::KeepOpenViews
//
//  The first snapshot reopens whatever was open when Casso last closed; each
//  later one saves the set when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::KeepOpenViews()
{
    std::string                                text;
    OpenViewsText::OpenViews                   views;
    std::function<bool (const std::string &)>  hasSpace;



    //  A walkthrough's sample has other source documents, which are not the
    //  user's to reopen.
    if (m_host == nullptr || m_sample != DebuggerSample::None)
    {
        return;
    }

    //  The source documents open, each at the line at its top (FR-113).
    text  = OpenViewsText::FormatOpenViews (*m_latest.Get());
    text += FormatOpenSources();
    text += BreakpointColumns::FormatShown (m_breakpointsPane->GetShown());
    text += DebuggerLayout::FormatBasicOpened (m_basicOpened);

    if (!text.empty() && text.front() == ' ')
    {
        text.erase (0, 1);
    }

    if (m_openViews.IsRestoreDue())
    {
        m_openViews.BeginRestore (m_host->GetDebuggerOpenViews());

        views         = OpenViewsText::ParseOpenViews (m_openViews.GetSaved());
        m_basicOpened = DebuggerLayout::ParseBasicOpened (m_openViews.GetSaved());

        m_sources->SetSaved         (SourceDocuments::Parse (m_openViews.GetSaved()));
        m_breakpointsPane->SetShown (BreakpointColumns::ParseShown (m_openViews.GetSaved()));

        //  A view saved in a bank this machine doesn't have reopens in the
        //  current view.
        hasSpace = [spaces = BankList::GetWords (m_latest.Get()->spaces)] (const std::string & space)
        {
            return !space.empty() && std::ranges::contains (spaces, space);
        };

        for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
        {
            const std::optional<Word>  & top   = views.code[(size_t) view];
            const std::string          & space = views.codeSpace[(size_t) view];



            if (top.has_value() && view > 0)
            {
                m_host->SetDebuggerCodeTop (*top, view);
            }

            if (top.has_value() && hasSpace (space))
            {
                m_host->SetDebuggerCodeSpace (space, *top, true, view);
            }
        }

        if (views.follow != 0)
        {
            m_host->SetDebuggerFollowView (views.follow);
        }

        for (int window = 1; window <= DebuggerViewState::kMaxMemoryWindows; window++)
        {
            const std::optional<Word>  & first = views.memory[(size_t) (window - 1)];
            const std::string          & space = views.memorySpace[(size_t) (window - 1)];



            if (first.has_value() && window > 1)
            {
                m_host->SetDebuggerMemoryWindow (window, first);
            }

            if (first.has_value() && hasSpace (space))
            {
                m_host->GoToDebuggerMemory (window, BankList::GetAddressText (space, *first));
            }
        }

        //  The panels reopen through the window's own action, quietly: the
        //  console shows only what the user did.
        for (const std::string & panel : views.panels)
        {
            DebuggerAction  reopen = SessionActions::GetPanel (panel, true, GetMode());

            reopen.quiet = true;
            RunAction (reopen);
        }

        //  A tool or BASIC pane open at the last close is on screen again
        //  after a layout; without one it stayed hidden until the next.
        if (!m_basicOpened.empty())
        {
            m_floating->MarkSyncNeeded();
            m_dockSite->Relayout();
            SetWindowMenus();
        }

        return;
    }

    if (m_openViews.ShouldSave (text))
    {
        m_host->SetDebuggerOpenViews (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsRestoringViews
//
//  True from the window's first snapshot until the views it reopens have
//  settled: what opens then was open when the window closed, so it does not
//  take the front of its tab group from the tab saved there.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsRestoringViews() const
{
    return m_openViews.IsRestoring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::AppendConsole
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::AppendConsole (const std::vector<std::string> & lines)
{
    m_consolePane->GetOutput().Append (lines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ConfigureCommandBarHost
//
//  The command bar docks and floats through a Dxui toolbar host; the
//  debugger supplies its preferences, its tooltips and its frames.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ConfigureCommandBarHost()
{
    m_barHost.Attach (this, m_commandBar, m_dockSite, m_hInstance);

    m_barHost.SetOnLayout     ([this] { LayoutWidgets(); });
    m_barHost.SetOnFloatMouse ([this] (const DxuiMouseEvent & ev) { return RouteFloatingBarMouse (ev); });
    m_barHost.SetOnDragStart  ([this] { GetRoutedTooltip().HideImmediate(); });

    m_barHost.SetOnSave ([this] (const std::wstring & text)
    {
        if (m_host != nullptr)
        {
            m_host->SetDebuggerCommandBarDock (SourcePathList::WideToUtf8 (text));
        }
    });

    m_barHost.SetOnFloatCreated ([this] (DxuiToolbarWindow & window)
    {
        std::unique_ptr<DxuiTooltip>  tip = std::make_unique<DxuiTooltip>();

        window.SetTheme  (m_look.GetTheme());
        window.GetKeyRouter().SetKeyMap (&DebuggerKeySchemes::GetMap (m_keyScheme));

        tip->SetPopupHost (window.GetPopupHost());
        tip->SetTheme     (*m_look.GetTheme());
        tip->SetDpi       (DxuiDisplay::Get().GetDpiForWindow (window.GetHwnd()));
        tip->SetMonospace (false);
        tip->ApplyVisualStudioLook();
        m_floating->SetTip (kBarFloatKey, std::move (tip));
    });

    m_barHost.SetOnFloatChanged ([this]
    {
        if (!m_barHost.IsFloating())
        {
            m_floating->EraseTip (kBarFloatKey);
        }

        m_focusMgr.Rebuild();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SyncCommandBarFloatTip
//
//  Once a frame, while the command bar floats: its window's tooltip sized
//  to that window, and ticked.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SyncCommandBarFloatTip()
{
    DxuiToolbarWindow  * window = m_barHost.GetFloatWindow();
    DxuiTooltip        * tip    = m_floating->FindTip (kBarFloatKey);
    RECT                 client = {};



    if (window == nullptr || tip == nullptr)
    {
        return;
    }

    if (GetClientRect (window->GetHwnd(), &client))
    {
        tip->SetDpi          (DxuiDisplay::Get().GetDpiForWindow (window->GetHwnd()));
        tip->SetViewportSize (client.right - client.left, client.bottom - client.top);
    }

    if (tip->WantsTick())
    {
        tip->Tick ((int64_t) GetTickCount64());
    }
}
