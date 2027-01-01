#include "Pch.h"

#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/DebuggerCommandLines.h"
#include "Ui/Debugger/DebuggerKeyActions.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SymbolActions.h"
#include "Ui/Debugger/ControlTreeWalk.h"
#include "resource.h"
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
#include "Ui/Debugger/Panes/MeterBar.h"
#include "Ui/Debugger/MemoryAddressEntry.h"
#include "Ui/Debugger/Panes/BasicProgramController.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/Panes/CodeEditCommands.h"
#include "Ui/Debugger/Panes/ConsolePanes.h"
#include "Ui/Debugger/ViewMenuRows.h"
#include "Ui/Debugger/Panes/DisassemblyGutter.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/PCodeGroup.h"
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





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetLists
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView *> DebuggerWindow::GetLists() const
{
    std::vector<DxuiListView *>  lists;



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        std::ranges::copy (pane->GetLists(), std::back_inserter (lists));
    }

    return lists;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetTextLists
//
//  The lists of the device panels. Every other list has symbols, addresses, or
//  code.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView *> DebuggerWindow::GetTextLists() const
{
    std::vector<DxuiListView *>  lists;



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        if (pane->HasTextLists())
        {
            std::ranges::copy (pane->GetLists(), std::back_inserter (lists));
        }
    }

    return lists;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetPressTargets
//
//  Every control a mouse press is offered to before the lists.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DebuggerWindow::GetPressTargets() const
{
    std::vector<IDxuiControl *>  targets;



    targets.push_back (m_consolePane->GetCommandLine().GetBox());

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        std::ranges::copy (pane->GetPressTargets(), std::back_inserter (targets));
    }

    std::ranges::copy (m_finds->GetPressTargets(), std::back_inserter (targets));

    return targets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NoteTabFocus
