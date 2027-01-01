#pragma once

#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/DebuggerTextColors.h"
#include "Ui/Debugger/IDebuggerWindowHost.h"
#include "Debugger/Events/DebugLogDelta.h"
#include "Debugger/HeatMapRangeSets.h"
#include "Debugger/HeatMapSymbols.h"
#include "Debugger/Project/DebugProject.h"
#include "Seams/IHostDialogs.h"
#include "Debugger/Reverse/ReplayControl.h"
#include "Ui/Debugger/BranchArrow.h"
#include "Ui/Debugger/CommandBarController.h"
#include "Ui/Debugger/CommandCompletion.h"
#include "Ui/Debugger/ByteChanges.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/ColorKeyPopup.h"
#include "Ui/Debugger/BreakpointColumns.h"
#include "Ui/Debugger/ConsoleHistory.h"
#include "Ui/Debugger/DebuggerKeySchemes.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerThemes.h"
#include "Ui/Debugger/DebuggerWindowText.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/GoToAddressText.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/DisassemblyOptions.h"
#include "Ui/Debugger/ReplayProgressDialog.h"
#include "Ui/Debugger/RegisterHistory.h"
#include "Ui/Debugger/StackHistory.h"
#include "Ui/Debugger/StopChanges.h"
#include "Ui/Debugger/KeyHintLine.h"
#include "Ui/Debugger/OpeningFocusDeferral.h"
#include "Ui/Debugger/StopFocus.h"
#include "Ui/Debugger/TextZoomLevels.h"
#include "Ui/Debugger/SymbolComments.h"
#include "Ui/Debugger/FocusAccentOwner.h"
#include "Ui/Debugger/OpenViewsKeeper.h"
#include "Ui/Debugger/OperandResultTip.h"
#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Ui/Debugger/HistoryTimelineControl.h"
#include "Debugger/Reverse/HistoryTimelineScrub.h"
#include "Ui/Debugger/DebuggerOptionsSheet.h"
#include "Ui/Debugger/MemoryFileDialog.h"
#include "Ui/Debugger/BreakpointDialog.h"
#include "Ui/Debugger/ByteDialog.h"
#include "Ui/Debugger/TextDialog.h"
#include "Ui/UiCommandTypes.h"
#include "Ui/Debugger/WholeWordButton.h"
#include "Ui/Debugger/WatchHistory.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/HeatMapZoomWidget.h"
#include "Ui/Debugger/Panes/InputLogPane.h"
#include "Ui/Debugger/ToolbarBoxEntry.h"
#include "Ui/Debugger/Panes/ConsolePanes.h"
#include "Ui/Debugger/Panes/FindWidgets.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Ui/Debugger/Panes/ICodeViews.h"
#include "Ui/Debugger/Panes/OperandTipController.h"
#include "Ui/Debugger/Panes/ProfileRows.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/SourceDocuments.h"
#include "Ui/Debugger/Panes/SourcePane.h"
#include "Ui/Debugger/FloatingPanes.h"
#include "Ui/Debugger/PaneColorKeys.h"
#include "Ui/Debugger/PaneContentMouse.h"
#include "Ui/Debugger/TooltipCoordinator.h"
#include "Ui/Debugger/DebuggerWalkthroughs.h"
#include "Ui/Debugger/WalkthroughSamples.h"
#include "Ui/Chrome/CassoTheme.h"

