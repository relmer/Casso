#include "Pch.h"

#include "Ui/Debugger/Panes/DisassemblyViewPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/HistoryBand.h"
#include "Ui/Debugger/Panes/CodeEditCommands.h"
#include "Ui/Debugger/Panes/CodeViewFind.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DisassemblyGutter.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"

#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::DisassemblyViewPane
//
////////////////////////////////////////////////////////////////////////////////

DisassemblyViewPane::DisassemblyViewPane (const DebuggerPaneParts & parts, DisassemblyGroup & group, int view, MemoryWindowGroup & memory) :
    m_windowHost    (parts.windowHost),
    m_paneWindow    (parts.window),
    m_paneLayout    (parts.layout),
    m_paneBars      (parts.bars),
    m_paneRouting   (parts.routing),
    m_paneNavigator (parts.navigator),
    m_paneCommands  (parts.commands),
    m_memory        (memory),
    m_latest        (parts.latest),
    m_group         (group),
    m_view          (view),
    m_id            (DebuggerLayout::GetCodePaneId (view)),
    m_bar           (parts, m_id, L"Disassembly options")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & DisassemblyViewPane::GetId() const
{
    return m_id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DisassemblyViewPane::GetTitle() const
{
    return std::format (L"Disassembly {}", m_view + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetTabTitle
//
//  The first view's tab has no number, as it is the only view by default.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DisassemblyViewPane::GetTabTitle() const
{
    return (m_view == 0) ? std::wstring (L"Disassembly") : GetTitle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetStopFocusRank
//
//  At a stop the focus moves to the active view, unless another pane has a
//  higher rank, such as a BASIC program stopped in.
//
////////////////////////////////////////////////////////////////////////////////

int DisassemblyViewPane::GetStopFocusRank() const
{
    return (m_group.GetActive() == m_view) ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::CreateControls
//
//  The first view's history band has its place in history and a Go live
//  link.
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::CreateControls()
{
    DxuiPanel  & parent = m_paneWindow;



    m_list   = parent.CreateChild<DxuiListView>();
    m_banner = parent.CreateChild<DxuiInfoBar>();
    m_bar.Create();

    m_banner->SetSeverity (DxuiInfoBar::Severity::Info);
    m_banner->SetVisible  (false);

    m_find = std::make_unique<CodeViewFind> (*m_list, m_group.GetOptions(),
                                             [this] { return GetFindLines(); },
                                             [this] (bool isTop) { return GetFindStart (isTop); },
                                             [this] (Word address) { SelectFound (address); },
                                             [this] (int fileId, int line, std::wstring & text) { return m_group.GetSourceText().TryGet (fileId, line, text); },
                                             [this] { RequestFindLines(); });

    if (m_view == 0)
    {
        m_historyBand = parent.CreateChild<HistoryBand>();
        m_historyBand->SetOnGoLive ([this] { m_paneNavigator.GoLive(); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetFindView
//
////////////////////////////////////////////////////////////////////////////////

IDxuiFindTarget * DisassemblyViewPane::GetFindView() const
{
    return m_find.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetFindLines
//
//  The paused machine's lines for the whole address space; none while it
//  runs, when the find searches the rows on screen. A view in a memory
//  space searches that space's lines.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const std::vector<DebuggerViewSnapshot::CodeLine>> DisassemblyViewPane::GetFindLines() const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (snapshot == nullptr || !snapshot->isPaused)
    {
        return nullptr;
    }

    return snapshot->codeSpace[(size_t) m_view].empty() ? snapshot->codeFind : snapshot->codeSpaceFind[(size_t) m_view];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::RequestFindLines
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::RequestFindLines()
{
    IDebuggerWindowHost  * host = m_windowHost;



    if (host != nullptr)
    {
        host->RequestDebuggerFindText();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::ApplyFind
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::ApplyFind()
{
    if (m_find != nullptr)
    {
        m_find->ApplyLines();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetFindStart
//
//  The selected instruction's address, or the top line's with isTop set;
//  none for a view with no lines.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> DisassemblyViewPane::GetFindStart (bool isTop) const
{
    const std::vector<DebuggerViewSnapshot::CodeLine>  & lines = m_group.GetCodeLines (m_view);
    int                                                  line  = isTop ? 0 : m_group.GetCodeLineOfRow (m_view, m_list->GetSelectedRow());



    if (line < 0 || (size_t) line >= lines.size())
    {
        return lines.empty() ? std::nullopt : std::optional<Word> (lines.front().address);
    }

    return lines[(size_t) line].address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::SelectFound
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::SelectFound (Word address)
{
    IDebuggerWindowHost  * host = m_windowHost;



    m_group.SetActive     (m_view);
    m_group.SetFindSelect (m_view, address);

    if (host != nullptr)
    {
        host->SelectDebuggerCode (m_view, address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::Configure
//
//  The bar is the viewing options as check boxes, as Visual Studio's are. A
//  breakpoint is set from the gutter (DisassemblyGutter), as in an editor;
//  the rest of the view is TEXT (FR-076): a drag selects characters, a
//  double-click selects the word under the pointer, and Ctrl+C copies what
//  is selected -- a double-click never touches a breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::Configure()
{
    DxuiToolbar  * bar = m_bar.GetBar();



    bar->SetTextRenderer  (m_paneWindow.GetTextRenderer());
    bar->SetPopupHost     (m_paneWindow.GetPopupHost());
    bar->SetCompact       (true);
    bar->SetPaneTextInset (true);
    SetBarEntries();
    bar->SetVisible       (false);

    //  A code row selected selects its line in the source pane (FR-054).
    m_list->SetOnSelectionChanged ([this] (int row) { m_group.OnRowSelected (m_view, row); });

    DisassemblyCells::Configure (*m_list);

    m_list->SetActivateOnDoubleClick (true);
    m_list->SetTextSelection         (true);
    m_list->SetOwnerWindow           (m_paneRouting.GetOwnerHwnd());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::SetBarEntries
//
//  The bank list first, on a machine with banks, then the viewing options
//  and Find.
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::SetBarEntries()
{
    std::vector<DxuiToolbar::Entry>  entries = m_group.BuildBarEntries();
    std::shared_ptr<DxuiCommand>     command = std::make_shared<DxuiCommand>();
    DxuiToolbar::Entry               bank;



    if (!m_bankWords.empty())
    {
        command->id              = kBankEntry;
        command->label           = L"Bank";
        command->tip             = L"Disassemble the memory mapped now, or one bank";
        command->labelText       = [this] { return BankList::GetLabel (m_group.GetSpace (m_view)); };
        command->widestLabelText = [] { return BankList::GetLabel (std::string()); };

        bank.command = command;
        bank.kind    = DxuiToolbar::Kind::DropDown;
        bank.group   = 1;
        entries.insert (entries.begin(), std::move (bank));
    }

    entries.push_back (m_paneBars.GetFindEntry (GetId()));
    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::ApplyBanks
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::ApplyBanks (const DebuggerViewSnapshot & snapshot)
{
    std::vector<std::string>  words    = snapshot.hasBanks ? BankList::GetWords (snapshot.spaces) : std::vector<std::string>();
    bool                      isShown  = !m_bankWords.empty();



    if (words == m_bankWords)
    {
        return;
    }

    m_bankWords = words;

    if (isShown != !words.empty())
    {
        SetBarEntries();
        m_paneLayout.RelayoutDock();
    }

    m_bar.GetBar()->SetDropDownItems (kBankEntry, BankList::BuildItems (snapshot.spaces,
                                                                        [this] { return m_group.GetSpace (m_view); },
                                                                        [this] (const std::string & word) { m_group.SetSpace (m_view, word); }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::TryGetOpened
//
//  The first view is always open.
//
////////////////////////////////////////////////////////////////////////////////

bool DisassemblyViewPane::TryGetOpened (bool & isOpened) const
{
    if (m_view == 0)
    {
        return false;
    }

    isOpened = m_group.IsOpen (m_view);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::RequestOpen
//
//  A view opened from the View menu starts at the PC.
//
////////////////////////////////////////////////////////////////////////////////

bool DisassemblyViewPane::RequestOpen()
{
    IDebuggerWindowHost         * host     = m_windowHost;
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (m_view > 0 && host != nullptr)
    {
        host->SetDebuggerCodeAddress ((snapshot != nullptr) ? snapshot->pc : (Word) 0, m_view);
    }

    return m_view > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

bool DisassemblyViewPane::RequestClose()
{
    IDebuggerWindowHost  * host = m_windowHost;



    if (m_view > 0 && host != nullptr)
    {
        host->CloseDebuggerCodeView (m_view);
    }

    return m_view > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::AddToDock
//
//  The toolbar, a place PlaceBar fills, over the lines; the first view has
//  its history band between them while the machine is back in history.
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);

    if (m_historyBand != nullptr)
    {
        m_frame->AddPart (m_historyBand, [this] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (HistoryBand::GetHeightDip (DensePaneList::kRowDip)); },
                          [this] { return HistoryBand::IsShown (m_historyBand->GetStatus()); });
    }

    m_frame->AddPart (m_banner,
                      [this] (int width, const DxuiDpiScaler & scaler) { return (int) m_banner->GetPreferredHeightPx ((float) width, scaler); },
                      [this] { return m_isBannerShown; });
    m_frame->AddPart (m_list);

    dock.AddPane (GetId(), GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DisassemblyViewPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::SetStaleText
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::SetStaleText (const std::wstring & text)
{
    bool  isShown = !text.empty();



    if (text == m_banner->GetText() && isShown == m_isBannerShown)
    {
        return;
    }

    m_banner->SetText (text);
    m_isBannerShown = isShown;

    if (m_frame != nullptr)
    {
        m_frame->Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetStaleText
//
//  A debug file has source lines and labels; a symbol file has labels
//  alone.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DisassemblyViewPane::GetStaleText (const std::vector<std::string> & names, bool isDebugFileStale)
{
    std::vector<std::string>  symbols  = names;
    std::string               text;
    std::string               joined;



    if (isDebugFileStale && !symbols.empty())
    {
        text = std::format ("The program in memory doesn't match {}, so its source lines and labels are hidden.", symbols.front());
        symbols.erase (symbols.begin());
    }

    for (size_t i = 0; i < symbols.size(); i++)
    {
        joined += (i == 0) ? "" : (i + 1 == symbols.size()) ? " or " : ", ";
        joined += symbols[i];
    }

    if (!symbols.empty())
    {
        text += text.empty() ? "" : "\n";
        text += std::format ("The program in memory doesn't match {}, so {} labels are hidden.", joined, (symbols.size() == 1) ? "its" : "their");
    }

    return TextEncoding::NarrowToWide (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DisassemblyViewPane::GetControls() const
{
    return { m_bar.GetSlot(), m_bar.GetBar(), m_banner, m_list };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::GetColorKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> DisassemblyViewPane::GetColorKey() const
{
    return PaneColorKeySpec { m_bar.GetSlot(), ColorLegend::Pane::Disassembly, nullptr };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::RouteBarMouse
//
//  The bar, then the history band, whose Go live link takes a press.
//
////////////////////////////////////////////////////////////////////////////////

bool DisassemblyViewPane::RouteBarMouse (const DxuiMouseEvent & ev)
{
    if (m_bar.RouteMouse (ev))
    {
        return true;
    }

    return m_historyBand != nullptr && m_historyBand->IsVisible() && DxuiDockSite::Contains (m_historyBand->GetBounds(), ev.positionDip) &&
           m_paneRouting.IsBarRouted (GetId()) && m_historyBand->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::AddMenuItems
//
//  In groups: running to the line, its breakpoint, copying and showing it in
//  memory (FR-084: the instruction's operand, resolved through its
//  addressing mode, or the line's address, one row for each memory pane
//  open), then the line's edits. A source or label row's menu is the menu of
//  the instruction below it. A line in a bank that isn't mapped has nothing
//  that sets the PC or stops at it by its address alone.
//
////////////////////////////////////////////////////////////////////////////////

bool DisassemblyViewPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    int                           index    = m_group.GetMenuLineOfRow (m_view, row);
    RECT                          bounds   = m_list->GetBounds();
    int                           column   = DensePaneList::GetColumnAt (m_list, m_paneRouting.GetLastPressPx().x - bounds.left);



    if (list != m_list)
    {
        return false;
    }

    if (index < 0)
    {
        return true;
    }

    const DebuggerViewSnapshot::CodeLine  & line       = m_group.GetCodeLines (m_view)[(size_t) index];
    Word                                    at         = line.address;
    Word                                    written    = at;
    auto                                    breakpoint = std::ranges::find_if (snapshot->breakpoints, [at, &line, snapshot] (const DebuggerViewSnapshot::BreakpointLine & each)
                                                                               { return each.address == at && each.info.processor == snapshot->processor && each.info.space.IsInScope (line.space); });



    if (line.isMapped)
    {
        items.push_back ({ L"Run to cursor", [this, at] { m_paneCommands.RunAction (RunActions::GetRunToCursor (at, m_latest.GetProcessor())); } });
    }

    if (snapshot->isPaused && line.isMapped && DisassemblyOptions::CanTakeBreakpoint (line))
    {
        items.push_back ({ L"Set next statement", [this, at] { m_group.GetGutter().SetNextStatement (at); } });
    }

    items.push_back ({ L"Show next statement", [this] { m_paneNavigator.GoToCode (std::nullopt); } });
    items.push_back (PaneMenu::MakeSeparator());

    if (line.hasBreakpoint)
    {
        PaneMenu::AddBreakpointRows (items, line.isEnabled, nullptr,
                                     (breakpoint == snapshot->breakpoints.end()) ? std::function<void (bool)>()
                                         : [this, id = breakpoint->id] (bool enable) { m_paneCommands.RunAction (BreakpointActions::GetEnableBreakpoint (id, enable, m_latest.GetMode())); },
                                     [this, line] { m_paneCommands.RunAction (BreakpointActions::GetToggleBreakpoint (*m_latest.Get(), line, m_latest.GetMode())); });
    }
    else if (DisassemblyOptions::CanTakeBreakpoint (line))
    {
        PaneMenu::AddBreakpointRows (items, std::nullopt,
                                     [this, line] { m_paneCommands.RunAction (BreakpointActions::GetToggleBreakpoint (*m_latest.Get(), line, m_latest.GetMode())); },
                                     nullptr, nullptr);
    }

    items.push_back (PaneMenu::MakeSeparator());
    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });

    if (column >= (int) DisassemblyCells::kInstructionColumn && line.z80Operand.has_value())
    {
        written = *line.z80Operand;
        AddShowZ80InItems (written, line.operandMemory, items);
    }
    else if (snapshot->processor == DebugProcessor::Z80)
    {
        AddShowZ80InItems (at, line.memory, items);
    }
    else if (column >= (int) DisassemblyCells::kInstructionColumn && !line.memoryOperand.empty())
    {
        written = PaneMenuRows::GetOperandAddress (line.memoryOperand).value_or (at);
        m_memory.AddShowInItems (TextEncoding::NarrowToWide (line.shownOperand), line.memoryOperand, items);
    }
    else
    {
        m_memory.AddShowInItems (std::format (L"${:04X}", at), BankList::GetAddressText (line.commandSpace, at), items);
    }

    PaneMenuRows::AddFindWriter (m_latest, m_paneCommands, written, items, snapshot->processor);

    items.push_back (PaneMenu::MakeSeparator());
    m_group.GetEdits().AddItems (m_view, line, row, items);

    if (m_view > 0)
    {
        items.push_back (PaneMenu::MakeSeparator());
        items.push_back ({ std::format (L"Close Disassembly {}", m_view + 1), [this] { (void) RequestClose(); } });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyViewPane::AddShowZ80InItems
//
//  The memory panes have 6502 addresses, so there are no rows for memory the
//  6502 has no address for.
//
////////////////////////////////////////////////////////////////////////////////

void DisassemblyViewPane::AddShowZ80InItems (Word address, std::optional<Word> memory, PaneMenuItems & items)
{
    if (memory.has_value())
    {
        m_memory.AddShowInItems (std::format (L"${:04X}", address), std::format ("{:04X}", *memory), items);
    }
}
