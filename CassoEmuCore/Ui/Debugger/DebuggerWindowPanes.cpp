#include "Pch.h"

#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/WatchActions.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/CommLogController.h"
#include "Ui/Debugger/Panes/DeviceLogController.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"
#include "Ui/Debugger/Panes/HeatRangesPane.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/BasicProgramController.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/Panes/CodeEditCommands.h"
#include "Ui/Debugger/Panes/ConsolePanes.h"
#include "Ui/Debugger/Panes/DisassemblyGutter.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/FindWidgets.h"
#include "Ui/Debugger/Panes/DevicePanelController.h"
#include "Ui/Debugger/Panes/CallStackController.h"
#include "Ui/Debugger/Panes/AutosPane.h"
#include "Ui/Debugger/Panes/BasicVariablesPane.h"
#include "Ui/Debugger/Panes/LocalsPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/PCodeGroup.h"
#include "Ui/Debugger/Panes/PCodePane.h"
#include "Ui/Debugger/Panes/PascalRegistersPane.h"
#include "Ui/Debugger/Panes/PascalStackPane.h"
#include "Ui/Debugger/Panes/SoftRegistersPane.h"
#include "Ui/Debugger/Panes/SoftStackPane.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/TracePaneController.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/Panes/ProfilerPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::CreatePanes
//
//  The panes on the pane interface, each created and called in this order.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::CreatePanes()
{
    const DebuggerPaneParts                & parts    = m_paneParts;
    std::unique_ptr<ProfilerPane>            profiler = std::make_unique<ProfilerPane>           (parts);
    std::unique_ptr<HeatMapPane>             heatMap  = std::make_unique<HeatMapPane>            (parts, HeatMapPane::Ranges
    {
        [this] () -> const HeatMapRangeSets & { return m_heatRangesPane->GetSets(); },
        [this] () -> const HeatMapSymbols &   { return m_heatRangesPane->GetSymbols(); },
        [this] { m_heatRangesPane->SetMenus(); },
    });
    std::unique_ptr<HeatRangesPane>          ranges   = std::make_unique<HeatRangesPane>         (parts, *heatMap);
    std::unique_ptr<MemoryWindowGroup>       memory   = std::make_unique<MemoryWindowGroup>      (parts, *heatMap);
    std::unique_ptr<RegistersPane>           regs     = std::make_unique<RegistersPane>          (parts, *memory);
    std::unique_ptr<StackPane>               stack    = std::make_unique<StackPane>              (parts, *memory);
    std::unique_ptr<WatchesPane>             watches  = std::make_unique<WatchesPane>            (parts, *memory);
    std::unique_ptr<BreakpointsPane>         bps      = std::make_unique<BreakpointsPane>        (parts);
    std::unique_ptr<TracePaneController>     trace    = std::make_unique<TracePaneController>    (parts);
    std::unique_ptr<BasicProgramController>  basic    = std::make_unique<BasicProgramController> (parts);
    std::vector<ILogLaneSource *>            sources;



    m_codeEdits = std::make_unique<CodeEditCommands> (parts, static_cast<const ICodeViews &> (*this));
    m_finds     = std::make_unique<FindWidgetSet> (parts, static_cast<IFindWidgetHost &> (*this));
    m_sources   = std::make_unique<SourceDocumentGroup> (parts);
    m_code      = std::make_unique<DisassemblyGroup> (parts, *m_gutter, *m_codeEdits, *m_sources, *memory);

    m_pcode     = std::make_unique<PCodeGroup> (parts);

    for (std::unique_ptr<IDebuggerPane> & view : m_code->CreateViews())
    {
        m_panes.push_back (std::move (view));
    }

    for (std::unique_ptr<IDebuggerPane> & document : m_sources->CreateDocuments())
    {
        m_panes.push_back (std::move (document));
    }

    {
        std::unique_ptr<ConsolePane>  console = std::make_unique<ConsolePane> (parts);

        m_consolePane = console.get();
        m_panes.push_back (std::move (console));
    }

    m_profilerPane    = profiler.get();
    m_heatMapPane     = heatMap.get();
    m_heatRangesPane  = ranges.get();
    m_memoryGroup     = memory.get();
    m_registersPane   = regs.get();
    m_stackPane       = stack.get();
    m_watchesPane     = watches.get();
    m_breakpointsPane = bps.get();
    m_tracePane       = trace.get();
    m_basicProgram    = basic.get();

    m_panes.push_back (std::move (regs));
    m_panes.push_back (std::move (watches));
    m_panes.push_back (std::move (stack));
    m_panes.push_back (std::make_unique<AutosPane>          (parts, *m_memoryGroup));
    m_panes.push_back (std::make_unique<LocalsPane>         (parts, *m_memoryGroup));
    m_panes.push_back (std::make_unique<BasicVariablesPane> (parts, *m_memoryGroup));
    m_panes.push_back (std::make_unique<SoftRegistersPane>  (parts));
    m_panes.push_back (std::make_unique<SoftStackPane>      (parts, *m_memoryGroup));

    for (std::unique_ptr<IDebuggerPane> & view : m_pcode->CreateViews())
    {
        m_panes.push_back (std::move (view));
    }

    m_panes.push_back (std::make_unique<PascalRegistersPane> (parts));
    m_panes.push_back (std::make_unique<PascalStackPane>    (parts));
    m_panes.push_back (std::move (bps));
    m_panes.push_back (std::make_unique<CallStackController> (parts, *m_memoryGroup));
    m_panes.push_back (std::move (trace));
    m_panes.push_back (std::move (basic));

    m_panes.push_back (std::move (heatMap));
    m_panes.push_back (std::move (ranges));
    m_panes.push_back (std::make_unique<DiskLogController>  (parts));
    m_panes.push_back (std::make_unique<InputLogController> (parts));
    m_panes.push_back (std::make_unique<IoLogController>    (parts, DebugLogKind::Video));
    m_panes.push_back (std::make_unique<IoLogController>    (parts, DebugLogKind::Sound));
    m_panes.push_back (std::make_unique<CommLogController>  (parts, DebugLogKind::Serial));
    m_panes.push_back (std::make_unique<CommLogController>  (parts, DebugLogKind::Network));

    for (DebugLogKind kind : { DebugLogKind::Dos, DebugLogKind::Memory, DebugLogKind::Interrupt, DebugLogKind::Device })
    {
        m_panes.push_back (std::make_unique<DeviceLogController> (parts, kind));
    }

    m_panes.push_back (std::move (memory));

    for (std::unique_ptr<IDebuggerPane> & window : m_memoryGroup->CreateWindows())
    {
        m_panes.push_back (std::move (window));
    }

    m_panes.push_back (std::make_unique<SymbolsPane>    (parts, SymbolsPane::Kind::User));
    m_panes.push_back (std::make_unique<SymbolsPane>    (parts, SymbolsPane::Kind::Machine));
    m_panes.push_back (std::make_unique<BookmarksPane>  (parts));
    m_panes.push_back (std::make_unique<StepFiltersPane> (parts));
    m_panes.push_back (std::move (profiler));
    m_panes.push_back (std::make_unique<DataBlocksPane> (parts));

    //  Every device panel the window can place; each shows while its device
    //  is present and its panel open.
    for (const DebuggerLayout::DiagnosticsPanel & panel : DebuggerLayout::GetDiagnosticsPanels())
    {
        m_panes.push_back (std::make_unique<DevicePanelController> (parts, panel.id, panel.title));
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->CreateControls();
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        if (pane->GetLaneSource() != nullptr)
        {
            sources.push_back (pane->GetLaneSource());
        }
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->SetLaneSources (sources);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::FindPane
//
//  The pane on the pane interface with a layout id, or null. Each frame and
//  each mouse event finds every pane several times, so a pane's place is
//  stored after the first search for it.
//
////////////////////////////////////////////////////////////////////////////////

IDebuggerPane * DebuggerWindow::FindPane (const std::wstring & pane) const
{
    std::unordered_map<std::wstring, size_t>::const_iterator  place = m_paneIndexes.find (pane);



    if (place != m_paneIndexes.end() && place->second < m_panes.size() && m_panes[place->second]->GetId() == pane)
    {
        return m_panes[place->second].get();
    }

    for (size_t i = 0; i < m_panes.size(); i++)
    {
        if (m_panes[i]->GetId() == pane)
        {
            m_paneIndexes[pane] = i;
            return m_panes[i].get();
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenEventLog
//
//  The pane in front, opened for good: it comes back open with the window.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenEventLog (DebugLogKind kind)
{
    switch (kind)
    {
    case DebugLogKind::Disk:    ShowPane (DebuggerLayout::kDiskLog);    break;
    case DebugLogKind::Input:   ShowPane (DebuggerLayout::kInputLog);   break;
    case DebugLogKind::Video:   ShowPane (DebuggerLayout::kVideoLog);   break;
    case DebugLogKind::Sound:   ShowPane (DebuggerLayout::kSoundLog);   break;
    case DebugLogKind::Serial:  ShowPane (DebuggerLayout::kSerialLog);  break;
    case DebugLogKind::Network: ShowPane (DebuggerLayout::kNetworkLog); break;
    case DebugLogKind::Dos: ShowPane (DebuggerLayout::kDosLog); break;
    case DebugLogKind::Memory: ShowPane (DebuggerLayout::kMemoryLog); break;
    case DebugLogKind::Interrupt: ShowPane (DebuggerLayout::kInterruptLog); break;
    case DebugLogKind::Device: ShowPane (DebuggerLayout::kDeviceLog); break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyLogDeltas
//
//  Each frame, the log events the machine's thread sent, to every pane. A
//  paint draws the whole window at once, so the panes that changed share the
//  one at the end of the frame.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyLogDeltas()
{
    DebugLogDeltas  deltas;



    if (m_host == nullptr)
    {
        return;
    }

    m_host->TakeDebuggerEventLogs (deltas);

    m_isApplyingLogs = true;

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->ApplyLogDeltas (deltas, IsVisible());
    }

    m_isApplyingLogs = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::Repaint
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::Repaint()
{
    if (m_isApplyingLogs)
    {
        m_isLogPaintDue = true;
        return;
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::HasOwnColumnWidths
//
//  Whether a list is a pane's whose column widths are saved in its own
//  settings, as an event log's are, not with the debug project.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::HasOwnColumnWidths (const DxuiListView * list) const
{
    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        if (pane->HasOwnColumnWidths() && std::ranges::count (pane->GetLists(), list) > 0)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetColumnWidthsKey
//
//  The name a list's column widths are saved under: its pane, and for a pane
//  with more than one set of columns, a dot and the set the list has now.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerWindow::GetColumnWidthsKey (const DxuiListView * list) const
{
    std::wstring  key = GetPaneOfControl (list);



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        if (std::ranges::count (pane->GetLists(), list) > 0 && !pane->GetColumnSet().empty())
        {
            key += L"." + pane->GetColumnSet();
        }
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsTextBox
//
//  Whether a control is a box that types: the command line, the Address box
//  or a pane's own box.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsTextBox (const IDxuiControl * control) const
{
    if (control == nullptr)
    {
        return false;
    }

    if (control == m_consolePane->GetCommandLine().GetBox())
    {
        return true;
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        if (std::ranges::count (pane->GetTextBoxes(), control) > 0)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ActivatePaneTab
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ActivatePaneTab (const std::wstring & pane)
{
    (void) m_dockSite->EditPaneLayout().Activate (pane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsSameTabGroup
//
//  Two panes in one group lie in the same rectangle.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsSameTabGroup (const std::wstring & a, const std::wstring & b) const
{
    RECT  first  = {};
    RECT  second = {};



    return m_dockSite->TryGetPaneGroupRect (a, first) && m_dockSite->TryGetPaneGroupRect (b, second) && EqualRect (&first, &second) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RelayoutDock
//
//  The panes in the window and those that float.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RelayoutDock()
{
    m_dockSite->Relayout();
    m_floating->RelayoutWindows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MoveSharedControls
//
//  Moves controls several panes share, such as the memory bar and its
//  Address box, into another window. Focus on one of them is left behind in
//  the window it leaves, so it goes to the command line there, as it does
//  when the control hides.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::MoveSharedControls (const std::vector<IDxuiControl *> & controls, DxuiWindow * from, DxuiWindow * to)
{
    if (to == from)
    {
        return;
    }

    if (std::ranges::count (controls, m_focusMgr.GetFocusedControl()) > 0)
    {
        m_focusMgr.SetFocused (m_consolePane->GetCommandLine().GetBox());
    }

    m_floating->ForgetFocus (controls);

    for (IDxuiControl * control : controls)
    {
        std::unique_ptr<IDxuiControl>  owned = from->DetachChild (control);

        if (owned != nullptr)
        {
            (void) to->AttachChild (std::move (owned));
        }
    }

    //  The site's strips and drop zones paint over the panes, so it is put
    //  back as this window's last child.
    if (to == this)
    {
        std::unique_ptr<IDxuiControl>  site = DetachChild (m_dockSite);

        (void) AttachChild (std::move (site));
    }

    m_focusMgr.Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NoteListReleased
//
//  A press on a list ended, the list having had it, for the pane whose list
//  it is, as a click on a register's value edits it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteListReleased (DxuiListView * list, POINT clientPx)
{
    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->OnListReleased (list, clientPx);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetLastChildren
//
//  The window's children that paint over the rest, in order: the site's
//  strips and drop zones over the panes, and a box being edited in place over
//  the site.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DebuggerWindow::GetLastChildren() const
{
    std::vector<IDxuiControl *>  last = { m_dockSite };



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        std::ranges::copy (pane->GetOverlays(), std::back_inserter (last));
    }

    return last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetUndoBar
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbar * DebuggerWindow::GetUndoBar (const std::wstring & pane) const
{
    for (UndoListPane * each : std::initializer_list<UndoListPane *> { m_registersPane, m_stackPane, m_watchesPane })
    {
        if (each->GetId() == pane)
        {
            return each->GetBar();
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyBreakpoints
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyBreakpoints()
{
    if (m_latest.Get() != nullptr)
    {
        m_breakpointsPane->Apply (*m_latest.Get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowMemoryAddress
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowMemoryAddress (Word address)
{
    m_memoryGroup->ShowAddress (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowBasicLine
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowBasicLine (Word line)
{
    m_basicProgram->ShowLine (line, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowProfile
//
//  Requested first, so opening the pane doesn't build the period in its menu.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowProfile (uint64_t first, uint64_t last)
{
    m_profilerPane->ShowCycles (first, last);
    OpenPane (DebuggerLayout::kProfiler, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenSource
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenSource (int fileId, int line)
{
    m_sources->Open (fileId, line, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowPCode
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowPCode (const PascalPosition & position)
{
    OpenPane (m_pcode->ShowPosition (position), true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SetPaneTabMark
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SetPaneTabMark (const std::wstring & pane, const DxuiTabGroup::LeadingMark & mark, const std::wstring & tip)
{
    m_dockSite->SetLeadingMark (pane, mark);
    m_dockSite->SetTabTip      (pane, tip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsTipBlocked
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsTipBlocked() const
{
    return m_gutter->IsDragging() || m_pcode->IsDragging() || IsAnyMenuOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCodeList
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView * DebuggerWindow::GetCodeList (int view) const
{
    return m_code->GetCodeList (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCodeLines
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<DebuggerViewSnapshot::CodeLine> & DebuggerWindow::GetCodeLines (int view) const
{
    return m_code->GetCodeLines (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCodeLineOfRow
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::GetCodeLineOfRow (int view, int row) const
{
    return m_code->GetCodeLineOfRow (view, row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetGutterLineOfRow
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::GetGutterLineOfRow (int view, int row) const
{
    return m_code->GetGutterLineOfRow (view, row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyCodeView
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyCodeView (int view)
{
    m_code->ApplyView (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SyncCodeOnScreen
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SyncCodeOnScreen()
{
    IDebuggerPane  * autos      = FindPane (DebuggerLayout::kAutos);
    CodeOnScreen     found;
    auto             isOnScreen = [this] (const std::wstring & pane)
    {
        IDebuggerPane  * each    = FindPane (pane);
        IDxuiControl   * content = (each != nullptr && IsPaneShown (pane)) ? each->GetContent() : nullptr;



        return content != nullptr && content->IsVisible();
    };



    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        found.isSource = found.isSource || isOnScreen (DebuggerLayout::GetSourcePaneId (slot));
    }

    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        found.isDisassembly = found.isDisassembly || isOnScreen (DebuggerLayout::GetCodePaneId (view));
    }

    for (int view = 0; view < DebuggerLayout::kMaxPCodeViews; view++)
    {
        found.isPCode = found.isPCode || isOnScreen (DebuggerLayout::GetPCodePaneId (view));
    }

    found.isBasic               = isOnScreen (DebuggerLayout::kBasicProgram);
    found.isSourceInDisassembly = found.isDisassembly && m_code->IsSourceShown();

    if (found.IsNone() || found == m_codeOnScreen)
    {
        return;
    }

    m_codeOnScreen = found;

    if (autos != nullptr && m_latest.Get() != nullptr)
    {
        autos->Apply (*m_latest.Get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsCodeHeatOn
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsCodeHeatOn() const
{
    return m_code->GetOptions().IsOn (DisassemblyOptions::Option::Heat);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsSourceHeatOn
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsSourceHeatOn() const
{
    return m_code->GetOptions().IsOn (DisassemblyOptions::Option::SourceHeat);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsSourceLineNumbersOn
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsSourceLineNumbersOn() const
{
    return m_code->GetOptions().IsOn (DisassemblyOptions::Option::SourceLineNumbers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ToggleSourceHeat
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ToggleSourceHeat()
{
    m_code->ToggleOption (DisassemblyOptions::Option::SourceHeat);
    m_sources->Apply();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ToggleSourceLineNumbers
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ToggleSourceLineNumbers()
{
    m_code->ToggleOption (DisassemblyOptions::Option::SourceLineNumbers);
    m_sources->Apply();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowNextStatement
//
//  Bring the code panes to the PC: the disassembly, and the PC's line in its
//  source file when it has one. The view of the step mode comes forward. A
//  source file that isn't found is reported only while stepping by source.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowNextStatement()
{
    StepUnit  unit = (m_latest.Get() != nullptr) ? m_latest.Get()->GetStepUnit() : StepUnit::Instruction;



    if (unit == StepUnit::SourceLine)
    {
        ShowCode (std::nullopt);
        (void) m_sources->ShowPc();
        return;
    }

    (void) m_sources->ShowPc (false);
    ShowCode (std::nullopt);

    if (unit == StepUnit::PCode)
    {
        ShowPane (DebuggerLayout::kPCode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowCode
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowCode (std::optional<Word> address)
{
    m_code->ShowCode (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GoToCodeInBank
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::GoToCodeInBank (const DebugAddress & at, DebugProcessor processor)
{
    bool  isMapped = m_latest.Get() == nullptr || m_latest.Get()->IsMapped (at);



    if (isMapped)
    {
        GoToCode (at.GetAddress(), processor);
        return;
    }

    m_code->ShowCode (at.GetAddress(), at.GetWord());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GoToCode
//
//  The processor changes first, so the address is put in its view.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::GoToCode (Word address, DebugProcessor processor)
{
    if (processor != m_latest.GetProcessor())
    {
        RunAction (SessionActions::GetSetProcessor (processor, GetMode()));
    }

    ShowCode (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SetPaneTitle
//
//  A floating pane's title is in its window.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SetPaneTitle (const std::wstring & pane, const std::wstring & title)
{
    DxuiDockSite  * floating = m_floating->FindSite (pane);



    m_dockSite->SetTitle (pane, title);

    if (floating != nullptr)
    {
        floating->SetTitle (pane, title);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TryGetBranchTip
//
//  Over the PC's branch arrow, whether the branch is taken and why.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TryGetBranchTip (POINT clientPx, DxuiTip & tip) const
{
    tip = DxuiTip();
    return m_code->GetArrows().TryGetBranchTip (clientPx, tip.anchor, tip.text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetFindView
//
//  The text a pane's find widget searches: the console's, or a source
//  document's.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiFindTarget * DebuggerWindow::GetFindView (const std::wstring & pane) const
{
    return (FindPane (pane) != nullptr) ? FindPane (pane)->GetFindView() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetFindFrame
//
////////////////////////////////////////////////////////////////////////////////

DebuggerPaneFrame * DebuggerWindow::GetFindFrame (const std::wstring & pane) const
{
    return (FindPane (pane) != nullptr) ? FindPane (pane)->GetFindFrame() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ReleaseFocusOf
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ReleaseFocusOf (IDxuiControl * control)
{
    if (m_focusMgr.GetFocusedControl() == control)
    {
        m_focusMgr.SetFocused (m_consolePane->GetCommandLine().GetBox());
    }

    m_floating->ForgetFocus ({ control });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::KeepDockLast
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::KeepDockLast()
{
    std::unique_ptr<IDxuiControl>  site = DetachChild (m_dockSite);



    (void) AttachChild (std::move (site));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::KeepOverlaysLast
//
//  The site's strips and drop zones paint over the panes, and a box being
//  edited in place over the site, so both are last.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::KeepOverlaysLast()
{
    for (IDxuiControl * last : GetLastChildren())
    {
        std::unique_ptr<IDxuiControl>  owned = (last != nullptr) ? DetachChild (last) : nullptr;

        if (owned != nullptr)
        {
            (void) AttachChild (std::move (owned));
        }
    }

    m_focusMgr.Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::FocusInPane
//
//  A floating pane has its own focus.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::FocusInPane (const std::wstring & pane, IDxuiControl * control)
{
    FloatingPanes::RouteScope  scope (*m_floating, m_floating->Contains (pane) ? pane : std::wstring());



    SetFocusedControl (control);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::BringPaneForward
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::BringPaneForward (const std::wstring & pane)
{
    if (m_dockSite != nullptr)
    {
        m_dockSite->ActivatePane (pane);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetModeChoices
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<DebuggerWindow::ModeChoice> & DebuggerWindow::GetModeChoices()
{
    return CommandModeBar::GetModeChoices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetModeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerWindow::GetModeLabel (const wchar_t * mode)
{
    return CommandModeBar::GetModeLabel (mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowListAbove
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowListAbove (const PaneMenuItems & items, const RECT & anchorPx, const DxuiContextMenu::ListLook & look)
{
    std::vector<DxuiPopupMenuItem>  menu;



    m_menuCommands.clear();
    SetWindowMenus();

    for (const auto & [label, action] : items)
    {
        m_menuCommands.push_back (PaneMenu::IsChecked (label) ? DebuggerMenuCommand::Make (PaneMenu::GetText (label), true, action) : DebuggerMenuCommand::Make (label, action));
        menu.push_back (DxuiPopupMenuItem::ForCommand (m_menuCommands.back()));
    }

    DxuiContextMenu::ShowAboveAtWidth (*GetMenuHost(), anchorPx, std::move (menu), look);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MarkPaneTab
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::MarkPaneTab (const std::wstring & pane)
{
    if (m_dockSite != nullptr)
    {
        m_dockSite->SetIndicator (pane, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyHeatMap
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyHeatMap()
{
    m_heatMapPane->Apply    (*m_latest.Get());
    m_heatRangesPane->Apply (*m_latest.Get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCursorAddress
//
//  In a source document that has the keyboard, the address of its selected
//  line, which is the 6502's; otherwise the selected disassembly line's
//  address, or the PC's, for the current processor.
//
////////////////////////////////////////////////////////////////////////////////

Word DebuggerWindow::GetCursorAddress (DebugProcessor * outProcessor) const
{
    int               line      = GetCodeLineOfRow (m_code->GetActive(), m_code->GetCodeList (m_code->GetActive())->GetSelectedRow());
    DebugProcessor    unused    = DebugProcessor::M6502;
    DebugProcessor  & processor = (outProcessor != nullptr) ? *outProcessor : unused;



    processor = m_latest.GetProcessor();

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        const SourceDocumentPane  & document = m_sources->GetDocument (slot);
        std::optional<Word>         address  = (document.GetView() != nullptr && GetFocused() == document.GetView()) ? document.GetModel().GetFocusAddress()
                                                                                                                      : std::nullopt;

        if (address.has_value())
        {
            processor = DebugProcessor::M6502;
            return *address;
        }
    }

    if (line >= 0)
    {
        return GetCodeLines (m_code->GetActive())[(size_t) line].address;
    }

    return (m_latest.Get() != nullptr) ? m_latest.Get()->pc : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetPascalCursor
//
//  The p-code of the Pascal line that has the keyboard, or of the P-code pane's
//  selected instruction.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugAddress> DebuggerWindow::GetPascalCursor()
{
    if (m_latest.Get() == nullptr)
    {
        return std::nullopt;
    }

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        const SourceDocumentPane  & document = m_sources->GetDocument (slot);

        if (document.GetView() != nullptr && GetFocused() == document.GetView())
        {
            return PascalSourcePlaces::FindAddress (*m_latest.Get(), document.GetModel().GetFileId(), document.GetModel().GetFocusLine());
        }
    }

    return m_pcode->GetFocusAddress (GetFocused());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ToggleBookmarkAtCursor
//
//  Ctrl+K, K (FR-189): a bookmark on the selected line is removed, and one
//  is added where there is none.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ToggleBookmarkAtCursor()
{
    DebugProcessor               processor = DebugProcessor::M6502;
    std::optional<DebugAddress>  pascalAt  = GetPascalCursor();
    std::string                  space     = pascalAt.has_value() ? pascalAt->GetWord() : std::string();
    Word                         at        = pascalAt.has_value() ? pascalAt->GetAddress() : GetCursorAddress (&processor);
    auto                         isHere    = [at, processor, &space] (const DebuggerViewSnapshot::WatchLine & each) { return each.address == at && each.processor == processor && (space.empty() || each.space.GetWord() == space); };
    auto                         bookmark  = std::ranges::find_if (m_latest.Get()->bookmarks, isHere);



    RunAction (bookmark != m_latest.Get()->bookmarks.end() ? WatchActions::GetClearBookmark (bookmark->id, GetMode())
                                                       : DebuggerActions::InSpace (WatchActions::GetAddBookmark (at, GetMode(), processor), space, GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GoToBookmark
//
//  Ctrl+K, N and Ctrl+K, P: the next bookmark after the selected line, or
//  the one before it, round from the last to the first, among those of the
//  line's processor.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::GoToBookmark (bool isBackward)
{
    DebugProcessor               processor = DebugProcessor::M6502;
    std::optional<DebugAddress>  pascalAt  = GetPascalCursor();
    Word                         from      = pascalAt.has_value() ? pascalAt->GetAddress() : GetCursorAddress (&processor);
    std::optional<Word>          next      = BookmarksPane::GetNext (m_latest.Get()->bookmarks, from, isBackward, processor);
    auto                         isNext    = [&next, processor] (const DebuggerViewSnapshot::WatchLine & each) { return each.address == *next && each.processor == processor; };



    if (next.has_value())
    {
        BookmarksPane::GoTo (m_latest.Get(), *this, *std::ranges::find_if (m_latest.Get()->bookmarks, isNext));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowMessageBox
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::ShowMessageBox (
    HWND                   owner,
    const std::wstring   & text,
    const wchar_t        * caption,
    UINT                   type)
{
    return DxuiMessageBox (owner, m_look.GetTheme(), text.c_str(), caption, type);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowMessageBox (buttons)
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::ShowMessageBox (
    HWND                                       owner,
    const std::wstring                       & text,
    const wchar_t                            * caption,
    UINT                                       type,
    const std::vector<DxuiMessageBoxButton>  & buttons,
    int                                        defaultId)
{
    return DxuiMessageBox (owner, m_look.GetTheme(), text.c_str(), caption, type, buttons, defaultId);
}