//
//  A press on a pane's tab counts as a press inside that pane: the pane takes
//  the focus, so its group draws the focus outline, and a disassembly,
//  source, or P-code tab sets what a step goes by.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteTabFocus (POINT pointDip)
{
    RECT            tab    = {};
    std::wstring    tip;
    std::wstring    pane   = m_dockSite->GetTabAt (pointDip, tab, tip);
    int             slot   = GetSourceSlotOf (pane);
    IDxuiControl  * target = nullptr;



    if (pane.empty())
    {
        return;
    }

    if (GetPaneOfFocus() != pane)
    {
        //  The pane's list or view, so a code view's focus line is drawn again,
        //  rather than the first button on its bar.
        target = GetMainControl (pane);
        target = (target != nullptr && target->IsFocusable()) ? target : nullptr;

        for (IDxuiControl * part : GetPaneControls (pane))
        {
            target = (target != nullptr) ? target : ControlTreeWalk::FindFirstFocusable (part);
        }

        if (target != nullptr)
        {
            SetFocusedControl (target);
        }
    }

    if (slot >= 0)
    {
        m_sources->SetActive (slot);
        NoteViewFocus (StepUnit::SourceLine);
        return;
    }

    if (DebuggerLayout::GetPCodeView (pane) >= 0)
    {
        m_pcode->SetActive (DebuggerLayout::GetPCodeView (pane));
        NoteViewFocus (StepUnit::PCode);
        return;
    }

    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        if (pane == DebuggerLayout::GetCodePaneId (view))
        {
            m_code->SetActive (view);
            NoteViewFocus (StepUnit::Instruction);
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NoteViewFocus
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteViewFocus (StepUnit unit)
{
    StepBy (RunActions::GetSteppingToFollow (m_latest.Get(), unit));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::StepBy
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::StepBy (const std::optional<DebuggerAction> & action)
{
    if (action.has_value())
    {
        RunAction (*action);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NoteCodeFocus
//
//  The focused control, when it is a source document, a disassembly view or
//  the BASIC program, becomes the one the cursor keys act on while the focus
//  is in another pane.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteCodeFocus()
{
    if (IsCodeControl (GetFocused()))
    {
        m_lastCode = GetFocused();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsCodeControl
//
//  Whether the control is the view of an open source document, a
//  disassembly view's list or the BASIC program's list. The control is
//  compared and never read, so one since destroyed is safe to pass.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsCodeControl (const IDxuiControl * control) const
{
    bool  isCode = control != nullptr && (m_code->GetViewOf (control) >= 0 ||
                                          (m_basicProgram != nullptr && control == m_basicProgram->GetList()));



    for (int slot = 0; slot < SourceDocuments::kMaxDocuments && !isCode && control != nullptr; slot++)
    {
        isCode = m_sources->GetDocument (slot).GetView() == control;
    }

    return isCode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnFilesDropped
//
//  A debug or symbol file loads as SYM LOAD would, and a source opens as File
//  > Open source file opens it. Any other file loads as symbols when it reads
//  as a symbol file; otherwise it is shown as text, or as a hex dump when it
//  is binary. One that cannot be read goes to SYM LOAD, which reports why.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::OnFilesDropped (const std::vector<std::wstring> & paths)
{
    SourceLookup  lookup;
    int           index  = -1;



    if (paths.empty() || m_host == nullptr)
    {
        return false;
    }

    for (const std::wstring & path : paths)
    {
        DroppedFiles::Kind     kind    = DroppedFiles::GetKind (path);
        DroppedFiles::Opening  opening = DroppedFiles::Opening::Symbols;

        if (kind == DroppedFiles::Kind::Source)
        {
            m_sources->OpenSourcePath (path);
            continue;
        }

        if (kind == DroppedFiles::Kind::Basic)
        {
            m_basicProgram->Load (path);
            continue;
        }

        if (kind == DroppedFiles::Kind::Other)
        {
            lookup  = m_host->MatchDroppedDebuggerSource ({}, path, std::string(), index);
            opening = lookup.path.empty() ? DroppedFiles::Opening::Symbols : DroppedFiles::GetOpening (lookup.text);
        }

        if (opening == DroppedFiles::Opening::Basic)
        {
            m_basicProgram->Load (path);
            continue;
        }

        if (opening == DroppedFiles::Opening::Symbols)
        {
            m_sources->ShowNextLoad();
            RunAction (SymbolActions::GetLoadSymbols (SourcePathList::WideToUtf8 (path), GetMode()));
            continue;
        }

        m_sources->OpenLooseFile (path, opening == DroppedFiles::Opening::Hex ? DroppedFiles::FormatHexDump (lookup.text) : lookup.text, false);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsSymbolFile
//
//  A debug file or one of the symbol tables SYM LOAD reads, by extension.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsSymbolFile (const std::wstring & path)
{
    return DroppedFiles::GetKind (path) == DroppedFiles::Kind::Symbols;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetFocusedBox
//
////////////////////////////////////////////////////////////////////////////////

DxuiTextInput * DebuggerWindow::GetFocusedBox() const
{
    IDxuiControl  * focused = GetFocused();



    if (focused != nullptr && focused == m_consolePane->GetCommandLine().GetBox())
    {
        return m_consolePane->GetCommandLine().GetBox();
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        for (DxuiTextInput * box : pane->GetTextBoxes())
        {
            if (focused != nullptr && focused == box)
            {
                return box;
            }
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnMappedCommand
//
//  Every action is the command its button sends, except Pause, which is the
//  channel's pause. A cursor action with no line to act on still consumes the
//  key, so it does not fall through to anything else.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::OnMappedCommand (int commandId)
{
    DebuggerKeySchemes::Action     action = (DebuggerKeySchemes::Action) commandId;
    std::optional<DebuggerAction>  taken;
    int                            row    = GetCodeLineOfRow (m_code->GetActive(), m_code->GetCodeList (m_code->GetActive())->GetSelectedRow());
    DebuggerViewSnapshot           active;



    //  The bookmark keys (FR-189).
    if (action == DebuggerKeySchemes::Action::ToggleBookmark || action == DebuggerKeySchemes::Action::NextBookmark ||
        action == DebuggerKeySchemes::Action::PreviousBookmark)
    {
        if (m_latest.Get() != nullptr && action == DebuggerKeySchemes::Action::ToggleBookmark)
        {
            ToggleBookmarkAtCursor();
        }
        else if (m_latest.Get() != nullptr)
        {
            GoToBookmark (action == DebuggerKeySchemes::Action::PreviousBookmark);
        }

        return true;
    }

    if (action == DebuggerKeySchemes::Action::RunOrPause)
    {
        RunCommandBarEntry (DebuggerCommands::kRunOrPause);
        return true;
    }

    if (action == DebuggerKeySchemes::Action::ShowNextStatement)
    {
        RunCommandBarEntry (DebuggerCommands::kShowNext);
        return true;
    }

    if (action == DebuggerKeySchemes::Action::SwitchProcessor)
    {
        RunCommandBarEntry (DebuggerCommands::kProcessor);
        return true;
    }

    if (action == DebuggerKeySchemes::Action::Reset || action == DebuggerKeySchemes::Action::ResetKey || action == DebuggerKeySchemes::Action::Reboot)
    {
        if (m_host != nullptr)
        {
            m_host->RunEmulatorCommand (action == DebuggerKeySchemes::Action::Reset    ? IDM_MACHINE_RESET
                                      : action == DebuggerKeySchemes::Action::ResetKey ? IDM_MACHINE_RESET_KEY
                                                                                       : IDM_MACHINE_REBOOT);
        }

        return true;
    }

    //  A pane's key opens it, or brings it forward, and focuses it.
    if (!DebuggerKeySchemes::GetPaneOfAction (action).empty())
    {
        ShowPane  (DebuggerKeySchemes::GetPaneOfAction (action));
        FocusPane (DebuggerKeySchemes::GetPaneOfAction (action));
        return true;
    }

    //  A pane's own use of an action while it has the focus, as a memory
    //  window's Find, which searches memory, and F3 and Shift+F3, which walk
    //  the matches.
    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        if (pane->OnMappedAction (action, GetFocused()))
        {
            return true;
        }
    }

    //  Find acts on the window, not the machine, and on the focused pane
    //  alone: a pane with no find of its own opens none, rather than another
    //  pane's, which would take the keys away from it.
    if (action == DebuggerKeySchemes::Action::Find)
    {
        if (GetFindView (GetFocusPane()) != nullptr)
        {
            m_finds->Open (GetFocusPane());
        }

        return true;
    }

    if (action == DebuggerKeySchemes::Action::FindNext || action == DebuggerKeySchemes::Action::FindPrevious)
    {
        m_finds->Find (action == DebuggerKeySchemes::Action::FindNext);
        return true;
    }

    //  A key that starts the machine running stops it while it runs, so a
    //  second press of F5 is Pause, as the bar's Run button becomes.
    if (action == DebuggerKeySchemes::Action::Pause ||
        (DebuggerKeyActions::IsRunAction (action) && IsCommandBarEntryEnabled (DebuggerCommands::kPause)))
    {
        if (m_host != nullptr)
        {
            TryStopReplay();
            m_host->PauseDebugger();
        }

        return true;
    }

    //  The cursor actions read the line the keyboard is on in the source
    //  document, disassembly view or BASIC program focused last, wherever
    //  the focus is now.
    NoteCodeFocus();

    if (!IsCodeControl (m_lastCode))
    {
        m_lastCode = nullptr;
    }

    if (m_lastCode != nullptr && m_code->GetViewOf (m_lastCode) >= 0)
    {
        m_code->SetActive (m_code->GetViewOf (m_lastCode));
        row = GetCodeLineOfRow (m_code->GetActive(), m_code->GetCodeList (m_code->GetActive())->GetSelectedRow());
    }

    if (m_lastCode != nullptr && m_basicProgram != nullptr && m_lastCode == m_basicProgram->GetList() &&
        (action == DebuggerKeySchemes::Action::ToggleBreakpoint || action == DebuggerKeySchemes::Action::RunToCursor))
    {
        //  Applesoft has no command that runs to a line.
        if (action == DebuggerKeySchemes::Action::ToggleBreakpoint)
        {
            m_basicProgram->ToggleFocusBreakpoint();
        }

        return true;
    }

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments && m_latest.Get() != nullptr; slot++)
    {
        const SourceDocumentPane  & document = m_sources->GetDocument (slot);

        if (document.GetView() == nullptr || m_lastCode != document.GetView())
        {
            continue;
        }

        if (action == DebuggerKeySchemes::Action::ToggleBreakpoint)
        {
            (void) document.GetModel().ToggleFocusBreakpoint();
            return true;
        }

        if (action == DebuggerKeySchemes::Action::RunToCursor)
        {
            if (document.GetModel().GetFocusAddress().has_value())
            {
                RunAction (RunActions::GetRunToCursor (*document.GetModel().GetFocusAddress()));
            }

            return true;
        }
    }

    //  The cursor actions read the disassembly view last used.
    if (m_latest.Get() != nullptr)
    {
        active      = *m_latest.Get();
        active.code = GetCodeLines (m_code->GetActive());
    }

    taken = DebuggerKeyActions::GetForKey (action, (m_latest.Get() != nullptr) ? &active : nullptr, row, GetMode());

    if (taken.has_value())
    {
        RunAction (*taken);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteBoxKey
//
//  A key-down in a focused text box that the box does not keep goes to the
//  scheme first. A memory window and the Address box count as boxes that are
//  never empty: every character typed into the one is an edit, and the
//  other is no command line. When the scheme took a Space, the character WM_CHAR delivers
//  for it is swallowed, or an empty box that stepped would be left holding a
//  space. Returns true when the key was decided here.
//
//  In GSSquared mode the empty command line has GSSquared's own keys first:
//  Space and F10 step and Return resumes, whatever the scheme. In Monitor
//  mode Return on the empty command line is the Monitor's own empty line,
//  which shows the next row of bytes.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteBoxKey (const DxuiKeyEvent & ev, bool & handled)
{
    DxuiTextInput                               * box           = GetFocusedBox();
    bool                                          inMemory      = std::ranges::any_of (m_panes, [this] (const std::unique_ptr<IDebuggerPane> & pane) { return pane->TakesTyping (GetFocused()); });
    bool                                          decided       = false;
    CommandMode                                   mode          = (m_latest.Get() != nullptr) ? m_latest.Get()->mode : CommandMode::AppleWin;
    std::optional<DebuggerKeySchemes::Action>     consoleAction;
    bool                                          boxEmpty      = false;
    bool                                          boxKeeps      = false;



    //  While the line assembler takes the box's lines, Return and Space are
    //  the box's, so an empty line ends the assembly.
    if (ev.kind == DxuiKeyEventKind::Down && box != nullptr && box == m_consolePane->GetCommandLine().GetBox() &&
        DebuggerCommandLines::DoesAssemblerKeepKey (m_latest.Get(), ev.vk, ev.ctrl, ev.alt))
    {
        return false;
    }

    consoleAction = (ev.kind == DxuiKeyEventKind::Down && box != nullptr && box == m_consolePane->GetCommandLine().GetBox())
                  ? DebuggerCommandLines::GetConsoleKeyAction (mode, ev.vk, ev.ctrl, ev.alt, ev.shift, box->GetText().empty())
                  : std::nullopt;

    //  Only the command line steps from an empty line; the Address box is no
    //  command line, so it keeps Space and Return however empty it is.
    boxEmpty = box != nullptr && box == m_consolePane->GetCommandLine().GetBox() && box->GetText().empty() &&
               !DebuggerCommandLines::DoesConsoleKeepKey (mode, ev.vk, ev.ctrl, ev.alt);

    boxKeeps = DebuggerKeySchemes::DoesBoxKeepKey (ev.vk, ev.ctrl, ev.alt, true, boxEmpty,
                                                   box != nullptr && box == m_consolePane->GetCommandLine().GetBox() && mode == CommandMode::Monitor);

    if (consoleAction.has_value())
    {
        OnMappedCommand ((int) *consoleAction);
        m_swallowSpace = ev.vk == VK_SPACE;
        handled        = true;
        decided        = true;
    }
    else if (ev.kind == DxuiKeyEventKind::Char)
    {
        decided        = m_swallowSpace && ev.vk == L' ';
        handled        = decided;
        m_swallowSpace = false;
    }
    else if (ev.kind == DxuiKeyEventKind::Down && (box != nullptr || inMemory) && !boxKeeps && GetKeyRouter().RouteMappedKey (ev))
    {
        m_swallowSpace = ev.vk == VK_SPACE;
        handled        = true;
        decided        = true;
    }
    else if (ev.kind == DxuiKeyEventKind::Down && (box != nullptr || inMemory) && boxKeeps && ev.vk != VK_TAB &&
             !(box != nullptr && ev.vk == VK_RETURN))
    {
        //  A key the box keeps stays with it even when the box does nothing
        //  with the key-down, so it never reaches the scheme after all.
        (void) GetFocused()->OnKey (ev);
        handled = true;
        decided = true;
    }

    return decided;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteFindPlateMouse
//
//  A press is offered to the widgets' controls alone, and a release given to
//  them; a right press over the box opens the box's edit menu. A press on the
//  plate between its controls, and the wheel, do nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RouteFindPlateMouse (const DxuiMouseEvent & ev)
{
    bool            handled = false;
    DxuiTextInput * box     = nullptr;



    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Right)
    {
        box = GetTextBoxAt (ev.positionDip);

        if (box != nullptr)
        {
            ShowTextBoxMenu (*box, ev.positionDip);
        }

        return;
    }

    for (IDxuiControl * control : m_finds->GetPressTargets())
    {
        //  Only the box takes the focus. The focus stays in the box when a
        //  button is pressed, as in Visual Studio Code's find widget; given to
        //  the button for the press and back to the box at the release, it
        //  blinked the box's focus border.
        if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && dynamic_cast<DxuiTextInput *> (control) != nullptr)
        {
            m_contentMouse.OfferPress (control, ev, handled);
        }
        else if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
        {
            handled = handled || (control != nullptr && IsRoutable (control) && control->IsVisible() && control->OnMouse (ev));
        }
        else if (ev.kind == DxuiMouseEventKind::Up && control != nullptr && IsRoutable (control) && control->IsVisible())
        {
            (void) control->OnMouse (ev);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteMenuKey
//
//  While a context menu or a drop-down of a bar is open, every key goes to
//  it, so Escape closes it and the arrows and Enter choose in it, in any
//  pane; nothing behind it takes the key.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteMenuKey (const DxuiKeyEvent & ev)
{
    DxuiHwndSource  * popups = GetPopupHost();



    if (ev.kind != DxuiKeyEventKind::Down)
    {
        return false;
    }

    if (popups != nullptr && popups->GetContextMenu().IsVisible())
    {
        (void) popups->GetContextMenu().OnKey (ev.vk);
        return true;
    }

    if (m_commandBar != nullptr && m_commandBar->IsMenuOpen())
    {
        (void) m_commandBar->HandleKey (ev.vk);
        return true;
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        for (DxuiToolbar * bar : pane->GetBars())
        {
            if (bar != nullptr && bar->IsMenuOpen())
            {
                (void) bar->HandleKey (ev.vk);
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteCommandBarMouse
//
//  The strip takes the pointer over itself and everything while one of its
//  menus is open, so a click meant for a menu row never reaches the pane
//  behind it.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteCommandBarMouse (const DxuiMouseEvent & ev)
{
    int   x    = ev.positionDip.x;
    int   y    = ev.positionDip.y;
    RECT  bars = m_commandBar->GetBounds();
    bool  over = x >= bars.left && x < bars.right && y >= bars.top && y < bars.bottom;



    if (!over && !m_commandBar->IsMenuOpen())
    {
        m_commandBar->OnToolbarMouseLeave();
        return false;
    }

    //  The tip follows the hover and goes the moment a press opens a menu,
    //  as Casso Explorer's toolbar tips do.
    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        UpdateTooltip (ev.positionDip);
        return m_commandBar->OnToolbarMouseMove (x, y);

    case DxuiMouseEventKind::Down:
        GetRoutedTips().OnPress();
        return m_commandBar->OnToolbarLButtonDown (x, y);

    case DxuiMouseEventKind::Up:
        return m_commandBar->OnToolbarLButtonUp (x, y);

    default:
        return m_commandBar->IsMenuOpen();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteFloatingBarMouse
//
//  Input over the floating bar's window, less its grab handle, which that
//  window takes itself, routed as the docked bar's is, with the window's
//  own tooltip.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteFloatingBarMouse (const DxuiMouseEvent & ev)
{
    FloatingPanes::RouteScope  scope (*m_floating, kBarFloatKey);



    return RouteCommandBarMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnMouse
//
//  The pointer does not move with the wheel, so once the view under it has
//  scrolled or zoomed, the operand tip is laid out again for the cell now
//  under the pointer. A press in a code view makes it the one the cursor
//  keys act on.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::OnMouse (const DxuiMouseEvent & ev)
{
    bool  handled = false;



    m_isAfterDialog = false;
    handled         = RouteWindowMouse (ev);

    //  After a press that puts the focus in a pane, the next Tab starts at
    //  that pane's first stop.
    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_clickedPane = (GetFocused() != nullptr) ? GetPaneOfControl (GetFocused()) : std::wstring();
        NoteCodeFocus();
    }

    if (ev.kind == DxuiMouseEventKind::Wheel)
    {
        m_operandTips->PlaceAtPointer();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetHoverBoxes
//
//  The command line's box and every pane's text box, each given the
//  pointer's moves for its hover and a drag begun in it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DebuggerWindow::GetHoverBoxes() const
{
    std::vector<IDxuiControl *>  boxes { m_consolePane->GetCommandLine().GetBox() };



    for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
    {
        std::ranges::copy (each->GetTextBoxes(), std::back_inserter (boxes));
    }

    return boxes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NoteCodeListPressed
//
//  A press on a disassembly view makes it the view last used, and steps go
//  by instruction.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteCodeListPressed (DxuiListView * list)
{
    int  view = m_code->GetViewOf (list);



    if (view < 0)
    {
        return;
    }

    m_code->SetActive (view);
    NoteViewFocus (StepUnit::Instruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ScrollCodeViewAt
//
//  The code pane has only the lines in view, so the vertical wheel scrolls
//  the disassembly itself, through all of memory. The horizontal wheel, or
//  Shift with the wheel, scrolls the list's columns sideways, as it does
//  every list's.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::ScrollCodeViewAt (const DxuiMouseEvent & ev)
{
    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        DxuiListView  * code = m_code->GetCodeList (view);

        if (!IsRoutable (code) || !code->IsVisible() || !DxuiDockSite::Contains (code->GetBounds(), ev.positionDip) || m_host == nullptr)
        {
            continue;
        }

        if (ev.wheelHorizontal || ev.shift)
        {
            (void) code->AsControl().OnMouse (ev);
        }
        else
        {
            m_host->ScrollDebuggerCode ((int) std::lround (-ev.wheelDelta * (float) code->GetWheelLinesPerNotch()), view);
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetRoutedPaneAt
//
//  In a floating window, its pane in front; in this window, the pane the
//  dock site has at the point, a pane slid out from an edge ahead of any
//  under it. Empty off the panes.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerWindow::GetRoutedPaneAt (POINT clientPx) const
{
    if (!m_floating->GetRoutingPane().empty())
    {
        return m_floating->GetRoutingPane();
    }

    return (m_dockSite != nullptr) ? m_dockSite->GetPaneAt (clientPx) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ZoomPaneContent
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::ZoomPaneContent (const std::wstring & pane, float notches, std::optional<POINT> clientPx)
{
    IDebuggerPane  * found = pane.empty() ? nullptr : FindPane (pane);



    return found != nullptr && found->ZoomContent (notches, clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::StepFocusedZoom
//
//  The focused pane's content zooms about its middle, as a focused printer
//  page does, when the pane has a zoom apart from the text; otherwise that
//  pane's text steps, and no other pane's.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::StepFocusedZoom (int steps)
{
    std::wstring  pane = GetPaneOfFocus();



    if (!ZoomPaneContent (pane, (float) steps, std::nullopt))
    {
        StepPaneTextZoom (pane, steps);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ResetFocusedZoom
//
//  The focused pane's content back to its starting zoom, or for a pane with
//  no zoom apart from the text, its text back to the window's size.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ResetFocusedZoom()
{
    std::wstring     pane  = GetPaneOfFocus();
    IDebuggerPane  * found = pane.empty() ? nullptr : FindPane (pane);



    if (found != nullptr && !found->ResetContentZoom())
    {
        StepPaneTextZoom (pane, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetTabRank
//
//  A control's place in the tab order, by its pane: the panes go in reading
//  order, by the top of each pane's group and then by its left edge, so Tab
//  runs left to right across a row of panes before the row below. A control
//  in no pane goes before the panes when it is above them, and after them
//  otherwise. Within a pane the controls go in reading order too, by the
//  middle of each control's row and then by its left edge, and the title
//  bar's controls go last.
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::GetTabRank (const IDxuiControl * control) const
{
    struct PlacedPane
    {
        std::wstring  id;
        RECT          rect = {};
    };

    std::wstring                                            pane    = GetPaneOfControl (control);
    std::vector<PlacedPane>                                 order;
    std::function<void (const DxuiPaneLayoutNode * node)>   walk    = [&] (const DxuiPaneLayoutNode * node)
    {
        RECT  rect = { INT_MAX, INT_MAX, INT_MAX, INT_MAX };



        if (node == nullptr)
        {
            return;
        }

        if (node->kind == DxuiPaneLayoutNode::Kind::Tabs)
        {
            for (const std::wstring & each : node->panes)
            {
                if (m_dockSite->TryGetPaneGroupRect (each, rect))
                {
                    break;
                }
            }

            for (const std::wstring & each : node->panes)
            {
                order.push_back (PlacedPane { each, rect });
            }

            return;
        }

        walk (node->first.get());
        walk (node->second.get());
    };
    auto                                                    at      = order.end();
    const DxuiToolbar                                     * host    = nullptr;
    const DxuiToolbar                                     * bar     = nullptr;
    RECT                                                    place   = control->GetBounds();
    int                                                     left    = place.left;
    int                                                     key     = 0;



    if (pane.empty() || m_dockSite == nullptr)
    {
        return (m_dockSite != nullptr && control->GetBounds().top < m_dockSite->GetBounds().top) ? -1 : INT_MAX;
    }

    walk (m_dockSite->GetPaneLayout().GetRoot());

    std::ranges::stable_sort (order, [] (const PlacedPane & lhs, const PlacedPane & rhs)
    {
        return (lhs.rect.top != rhs.rect.top) ? lhs.rect.top < rhs.rect.top : lhs.rect.left < rhs.rect.left;
    });

    at = std::ranges::find (order, pane, &PlacedPane::id);

    if (at == order.end())
    {
        return INT_MAX - 1;
    }

    //  A box a toolbar places is on the toolbar's row; a toolbar is placed at
    //  its first button, so a box to the left of the buttons comes first.
    host = FindHostingToolbar (control, *this);
    bar  = dynamic_cast<const DxuiToolbar *> (control);

    if (host != nullptr)
    {
        place = host->GetBounds();
    }
    else if (bar != nullptr)
    {
        left = bar->GetFirstStopLeft();
    }

    if (dynamic_cast<const DxuiTabGroup *> (control) != nullptr)
    {
        key = kPaneRankSpan - 1;
    }
    else if (dynamic_cast<const ColorKeyButton *> (control) != nullptr)
    {
        key = kPaneRankSpan - 2;
    }
    else
    {
        key = std::clamp ((int) ((place.top + place.bottom) / 2 - at->rect.top), 0, kPaneRankRow - 1) * kPaneRankRow +
              std::clamp ((int) (left - at->rect.left), 0, kPaneRankRow - 1);
    }

    return (int) (at - order.begin()) * kPaneRankSpan + key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::FindHostingToolbar
//
//  The toolbar under `node` that places `control` in one of its entries, or
//  null.
//
////////////////////////////////////////////////////////////////////////////////

const DxuiToolbar * DebuggerWindow::FindHostingToolbar (const IDxuiControl * control, const IDxuiControl & node)
{
    const DxuiToolbar  * bar   = dynamic_cast<const DxuiToolbar *> (&node);
    const DxuiToolbar  * found = nullptr;



    if (bar != nullptr && bar->HostsControl (control))
    {
        return bar;
    }

    for (size_t i = 0; i < node.GetChildCount() && found == nullptr; i++)
    {
        const IDxuiControl  * child = node.GetChild (i);

        found = (child != nullptr) ? FindHostingToolbar (control, *child) : nullptr;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetPaneOfControl
//
//  Empty for a control that belongs to no pane: the toolbar, which never
//  leaves this window. The memory bar and its box belong to the memory pane
//  they sit in.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerWindow::GetPaneOfControl (const IDxuiControl * control) const
{
    std::wstring  group = (m_dockSite != nullptr) ? m_dockSite->GetPaneOfGroup (control) : std::wstring();



    if (!group.empty())
    {
        return group;
    }

    for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
    {
        std::wstring  shared = each->GetPaneOfSharedControl (control);



        if (!shared.empty())
        {
            return shared;
        }
    }

    //  A find widget is the pane's it searches, and goes with it.
    if (!m_finds->GetPaneOfControl (control).empty())
    {
        return m_finds->GetPaneOfControl (control);
    }

    for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
    {
        for (const IDxuiControl * part : GetPaneControls (each->GetId()))
        {
            if (part == control)
            {
                return each->GetId();
            }
        }
    }

    for (const std::wstring & pane : DebuggerLayout::GetPaneIds())
    {
        for (const IDxuiControl * part : GetPaneControls (pane))
        {
            if (part == control)
            {
                return pane;
            }
        }
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsRoutable
//
//  Whether an event now being routed may reach a control: an event from this
//  window reaches the controls still here, one from a floating window only
//  the controls of its pane.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsRoutable (const IDxuiControl * control) const
{
    return m_floating->IsRoutable (GetPaneOfControl (control));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetFocused
//
//  A floating window keeps its own focus: the control last pressed in it.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DebuggerWindow::GetFocused() const
{
    return m_floating->IsRoutedToFloat() ? m_floating->GetRoutedFocus() : m_focusMgr.GetFocusedControl();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SetFocusedControl
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SetFocusedControl (IDxuiControl * control)
{
    if (!m_floating->IsRoutedToFloat())
    {
        m_focusMgr.SetFocused (control);
        return;
    }

    m_floating->SetRoutedFocus (control);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetRoutingHwnd
//
////////////////////////////////////////////////////////////////////////////////

HWND DebuggerWindow::GetRoutingHwnd() const
{
    HWND  hwnd = m_floating->GetRoutedHwnd();



    return (hwnd != nullptr) ? hwnd : GetHwnd();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteDockKey
//
//  Docking from the keyboard (FR-042): Shift+F10 or the menu key opens Dock To
//  for the focused pane, and Alt+Shift with an arrow moves it into the group
//  that way.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteDockKey (const DxuiKeyEvent & ev)
{
    std::wstring     pane    = GetPaneOfFocus();
    IDxuiControl   * focused = GetFocused();
    RECT             bounds  = {};
    DxuiDockSide     side    = DxuiDockSide::Left;



    if (pane.empty())
    {
        return false;
    }

    //  The menu opens at the focused control of the window the key came from,
    //  a floating pane's own when it came from one.
    if (ev.vk == VK_APPS || (ev.vk == VK_F10 && ev.shift && !ev.ctrl && !ev.alt))
    {
        bounds = (focused != nullptr) ? focused->GetBounds() : RECT {};
        ShowDockToMenu (pane, POINT { bounds.left, bounds.top });
        return true;
    }

    if (!ev.alt || !ev.shift || ev.ctrl)
    {
        return false;
    }

    switch (ev.vk)
    {
    case VK_LEFT:  side = DxuiDockSide::Left;   break;
    case VK_RIGHT: side = DxuiDockSide::Right;  break;
    case VK_UP:    side = DxuiDockSide::Top;    break;
    case VK_DOWN:  side = DxuiDockSide::Bottom; break;
    default:       return false;
    }

    (void) m_dockSite->MovePaneByArrow (pane, side);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnKey
//
//  A key moves the caret of a memory view, or the focus onto one, so the
//  tip of the byte at the caret is updated after every press. A key that moves
//  the focus into a code view makes it the one the cursor keys act on.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = RouteKey (ev);



    if (ev.kind == DxuiKeyEventKind::Down)
    {
        NoteCodeFocus();
        ShowCaretTip();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowCaretTip
//
//  A control focused by the keyboard opens the tip of the part the keyboard
//  is on after the open delay, as the pointer's tip over that part does: in
//  a memory view the byte at the caret, on a toolbar the focused button, in
//  the heat map the cell framed by the keys. The tip opens in the window the
//  key came from, a floating pane's included. A
//  move of the focus to a part without a tip closes the tip.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowCaretTip()
{
    int64_t          now     = (int64_t) GetTickCount64();
    IDxuiControl   * focused = GetFocused();
    DxuiTip          tip;
    bool             found   = false;
    RECT             part    = {};
    POINT            point   = {};



    found = focused != nullptr && focused->IsFocusCueVisible() && !IsAnyMenuOpen();

    if (found && !m_memoryGroup->TryGetCaretTip (focused, tip))
    {
        part  = focused->GetKeyboardPartRect();
        point = POINT { (part.left + part.right) / 2, (part.top + part.bottom) / 2 };
        found = !IsRectEmpty (&part) && TryGetRoutedTip (point, tip);

        //  The tip is placed against the part, wherever the pointer is.
        tip.anchor      = found ? part : tip.anchor;
        tip.placement   = DxuiTip::Placement::AtAnchor;
        tip.isImmediate = false;
    }

    if (found)
    {
        GetRoutedTips().Show (tip, POINT { tip.anchor.left, tip.anchor.bottom }, now);
        m_tips->NoteKeyTip();
        m_isCaretTipUp = true;
    }
    else if (m_isCaretTipUp)
    {
        GetRoutedTips().Hide (now);
        m_isCaretTipUp = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteConsolePaste
//
//  Ctrl+V or Shift+Insert in the console's output pastes into the command
//  line, which takes the focus, as typing there does.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteConsolePaste (const DxuiKeyEvent & ev)
{
    DxuiTextInput  * box     = m_consolePane->GetCommandLine().GetBox();
    bool             isPaste = (ev.vk == 'V' && ev.ctrl && !ev.alt && !ev.shift) || (ev.vk == VK_INSERT && ev.shift && !ev.ctrl && !ev.alt);



    if (ev.kind != DxuiKeyEventKind::Down || !isPaste || GetFocused() != m_consolePane->GetOutput().GetView() || !box->IsVisible())
    {
        return false;
    }

    SetFocusedControl (box);
    (void) box->InvokeCommand (DxuiStandardCommand::Paste);
    Invalidate();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteKey
//
//  Enter in a box submits it. The text input has no submit event of its own,
//  so the window catches Enter before the focused box would ignore it.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteKey (const DxuiKeyEvent & ev)
{
    IDxuiControl  * focused = GetFocused();
    bool            handled = false;



    m_isAfterDialog = false;

    if (ev.kind == DxuiKeyEventKind::Down || ev.kind == DxuiKeyEventKind::Char)
    {
        m_openingFocus.OnUserInput();
        m_stopFocus.OnInput (IsCommandPane (GetPaneOfFocus()));
    }

    //  A key can scroll, step or resize what the operand tip lies over, so
    //  the tip goes; new rows or the next move of the pointer bring it back.
    if (ev.kind == DxuiKeyEventKind::Down)
    {
        m_operandTips->Hide();
    }

    //  Ctrl pressed or let go over a symbol turns the link cursor on or off
    //  without waiting for the pointer to move.
    if (ev.vk == VK_CONTROL && (ev.kind == DxuiKeyEventKind::Down || ev.kind == DxuiKeyEventKind::Up))
    {
        RefreshCursor();
        m_isCursorRefreshDue = true;
    }

    //  Escape cancels a pane's drag, as in Visual Studio, and every pane
    //  stays where it was.
    if (m_floating->GetRoutingPane().empty() && m_dockSite->OnDragKey (ev))
    {
        return true;
    }

    if (RouteMenuKey (ev) || RouteConsolePaste (ev))
    {
        return true;
    }

    //  The second key of a chord goes to the key scheme before any box or
    //  list, so the 1 of Ctrl+Alt+M, 1 opens Memory 1 rather than typing,
    //  and the character it would type goes too.
    if (ev.kind == DxuiKeyEventKind::Down && GetKeyRouter().IsKeyPrefixPending())
    {
        m_swallowChordChar = ev.vk != VK_CONTROL && ev.vk != VK_MENU && ev.vk != VK_SHIFT;
        (void) GetKeyRouter().RouteMappedKey (ev);
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Char && m_swallowChordChar)
    {
        m_swallowChordChar = false;
        return true;
    }

    //  The menu bar takes the keys while one of its menus is open, and Alt
    //  with a letter opens the menu it marks.
    if (RouteMenuBarKey (ev, handled))
    {
        return handled;
    }

    //  A pane's color key, while it is up, closes on Escape.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && m_colorKeys->IsShown())
    {
        m_colorKeys->Hide();
        return true;
    }

    //  The zoom panel, while open, takes Escape to close.
    if (m_windowZoom.IsOpen() && ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE)
    {
        CloseZoomPopup();
        return true;
    }

    //  While a replay runs, Escape stops it where it has reached.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && TryStopReplay())
    {
        return true;
    }

    //  While a HISTORY SAVE runs, Escape cancels it, wherever the focus is.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && !ev.shift && !ev.ctrl && !ev.alt && TryCancelTraceSave())
    {
        return true;
    }

    //  While a HISTORY FIND typed in the console runs, Escape cancels it,
    //  wherever the focus is.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && !ev.shift && !ev.ctrl && !ev.alt && m_consolePane->TryCancelFind())
    {
        return true;
    }

    //  A pane's own box being edited, such as a breakpoint's name, a watch, a
    //  register or a heat map range, takes every key; and a pane's list with
    //  the focus takes its own keys, as F2 and Ctrl+Z in the registers, stack,
    //  watches and breakpoints.
    for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
    {
        if (each->RouteEditKey (ev, focused))
        {
            return true;
        }
    }

    //  Ctrl+G goes to an address: in a code view through a box for one, in
    //  a Memory window through its Address box.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == 'G' && ev.ctrl && !ev.shift && !ev.alt && GoToAddressInPane())
    {
        return true;
    }

    //  Shift+Esc closes the pane that has the focus, as in Visual Studio.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && ev.shift && !ev.ctrl && !ev.alt && ClosePaneOfFocus())
    {
        return true;
    }

    if (m_finds->RouteKey (ev, handled))
    {
        return handled;
    }

    if (RouteBoxKey (ev, handled))
    {
        return handled;
    }

    if (ev.kind == DxuiKeyEventKind::Down && RouteDockKey (ev))
    {
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_RETURN)
    {
        for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
        {
            if (each->SubmitTextBox (dynamic_cast<DxuiTextInput *> (focused)))
            {
                return true;
            }
        }
    }

    //  A floating window types into its own focused control.
    if (ev.kind == DxuiKeyEventKind::Char && !m_floating->GetRoutingPane().empty())
    {
        return focused != nullptr && focused->OnKey (ev);
    }

    //  Only the box this window's focus is on types. A box focused in a
    //  floating window keeps its own focused flag after a click back here.
    if (ev.kind == DxuiKeyEventKind::Char)
    {
        return IsTextBox (focused) && focused->OnKey (ev);
    }

    //  Ctrl+Plus, Ctrl+Minus and Ctrl+0 size the panes' text, or zoom the
    //  content of a pane with a zoom apart from the text while it has the
    //  focus.
    if (ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt)
    {
        switch (ev.vk)
        {
        case VK_OEM_PLUS:  case VK_ADD:       StepFocusedZoom (+1);              return true;
        case VK_OEM_MINUS: case VK_SUBTRACT:  StepFocusedZoom (-1);              return true;
        case '0':          case VK_NUMPAD0:   ResetFocusedZoom();                return true;
        default:                                                                 break;
        }
    }

    if (ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt && m_code->ScrollCodeAtEdge (ev.vk, focused))
    {
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt && !ev.shift && m_code->SelectCodeViewEdge (ev.vk, focused))
    {
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down && TryTabToClickedPane (ev))
    {
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down)
    {
        handled = (focused != nullptr) && focused->OnKey (ev);

        //  Ctrl+C and Ctrl+A copy and select in a pane whose own keys do not
        //  take them, as its Edit menu does.
        if (!handled && focused != nullptr && ev.ctrl && !ev.alt && !ev.shift && (ev.vk == 'C' || ev.vk == 'A'))
        {
            handled = focused->InvokeCommand (ev.vk == 'C' ? DxuiStandardCommand::Copy : DxuiStandardCommand::SelectAll);
        }

        if (!handled && ev.vk == VK_TAB && m_floating->GetRoutingPane().empty())
        {
            //  Panes show, hide and move between one Tab and the next, so the
            //  order is taken from the layout as it stands now.
            m_focusMgr.Rebuild();
            m_focusMgr.HandleKey (ev.shift ? DxuiFocusKey::ShiftTab : DxuiFocusKey::Tab);
            handled = true;
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetTextBoxAt
//
//  The text box under a point in the window the event came from: the command
//  line, a pane's box, a find widget's box, or the box of a list cell being
//  edited, as a new watch's.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTextInput * DebuggerWindow::GetTextBoxAt (POINT clientPx) const
{
    std::vector<DxuiTextInput *>  boxes = { m_consolePane->GetCommandLine().GetBox() };



    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        std::ranges::copy (pane->GetTextBoxes(), std::back_inserter (boxes));
    }

    for (IDxuiControl * control : m_finds->GetPressTargets())
    {
        if (DxuiTextInput * box = dynamic_cast<DxuiTextInput *> (control); box != nullptr)
        {
            boxes.push_back (box);
        }
    }

    for (DxuiTextInput * box : boxes)
    {
        if (box != nullptr && IsRoutable (box) && box->IsVisible() && box->HitTest (clientPx.x, clientPx.y))
        {
            return box;
        }
    }

    for (DxuiListView * list : GetLists())
    {
        DxuiEditableGrid  * grid = dynamic_cast<DxuiEditableGrid *> (list);

        if (grid != nullptr && grid->IsEditing() && IsRoutable (grid) && grid->IsVisible() && grid->GetEditor().HitTest (clientPx.x, clientPx.y))
        {
            return &grid->GetEditor();
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsOverPaneContent
//
//  Whether a point is on a pane's content, below its tab or title, in the
//  window the pane is docked in or floats in. An auto-hidden pane's content
//  is hidden with the bounds it had when docked, which can cover its edge
//  tab, so hidden content is never under the point.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsOverPaneContent (const std::wstring & pane, POINT clientPx) const
{
    const DxuiDockSite  * site    = m_floating->GetRoutingPane().empty() ? m_dockSite : m_floating->FindSite (pane);
    IDxuiControl        * content = (site != nullptr) ? site->GetPaneContent (pane) : nullptr;



    return content != nullptr && content->IsVisible() && DxuiDockSite::Contains (content->GetBounds(), clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowTextBoxMenu
//
//  A box takes the focus on a right-click, as an edit control does, with its
//  selection left as it is for the menu to act on.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowTextBoxMenu (DxuiTextInput & box, POINT clientPx)
{
    DxuiHwndSource  * host = GetMenuHost();



    GetRoutedTooltip().HideImmediate();

    if (!box.IsFocused())
    {
        SetFocusedControl (&box);
    }

    if (host != nullptr)
    {
        DxuiContextMenu::Show (*host, clientPx.x, clientPx.y, DxuiContextMenu::MakeEditItems (box));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DebuggerWindow::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  sash = (m_dockSite != nullptr) ? m_dockSite->GetCursorForPoint (clientPx) : nullptr;



    if (sash != nullptr)
    {
        return sash;
    }

    //  The find widget floats over its pane's text: the I-beam over its box,
    //  and the arrow over its buttons and the rest of it, not the text's
    //  I-beam beneath.
    if (LPCWSTR cursor = m_finds->GetCursor (clientPx); cursor != nullptr)
    {
        return cursor;
    }

    //  With Ctrl down, a symbol a click would go to the definition of is a
    //  link. The key's state now, not the state of the message being
    //  handled, so a Ctrl pressed with the pointer at rest is seen.
    if ((DxuiInputState::GetAsyncKeyState (VK_CONTROL) & 0x8000) != 0)
    {
        Word  address = 0;
        int   fileId  = -1;
        int   line    = 0;



        if (TryGetDefinitionAt (clientPx, address) || TryGetMacroDefinitionAt (clientPx, fileId, line))
        {
            return IDC_HAND;
        }
    }

    //  A code view's glyph margin and the lanes of its branch arrows are not
    //  text, though they lie among the code's cells.
    if (m_code->GetArrows().IsOverArrowsOrGutter (clientPx) || m_pcode->GetArrows().IsOverArrowsOrGutter (clientPx))
    {
        return IDC_ARROW;
    }

    for (DxuiListView * list : GetLists())
    {
        if (!list->IsVisible() || !IsRoutable (list))
        {
            continue;
        }

        LPCWSTR  cursor = list->AsControl().GetCursorForPoint (clientPx);

        if (cursor != nullptr)
        {
            return cursor;
        }
    }

    return ControlTreeWalk::GetCursorOutsideLists (*this, clientPx, GetLists());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GoToAddressInPane
//
//  Ctrl+G in the pane with the focus: in a code view a box takes an
//  address and the view goes there; a Memory window's Address box takes the
//  focus. False in any other pane, so the key goes on to the scheme.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::GoToAddressInPane()
{
    std::wstring                 pane     = GetFocusPane();
    bool                         isCode   = false;
    std::optional<std::wstring>  text;
    std::string                  space;
    std::wstring                 problem;
    Word                         address  = 0;
    bool                         hasBanks = m_latest.Get() != nullptr && m_latest.Get()->hasBanks;



    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        isCode = isCode || pane == DebuggerLayout::GetCodePaneId (view);
    }

    if (!isCode)
    {
        return FindPane (pane) != nullptr && FindPane (pane)->OnGoToKey();
    }

    text = RunTextDialog (L"Go to", L"Address", hasBanks ? L"A hex address, PC, a symbol, or BANK2:3000" : L"A hex address, PC, or a symbol",
                          [this, hasBanks] (const std::wstring & typed, std::wstring & error)
    {
        std::string  ignoredSpace;
        Word         ignored = 0;
        bool         isOk    = GoToAddressText::TryParseSpaceGoTo (typed, m_latest.Get(), ignoredSpace, ignored, error);



        if (error.empty())
        {
            error = hasBanks ? L"Type a hex address such as 0300, PC, or a symbol's name. For one bank, type BANK2:3000, SYSTEM:A000, or ROM:F000."
                             : L"Type a hex address such as 0300, PC, or a symbol's name.";
        }

        return isOk;
    });

    if (text.has_value() && GoToAddressText::TryParseSpaceGoTo (*text, m_latest.Get(), space, address, problem))
    {
        m_code->ShowCode (address, space);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RefreshCursor
//
//  The cursor for where the pointer is now, set at once, while the pointer
//  is over the window.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RefreshCursor()
{
    HWND     hwnd   = GetHwnd();
    POINT    point  = {};
    RECT     client = {};
    LPCWSTR  cursor = nullptr;



    if (hwnd == nullptr || !GetCursorPos (&point) || !ScreenToClient (hwnd, &point) || !GetClientRect (hwnd, &client) || !PtInRect (&client, point))
    {
        return;
    }

    cursor = GetCursorForPoint (point);
    SetCursor (LoadCursorW (nullptr, (cursor != nullptr) ? cursor : IDC_ARROW));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TryTabToClickedPane
//
//  Tab after a press that activated a pane moves to the pane's first stop,
//  unless the press focused one of the pane's stops other than its title
//  bar: then Tab moves on from that stop. Any other key clears the pane.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TryTabToClickedPane (const DxuiKeyEvent & ev)
{
    std::wstring  pane = std::move (m_clickedPane);



    m_clickedPane.clear();

    if (pane.empty() || ev.vk != VK_TAB || ev.shift || ev.ctrl || ev.alt || !m_floating->GetRoutingPane().empty())
    {
        return false;
    }

    m_focusMgr.Rebuild();

    for (size_t i = 0; i < m_focusMgr.GetTabOrderCount(); i++)
    {
        if (m_focusMgr.GetTabOrderAt (i) == GetFocused() && dynamic_cast<DxuiTabGroup *> (GetFocused()) == nullptr)
        {
            return false;
        }
    }

    for (size_t i = 0; i < m_focusMgr.GetTabOrderCount(); i++)
    {
        IDxuiControl  * control = m_focusMgr.GetTabOrderAt (i);

        if (GetPaneOfControl (control) == pane)
        {
            FocusControl (control);
            control->OnFocusEntered (true);
            return true;
        }
    }

    return false;
}
