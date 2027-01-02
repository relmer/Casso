#include "Pch.h"

#include "Ui/Debugger/Panes/TracePaneController.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/SessionActions.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/BreakpointDefinitionCheck.h"
#include "Ui/Debugger/DebuggerCommandLines.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/KeyHintLine.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/TraceFindView.h"
#include "Ui/Debugger/Panes/TracePane.h"
#include "Ui/Debugger/ToolbarLabelEntry.h"
#include "Ui/Debugger/TraceSaveDialog.h"
#include "Debugger/AccessHeatMap.h"
#include "Debugger/Source/SourcePathList.h"
#include "Debugger/Channel/Win32HostPathResolver.h"



//  How far the trace marks' row color is from the background toward the accent.
static constexpr float  s_kMarkRowMix = 0.3f;

//  The saved setting with the trace's columns.
static constexpr const char *  s_kColumnsState   = "traceColumns";
static constexpr const char *  s_kProcessorState = "traceProcessor";





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::TracePaneController
//
////////////////////////////////////////////////////////////////////////////////

TracePaneController::TracePaneController (const DebuggerPaneParts & parts) :
    m_windowHost (parts.windowHost),
    m_paneWindow (parts.window),
    m_paneDialogs (parts.dialogs),
    m_paneLayout (parts.layout),
    m_paneRouting (parts.routing),
    m_paneFocus (parts.focus),
    m_paneCommands (parts.commands),
    m_latest (parts.latest),
    m_look (parts.look),
    m_modeBar (parts, DebuggerLayout::kTrace, L"Trace commands", L"Choose the command mode, which sets the trace's columns")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::~TracePaneController
//
////////////////////////////////////////////////////////////////////////////////