class DebuggerCommands;
class MemoryAddressEntry;
class UndoBarCommands;
class MemoryBarCommands;
class HeatMapBarCommands;
class HeatMapRangeBarCommands;
class ColorKeyButton;
class ToolbarCheckEntry;
class ToolbarLabelEntry;
class HistoryBand;
class BasicProgramController;
class BookmarksPane;
class DataBlocksPane;
class ProfilerPane;
class ProfileTimeline;
class FlameGraphView;
class HeatMapPane;
class HeatRangesPane;
class MemoryWindowGroup;
class RegistersPane;
class StackPane;
class WatchesPane;
class SymbolsPane;
class BreakpointsPane;
class CodeEditCommands;
class DisassemblyGutter;
class DisassemblyGroup;
class PCodeGroup;
class SourceDocumentGroup;
class SourceDocumentPane;
class MemoryPane;
class Cc65NoticeInfobar;
class PascalNoticeInfobar;
class TraceSavedInfobar;
class TracePaneController;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow
//
//  The debugger beside the emulator: code, registers, memory, stack, watches
//  and breakpoints, a command box, and step and run controls.
//
//  IT DRAWS SNAPSHOTS AND SENDS COMMANDS. It holds no session and reads no
//  machine state; the CPU thread builds a DebuggerViewSnapshot and the window
//  paints the latest one it has. Every control produces a command line through
//  DebuggerViewState, so what a click does is exactly what typing the command
//  would do.
//
//  THE CURRENT LINE AND BREAKPOINTS ARE MARKED IN A GUTTER. The code pane's
//  first column carries the PC's arrow and a breakpoint's dot, and a click
//  there sets or clears the breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerWindow : public DxuiWindow, private IPaneCommands, private IPaneNavigator, private IPanePlaces, private IPaneTabs, private IPaneFocus, private IPaneRouting, private IPaneBars, private IPaneTips, private IPaneLayout, private IPaneViews, private IPaneDialogs, private IPaneReplies, private ICommandBarHost, private IPaneContentMouseHost, private ICodeViews, private IOperandTipHost, private IFindWidgetHost, private ITooltipSources,
                       private IFloatingPanesHost, private IColorKeysHost, private IDebuggerWalkthroughHost
{
public:
    DebuggerWindow();
    ~DebuggerWindow() override;

    HRESULT  Create      (HINSTANCE hInstance, HWND hwndOwner, const CassoTheme * theme, IDebuggerWindowHost * host, bool activate);
    void     RenderFrame ();

    //  The caption: the label from `--title`, ahead of Debugger, as on the
    //  emulator's window, then the open project's label.
    void                 SetTitlePrefix (const std::wstring & titlePrefix) { m_titlePrefix = titlePrefix; SetTitle (DebuggerWindowText::GetCaption (m_titlePrefix, m_projectLabel)); }

    //  Detaches the host, for a shell tearing down before the window.
    void     DetachHost  () { m_host = nullptr; }

    //  The theme in force, for a message box the host raises over the window.
    const DxuiTheme *  GetThemeInForce () const { return m_look.GetTheme(); }

    //  Writes the placement if the user put the window somewhere else, for a
    //  shell shutting down while the window is still open.
    void     SavePlacementIfMoved ();

    //  Puts an event log pane in front, opening it for good.
    void     OpenEventLog         (DebugLogKind kind);

protected:
    //  Posted to the window to run a frame, the floating panes' Sync first,
    //  from whichever message loop is running, a modal dialog's included.
    static constexpr UINT  s_kFrameMessage = WM_APP + 1;

    void               OnCreate        () override;
    void               OnWindowPlaced  () override;
    void               OnWindowClose   () override;
    void               Layout          (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool               OnMouse         (const DxuiMouseEvent & ev) override;
    bool               OnKey           (const DxuiKeyEvent   & ev) override;
    DxuiMessageResult  OnWindowKeyUp   (WPARAM vk, LPARAM lParam) override;
    bool               OnMappedCommand (int commandId) override;

    //  ICommandBarHost.
    const DebuggerViewSnapshot * GetCommandBarSnapshot () const override { return m_latest.Get(); }
    bool                         IsReplayingHistory    () const override { return m_host != nullptr && m_host->IsReplayingHistory(); }
    bool                         HasSelectedCodeRow    () const override;
    bool                         RunMappedCommand      (int commandId) override { return OnMappedCommand (commandId); }

    bool     IsCommandBarEntryEnabled (int id) const { return m_runControls.IsEnabled (id); }
    bool     TryStopReplay            ();
    bool     TryCancelTraceSave       ();
    bool     IsTraceSaveRunning       () const;
    bool     OnFilesDropped           (const std::vector<std::wstring> & paths) override;
    LPCWSTR  GetCursorForPoint        (POINT clientPx) const override;

    //  RouteDockKey opens the menu for the Menu key and Shift+F10, for this
    //  window and the floating ones whose keys it is given.
    bool  ShowKeyboardContextMenu() override { return false; }

    void  PaintTopLayer        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  HasTopLayer          () const override;
    void  PaintDragLayer       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  HasDragLayer         () const override;
    void  OnWindowFocusChanged (bool focused) override;
    void  OnWindowEnabled      (bool enabled) override { m_isAfterDialog = m_isAfterDialog || enabled; }

    //  Protected so a test can apply one as the status bar's slider does, and
    //  step one pane's as the keys and Ctrl+wheel do.
    void                    ApplyTextZoom    (float zoom);
    void                    StepTextZoom     (int steps);
    void                    ResetTextZoom    ();
    float                   GetTextZoom      () const { return m_textZooms.GetWindowZoom(); }
    const TextZoomLevels  & GetTextZooms     () const { return m_textZooms; }
    void                    StepPaneTextZoom (const std::wstring & pane, int steps);

    //  Protected so a test can focus a control as a click does.
    void             FocusControl    (IDxuiControl * control) override { SetFocusedControl (control); }

    //  Protected so a test can write to the console as the host's lines do.
    void             AppendConsole   (const std::vector<std::string> & lines);

    //  Protected so a test can raise a pane's reply as an action raises one.
    void             ShowPaneReply   (const std::wstring & pane, const std::vector<std::string> & lines, bool isError) override;

    //  Protected so a test can choose a scheme as the Keys menu does, and
    //  read the drop-down rows it leaves.
    void                                               ApplyKeyScheme  (DebuggerKeyScheme scheme);
    const std::vector<std::shared_ptr<DxuiCommand>>  & GetMenuCommands () const { return m_menuCommands; }

    //  Protected so a test can choose a theme as the Theme menu does.
    void                 ApplyTheme   (const std::string & name);
    const std::string  & GetThemeName () const { return m_themeName; }

    //  The typography the window's text is drawn in.
    const DxuiTextRenderer::Typography &  GetTypography () const;

    //  The colors the system themes take, given by a test in place of the
    //  ones Windows holds.
    void             SetSystemColorsForTest (const DxuiWindowsThemeColors::SystemColors & colors) { m_systemColorsForTest = colors; }

    //  A Theme row under the highlight shows its theme at once; the theme in
    //  force when the menu opened comes back if it closes without a choice.
    void                 PreviewTheme    (const std::string & name);
    void                 EndThemePreview ();
    void                 PinMenuFont     ();
    void                 UnpinMenuFont   ();

    //  Protected so a test can hand the window a snapshot as a frame does.
    void             TakeSnapshot    (std::shared_ptr<const DebuggerViewSnapshot> snapshot);

    static bool      IsSymbolFile      (const std::wstring & path);

    //  Protected so a test can see which pane a control is in.
    std::wstring     GetPaneOfControl (const IDxuiControl * control) const;
    int              GetTabRank       (const IDxuiControl * control) const;

    //  Protected so a test can apply a snapshot's disassembly as a frame does.
    void            ApplyCodeSnapshot (std::shared_ptr<const DebuggerViewSnapshot> snapshot, int view) { m_latest.Set (std::move (snapshot)); ApplyCodeView (view); }
    DxuiListView  * GetCodeList       (int view) const override;

    //  The operand tip's view for the BASIC program's values, after the
    //  disassembly views, then a view for each source document; and the
    //  list or text view each covers. Protected for a test.
    static constexpr int  kBasicTipView  = DebuggerViewState::kMaxCodeViews;
    static constexpr int  kSourceTipView = kBasicTipView + 1;
    DxuiListView  * GetTipList       (int view) const override;
    DxuiTextView  * GetTipTextView   (int view) const override;

    //  Protected so a test can press Ctrl+Page Up or Ctrl+Page Down in a view.

    //  Protected so a test can read the rows a view shows.
    int                          GetCodeLineOfRow    (int view, int row) const override;
    int                          GetGutterLineOfRow  (int view, int row) const override;

    //  Protected so a test can see where the keys go.
    IDxuiControl  * GetFocused     () const;

    //  Protected so a test can see which pane has the focus border.
    std::wstring    GetPaneOfFocus () const;

    //  Protected so a test can press Shift+Esc's close.
    bool            ClosePaneOfFocus ();

    //  Protected so a test can close a floating pane as its close button
    //  does, and see the layout it leaves.
    void  CloseFloatingPane (const std::wstring & pane);

    //  Protected so a test can work the View menu as a click does: the
    //  panes it lists, and showing or closing one.
    std::vector<std::wstring>  GetViewMenuPanes () const;
    void                       ShowPane         (const std::wstring & pane, bool isFocused = true);
    void                       ClosePane        (const std::wstring & pane) override;
    bool                       IsPaneShown      (const std::wstring & pane) const override;

    //  Whether the host was last told to record the heat map, and the step
    //  that brings the recording up to date.
    bool                       IsHeatMapRecording   () const { return m_isHeatMapRecording; }
    void                       SyncHeatMapRecording ();

    //  Finds the kinds of code on screen, and lists the Autos pane's rows again
    //  when they changed.
    void                       SyncCodeOnScreen     ();

    //  Whether any heat column is on.
    bool                       IsAnyHeatColumnOn    () const;

    void                       ApplyHeatMap         ();

    //  Protected so a test can add a pane of its own ahead of OnCreate, as
    //  CreatePanes adds the window's, over the window's pane parts.
    void                       AddPane             (std::unique_ptr<IDebuggerPane> pane) { m_panes.push_back (std::move (pane)); }
    const DebuggerPaneParts  & GetPanePartsForTest () const { return m_paneParts; }

    //  A question put to the user in a message box centered on owner, as
    //  DxuiMessageBox puts it, with its answer; a test answers it instead.
    int                        ShowMessageBox         (HWND owner, const std::wstring & text, const wchar_t * caption, UINT type) override;
    virtual int                ShowCheckMessageBox    (HWND owner, const std::wstring & text, const wchar_t * caption, UINT type, const std::wstring & checkLabel, bool & ioChecked);
    int                        ShowMessageBox         (HWND owner, const std::wstring & text, const wchar_t * caption, UINT type,
                                                       const std::vector<DxuiMessageBoxButton> & buttons, int defaultId) override;

    //  The format, address and length of a file loaded into memory, or the
    //  address and length of memory saved to one; none when canceled. A test
    //  overrides it.
    //  A byte for Push byte..., none when canceled; a test overrides it.
    std::optional<Byte>  RunByteDialog (const std::wstring & title, const std::wstring & label, const std::wstring & description) override;

    //  A line typed for a Memory pane's Find, Fill, Copy or Compare, none when
    //  canceled; a test overrides it.
    std::optional<std::wstring>  RunTextDialog (const std::wstring & title, const std::wstring & label, const std::wstring & placeholder,
                                                TextDialog::CheckFn check) override;

    virtual std::optional<MemoryFileDialog::Fields>  RunMemoryFileDialog   (const std::wstring & path, bool isSave, const MemoryFileDialog::Fields & initial);
    std::vector<std::string>                         RunPascalLabelDialog  (const PascalLabelChoices & choices) override;
    std::optional<TraceSaveDialog::Fields>           RunTraceSaveDialog    (const TraceSaveDialog::Fields & initial, const TraceSaveDialog::Marks & marks, TraceSaveDialog::BrowseFn browse) override;
    std::optional<TraceColumns>                      RunTraceColumnsDialog (const TraceColumns & initial, bool hasZ80) override;

    //  Whether a frame repaints the window: when it took an update, or while
    //  something moves, a caret's blink among them.
    static bool                IsFramePaintDue        (bool hasUpdate, bool isAnimating);
    void                       RequestPaint           ();

    //  RenderFrame's stages, in order.
    bool                       TakeHostUpdates        (int64_t now);
    void                       RefreshFrame           (int64_t now);
    bool                       TickFrame              (int64_t now);
    bool                       TickMenuStrips         (int64_t now);
    void                       PlaceFrameParts        ();
    void                       PaintFrameIfDue        (bool hasUpdate, bool isAnimating);

    //  Protected so a test can apply the breakpoints and the open views as a
    //  snapshot does, set a snapshot without applying it, and read a pane's
    //  content.
    void                      ApplyBreakpoints       ();
    void                      KeepOpenViews          ();
    std::string               FormatOpenSources      ();
    void                      SetSnapshotForTest     (std::shared_ptr<const DebuggerViewSnapshot> snapshot) { m_latest.Set (std::move (snapshot)); }
    IDxuiControl            * GetPaneContentForTest  (const std::wstring & pane) const { return GetPaneContent (pane); }
    IDebuggerPane           * FindPaneForTest        (const std::wstring & pane) const { return FindPane (pane); }
    void                      FocusPaneForTest       (const std::wstring & pane)       { FocusPane (pane); }
    const CodeOnScreen      & GetCodeOnScreenForTest () const { return m_codeOnScreen; }
    const DxuiFocusManager  & GetFocusManagerForTest () const { return m_focusMgr; }

    Cc65NoticeInfobar    * GetCc65NoticeForTest   () const { return m_cc65Notice.get(); }
    PascalNoticeInfobar  * GetPascalNoticeForTest () const { return m_pascalNotice.get(); }
    TraceSavedInfobar    * GetTraceSavedForTest   () const { return m_traceSaved.get(); }

    DebuggerWalkthroughs  & GetWalkthroughsForTest     ()                  { return *m_walkthroughs; }
    RECT                    GetWalkthroughAreaForTest  (DebuggerArea area) { return GetWalkthroughAreaRect (area); }
    bool                    TickWalkthroughDemoForTest (int64_t now)      { return TickWalkthroughDemo (now); }

    //  Protected so a test can open the pointer watch dialog as Add pointer
    //  watch... does.

    //  Protected so a test can work the registers, stack and watch panes'
    //  Undo and Redo bars as a click does.
    DxuiToolbar *  GetUndoBar (const std::wstring & pane) const;

    //  Protected so a test can read the menu bar's menus as a click opens
    //  them, and the command bar's and the console bar's entries.
    static constexpr int  kDialectEntry = 1;
    static constexpr int  kFindEntry    = 2;

    void                                  SetWindowMenus  ();
    void                                  Detach          ();
    const std::vector<DxuiMenuBarItem>  & GetMenuBarItems () const { return m_menuBarItems; }
    DxuiToolbar                         * GetCommandBar   () const { return m_commandBar; }
    static std::wstring                   GetModeLabel    (const wchar_t * mode);
    DxuiMenuBar                         * GetMenuBar      () const { return m_menuBar; }

    //  The console's modes in its drop-down's order: alphabetical by label,
    //  without regard to case.
    using ModeChoice = CommandModeBar::ModeChoice;

    static const std::vector<ModeChoice> &  GetModeChoices ();

    //  Protected so a test can see whether a tip shows over the command bar,
    //  and that none shows while a menu is open.
    const DxuiTooltip &  GetTooltip    () const { return m_tooltip; }

    //  Protected so a test can see whether a menu is open, and run the tip's
    //  timer as a frame does.
    bool                 IsAnyMenuOpen () const override;
    bool                 TickTooltip   (int64_t now);

    //  Protected so a test can read the status bar as a frame leaves it, and
    //  work its zoom popup as a click does.
    static constexpr size_t  kStatusReplay    = 0;
    static constexpr size_t  kStatusProject   = 1;   // the debug project's levels in effect
    static constexpr size_t  kStatusSpeed     = 2;
    static constexpr size_t  kStatusBeam      = 3;
    static constexpr size_t  kStatusProcessor = 4;   // the current processor, on a machine with a Z80
    static constexpr size_t  kStatusHistory   = 5;
    static constexpr size_t  kStatusStep      = 6;   // what a step goes by
    static constexpr size_t  kStatusCursor    = 7;   // the source cursor's line and column
    static constexpr size_t  kStatusZoom      = 8;

    DxuiStatusBar      * GetStatusBar     () const { return m_statusBar; }
    HeatMapZoomWidget  & GetWindowZoom    ()       { return m_windowZoom; }
    bool                 IsZoomPopupOpen  () const { return m_windowZoom.IsOpen(); }
    RECT                 GetZoomPopupRect () const { return m_windowZoom.GetPanelRect(); }
    RECT                 GetZoomResetRect () const { return m_windowZoom.GetResetRect(); }

    void             UpdateStatusBar     ();

    //  The status bar's processors, the current one checked. Empty on a
    //  machine with no Z80.
    std::vector<DxuiPopupMenuItem>  MakeProcessorMenu ();

    //  The line and column of the cursor in the last source document used,
    //  none while it is closed or has no row focused.
    std::optional<std::pair<int, int>>  GetSourceCursor     () const;
    void                                SyncReplayDialog    (const ReplayProgress & progress);
    bool                                RouteStatusBarMouse (const DxuiMouseEvent & ev);
    void                                FitHistoryField     (IDxuiTextRenderer & text);

    //  The legend's colors.
    ColorLegend::Palette  GetColorPalette  () const override { return m_look.GetColorPalette(); }

    //  The screen and cell of the tip over a disassembly row's operand and
    //  result, as a test passes them to the OperandTipController.
    using OperandTipCell   = ::OperandTipCell;
    using OperandTipScreen = ::OperandTipScreen;

    void  CheckOperandTip        (int view) override { m_operandTips->Check (view); }

    //  Protected so a test can slide out an auto-hidden pane, as a press on
    //  its tab does.
    DxuiDockSite *  GetDockSite () const { return m_dockSite; }

    //  Protected so a test can run the floating panes' Sync as the posted
    //  message does.
    FloatingPanes &     GetFloatingPanes () { return *m_floating; }
    DxuiMessageResult   OnAppMessage     (UINT msg, WPARAM wParam, LPARAM lParam) override;

    //  Protected so a test can make a seek or a go live asked for while the
    //  machine ran once it has stopped, as a frame does.
    void  MakePendingSeek ();

    //  Set by Create; protected so a test can build the controls without a
    //  window, as OnCreate does, over a theme and host of its own.
    //  m_look has the theme in force; m_emulatorTheme is the emulator's,
    //  which a window on its own theme returns to. m_latest has the snapshot
    //  applied last. m_paneParts is what each pane is built with.
    DebuggerPaneLook       m_look;
    LatestSnapshot         m_latest;
    const CassoTheme     * m_emulatorTheme = nullptr;
    IDebuggerWindowHost  * m_host          = nullptr;
    DebuggerPaneParts      m_paneParts     { *this, m_scaler, m_host, m_look, m_latest, m_symbolComments, *this, *this, *this, *this, *this, *this, *this, *this, *this, *this, *this, *this };

    //  Protected so a test can work each pane and group through its own
    //  class, as the window does.
    BreakpointsPane        & GetBreakpointsPane () const { return *m_breakpointsPane; }
    CodeEditCommands       & GetCodeEdits       () const { return *m_codeEdits; }
    DisassemblyGroup       & GetCodeGroup       () const { return *m_code; }
    PCodeGroup             & GetPCodeGroup      () const { return *m_pcode; }
    DisassemblyGutter      & GetCodeGutter      () const override { return *m_gutter; }
    PaneColorKeys          & GetColorKeys       () const { return *m_colorKeys; }
    ConsolePane            & GetConsolePane     () const { return *m_consolePane; }
    FindWidgetSet          & GetFindWidgets     () const override { return *m_finds; }
    HeatMapPane            & GetHeatMapPane     () const { return *m_heatMapPane; }
    HeatRangesPane         & GetHeatRangesPane  () const { return *m_heatRangesPane; }
    TracePaneController    & GetTracePane       () const { return *m_tracePane; }
    MemoryWindowGroup      & GetMemoryGroup     () const { return *m_memoryGroup; }
    ProfilerPane           & GetProfilerPane    () const { return *m_profilerPane; }
    RegistersPane          & GetRegistersPane   () const { return *m_registersPane; }
    SourceDocumentGroup    & GetSourceGroup     () const { return *m_sources; }
    StackPane              & GetStackPane       () const { return *m_stackPane; }
    TooltipCoordinator     & GetTipCoordinator  () const { return *m_tips; }
    WatchesPane            & GetWatchesPane     () const { return *m_watchesPane; }
    OperandTipController   & GetOperandTips     () override { return *m_operandTips; }

    //  The view of the step mode brought forward, at the PC.
    void                     ShowNextStatement  () override;

    //  Protected so a test can read a content menu's Go to definition row,
    //  and run it.
    void     AddGoToDefinition       (POINT clientPx, std::vector<std::pair<std::wstring, std::function<void()>>> & items);
    bool     TryGetDefinitionAt      (POINT clientPx, Word & address) const;
    bool     TryGetMacroDefinitionAt (POINT clientPx, int & fileId, int & line) const;
    void     GoToDefinition          (Word address);

private:
    static constexpr int    kPreferredWidthDip  = 1100;
    static constexpr int    kPreferredHeightDip = 840;
    static constexpr int    kMinWidthDip        = 760;
    static constexpr int    kMinHeightDip       = 520;

    //  Pane metrics (FR-026a): eight rows owed to every pane at the default
    //  size. DensePaneList has the font, row height and cell padding.
    static constexpr int    kPaneRows              = 8;
    static constexpr int    kMinContentDip         = 60;
    static constexpr int    kRegisterRows          = 6;
    static constexpr size_t kCodeGutterColumn      = DisassemblyCells::kGutterColumn;
    static constexpr size_t kCodeHeatColumn        = DisassemblyCells::kHeatColumn;
    static constexpr size_t kCodeAddressColumn     = DisassemblyCells::kAddressColumn;
    static constexpr size_t kCodeBytesColumn       = DisassemblyCells::kBytesColumn;
    static constexpr size_t kCodeLabelColumn       = DisassemblyCells::kLabelColumn;
    static constexpr size_t kCodeInstructionColumn = DisassemblyCells::kInstructionColumn;
    static constexpr size_t kCodeOperandColumn     = DisassemblyCells::kOperandColumn;
    static constexpr size_t kCodeFirstTextColumn   = kCodeAddressColumn;
    static constexpr size_t kCodeColumnCount       = DisassemblyCells::kColumnCount;

    void                                               ConfigureWidgets        ();
    void                                               LayoutWidgets           ();
    void                                               CreateStatusBar         ();
    int                                                PlaceStatusBar          (int width, int height);
    void                                               ToggleBeamMark          ();
    void                                               OpenZoomPopup           ();
    void                                               CloseZoomPopup          ();
    void                                               PaintZoomPopup          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void                                               ApplySnapshot           ();
    void                                               ApplyProcessor          ();
    void                                               UpdateLiveTrace         ();
    void                                               RunToCursor             (Word address);
    void                                               RunAction               (const DebuggerAction & action) override;
    CommandMode                                        GetMode                 () const override { return m_latest.GetMode(); }
    DebuggerKeyScheme                                  GetSavedKeyScheme       () const;
    bool                                               RouteBoxKey             (const DxuiKeyEvent & ev, bool & handled);
    void                                               UpdateTopLayer          ();
    void                                               SearchAsTyped           ();
    void                                               ConfigureDockSite       ();
    void                                               ConfigureCommandBar     ();
    std::string                                        GetMenuState            () const;
    void                                               AddUnloadSymbolsRow     (std::vector<DxuiPopupMenuItem> & file);
    std::vector<DebuggerViewSnapshot::SymbolTableRow>  GetLoadedSymbolTables   () const;
    void                                               RunCommandBarEntry      (int id) override { m_runControls.Run (id); }
    bool                                               RouteCommandBarMouse    (const DxuiMouseEvent & ev);
    bool                                               RouteMenuKey            (const DxuiKeyEvent & ev);
    void                                               ConfigureCommandBarHost ();
    void                                               SyncCommandBarFloatTip  ();
    bool                                               RouteFloatingBarMouse   (const DxuiMouseEvent & ev);

    //  The history timeline: a toolbar of history thumbnails docked and
    //  floated as the command bar is, and the click that seeks there. A
    //  history band's Go live link goes live through it while the machine
    //  runs.
    void                          ConfigureTimeline    ();
    bool                          RouteTimelineMouse   (const DxuiMouseEvent & ev);
    void                          SyncTimeline         ();
    void                          OnTimelineSeek       (const HistoryThumbnailCell & cell);
    void                          OnTimelineScrub      (uint64_t cycle, bool isFinal);
    void                          SyncTimelineScrub    ();
    void                          ApplyTimelineScrub   (const HistoryTimelineScrubStep & step);
    void                          GoLiveFromBand       ();
    void                          ConfigureMenuBar     ();
    bool                          RouteMenuBarMouse    (const DxuiMouseEvent & ev);
    bool                          RouteWindowMouse     (const DxuiMouseEvent & ev);
    void                          NotePointer          (const DxuiMouseEvent & ev);
    bool                          RoutePaneDragMouse   (const DxuiMouseEvent & ev);
    bool                          RoutePaneEditMouse   (const DxuiMouseEvent & ev);
    bool                          RouteCtrlMouse       (const DxuiMouseEvent & ev);
    bool                          RouteChromeMouse     (const DxuiMouseEvent & ev);
    bool                          RouteOverPanesMouse  (const DxuiMouseEvent & ev);
    bool                          RouteRightPressMouse (const DxuiMouseEvent & ev);
    bool                          RouteContentMouse    (const DxuiMouseEvent & ev);
    bool                          RouteMenuBarKey      (const DxuiKeyEvent & ev, bool & handled);
    bool                          RouteFocusedMenuKey  (const DxuiKeyEvent & ev);
    bool                          RouteKey             (const DxuiKeyEvent & ev);
    void                          ShowCaretTip         ();
    bool                          StepToolbarFocus     (bool forward);
    std::shared_ptr<DxuiCommand>  MakeKeyedMenuCommand (int id, const std::wstring & label);
    std::shared_ptr<DxuiCommand>  MakeEditMenuCommand  (DxuiStandardCommand command, const std::wstring & label, const std::wstring & accelerator);
    void                          ResetPaneLayout      ();
    void                          ResetOpenPanes       ();
    void                          OpenSourceFile       ();
    void                          OpenOptions          ();
    void                          LoadFileIntoMemory   () override;

    //  The window's state a debug project saves with no setting of its own:
    //  the console history, each pane's find history and options, and the
    //  widths of the columns the user sized. A project's switch brings back
    //  the rest of its settings too.
    void         RestoreWindowState   (bool isProjectSwitch);
    void         SaveColumnWidths     ();
    void         ApplyColumnWidths    ();
    void         SaveUndoHistories    ();
    void         UpdateProjects       ();
    bool         IsTimelineShimmering () const;
    void         PaintTimelineShimmer (IDxuiPainter & painter);
    bool         HasAnimationLayer    () const override { return IsTimelineShimmering(); }
    void         PaintAnimationLayer  (IDxuiPainter & painter, IDxuiTextRenderer &, const IDxuiTheme &) override { PaintTimelineShimmer (painter); }
    std::string  GetUndoHistoriesText () const;
    void         OpenSpeedMenu        (const RECT & field);
    void         OpenProcessorMenu    (const RECT & field);
    void         SaveMemoryToFile     ();

    //  A listing replaces the program in memory, after a question when there
    //  may be one there, and the BASIC program pane comes forward.
    DxuiToolbar::Entry  MakeFindEntry       (const std::wstring & pane);
    bool                RouteSourceBarMouse (DxuiToolbar * bar, const DxuiMouseEvent & ev);
    bool                IsDocumentPane      (const std::wstring & pane) const;
    bool                CanClosePane        (const std::wstring & pane) const override;
    bool                IsFixedPane         (const std::wstring & pane) const;
    void                ShowPendingPane     ();
    void                ShowDockToMenu      (const std::wstring & pane, POINT clientPx) override;
    void                PressTitleKey       (const std::wstring & pane) override { if (m_colorKeys != nullptr) { m_colorKeys->PressTitleKey (pane); } }
    void                FocusTitleKey       (const std::wstring & pane, bool focused) override { if (m_colorKeys != nullptr) { m_colorKeys->FocusTitleKey (pane, focused); } }

    //  The floating panes' host calls (IFloatingPanesHost).
    HWND                              GetFloatOwner       () const override { return GetHwnd(); }
    HINSTANCE                         GetFloatInstance    () const override { return m_hInstance; }
    DxuiDockSite                    * GetFloatDockSite    () const override { return m_dockSite; }
    const DxuiKeyMap                * GetFloatKeyMap      () const override { return &DebuggerKeySchemes::GetMap (m_keyScheme); }
    const DxuiDpiScaler             & GetFloatScaler      () const override { return m_scaler; }
    std::unique_ptr<IDxuiControl>     DetachFloatControl  (IDxuiControl * control) override { return DetachChild (control); }
    void                              AttachFloatControl  (std::unique_ptr<IDxuiControl> control) override { (void) AttachChild (std::move (control)); }
    bool                              RouteFloatedMouse   (const DxuiMouseEvent & ev) override { return OnMouse (ev); }
    bool                              RouteFloatedKey     (const DxuiKeyEvent & ev) override { return OnKey (ev); }
    bool                              RunFloatedCommand   (int commandId) override { return OnMappedCommand (commandId); }
    bool                              DropFloatedFiles    (const std::vector<std::wstring> & paths) override { return OnFilesDropped (paths); }
    void                              OnFloatFocusChanged (const std::wstring & pane, bool focused) override;
    void                              OnFloatDocked       (const std::wstring & pane, DxuiDockedWindow * window) override;
    void                              OnFloatsSynced      () override;
    void                              OnFloatTipErased    (const DxuiTooltip * tip) override { m_operandTips->ForgetColorTip (tip); }
    void                              RequestFloatSync    () override;
    void                              PumpFloatFrame      () override { RunModalLoopTick(); }
    bool                              ShowContentMenu     (const std::wstring & pane, POINT clientPx);
    void                              HoldCodeView        (int view);
    bool                              IsOverPaneContent   (const std::wstring & pane, POINT clientPx) const;
    bool                              IsCodeList          (const DxuiListView * list) const;
    std::vector<DxuiPopupMenuItem>    MakePaneMenuRows    (const PaneMenuItems & items);
    void                              ShowEditMenu        (IDxuiControl * control, POINT clientPx, std::vector<std::shared_ptr<DxuiCommand>> extra, IDxuiControl * pasteTarget = nullptr);
    bool                              RouteConsolePaste   (const DxuiKeyEvent & ev);
    bool                              TryTabToClickedPane (const DxuiKeyEvent & ev);
    static const DxuiToolbar        * FindHostingToolbar  (const IDxuiControl * control, const IDxuiControl & node);

    //  A pane's span of tab ranks: a row and a column of up to kPaneRankRow
    //  pixels each from the pane's top left.
    static constexpr int                         kPaneRankRow           = 4096;
    static constexpr int                         kPaneRankSpan          = kPaneRankRow * kPaneRankRow;
    std::vector<std::shared_ptr<DxuiCommand>>    GetConsoleMenuCommands ();
    void                                         AddListMenuItems       (DxuiListView * list, int row, int column, std::vector<std::pair<std::wstring, std::function<void()>>> & items);
    bool                                         RouteDockKey           (const DxuiKeyEvent & ev);
    void                                         ApplySavedPlacement    ();

    //  Debug projects (FR-170, FR-171): File's Save project as..., Open
    //  project... and Project settings..., and the layout, options and views
    //  read again when another project opens.
    void     SaveProjectAs        (std::optional<ProjectLevel> level = std::nullopt);
    void     OpenProject          (std::optional<ProjectLevel> level = std::nullopt);
    void     EditProjectSettings  ();
    void     ReloadProjectState   ();

    //  The rows for the levels in effect, in the status bar's menu and in a
    //  submenu of File: each level's file and items, and Keep new items for.
    std::vector<DxuiPopupMenuItem>  MakeProjectMenuRows ();
    void                            OpenProjectMenu     (const RECT & field);
    void                            ClearProjectItems   (const ProjectData::Entry & entry);
    void                            FitProjectField     (int widthPx);

    //  Floating panes (FR-040): each floats in a DxuiDockedWindow of its own,
    //  its controls moved there whole. The window's routing serves every
    //  window, filtered to the controls of the one the event came from.
    std::vector<IDxuiControl *>  GetPaneControls   (const std::wstring & pane) const override;
    std::vector<IDxuiControl *>  GetOwnControls    (const std::wstring & pane) const;
    IDxuiControl *               GetPaneContent    (const std::wstring & pane) const override;
    std::wstring                 GetPaneTitle      (const std::wstring & pane) const override;
    bool                         IsRoutable        (const IDxuiControl * control) const override;
    void                         SetFocusedControl (IDxuiControl * control);
    HWND                         GetRoutingHwnd    () const;
    void                         PlaceOpeningFocus ();
    void                         PlaceLateFocus    ();
    std::wstring                 GetSavedFocusPane () const;
    bool                         IsFocusPaneReady  (const std::wstring & pane) const;
    void                         FocusPane         (const std::wstring & pane);
    IDxuiControl *               GetMainControl    (const std::wstring & pane) const;
    bool                         IsCommandPane     (const std::wstring & pane) const;
    std::wstring                 GetCommandPane    () const;
    std::wstring                 GetStopFocusPane  () const;
    void                         SaveFocusedPane   ();
    void                         SaveLayout        () override;
    std::wstring                 ReadSavedLayout   ();
    void                         FitDefaultLayout  ();
    DebuggerLayout::Orientation  GetOrientation    () const;
    SIZE                         GetPaneMinimum    (const std::wstring & pane) const;
    void                         ShowFocusAccent   ();

    static std::vector<DxuiPaneLayout::Monitor>  GetMonitors   ();

    void                                                 ApplyUndoHistories ();
    DxuiWindow                                         * GetPaneHost        (const std::wstring & pane);
    std::wstring                                         GetBarRoutingPane  (const std::wstring & pane) const;
    DxuiHwndSource                                     * GetMenuHost        () const;
    DxuiTipService                                     & GetRoutedTips      () override;
    DxuiTooltip                                        & GetRoutedTooltip   () { return GetRoutedTips().GetTooltip(); }
    void                                                 ClipPaneControls   ();
    void                                                 NoteViewFocus      (StepUnit unit);
    void                                                 StepBy             (const std::optional<DebuggerAction> & action);
    void                                                 NoteTabFocus       (POINT pointDip);
    void                                                 NoteCodeFocus      ();
    bool                                                 IsCodeControl      (const IDxuiControl * control) const;
    int                                                  GetSourceSlotOf    (const std::wstring & pane) const;
    bool                                                 IsRestoringViews   () const override;
    void                                                 ShowCode           (std::optional<Word> address);
    const std::vector<DebuggerViewSnapshot::CodeLine>  & GetCodeLines       (int view) const override;
    void                                                 ApplyCodeView      (int view);
    void                                                 UpdateTooltip      (POINT clientPx) override;

    //  The pane under a point in the window the event being routed came
    //  from; and the zoom of a pane whose content zooms apart from the text,
    //  false for a pane with none. The keys' zoom is the focused pane's. Then
    //  every pane's text set to the window's size times the pane's.
    std::wstring GetRoutedPaneAt  (POINT clientPx) const;
    bool         ZoomPaneContent  (const std::wstring & pane, float notches, std::optional<POINT> clientPx);
    void         StepFocusedZoom  (int steps);
    void         ResetFocusedZoom ();
    void         ApplyTextSizes   ();

    //  The operand tip's window facts (IOperandTipHost): the view and row under
    //  a point, and what may lie over the tip.
    DxuiHwndSource       * GetTipPopupHost      () override { return GetRoutedTooltip().GetPopupHost(); }
    IDxuiTextRenderer    * GetTipText           () override { return GetTextRenderer(); }
    const DxuiDpiScaler  & GetTipScaler         () const override { return m_scaler; }
    const DxuiTheme      * GetTipTheme          () const override { return m_look.GetTheme(); }
    HWND                   GetTipOwner          () const override { return GetHwnd(); }
    bool                   IsTipBlocked         () const override;
    bool                   TryFindTipRow        (POINT clientPx, int & view, int & row) const override { return TryFindOperandTipRow (clientPx, view, row); }
    OperandTipParts        GetTipParts          (int view, int row) const override;
    bool                   IsTipCovered         (int view, POINT clientPx, const RECT & tipRect, const OperandTipScreen & screen) const override
                                                { return IsOperandTipCovered (view, clientPx, tipRect, screen); }
    int                    FindOperandTipView   (POINT clientPx) const;
    bool                   TryFindOperandTipRow (POINT clientPx, int & view, int & row) const;
    bool                   TryFindSourceTipRow  (POINT clientPx, int & view, int & row) const;
    bool                   IsOperandTipCovered  (int view, POINT clientPx, const RECT & tipRect, const OperandTipScreen & screen) const;
    std::wstring           GetTipPaneId         (int view) const;
    static bool            Meets                (const RECT & over, POINT clientPx, const RECT & tipRect);

    //  The tip of the control under a point (ITooltipSources): the floating
    //  window's chrome, or the control this window's hit test finds, of the
    //  window the event came from. The tips that join two parts' facts, which
    //  the window installs on the controls: a disassembly row's branch arrow
    //  and symbol, a source line's arrow and heat, and the history meter.
    bool         TryGetRoutedTip       (POINT clientPx, DxuiTip & tip) const override;
    bool         TryGetTip             (POINT clientPx, DxuiTip & tip) const override;
    bool         IsChildHitTestable    (const IDxuiControl & child) const override;
    void         ConfigureTips         ();
    bool         TryGetCodeTip         (const DxuiListView & list, POINT clientPx, DxuiTip & tip) const;
    bool         TryGetBranchTip       (POINT clientPx, DxuiTip & tip) const;
    bool         TryGetSourceSymbolTip (const SourceDocumentPane & document, POINT clientPx, DxuiTip & tip);
    bool         TryGetVariableTip     (const SourceDocumentPane & document, POINT clientPx, DxuiTip & tip) const;
    bool         TryGetGraphicTip      (POINT clientPx, DxuiTip & tip) const;

    //  The anchor of a tip that follows the pointer: the pointer's own pixel.
    static RECT          GetPointerAnchor (POINT clientPx) { return RECT { clientPx.x, clientPx.y, clientPx.x + 1, clientPx.y + 1 }; }

    //  Whether the theme in force is dark, for the command bar's icons.
    bool  IsDarkTheme () const override { return m_look.IsDark(); }

    //  The pointer's press, release or wheel over a find widget's plate.
    void                     RouteFindPlateMouse (const DxuiMouseEvent & ev);

    std::vector<DxuiListView *>  GetLists          () const override;
    std::vector<DxuiListView *>  GetTextLists      () const;

    void                           RefreshCursor         ();
    bool                           GoToAddressInPane     ();
    std::vector<IDxuiControl *>    GetPressTargets       () const override;
    DxuiTextInput                * GetFocusedBox         () const;
    const DxuiTextInput          * GetBlinkingBox        () const;
    DxuiTextInput                * GetTextBoxAt          (POINT clientPx) const;
    void                           ShowTextBoxMenu       (DxuiTextInput & box, POINT clientPx);

    DxuiDpiScaler                           m_scaler;
    SymbolComments                          m_symbolComments;
    int                                     m_widthDip           = 0;
    int                                     m_heightDip          = 0;
    bool                                    m_isLayoutDefault    = false;   // no saved layout, so the default follows where the window opens
    DxuiFocusManager                        m_focusMgr;
    DebuggerKeyScheme                       m_keyScheme          = DebuggerKeySchemes::kDefault;
    std::string                             m_themeName;
    std::optional<std::string>              m_themeBeforePreview;
    CassoTheme                              m_ownTheme;

    //  While a theme is previewed, the menus open when it began are drawn in
    //  a copy of the typography they opened with, so their text fits the rows
    //  measured in it, and whether that copy is in use.
    DxuiTextRenderer::Typography            m_menuTypography;
    bool                                    m_isMenuFontPinned   = false;
    DxuiLightTheme                          m_lightTheme;
    DxuiDarkTheme                           m_darkTheme;

    //  Set by a test, so choosing a system theme reads nothing from Windows.
    std::optional<DxuiWindowsThemeColors::SystemColors>  m_systemColorsForTest;

    bool                                    m_swallowSpace       = false;
    bool                                    m_swallowChordChar   = false;


    std::map<std::wstring, std::vector<int>>  m_columnWidths;
    UINT                                      m_columnWidthsDpi = 0;     // the DPI m_columnWidths were last applied at
    uint64_t                                  m_undoSavedMs = 0;

    //  Set when a restore replaced the undo histories, so the machine change
    //  that follows clears none of them.
    bool                                      m_isHistoryRestored = false;

    RECT                                    m_openedRect         = {};
    bool                                    m_placed             = false;
    std::string                             m_menuState;
    uint32_t                                m_goToSerial         = 0;

    POINT                                   m_lastPressPx        = {};

    //  The optional views open at the last save, and whether the ones saved
    //  before have been reopened yet. Reopening is asynchronous, so saving
    //  waits until a snapshot shows them -- or a few pass without -- rather
    //  than write back the empty set the window started with.

    //  The caption's parts, and the project's levels they are from.
    std::wstring                          m_titlePrefix;
    std::wstring                          m_projectLabel;
    ProjectData                           m_projects;
    bool                                  m_isProjectMenuStale  = false;
    bool                                  m_isProcessorInTitles = false;
    OpenViewsKeeper                       m_openViews;
    TextZoomLevels                        m_textZooms;
    DxuiTooltip                           m_tooltip;
    DxuiTipService                        m_tipService          { m_tooltip };
    bool                                  m_isCaretTipUp        = false;

    //  A disassembly row's operand and result that the pane cuts off, shown
    //  whole over their cell.
    std::unique_ptr<OperandTipController>   m_operandTips;

    //  The tip at the pointer.
    std::unique_ptr<TooltipCoordinator>     m_tips;

    //  The disassembly views' breakpoint column and the PC's arrow in it.
    std::unique_ptr<DisassemblyGutter>      m_gutter;

    //  The disassembly views and what they share.
    std::unique_ptr<DisassemblyGroup>       m_code;

    //  The P-code views and what they share.
    std::unique_ptr<PCodeGroup>             m_pcode;

    //  The searchable panes' find widgets.
    std::unique_ptr<FindWidgetSet>          m_finds;

    //  The console, on the pane list.
    ConsolePane                           * m_consolePane = nullptr;

    //  The infobar under the menu bar for a cc65 debug file with C symbols.
    std::unique_ptr<Cc65NoticeInfobar>      m_cc65Notice;
    std::unique_ptr<PascalNoticeInfobar>    m_pascalNotice;
    std::unique_ptr<TraceSavedInfobar>      m_traceSaved;
    void                                    ApplyCc65Notice      ();
    void                                    ApplyPascalNotice    ();
    void                                    OnInfobarChanged     ();

    //  The window's parts the find widgets reach (IFindWidgetHost).
    IDxuiFindTarget      * GetFindView      (const std::wstring & pane) const override;
    DebuggerPaneFrame    * GetFindFrame     (const std::wstring & pane) const override;
    DxuiWindow           * GetFindWindow    (const std::wstring & pane) override { return GetPaneHost (pane); }
    DxuiWindow           & GetMainWindow    () override { return *this; }
    void                   ReleaseFocusOf   (IDxuiControl * control) override;
    void                   KeepDockLast     () override;
    void                   KeepOverlaysLast () override;
    void                   FocusInPane      (const std::wstring & pane, IDxuiControl * control) override;
    IDxuiControl         * GetFindFocus     () const override { return GetFocused(); }
    std::wstring           GetFocusPane     () const override { return GetPaneOfFocus(); }
    IDxuiControl         * GetCommandLine   () const override { return m_consolePane->GetCommandLine().GetBox(); }
    void                   BringPaneForward (const std::wstring & pane) override;
    void                   UpdateFindLayer  () override { UpdateTopLayer(); }

    //  The status bar along the bottom, and the zoom popup its zoom field
    //  opens above it, drawn on the top layer.
    static constexpr int                  kStatusZoomDip        = 64;
    static constexpr int                  kStatusProjectMinDip  = 120;
    static constexpr int                  kStatusProjectMaxDip  = 420;
    static constexpr int                  kStatusCursorDip      = 96;
    static constexpr int                  kStatusSpeedDip       = 90;
    static constexpr int                  kStatusStepDip        = 150;
    static constexpr int                  kStatusHistoryDip     = 480;
    static constexpr int                  kStatusBeamDip        = 220;
    static constexpr int                  kStatusProcessorDip   = 64;
    DxuiStatusBar                       * m_statusBar           = nullptr;
    HeatMapZoomWidget                     m_windowZoom;
    bool                                  m_isSpeedPressed      = false;
    bool                                  m_isProcessorPressed  = false;
    bool                                  m_isProjectPressed    = false;
    bool                                  m_isHistoryPressed    = false;
    std::optional<bool>                   m_liveTraceRequest;           // the live trace state requested of the session, until a snapshot has it

    bool                                  m_isHistoryFitted     = false;

    //  The reply to an action run from the window: the serial of the last one
    //  seen, none until the first snapshot, whose reply is older than the
    //  window; the infobar over the pane it came from, laid over that pane's
    //  top until it times out; and a reply waiting for its message box.
    //  m_isAfterDialog is set once a modal dialog closes, until the next
    //  input event, so an action the dialog ran is known as the dialog's.
    std::optional<uint32_t>               m_actionReplySerial;
    std::optional<uint32_t>               m_savedFileSerial;
    DxuiTimedInfoBar                    * m_replyBanner         = nullptr;
    std::wstring                          m_replyBannerPane;
    std::optional<std::wstring>           m_pendingReplyBox;
    bool                                  m_isPendingReplyError = false;
    bool                                  m_isReplyBoxUp        = false;
    bool                                  m_isAfterDialog       = false;

    //  Ctrl went down or up, so the pointer's cursor is set again on the next
    //  frame too, after whatever the key did has been drawn.
    bool                                  m_isCursorRefreshDue  = false;

    void  ShowActionReply     (const DebuggerViewSnapshot & snapshot);
    void  PlaceReplyBanner    (int64_t nowMs);
    void  ShowPendingReplyBox ();

    static std::vector<std::wstring>  GetReplyLines (const std::vector<std::string> & lines);


    DxuiToolbar                                * m_commandBar             = nullptr;
    DxuiMenuBar                                * m_menuBar                = nullptr;
    std::vector<DxuiMenuBarItem>                 m_menuBarItems;
    CommandBarController                         m_runControls            { static_cast<ICommandBarHost &> (*this) };
    PaneContentMouse                             m_contentMouse           { static_cast<IPaneContentMouseHost &> (*this) };
    std::vector<std::shared_ptr<DxuiCommand>>    m_menuCommands;
    int                                          m_heldCodeView           = -1;   // the code view whose menu is open
    DxuiDockSite                               * m_dockSite               = nullptr;
    HINSTANCE                                    m_hInstance              = nullptr;
    std::unique_ptr<FloatingPanes>               m_floating;
    bool                                         m_isFloatSyncPosted      = false;   // a s_kFrameMessage is waiting in the queue
    FocusAccentOwner                             m_accentOwner;
    bool                                         m_isOpeningFocusDue      = true;
    OpeningFocusDeferral                         m_openingFocus;
    std::wstring                                 m_savedFocusPane;   // the pane last saved as having the focus
    StopFocus                                    m_stopFocus;
    uint32_t                                     m_shownPaneSerial        = 0;
    bool                                         m_isHeatMapRecording     = false;
    bool                                         m_isHeatColumnsRecording = false;
    std::optional<bool>                          m_isTraceShownSent;
    const DxuiTextInput                        * m_paintedCaret           = nullptr;   // the box whose caret the last paint drew
    bool                                         m_isPaintedCaretOn       = false;

    //  The BASIC program pane and the tool panes, each closed until the user
    //  first opens it, that were opened.
    std::set<std::wstring>                 m_basicOpened;

    //  The panes on the pane interface, in the order the window creates and
    //  calls them, and the profiler among them, whose bar's commands a test
    //  reads.
    std::vector<std::unique_ptr<IDebuggerPane>>    m_panes;

    //  Each pane's place in m_panes by its id, as FindPane last found it.
    mutable std::unordered_map<std::wstring, size_t>  m_paneIndexes;

    ProfilerPane                                 * m_profilerPane    = nullptr;
    HeatMapPane                                  * m_heatMapPane     = nullptr;
    HeatRangesPane                               * m_heatRangesPane  = nullptr;
    MemoryWindowGroup                            * m_memoryGroup     = nullptr;
    RegistersPane                                * m_registersPane   = nullptr;
    StackPane                                    * m_stackPane       = nullptr;
    WatchesPane                                  * m_watchesPane     = nullptr;
    BreakpointsPane                              * m_breakpointsPane = nullptr;
    TracePaneController                          * m_tracePane       = nullptr;
    BasicProgramController                       * m_basicProgram    = nullptr;

    void                 CreatePanes            ();
    IDebuggerPane      * FindPane               (const std::wstring & pane) const;

    //  The window's calls the panes make (PaneHostInterfaces.h).
    void                  GoToCode                (std::optional<Word> address) override { ShowCode (address); }
    void                  GoToCode                (Word address, DebugProcessor processor) override;
    void                  GoToCodeInBank          (const DebugAddress & at, DebugProcessor processor) override;
    bool                  IsPaneOpen              (const std::wstring & pane) const override { return IsPaneShown (pane); }
    IDxuiControl        * GetFocusedControl       () const override { return GetFocused(); }
    void                  FocusDefault            () override { m_focusMgr.SetFocused (m_consolePane->GetCommandLine().GetBox()); }
    void                  HideTooltip             () override { GetRoutedTooltip().HideImmediate(); }
    void                  AddSkipItem             (const std::string & name, Word address, PaneMenuItems & items) override;
    void                  ShowSkipNotice          (const std::string & routine);
    void                  GoToHistory             (uint64_t cycle) override { OnTimelineSeek (HistoryThumbnailCell { 0, cycle, 0, false }); }
    void                  GoLive                  () override { GoLiveFromBand(); }
    POINT                 GetLastPressPx          () const override { return m_lastPressPx; }
    void                  ActivatePaneTab         (const std::wstring & pane) override;
    bool                  IsSameTabGroup          (const std::wstring & a, const std::wstring & b) const override;
    void                  RelayoutDock            () override;
    void                  RelayoutWindow          () override { LayoutWidgets(); }
    void                  SyncHeatRecording       () override { SyncHeatMapRecording(); }
    void                  MoveSharedControls      (const std::vector<IDxuiControl *> & controls, DxuiWindow * from, DxuiWindow * to) override;
    void                  OpenPane                (const std::wstring & pane, bool isFocused) override { ShowPane (pane, isFocused); }
    void                  OpenPaneBehind          (const std::wstring & pane) override;
    void                  ShowMemoryAddress       (Word address) override;
    IHostDialogs        * GetHostDialogs          () override { return (m_host != nullptr) ? &m_host->GetHostDialogs() : nullptr; }
    void                  UpdatePaneTooltip       (const std::wstring & pane, POINT clientPx) override;
    bool                  IsPaneTooltipVisible    (const std::wstring & pane) const override;
    void                  OpenFiles               (const std::vector<std::wstring> & paths) override { (void) OnFilesDropped (paths); }
    const DxuiTheme     * GetTheme                () const override { return m_look.GetTheme(); }
    void                  RepaintLater            () override { RequestPaint(); }
    HWND                  GetOwnerHwnd            () const override { return GetRoutingHwnd(); }
    DxuiWindow          * GetPaneWindow           (const std::wstring & pane) override { return GetPaneHost (pane); }
    bool                  IsBarRouted             (const std::wstring & pane) const override { return m_floating->GetRoutingPane() == GetBarRoutingPane (pane); }
    void                  Repaint                 () override;
    void                  OpenSource              (int fileId, int line) override;
    void                  ShowPCode               (const PascalPosition & position) override;
    void                  SetPaneTitle            (const std::wstring & pane, const std::wstring & title) override;
    void                  SetPaneTabMark          (const std::wstring & pane, const DxuiTabGroup::LeadingMark & mark, const std::wstring & tip) override;
    void                  UpdateWindowMenus       () override { SetWindowMenus(); }
    void                  ShowListAbove           (const PaneMenuItems & items, const RECT & anchorPx, const DxuiContextMenu::ListLook & look) override;
    void                  MarkPaneTab             (const std::wstring & pane) override;
    DxuiToolbar::Entry    GetFindEntry            (const std::wstring & pane) override { return MakeFindEntry (pane); }
    void                  SaveOpenViews           () override { KeepOpenViews(); }
    const CodeOnScreen  & GetCodeOnScreen         () const override { return m_codeOnScreen; }
    bool                  IsCodeHeatOn            () const override;
    bool                  IsSourceHeatOn          () const override;
    bool                  IsSourceLineNumbersOn   () const override;
    void                  ToggleSourceHeat        () override;
    void                  ToggleSourceLineNumbers () override;
    bool                  RunKeyAction            (DebuggerKeySchemes::Action action) override { return OnMappedCommand ((int) action); }

    Word                         GetCursorAddress       (DebugProcessor * outProcessor = nullptr) const;
    void                         ToggleBookmarkAtCursor ();
    std::optional<DebugAddress>  GetPascalCursor        ();
    void                         GoToBookmark           (bool isBackward);

    void                 ShowBasicLine          (Word line) override;
    void                 ShowProfile            (uint64_t first, uint64_t last) override;

    bool                         ShowColumnMenu      (DxuiListView * list, POINT clientPx);
    bool                         HasOwnColumnWidths  (const DxuiListView * list) const;
    std::wstring                 GetColumnWidthsKey  (const DxuiListView * list) const;
    bool                         IsTextBox           (const IDxuiControl * control) const;
    void                         NoteListReleased    (DxuiListView * list, POINT clientPx) override;
    std::vector<IDxuiControl *>  GetHoverBoxes       () const override;
    void                         NoteCodeListPressed (DxuiListView * list) override;
    bool                         ScrollCodeViewAt    (const DxuiMouseEvent & ev) override;
    std::vector<IDxuiControl *>  GetLastChildren     () const;
    void                         ApplyLogDeltas      ();

    //  The panes' info buttons and the color key they open, and the window's
    //  calls for them (IColorKeysHost).
    std::unique_ptr<PaneColorKeys>  m_colorKeys;

    ColorKeyButton       * CreateColorKeyButton (const std::wstring & pane, ColorLegend::Pane legend) override { return CreateChild<ColorKeyButton> (pane, legend); }
    DxuiDockSite         * FindDockSiteOf       (const std::wstring & pane) const override { return m_floating->Contains (pane) ? m_floating->FindSite (pane) : m_dockSite; }
    void                   HideRoutedTip        () override { GetRoutedTooltip().HideImmediate(); }
    RECT                   GetBarStrip          (const std::wstring & pane, const RECT & slot) override { return m_colorKeys->GetBarStrip (pane, slot); }
    const DxuiDpiScaler  & GetPaneScaler        () const override { return m_scaler; }

    std::string                             m_machine;
    std::wstring                            m_slidPane;
    std::wstring                            m_clickedPane;   // the pane the last press focused, for the next Tab
    const IDxuiControl                    * m_lastCode       = nullptr;   // the source, disassembly or BASIC view last focused
    std::unique_ptr<SourceDocumentGroup>    m_sources;
    MemoryFileDialog::Fields                m_loadFileFields;
    MemoryFileDialog::Fields                m_saveFileFields;
    bool                                    m_showSourceCode = true;
    CodeOnScreen                            m_codeOnScreen;

    //  The fixed panes closed from their close buttons, which the View menu
    //  shows again where the layout still keeps them, and a pane the View
    //  menu opened that comes forward once the next snapshot shows it.
    std::set<std::wstring>                                                           m_closedPanes;
    std::wstring                                                                     m_pendingShowPane;
    bool                                                                             m_isPendingShowFocused = true;

    //  The disassembly views' menu entries that change a line.
    std::unique_ptr<CodeEditCommands>                                                m_codeEdits;

    //  A long reverse continue's progress, open while its search runs.
    std::unique_ptr<ReplayProgressDialog>                                            m_replayDialog;

    //  The command bar and the history timeline, laid out together in bands
    //  along the window's edges. Declared ahead of their hosts, which leave
    //  it as they go.
    DxuiToolbarDockGroup                                                             m_toolbarDocks;

    //  The command bar's place, docked or floating, and the drags that move
    //  it. Events from its floating window route under kBarFloatKey, which
    //  no pane has, with that window's own tooltip, which shows only over it.
    DxuiToolbarHost                                                                  m_barHost;
    static constexpr wchar_t                                                         kBarFloatKey[] = L"~commandBar";

    //  The File menu's rows that walkthrough cards are about.
    static constexpr LPCWSTR                                                         s_kpszOpenSymbolsLabel = L"Open symbol or debug file...";
    static constexpr LPCWSTR                                                         s_kpszSaveProjectLabel = L"Save project as...";

    //  The history timeline, its entries the Live or Replay state and the strip
    //  of thumbnails, its own dock, a seek asked for while the machine ran,
    //  made once it stops, and the drag of its playhead line.
    DxuiToolbar                          * m_timelineBar           = nullptr;
    HistoryTimelineControl                 m_timeline;
    DxuiToolbarHost                        m_timelineHost;
    std::shared_ptr<DxuiCommand>           m_timelineCommand;
    std::optional<HistoryThumbnailCell>    m_pendingSeek;
    HistoryTimelineScrub                   m_timelineScrub;

    //  The walkthroughs (FR-429 to FR-438), drawn over everything and given
    //  every event first while one is open; whether the first snapshot has
    //  come, which opens the general one; and the panes that were in front
    //  of their tab groups before a step brought another to the front.
    RECT                                   GetWalkthroughAreaRect  (DebuggerArea area) override;
    RECT                                   GetHeatMapPartRect      (DebuggerArea area);
    RECT                                   GetProfilerPartRect     (DebuggerArea area);
    RECT                                   GetCommandPartRect      (DebuggerArea area);
    RECT                                   GetSourcePartRect       (DebuggerArea area);
    RECT                                   GetCodeTipsRect         ();
    RECT                                   GetCodeArrowsRect       ();
    bool                                   IsPaneGroupRect         (const std::wstring & pane, const RECT & rect);
    RECT                                   GetHeatMapByteRect      ();
    RECT                                   GetMenuAreaRect         (DebuggerArea area);
    int                                    GetMenuIndexOf          (DebuggerArea area) const;
    static const wchar_t                 * GetSubmenuOf            (DebuggerArea area);
    static const wchar_t                 * GetMenuRowOf            (DebuggerArea area);
    bool                                   NeedsWalkthroughSample  (DebuggerSample sample) override;
    bool                                   HasWalkthroughBanks     () override { return m_machineSnapshot != nullptr && m_machineSnapshot->hasBankedMemory; }
    void                                   SetWalkthroughSample    (DebuggerSample sample) override;
    void                                   SaveWalkthroughFronts   ();
    void                                   MakeWalkthroughRoom     ();
    void                                   RestoreWalkthroughFloat ();
    std::wstring                           GetWalkthroughPane      (DebuggerArea area) const;
    void                                   BringWalkthroughArea    (DebuggerArea area) override;
    void                                   RestoreWalkthroughTabs  () override;
    void                                   RunWalkthroughDemo      (DebuggerDemo demo) override;
    void                                   RunRangeSetDemo         ();
    void                                   ShowByteMenuDemo        ();
    void                                   RunPaneDemo             (DebuggerDemo demo);
    void                                   EndWalkthroughDemo      () override;
    void                                   EndZoomDemo             ();
    void                                   EndRangeSetDemo         ();
    void                                   EndByteMenuDemo         ();
    void                                   EndPaneDemos            ();
    bool                                   TickWalkthroughDemo     (int64_t now);
    bool                                   CanOpenWalkthrough      () override;
    void                                   RepaintWalkthrough      () override { Invalidate(); }
    std::shared_ptr<const DxuiIconImage>   GetWalkthroughIcon      () override;
    void                                   NoteWalkthroughSnapshot ();
    void                                   NoteWalkthroughPane     (const std::wstring & pane);
    void                                   RequestWalkthrough      (DebuggerTopic topic);

    std::unique_ptr<DebuggerWalkthroughs>  m_walkthroughs;
    bool                                   m_hasWalkthroughSnapshot = false;
    std::vector<std::wstring>              m_walkthroughFronts;

    //  The panes closed before a walkthrough, to close again after it, and
    //  the ones of them never opened, which can open by themselves later; the
    //  sample drawn in its panes, and the machine's snapshot under it; and
    //  the source documents open before it.
    std::vector<std::wstring>                    m_walkthroughClosed;
    std::vector<std::wstring>                    m_walkthroughUnopened;
    WalkthroughSamples                           m_samples;
    DebuggerSample                               m_sample = DebuggerSample::None;
    std::shared_ptr<const DebuggerViewSnapshot>  m_machineSnapshot;
    std::string                                  m_sampleSourcesWas;

    //  A floating pane moved to make room for its card, and where its window
    //  was on the screen.
    std::optional<std::pair<std::wstring, RECT>>  m_walkthroughMoved;

    //  The zoom demonstration: the address it zooms in on, chosen when it
    //  first runs, and the animation from one cell size to another, its start
    //  taken on the first frame after it is asked for.
    std::optional<Word>                    m_demoAddress;
    int                                    m_demoFromPx      = 0;
    int                                    m_demoToPx        = 0;
    int64_t                                m_demoStartMs     = -1;
    bool                                   m_isDemoRunning   = false;

    //  The byte demonstration: whether it waits for the zoom to finish, and
    //  whether its tip and its menu are up.
    bool                                   m_isByteMenuPending = false;
    bool                                   m_isByteMenuShown   = false;
    int64_t                                m_byteMenuDueMs     = -1;

    //  The set of ranges on the map before the ranges demonstration put
    //  another on it, to put back when the demonstration ends, and whether it
    //  opened the range set list.
    std::optional<std::string>             m_demoRangeSetWas;
    bool                                   m_isDemoRangeListOpen = false;

    //  The area of the step on screen, whose menu the menu demonstration
    //  opens; whether a demonstration opened the menu bar's menu or the
    //  profiler, to close again; and the profiler's view before the flame
    //  graph demonstration.
    DebuggerArea                           m_walkthroughArea      = DebuggerArea::None;
    bool                                   m_isApplyingLogs       = false;   // each pane's Repaint waits for the frame's one paint
    bool                                   m_isLogPaintDue        = false;
    bool                                   m_isDemoMenuOpen       = false;
    bool                                   m_isDemoProfilerOpen   = false;
    std::optional<ProfileRows::View>       m_demoProfilerViewWas;
};