TracePaneController::~TracePaneController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & TracePaneController::GetId() const
{
    static const std::wstring  s_kId = DebuggerLayout::kTrace;



    return s_kId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::CreateControls
//
//  The rows' model sends the top row the list scrolled to, for the machine
//  to read the entries around it.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::CreateControls()
{
    DxuiPanel  & parent = m_paneWindow;



    m_list = parent.CreateChild<DxuiListView>();
    m_hint = parent.CreateChild<KeyHintLine>();
    m_modeBar.Create();

    m_model = std::make_unique<TracePane> (m_list, [this] (std::optional<uint64_t> first)
    {
        IDebuggerWindowHost  * host = m_windowHost;

        if (host != nullptr)
        {
            host->SetDebuggerTraceTop (first);
        }
    });

    //  Next and Previous search all of history on the machine's thread.
    m_findView = std::make_unique<TraceFindView> (*m_list,
        [this] (const TraceFindRequest & request)
        {
            IDebuggerWindowHost  * host = m_windowHost;

            if (host != nullptr)
            {
                host->StartDebuggerTraceFind (request);
            }
        },
        [this]
        {
            IDebuggerWindowHost  * host = m_windowHost;

            if (host != nullptr)
            {
                host->CancelDebuggerTraceFind();
            }
        });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::GetFindView
//
////////////////////////////////////////////////////////////////////////////////

IDxuiFindTarget * TracePaneController::GetFindView() const
{
    return m_findView.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::GetColumnSet
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TracePaneController::GetColumnSet() const
{
    return (m_model != nullptr && m_model->GetLayout() == TraceLayout::GSSquared) ? L"gssquared" : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::Configure()
{
    m_model->Configure();
    m_modeBar.Configure();
    m_hint->SetPairs  (TracePane::GetKeyPairs());
    m_hint->SetOnPick ([this] (int id) { (void) RunTraceAction (id); });

    //  A heading dragged to another place. The Bank column's place is fixed.
    m_list->SetOnColumnsReordered ([this] (const std::vector<size_t> & order)
    {
        TraceColumns         columns = m_model->GetTraceColumns();
        std::vector<size_t>  chosen  = order;



        std::erase (chosen, TraceRowText::kCassoBankColumn);

        if (m_model->GetLayout() == TraceLayout::Casso && columns.SetOrder (chosen))
        {
            SaveColumns (columns);
        }
    });

    m_showLabel      = std::make_unique<ToolbarLabelEntry> (L"Show:");
    m_showList       = std::make_shared<DxuiCommand>();
    m_showList->id   = kProcessorEntry;
    m_showList->tip  = L"Choose which processor's instructions to list";

    LoadColumns();
    LoadProcessor();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::LoadColumns
//
//  The default columns when none were saved. The ones for a machine
//  with a Z80 aren't in the pane on any other.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::LoadColumns()
{
    IDebuggerWindowHost  * host    = m_windowHost;
    TraceColumns           columns = TraceColumns::GetDefault (true);



    if (host != nullptr)
    {
        (void) TraceColumns::TryParseSaved (host->GetDebuggerWindowState (s_kColumnsState), columns);
    }

    m_model->SetTraceColumns (columns);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::SaveColumns
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::SaveColumns (const TraceColumns & columns)
{
    IDebuggerWindowHost  * host = m_windowHost;



    m_model->SetTraceColumns (columns);

    if (host != nullptr)
    {
        host->SetDebuggerWindowState (s_kColumnsState, m_model->GetSavedColumns().FormatAll());
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::ChooseColumns
//
//  GSSquared's columns are fixed.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::ChooseColumns()
{
    std::optional<TraceColumns>  chosen;



    if (m_model->GetLayout() == TraceLayout::GSSquared)
    {
        return;
    }

    chosen = m_paneDialogs.RunTraceColumnsDialog (m_model->GetTraceColumns(), m_model->HasZ80());

    if (chosen.has_value())
    {
        SaveColumns (*chosen);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::OnProjectSwitched
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::OnProjectSwitched()
{
    LoadColumns();
    LoadProcessor();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::ConfigureLists
//
//  The trace's rows come from a provider, which a precise fit never
//  measures, so its columns are fitted to the text of the rows drawn.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::ConfigureLists()
{
    m_list->SetPreciseAutoFit (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::AddToDock
//
//  The mode bar over the keys over the rows. The keys' text starts where
//  the pane's title does.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (L"Trace");
    m_frame->AddPart (m_modeBar.GetSlot().GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_hint, [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (kHintDip); });
    m_frame->AddPart (m_list);
    m_frame->SetPartTextAligned (m_hint);

    dock.AddPane (DebuggerLayout::kTrace, L"Trace", m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * TracePaneController::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> TracePaneController::GetControls() const
{
    return { m_modeBar.GetSlot().GetSlot(), m_modeBar.GetSlot().GetBar(), m_hint, m_list };
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::Apply
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::Apply (const DebuggerViewSnapshot & snapshot)
{
    TraceLayout  layout          = (snapshot.mode == CommandMode::GSSquared) ? TraceLayout::GSSquared : TraceLayout::Casso;
    bool         isTraceChanged  = false;
    bool         isSaveChanged   = false;
    bool         isChooseChanged = false;



    m_model->SetColors  (m_look.GetTextColors());
    m_model->SetPcStyle (m_look.GetPcIcon (nullptr), m_look.GetTextColors().pcRow);

    if (m_look.GetTheme() != nullptr)
    {
        m_model->SetMarkRowArgb (DxuiColor::Mix (m_look.GetTheme()->Background() | 0xFF000000u, m_look.GetTheme()->Accent() | 0xFF000000u, s_kMarkRowMix), m_look.GetTheme()->Accent() | 0xFF000000u);
        m_model->SetStopIcon    (m_look.GetBreakpointIcon (true));
    }

    //  The GSSquared command mode selects GSSquared's columns.
    m_model->SetLayout   (layout);
    m_model->SetHasBanks (snapshot.hasBanks);
    m_model->SetHasZ80   (snapshot.hasZ80);
    m_model->Apply       (snapshot.trace);

    //  The PC's row has the dot of an enabled breakpoint at the PC, however
    //  the machine got there, a reverse run included.
    m_model->SetAtBreakpoint (!snapshot.trace.next.empty() &&
                              std::ranges::any_of (snapshot.breakpoints, [&] (const DebuggerViewSnapshot::BreakpointLine & bp)
                              {
                                  return bp.enabled && DebuggerCommandLines::IsCodeBreakpointAt (bp, snapshot.trace.next.front().pc, snapshot.trace.next.front().processor);
                              }));

    SetHasZ80 (snapshot.hasZ80);

    //  The choice saved, or the one a machine with no Z80 has.
    if (snapshot.trace.skip.processor == GetProcessor())
    {
        m_isProcessorSent = false;
    }
    else if (!m_isProcessorSent)
    {
        SetSkip (snapshot.trace.skip);
    }

    if (m_isSkipping != snapshot.trace.skip.HasRoutines())
    {
        m_isSkipping = !m_isSkipping;
        m_hint->SetPairs (TracePane::GetKeyPairs (m_isSkipping));
        m_paneLayout.Repaint();
    }

    //  The trace is rebuilt from history while history recording is on,
    //  and saved only at a stop.
    isTraceChanged = m_hint->SetPairEnabled ((int) TracePane::KeyAction::ToggleTrace, !snapshot.history.isRecording);
    isSaveChanged  = m_hint->SetPairEnabled ((int) TracePane::KeyAction::Save,        snapshot.isPaused);

    //  GSSquared's columns are fixed.
    isChooseChanged = m_hint->SetPairEnabled ((int) TracePane::KeyAction::ChooseColumns, layout == TraceLayout::Casso);

    if (isTraceChanged || isSaveChanged || isChooseChanged)
    {
        m_paneLayout.Repaint();
    }

    if (m_findView != nullptr)
    {
        m_findView->SetLayout (layout);
        m_findView->Apply     (snapshot.traceFind);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::Tick
//
//  Requests the entries around the row the list scrolled to from the
//  machine.
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::Tick (int64_t nowMs)
{
    (void) nowMs;

    m_model->FollowScroll();
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::RouteContentMouse
//
//  The key hints light under the pointer; each is a button, and a press on
//  one moves the focus to the rows.
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::RouteContentMouse (const DxuiMouseEvent & ev)
{
    if (!m_paneRouting.IsRoutable (m_hint))
    {
        return false;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        if (m_hint->OnMouse (ev))
        {
            m_paneLayout.Repaint();
        }

        return false;

    case DxuiMouseEventKind::Down:
        if (ev.button == DxuiMouseButton::Left && m_hint->IsVisible() && m_hint->OnMouse (ev))
        {
            m_paneFocus.FocusControl (m_list);
            m_paneLayout.Repaint();
            return true;
        }

        return false;

    case DxuiMouseEventKind::Up:
        if (m_hint->OnMouse (ev))
        {
            m_paneLayout.Repaint();
            return true;
        }

        return false;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::RouteEditKey
//
//  The pane's own keys while its rows have the focus. Each step and Run goes
//  the way its key-scheme key does.
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    if (ev.kind != DxuiKeyEventKind::Down || focused != m_list)
    {
        return false;
    }

    return RunTraceAction ((int) TracePane::GetKeyAction (ev.vk, ev.ctrl, ev.alt, ev.shift));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::RunTraceAction
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::RunTraceAction (int action)
{
    using Action = DebuggerKeySchemes::Action;



    switch ((TracePane::KeyAction) action)
    {
    case TracePane::KeyAction::StepInto:    return m_paneCommands.RunKeyAction (Action::StepInto);
    case TracePane::KeyAction::StepOver:    return m_paneCommands.RunKeyAction (Action::StepOver);
    case TracePane::KeyAction::StepOut:     return m_paneCommands.RunKeyAction (Action::StepOut);
    case TracePane::KeyAction::Run:         return m_paneCommands.RunKeyAction (Action::Run);
    case TracePane::KeyAction::ToggleTrace: m_paneCommands.RunCommandBarEntry (DebuggerCommands::kTrace); return true;
    case TracePane::KeyAction::ToggleBytes: m_model->ToggleBytes(); SaveColumns (m_model->GetTraceColumns()); return true;
    case TracePane::KeyAction::ChooseColumns: ChooseColumns(); return true;
    case TracePane::KeyAction::ToggleSkip:    ToggleSkip();    return true;
    case TracePane::KeyAction::Save:        Save();                                               return true;
    default:                                                                                      return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::IsSaveEnabled
//
//  The trace is saved only at a stop.
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::IsSaveEnabled() const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    return snapshot != nullptr && snapshot->isPaused;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::Save
//
//  Backing out of the picker or the dialog saves nothing.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::Save()
{
    HRESULT                                 hr        = S_OK;
    IHostDialogs                          * dialogs   = m_paneDialogs.GetHostDialogs();
    const DebuggerViewSnapshot            * snapshot  = m_latest.Get();
    HWND                                    owner     = m_paneRouting.GetOwnerHwnd();
    std::optional<TraceSaveDialog::Fields>  fields;
    TraceSaveDialog::Fields                 initial;
    TraceSaveDialog::Marks                  marks;
    DebuggerAction                          action;
    std::wstring                            error;
    std::wstring                            documents;
    Win32HostPathResolver                   resolver;
    SYSTEMTIME                              now       = {};
    std::error_code                         ec;



    BAIL_OUT_IF (snapshot == nullptr || !snapshot->isPaused, S_OK);

    //  The folder of the last save, else Documents, and a name with the time
    //  so a save doesn't replace the last one.
    if (m_traceFolder.empty() && resolver.TryGetKnownFolder (HostKnownFolder::Documents, documents))
    {
        m_traceFolder = std::filesystem::path (documents) / L"Casso";
    }

    //  The folder is made here so Browse opens in it and the save finds it.
    std::filesystem::create_directories (m_traceFolder, ec);

    marks.start         = snapshot->trace.markStart;
    marks.end           = snapshot->trace.markEnd;
    marks.startWallTime = snapshot->trace.markStartWallTime;
    marks.endWallTime   = snapshot->trace.markEndWallTime;
    marks.runStart      = snapshot->trace.runStart;
    marks.runStartTime  = snapshot->trace.runStartTime;
    marks.historyBegin  = snapshot->history.hasHistory ? snapshot->history.beginCycle : 0;
    marks.stopCycle     = snapshot->history.cycle;

    //  A filter's names are checked against the symbols of this snapshot.
    marks.checkFilter = [kept = m_latest.GetShared()] (const std::string & text)
    {
        return BreakpointDefinitionCheck::GetConditionError (text, *kept);
    };

    //  GSSquared's columns are fixed and aren't among a save's, so with them
    //  the save starts with the default ones.
    initial = TraceSaveDialog::GetInitialFields (true, TraceSaveDialog::HasMarkedSpan (marks),
                                                 m_model->GetLayout() == TraceLayout::GSSquared ? TraceColumns::GetDefault (snapshot->hasZ80) : m_model->GetTraceColumns(),
                                                 snapshot->trace.skip);

    initial.hasZ80 = snapshot->hasZ80;

    GetLocalTime (&now);
    initial.path = TraceSaveDialog::GetDefaultPath (m_traceFolder, now);

    //  The most entries, and the most frames, there are to save.
    marks.entryCount = snapshot->trace.entryCount;
    marks.paneSkip   = snapshot->trace.skip;
    marks.name6502   = snapshot->name6502;
    marks.frameCount = snapshot->history.hasHistory ? (snapshot->history.cycle - snapshot->history.beginCycle) / AccessHeatMap::kCyclesPerFrame + 1
                                                   : TraceSaveDialog::kMaxNumber;

    //  HITS takes an address breakpoint.
    for (const DebuggerViewSnapshot::BreakpointLine & line : snapshot->breakpoints)
    {
        if (line.info.kind == BreakpointKind::Address)
        {
            marks.breakpoints.push_back ({ line.id, std::format (L"#{}  {}${:04X}  {}", line.id, TextEncoding::NarrowToWide (DebugProcessorText::GetPrefix (line.info.processor)), line.address, TextEncoding::NarrowToWide (line.label)) });
        }
    }

    fields = m_paneDialogs.RunTraceSaveDialog (initial, marks, [dialogs, owner] (const std::wstring & path) -> std::optional<std::wstring>
    {
        FileDialogSpec          spec;
        std::filesystem::path   chosen;
        bool                    picked = false;
        HRESULT                 hrPick = S_OK;



        spec.filters          = { { L"Text files", L"*.txt" }, { L"All files", L"*.*" } };
        spec.defaultExtension = L"txt";
        spec.defaultFileName  = std::filesystem::path (path).filename().wstring();
        spec.initialFolder    = std::filesystem::path (path).parent_path();
        spec.askToReplace     = false;

        hrPick = (dialogs != nullptr) ? dialogs->PickFileToSave (owner, spec, chosen, picked) : S_OK;
        return (SUCCEEDED (hrPick) && picked) ? std::optional<std::wstring> (chosen.wstring()) : std::nullopt;
    });

    BAIL_OUT_IF (!fields.has_value(), S_OK);

    m_traceFolder = std::filesystem::path (fields->path).parent_path();
    hr            = TraceSaveDialog::TryMakeSave (SourcePathList::WideToUtf8 (fields->path), *fields, m_latest.GetMode(), action, error) ? S_OK : E_FAIL;
    BAIL_OUT_IF (FAILED (hr), S_OK);

    action.isSavedFileOffered = true;
    m_paneCommands.RunAction (action);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::AddColumnMenuItems
//
//  A check for each column, in the order of the headings, then the row that
//  opens the dialog. The only visible column can't be hidden, so its check
//  is dimmed.
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::AddColumnMenuItems (DxuiListView * list, std::vector<std::shared_ptr<DxuiCommand>> & commands)
{
    if (list != m_list || m_model->GetLayout() == TraceLayout::GSSquared)
    {
        return false;
    }

    for (const TraceColumns::Place & place : m_model->GetTraceColumns().GetPlaces())
    {
        TraceColumn  column  = place.column;
        bool         isShown = place.isShown;



        if (TraceColumns::IsZ80Only (column) && !m_model->HasZ80())
        {
            continue;
        }

        commands.push_back (DebuggerMenuCommand::Make (TraceColumns::GetTitle (column), isShown, [this, column, isShown]
        {
            TraceColumns  columns = m_model->GetTraceColumns();



            if (columns.SetShown (column, !isShown))
            {
                SaveColumns (columns);
            }
        }));

        if (isShown && m_model->GetTraceColumns().GetShown().size() == 1)
        {
            commands.back()->isEnabled = [] { return false; };
        }
    }

    commands.push_back (DebuggerMenuCommand::Make (L"Choose columns...", [this] { ChooseColumns(); }));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::SetSkip
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::SetSkip (TraceSkip skip)
{
    IDebuggerWindowHost  * host = m_windowHost;



    if (host == nullptr)
    {
        return;
    }

    skip.processor    = GetProcessor();
    m_isProcessorSent = true;

    host->SetDebuggerTraceSkip (skip);
    m_model->GoToNewest();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::SetHasZ80
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::SetHasZ80 (bool hasZ80)
{
    DxuiToolbar::Entry  label;
    DxuiToolbar::Entry  list;



    if (hasZ80 == m_hasZ80)
    {
        return;
    }

    m_hasZ80          = hasZ80;
    m_isProcessorSent = false;

    if (!hasZ80)
    {
        m_modeBar.SetSecondList ({}, nullptr);
        return;
    }

    label.command = m_showLabel->GetCommand();
    label.custom  = m_showLabel.get();
    label.pinned  = true;

    list.command  = m_showList;
    list.kind     = DxuiToolbar::Kind::DropDown;
    list.pinned   = true;

    m_modeBar.SetSecondList ({ label, list }, [this] { SetProcessorMenu(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::SetProcessorMenu
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::SetProcessorMenu()
{
    const DebuggerViewSnapshot      * snapshot = m_latest.Get();
    std::vector<std::wstring>         labels   = TraceProcessorChoice::GetLabels (snapshot != nullptr ? snapshot->name6502 : "6502");
    std::vector<DxuiPopupMenuItem>    items;
    size_t                            chosen   = TraceProcessorChoice::GetIndex (m_processor);



    for (size_t i = 0; i < labels.size(); i++)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (labels[i].c_str(), i == chosen, [this, i] { ChooseProcessor (TraceProcessorChoice::GetChoice (i)); })));
    }

    m_showList->label = labels[chosen];
    m_modeBar.GetSlot().GetBar()->SetDropDownItems (kProcessorEntry, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::ChooseProcessor
//
//  The list is as wide as its text, so the bar is laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::ChooseProcessor (TraceProcessorChoice::Choice choice)
{
    IDebuggerWindowHost         * host     = m_windowHost;
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    m_processor = choice;

    if (host != nullptr)
    {
        host->SetDebuggerWindowState (s_kProcessorState, TraceProcessorChoice::Format (choice));
    }

    SetSkip (snapshot != nullptr ? snapshot->trace.skip : TraceSkip());
    SetProcessorMenu();
    m_modeBar.GetSlot().Place();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::LoadProcessor
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::LoadProcessor()
{
    IDebuggerWindowHost  * host = m_windowHost;



    m_processor       = (host != nullptr) ? TraceProcessorChoice::Parse (host->GetDebuggerWindowState (s_kProcessorState)) : std::nullopt;
    m_isProcessorSent = false;

    if (m_hasZ80)
    {
        SetProcessorMenu();
        m_modeBar.GetSlot().Place();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::ToggleSkip
//
//  Every call when none is skipped, otherwise none.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::ToggleSkip()
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    TraceSkip                     skip;



    skip.areCallsSkipped = snapshot == nullptr || !snapshot->trace.skip.HasRoutines();
    SetSkip (skip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::AddSkipItems
//
//  On a JSR, the routine it calls is skipped or listed again.
//
////////////////////////////////////////////////////////////////////////////////

void TracePaneController::AddSkipItems (int row, PaneMenuItems & items)
{
    static constexpr Byte         kOpcodeJsr = 0x20;
    const DebuggerViewSnapshot  * snapshot   = m_latest.Get();
    const TraceRecord           * record     = m_model->GetRowRecord (row);
    TraceSkip                     skip       = (snapshot != nullptr) ? snapshot->trace.skip : TraceSkip();
    TraceSkip                     all        = skip;
    TraceSkip                     one        = skip;
    TraceSkip::Range              routine;
    std::wstring                  label;
    bool                          isListed   = false;



    if (record != nullptr && record->isAvailable && record->processor == DebugProcessor::M6502 && record->dispatch == TraceInterrupt::None &&
        record->opcode == kOpcodeJsr && !skip.areCallsSkipped)
    {
        routine.first = (Word) (record->op1 | (record->op2 << 8));
        routine.last  = routine.first;
        label         = L"Skip calls to " + (record->operandSymbol.empty() ? std::format (L"${:04X}", routine.first) : TextEncoding::NarrowToWide (record->operandSymbol));
        isListed      = std::erase (one.routines, routine) != 0;

        if (!isListed)
        {
            one.routines.push_back (routine);
        }

        items.push_back ({ isListed ? PaneMenu::MakeChecked (label) : label, [this, one] { SetSkip (one); } });
    }

    all.areCallsSkipped = !skip.areCallsSkipped;
    items.push_back ({ skip.areCallsSkipped ? PaneMenu::MakeChecked (L"Skip all calls") : L"Skip all calls", [this, all] { SetSkip (all); } });

    if (!skip.routines.empty())
    {
        items.push_back ({ L"Show every call", [this] { SetSkip (TraceSkip()); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool TracePaneController::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    bool                          isPaused = snapshot != nullptr && snapshot->isPaused;
    std::optional<Word>           pc;
    std::optional<uint64_t>       cycle;



    if (list != m_list)
    {
        return false;
    }

    pc = m_model->GetRowPc (row);

    //  A bookmark is at an address of the 6502's.
    if (pc.has_value() && m_model->GetRowProcessor (row) == DebugProcessor::M6502)
    {
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, *pc, items);
    }

    //  The marks HISTORY SAVE ... MARKS saves between.
    cycle = m_model->GetRowCycle (row);

    if (cycle.has_value() && isPaused)
    {
        items.push_back ({ L"Trace start here", [this, at = *cycle] { m_paneCommands.RunAction (SessionActions::GetHistoryMark (HistoryMark::Start, at, m_latest.GetMode())); } });
        items.push_back ({ L"Trace end here",   [this, at = *cycle] { m_paneCommands.RunAction (SessionActions::GetHistoryMark (HistoryMark::End,   at, m_latest.GetMode())); } });
    }

    AddSkipItems (row, items);

    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
    return true;
}
