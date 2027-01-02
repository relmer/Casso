#include "Pch.h"

#include "Ui/Debugger/Panes/UndoListPanes.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/RunActions.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/FlagsDialog.h"
#include "Ui/Debugger/HistoryBand.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/TextDialog.h"
#include "Ui/Debugger/UndoBarCommands.h"
#include "Ui/Debugger/UndoText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::UndoListPane
//
////////////////////////////////////////////////////////////////////////////////

UndoListPane::UndoListPane (const DebuggerPaneParts & parts, std::wstring id, std::wstring title, ColorLegend::Pane legend) :
    m_paneWindow  (parts.window),
    m_paneLayout  (parts.layout),
    m_paneRouting (parts.routing),
    m_id          (id),
    m_title       (std::move (title)),
    m_legend      (legend),
    m_bar         (parts, std::move (id), L"Undo commands")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::~UndoListPane
//
////////////////////////////////////////////////////////////////////////////////

UndoListPane::~UndoListPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void UndoListPane::CreateControls()
{
    m_list = CreateList();
    m_bar.Create();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::CreateList
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView * UndoListPane::CreateList()
{
    return m_paneWindow.CreateChild<DxuiListView>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::Configure
//
//  Undo and Redo, each tip quoting the edit it would act on.
//
////////////////////////////////////////////////////////////////////////////////

void UndoListPane::Configure()
{
    UndoBarCommands::Handlers  handlers;



    handlers.dispatch  = [this] (int id) { Undo (id == UndoBarCommands::kRedo); m_paneLayout.Repaint(); };
    handlers.isEnabled = [this] (int id) { return CanUndo (id == UndoBarCommands::kRedo); };
    handlers.getTip    = [this] (int id)
    {
        bool  redo = id == UndoBarCommands::kRedo;

        return CanUndo (redo) ? UndoText::GetLabel (redo, GetUndoText (redo)) : std::wstring();
    };

    m_commands = std::make_unique<UndoBarCommands> (std::move (handlers));

    m_bar.Configure();
    m_bar.GetBar()->SetEntries (m_commands->BuildEntries());

    m_list->SetActivateOnDoubleClick (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::AddToDock
//
//  The bar, a place PlaceBar fills, over the list.
//
////////////////////////////////////////////////////////////////////////////////

void UndoListPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    AddMiddleParts (*m_frame);
    m_frame->AddPart (m_list);

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * UndoListPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::GetColorKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> UndoListPane::GetColorKey() const
{
    return PaneColorKeySpec { m_bar.GetSlot(), m_legend, nullptr };
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::AddUndoItems
//
////////////////////////////////////////////////////////////////////////////////

void UndoListPane::AddUndoItems (PaneMenuItems & items)
{
    if (CanUndo (false))
    {
        items.push_back ({ UndoText::GetLabel (false, GetUndoText (false)), [this] { Undo (false); } });
    }

    if (CanUndo (true))
    {
        items.push_back ({ UndoText::GetLabel (true, GetUndoText (true)), [this] { Undo (true); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoListPane::IsPressRightOf
//
//  Whether the last press landed at or right of a cell's text, in a row of
//  the list.
//
////////////////////////////////////////////////////////////////////////////////

bool UndoListPane::IsPressRightOf (int row, size_t column) const
{
    RECT  cell = {};
    RECT  list = m_list->GetBounds();



    return m_list->GetCellTextRectPx (row, column, cell) && m_paneRouting.GetLastPressPx().x - list.left >= cell.left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::ValueEditPane
//
////////////////////////////////////////////////////////////////////////////////

ValueEditPane::ValueEditPane (const DebuggerPaneParts & parts, std::wstring id, std::wstring title, ColorLegend::Pane legend) :
    UndoListPane (parts, std::move (id), std::move (title), legend),
    m_paneScaler (parts.scaler),
    m_paneWindow (parts.window),
    m_paneReplies (parts.replies),
    m_paneLayout (parts.layout),
    m_paneRouting (parts.routing),
    m_paneFocus (parts.focus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::~ValueEditPane
//
////////////////////////////////////////////////////////////////////////////////

ValueEditPane::~ValueEditPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::CreateOverlays
//
//  The value box, drawn over its row.
//
////////////////////////////////////////////////////////////////////////////////

void ValueEditPane::CreateOverlays()
{
    m_editor = m_paneWindow.CreateChild<DxuiTextInput>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void ValueEditPane::Configure()
{
    UndoListPane::Configure();

    m_editor->SetVisible   (false);
    m_editor->SetOverText  (true);
    m_editor->SetHwnd      (m_paneRouting.GetOwnerHwnd());
    m_editor->SetMaxLength (kEditMaxChars);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> ValueEditPane::GetControls() const
{
    return { m_bar.GetSlot(), m_list, m_editor, m_bar.GetBar() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void ValueEditPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    m_isPaused = snapshot.isPaused;
    m_pc       = snapshot.pc;
    m_cycles   = snapshot.cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::BeginEdit
//
//  Only a paused machine takes an edit, of a byte or, for a row such as
//  PC's, a word. The box is in the list's face and size, so the text
//  does not jump when it opens over the row.
//
////////////////////////////////////////////////////////////////////////////////

void ValueEditPane::BeginEdit (int row)
{
    RECT                   cell   = {};
    RECT                   bounds = {};
    std::optional<Byte>    value  = (row >= 0) ? GetEditValue (row) : std::nullopt;
    std::optional<Word>    word   = (row >= 0) ? GetEditWord (row)  : std::nullopt;



    if (!value.has_value() && !word.has_value())
    {
        return;
    }

    if (!m_isPaused)
    {
        m_paneReplies.ShowPaneReply (GetId(), { GetPauseNote() }, false);
        return;
    }

    if (m_editRow >= 0)
    {
        EndEdit (false);
    }

    if (!m_list->GetCellTextRectPx (row, 1, cell))
    {
        return;
    }

    bounds = m_list->GetBounds();
    OffsetRect (&cell, bounds.left, bounds.top);

    m_editRow = row;

    m_editor->SetTextRenderer (m_paneWindow.GetTextRenderer());
    m_editor->SetFont         (DxuiTheme::kMonoFace, m_list->GetFontSizeDip());
    m_editor->SetText         (word.has_value() ? std::format (L"{:04X}", *word) : std::format (L"{:02X}", *value));
    m_editor->Layout          (cell, m_paneScaler);
    m_editor->SetVisible      (true);
    m_paneFocus.FocusControl (m_editor);
    m_editor->SelectAll();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::EndEdit
//
//  A click anywhere else commits what was typed, as with a watch. What is
//  not a byte in hex, or a word for a word's row, is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void ValueEditPane::EndEdit (bool commit)
{
    int   row    = m_editRow;
    Word  typed  = 0;
    bool  isHex  = false;
    bool  isWord = false;



    if (row < 0)
    {
        return;
    }

    isHex  = TextDialog::TryParseHexWord (m_editor->GetText(), typed);
    isWord = GetEditWord (row).has_value();

    m_editRow = -1;
    m_editor->SetVisible (false);
    m_paneFocus.FocusControl (m_list);
    m_paneLayout.Repaint();

    if (commit && isHex && isWord)
    {
        CommitWord (row, typed);
    }
    else if (commit && isHex && typed <= 0xFF)
    {
        CommitEdit (row, (Byte) typed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::RouteEditMouse
//
//  The box being edited takes the pointer while it is over the box; a press
//  or a wheel anywhere else commits the edit and passes the event on.
//
////////////////////////////////////////////////////////////////////////////////

bool ValueEditPane::RouteEditMouse (const DxuiMouseEvent & ev)
{
    if (m_editRow < 0)
    {
        return false;
    }

    if (DxuiDockSite::Contains (m_editor->GetBounds(), ev.positionDip))
    {
        m_editor->OnMouse (ev);
        m_paneLayout.Repaint();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel)
    {
        EndEdit (true);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::RouteEditKey
//
//  The box being edited takes every key: Enter commits what was typed, and
//  Escape cancels the edit.
//
////////////////////////////////////////////////////////////////////////////////

bool ValueEditPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    if (m_editRow >= 0)
    {
        if (ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_RETURN || ev.vk == VK_ESCAPE))
        {
            EndEdit (ev.vk == VK_RETURN);
        }
        else
        {
            m_editor->OnKey (ev);
        }

        m_paneLayout.RepaintLater();
        return true;
    }

    return focused == m_list && RouteListKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValueEditPane::RouteListKey
//
////////////////////////////////////////////////////////////////////////////////

bool ValueEditPane::RouteListKey (const DxuiKeyEvent &)
{
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::RegistersPane
//
////////////////////////////////////////////////////////////////////////////////

RegistersPane::RegistersPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory) :
    ValueEditPane (parts, DebuggerLayout::kRegisters, L"Registers", ColorLegend::Pane::Registers),
    m_paneWindow (parts.window),
    m_paneReplies (parts.replies),
    m_paneRouting (parts.routing),
    m_paneNavigator (parts.navigator),
    m_paneCommands (parts.commands),
    m_memory (memory),
    m_latest (parts.latest),
    m_look (parts.look)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::~RegistersPane
//
////////////////////////////////////////////////////////////////////////////////

RegistersPane::~RegistersPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::CreateControls()
{
    ValueEditPane::CreateControls();

    m_band = m_paneWindow.CreateChild<HistoryBand>();
    m_band->SetOnGoLive ([this] { m_paneNavigator.GoLive(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::Configure
//
//  Double-clicking PC shows the PC, as Show Next Statement does; on P's
//  flags it opens their editor, and on any other value it edits the value
//  in place, as a single click on it does.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::Configure()
{
    ValueEditPane::Configure();

    m_list->SetOnActivateRow ([this] (int row) { EditRegister (row, IsPressRightOf (row, 2)); });

    m_list->SetColumns ({ { L"Reg",   0, false, DxuiTextHAlign::Left },
                          { L"Value", 0, false, DxuiTextHAlign::Left },
                          { L"",      0, false, DxuiTextHAlign::Left } });

    //  Over P's value, its flags.
    m_list->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::OnDocked
//
//  The registers' list has no headings, since each row starts with its
//  register. Hidden once the window has made every list dense, which turns
//  them on.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::OnDocked()
{
    m_list->SetShowHeader (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::AddMiddleParts
//
//  The history band, shown while the machine is taken back in history.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::AddMiddleParts (DebuggerPaneFrame & frame)
{
    frame.AddPart (m_band, [this] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (HistoryBand::GetHeightDip (DensePaneList::kRowDip)); },
                   [this] { return HistoryBand::IsShown (m_band->GetStatus()); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::Apply
//
//  THE FLAGS ARE THE P REGISTER, or the Z80's F, written so a person can read
//  it, so they sit on P's row, or AF's, beside the byte they come from, in the same monospace face,
//  where a bit changing moves nothing else. The cycle count's row runs across
//  the pane, its digits grouped, with how far it moved since the stop before
//  after it, signed, so a step back reads as one. Spanning, it sets no
//  column's width, so a long count never pushes the flags along.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    const StopChanges                             & changes  = m_latest.GetStopChanges();
    uint32_t                                        changed  = m_look.GetTextColors().changed;
    std::vector<std::vector<DxuiListView::Cell>>    rows;
    bool                                            wasShown = HistoryBand::IsShown (m_band->GetStatus());



    ValueEditPane::Apply (snapshot);

    //  An edit of the other processor's registers can't be undone by R here.
    if (snapshot.processor != m_processor)
    {
        m_history.Clear();
        m_processor = snapshot.processor;
    }

    m_registers      = snapshot.registers;
    m_lastBranchFrom = snapshot.lastBranchFrom;
    m_lastBranchTo   = snapshot.lastBranchTo;

    for (const DebuggerViewSnapshot::RegisterRow & reg : snapshot.registers)
    {
        bool                isCycles = reg.name == DebuggerViewState::kCyclesRegister;
        bool                isCount  = isCycles || reg.name == DebuggerViewState::kTripRegister;
        bool                isBranch = reg.name == DebuggerViewState::kLastBranchRegister;
        DxuiListView::Cell  value    = { TextEncoding::NarrowToWide (reg.value) };
        std::string         key      = LatestSnapshot::GetRegisterKey (snapshot.processor, reg.name);
        DxuiListView::Cell  flags    = { reg.name == GetFlagsRegister() ? L"Flags: " + TextEncoding::NarrowToWide (snapshot.flags) : L"" };
        std::wstring        delta;
        uint64_t            count    = 0;

        //  The flags in the fixed-width face, so each letter and dot has a
        //  column of its own in a list otherwise in the proportional face.
        flags.face = DxuiTheme::kMonoFace;

        if (isCount)
        {
            delta = isCycles ? TextEncoding::NarrowToWide (changes.GetDelta (key)) : std::wstring();

            if (std::from_chars (reg.value.data(), reg.value.data() + reg.value.size(), count).ec == std::errc())
            {
                value.text = DebuggerStatusText::FormatCount (count, LOCALE_NAME_USER_DEFAULT);
            }

            value.text     += delta.empty() ? std::wstring() : L"  (" + delta + L")";
            value.spansRow  = true;
        }

        //  From and to, as Visual Studio's Registers window has its last
        //  branch; Go to is on the row's menu.
        if (isBranch)
        {
            value.text     = !snapshot.lastBranchFrom.has_value() ? L"None" :
                             std::format (L"${:04X} {} {}", *snapshot.lastBranchFrom, s_kpszRightArrow,
                                          snapshot.lastBranchTo.has_value() ? std::format (L"${:04X}", *snapshot.lastBranchTo) : std::wstring (L"?"));
            value.spansRow = true;
        }

        //  On P's row only the flags that changed are in the changed color.
        if (!isCount && !isBranch && changes.IsChanged (key))
        {
            value.argb = changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
            flags.tip  = value.tip;
        }

        if (reg.name == GetFlagsRegister())
        {
            AddChangedFlagRanges (changes.GetChangedBits (key), flags);
        }

        rows.push_back ({ { TextEncoding::NarrowToWide (reg.name) }, value, flags });
    }

    m_list->SetRows (std::move (rows));

    m_history.OnSnapshot (snapshot.isPaused, snapshot.pc, snapshot.cycles);

    //  The band follows the snapshot's place in history, and the pane is
    //  laid out again when the band appears or goes.
    m_band->SetStatus (snapshot.history);

    if (wasShown != HistoryBand::IsShown (snapshot.history) && m_frame != nullptr)
    {
        m_frame->Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::AddChangedFlagRanges
//
//  The changed color on each flag letter at the end of P's flags whose bit
//  is set in changedBits. The flags are the last eight letters of the cell,
//  N first, so bit 7 is the first of them.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::AddChangedFlagRanges (uint32_t changedBits, DxuiListView::Cell & flags) const
{
    static constexpr int  kFlagCount = 8;
    int                   start      = (int) flags.text.size() - kFlagCount;
    int                   at         = 0;
    uint32_t              changed    = m_look.GetTextColors().changed;



    if (start < 0)
    {
        return;
    }

    for (int bit = kFlagCount - 1; bit >= 0; bit--)
    {
        at = start + (kFlagCount - 1 - bit);

        if (((changedBits >> bit) & 1u) != 0)
        {
            flags.colorRanges.push_back ({ at, at + 1, changed });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::GetRegisterByte
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Byte> RegistersPane::GetRegisterByte (const std::string & name) const
{
    Word  value = 0;



    for (const DebuggerViewSnapshot::RegisterRow & reg : m_registers)
    {
        if (reg.name == name && !reg.isWord && !DebuggerViewState::IsReadOnlyRegister (name) && TextDialog::TryParseHexWord (TextEncoding::NarrowToWide (reg.value), value) && value <= 0xFF)
        {
            return (Byte) value;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::GetEditValue
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Byte> RegistersPane::GetEditValue (int row) const
{
    return (row < (int) m_registers.size()) ? GetRegisterByte (m_registers[(size_t) row].name) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::CommitEdit
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::CommitEdit (int row, Byte typed)
{
    if (row < (int) m_registers.size())
    {
        CommitRegister (m_registers[(size_t) row].name, typed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::GetEditWord
//
//  PC's value, or that of any of the Z80's registers that are words.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> RegistersPane::GetEditWord (int row) const
{
    Word  value = 0;



    if (row < 0 || row >= (int) m_registers.size() || !m_registers[(size_t) row].isWord ||
        !TextDialog::TryParseHexWord (TextEncoding::NarrowToWide (m_registers[(size_t) row].value), value))
    {
        return std::nullopt;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::CommitWord
//
//  Set by R, as the command a person would type sets it. An edit is undone
//  only at the PC it was made at, so a new PC isn't in the history.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::CommitWord (int row, Word typed)
{
    std::optional<Word>  value = GetEditWord (row);
    std::string          name;



    if (!value.has_value() || *value == typed)
    {
        return;
    }

    name = m_registers[(size_t) row].name;

    if (name != "PC")
    {
        m_history.Record (name, *value, typed, m_pc, m_cycles);
    }

    m_paneCommands.RunAction (MemoryActions::GetSetRegister (name, typed, m_latest.GetMode(), m_processor));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::GetFlagsRegister
//
//  The register whose row has the flags.
//
////////////////////////////////////////////////////////////////////////////////

const char * RegistersPane::GetFlagsRegister() const
{
    return (m_processor == DebugProcessor::Z80) ? "AF" : "P";
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::GetFlagsByte
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Byte> RegistersPane::GetFlagsByte (int row) const
{
    std::optional<Word>  af = GetEditWord (row);



    if (row < 0 || row >= (int) m_registers.size() || m_registers[(size_t) row].name != GetFlagsRegister())
    {
        return std::nullopt;
    }

    return af.has_value() ? std::optional<Byte> ((Byte) *af) : GetEditValue (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::CommitRegister
//
//  Writes a byte register by R, the command a person would type, recording
//  the edit for the pane's undo.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::CommitRegister (const std::string & name, Byte typed)
{
    std::optional<Byte>  value = GetRegisterByte (name);



    if (!value.has_value())
    {
        return;
    }

    m_history.Record (name, *value, typed, m_pc, m_cycles);
    m_paneCommands.RunAction (MemoryActions::GetSetRegister (name, typed, m_latest.GetMode(), m_processor));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::EditRegister
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::EditRegister (int row, bool onFlags)
{
    static constexpr Word  kHighByte = 0xFF00;
    std::string            name;
    std::optional<Byte>    value;
    std::optional<Word>    af;
    Byte                   p         = 0;



    if (row < 0 || row >= (int) m_registers.size())
    {
        return;
    }

    name  = m_registers[(size_t) row].name;
    value = GetFlagsByte (row);
    af    = GetEditWord  (row);

    if (DebuggerViewState::IsReadOnlyRegister (name))
    {
        return;
    }

    if (name != GetFlagsRegister() || !onFlags)
    {
        BeginEdit (row);
        return;
    }

    if (!m_isPaused)
    {
        m_paneReplies.ShowPaneReply (GetId(), { GetPauseNote() }, false);
        return;
    }

    if (!value.has_value() || !FlagsDialog::Ask (m_paneRouting.GetOwnerHwnd(), m_look.GetTheme(), *value, p, m_processor))
    {
        return;
    }

    if (af.has_value())
    {
        CommitWord (row, (Word) ((*af & kHighByte) | p));
    }
    else
    {
        CommitEdit (row, p);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::OnListReleased
//
//  A click on a register's value edits it in place, as a click on a value
//  does in Visual Studio's registers window. The click has already selected
//  the row it landed on.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::OnListReleased (DxuiListView * list, POINT clientPx)
{
    RECT  bounds = m_list->GetBounds();
    RECT  value  = {};
    RECT  flags  = {};
    int   row    = m_list->GetSelectedRow();



    if (list != m_list || row < 0 || row >= (int) m_registers.size() || !m_isPaused)
    {
        return;
    }

    if (!m_list->GetCellTextRectPx (row, 1, value) || !m_list->GetCellTextRectPx (row, 2, flags))
    {
        return;
    }

    OffsetRect (&value, bounds.left, bounds.top);
    value.right = bounds.left + flags.left;

    if (DxuiDockSite::Contains (value, clientPx) && (GetRegisterByte (m_registers[(size_t) row].name).has_value() || GetEditWord (row).has_value()))
    {
        BeginEdit (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::RouteBarMouse
//
//  The bar, then the history band, whose Go live link takes a press.
//
////////////////////////////////////////////////////////////////////////////////

bool RegistersPane::RouteBarMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = m_band->IsVisible() && DxuiDockSite::Contains (m_band->GetBounds(), ev.positionDip);



    if (ValueEditPane::RouteBarMouse (ev))
    {
        return true;
    }

    return isOver && m_paneRouting.IsBarRouted (m_id) && m_band->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::TryGetTipAt
//
//  Over the flags, a line for each flag, a flag that changed since the last
//  stop in the changed color, as its letter is in the cell. Over a machine
//  register's row, as the Apple ///'s E, a line for each of its bits.
//
////////////////////////////////////////////////////////////////////////////////

bool RegistersPane::TryGetTipAt (POINT clientPx, DxuiTip & tip)
{
    RECT                 bounds  = m_list->GetBounds();
    RECT                 cell    = {};
    int                  row     = -1;
    std::optional<Byte>  p;
    uint32_t             changed = 0;



    if (!m_paneRouting.IsRoutable (m_list) || !m_list->IsVisible() || !DxuiDockSite::Contains (bounds, clientPx))
    {
        return false;
    }

    row = m_list->HitTestRow (clientPx.x - bounds.left, clientPx.y - bounds.top);

    if (row >= 0 && row < (int) m_registers.size() && !m_registers[(size_t) row].bits.empty() && m_list->GetItemRectPx (row, cell))
    {
        OffsetRect (&cell, bounds.left, bounds.top);

        tip.placement = DxuiTip::Placement::AtPointer;
        tip.anchor    = cell;
        tip.text      = TextEncoding::NarrowToWide (m_registers[(size_t) row].bits);
        return true;
    }

    if (GetFlagsByte (row).has_value() &&
        m_list->GetCellTextRectPx (row, 2, cell) &&
        clientPx.x - bounds.left >= cell.left && clientPx.x - bounds.left < cell.right)
    {
        p = GetFlagsByte (row);
    }

    if (!p.has_value())
    {
        return false;
    }

    changed = m_latest.GetStopChanges().GetChangedBits (LatestSnapshot::GetRegisterKey (m_processor, GetFlagsRegister()));

    for (const FlagsDialog::Flag & flag : FlagsDialog::GetFlags (m_processor))
    {
        tip.lineColors.push_back ((changed & flag.bit) != 0 ? m_look.GetTextColors().changed : 0);
    }

    OffsetRect (&cell, bounds.left, bounds.top);

    tip.placement = DxuiTip::Placement::AtPointer;
    tip.anchor    = cell;
    tip.text      = FlagsDialog::Describe (*p, m_processor);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::AddMenuItems
//
//  The trip count starts again from here, as RCC starts it; the total never
//  does.
//
////////////////////////////////////////////////////////////////////////////////

bool RegistersPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::string  name;



    if (list != m_list)
    {
        return false;
    }

    if (row < 0 || row >= (int) m_registers.size())
    {
        return true;
    }

    name = m_registers[(size_t) row].name;

    if (name == "PC")
    {
        items.push_back ({ L"Go to PC", [this] { m_paneNavigator.GoToCode (std::nullopt); } });
    }

    if (!DebuggerViewState::IsReadOnlyRegister (name) && m_processor == DebugProcessor::M6502 && m_registers[(size_t) row].bits.empty())
    {
        m_memory.AddShowInItems (TextEncoding::NarrowToWide (name), name, items);
    }

    if (name == DebuggerViewState::kCyclesRegister || name == DebuggerViewState::kTripRegister)
    {
        items.push_back ({ L"Reset trip count", [this] { m_paneCommands.RunAction (RunActions::GetResetCycles (m_latest.GetMode())); } });
    }

    if (name == DebuggerViewState::kLastBranchRegister && m_lastBranchFrom.has_value())
    {
        items.push_back ({ L"Go to branch", [this, at = *m_lastBranchFrom] { m_paneNavigator.GoToCode (at); } });

        if (m_lastBranchTo.has_value())
        {
            items.push_back ({ L"Go to target", [this, at = *m_lastBranchTo] { m_paneNavigator.GoToCode (at); } });
        }
    }

    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
    AddUndoItems (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::RouteListKey
//
//  F2 edits the selected value in place, or on P's row opens the flags,
//  which share the row; Ctrl+Z and Ctrl+Y undo and redo the pane's edits.
//
////////////////////////////////////////////////////////////////////////////////

bool RegistersPane::RouteListKey (const DxuiKeyEvent & ev)
{
    if (ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt && ev.vk == VK_F2)
    {
        EditRegister (m_list->GetSelectedRow(), true);
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt && (ev.vk == 'Z' || ev.vk == 'Y'))
    {
        Undo (ev.vk == 'Y');
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::CanUndo
//
////////////////////////////////////////////////////////////////////////////////

bool RegistersPane::CanUndo (bool redo) const
{
    return redo ? m_history.CanRedo() : m_history.CanUndo();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::GetUndoText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RegistersPane::GetUndoText (bool redo) const
{
    return redo ? m_history.GetRedoText() : m_history.GetUndoText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegistersPane::Undo
//
//  The pane's last edit taken back, or with `redo` made again, while the
//  machine is at the stop it was made at.
//
////////////////////////////////////////////////////////////////////////////////

void RegistersPane::Undo (bool redo)
{
    std::optional<DebuggerAction>  action = redo ? m_history.TryRedo (m_latest.GetMode(), m_processor) : m_history.TryUndo (m_latest.GetMode(), m_processor);



    if (action.has_value())
    {
        m_paneCommands.RunAction (*action);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::StackPane
//
////////////////////////////////////////////////////////////////////////////////

StackPane::StackPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory) :
    ValueEditPane (parts, DebuggerLayout::kStack, L"Stack", ColorLegend::Pane::Stack),
    m_paneDialogs (parts.dialogs),
    m_paneRouting (parts.routing),
    m_paneCommands (parts.commands),
    m_memory (memory),
    m_latest (parts.latest),
    m_look (parts.look)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::~StackPane
//
////////////////////////////////////////////////////////////////////////////////

StackPane::~StackPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::Configure
//
//  Double-clicking a byte's value edits it in place; double-clicking its
//  address shows it in memory. The pane lists the stack newest first, so its
//  rows run backwards through STACK's.
//
////////////////////////////////////////////////////////////////////////////////

void StackPane::Configure()
{
    ValueEditPane::Configure();

    m_list->SetOnActivateRow ([this] (int row)
    {
        if (row < 0 || row >= (int) m_stack.size())
        {
            return;
        }

        if (IsPressRightOf (row, 1))
        {
            BeginEdit (row);
            return;
        }

        if (GetEntry (row)->memory.has_value())
        {
            m_memory.GetActive()->GetModel().GoTo (*GetEntry (row)->memory);
        }
    });

    m_list->SetColumns ({ { L"Stack", 0, false, DxuiTextHAlign::Left },
                          { L"Value", 0, false, DxuiTextHAlign::Left } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void StackPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    const StopChanges                             & changes = m_latest.GetStopChanges();
    std::vector<std::vector<DxuiListView::Cell>>    rows;



    ValueEditPane::Apply (snapshot);

    m_stack     = snapshot.stack;
    m_processor = snapshot.processor;

    for (auto it = snapshot.stack.rbegin(); it != snapshot.stack.rend(); ++it)
    {
        DxuiListView::Cell  value = { it->isWord ? std::format (L"{:04X}", it->value) : std::format (L"{:02X}", it->value) };

        if (changes.IsChanged (LatestSnapshot::GetStackKey (snapshot.processor, it->address)))
        {
            value.argb = m_look.GetTextColors().changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        rows.push_back ({ { std::format (L"${:04X}", it->address) }, value });
    }

    m_list->SetRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_list, snapshot.isPaused, m_fittedText);
    m_history.OnSnapshot (snapshot.isPaused, snapshot.pc, snapshot.cycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::GetEditValue
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Byte> StackPane::GetEditValue (int row) const
{
    const DebuggerViewSnapshot::StackLine  * entry = GetEntry (row);



    return (entry != nullptr && !entry->isWord) ? std::optional<Byte> ((Byte) entry->value) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::GetEditWord
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> StackPane::GetEditWord (int row) const
{
    const DebuggerViewSnapshot::StackLine  * entry = GetEntry (row);



    return (entry != nullptr && entry->isWord) ? std::optional<Word> (entry->value) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::GetEntry
//
//  The rows run backwards through the entries.
//
////////////////////////////////////////////////////////////////////////////////

const DebuggerViewSnapshot::StackLine * StackPane::GetEntry (int row) const
{
    return (row >= 0 && row < (int) m_stack.size()) ? &m_stack[m_stack.size() - 1 - (size_t) row] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::CommitEdit
//
//  Writes a stack byte by the byte-entry command a person would type.
//
////////////////////////////////////////////////////////////////////////////////

void StackPane::CommitEdit (int row, Byte typed)
{
    const DebuggerViewSnapshot::StackLine  * entry = GetEntry (row);



    if (entry == nullptr)
    {
        return;
    }

    m_history.Record (entry->address, (Byte) entry->value, typed, m_pc, m_cycles);
    m_paneCommands.RunAction (MemoryActions::GetEnterByte (entry->address, typed, m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::CommitWord
//
////////////////////////////////////////////////////////////////////////////////

void StackPane::CommitWord (int row, Word typed)
{
    const DebuggerViewSnapshot::StackLine  * entry = GetEntry (row);



    if (entry == nullptr)
    {
        return;
    }

    m_history.RecordWord (entry->address, entry->value, typed, m_pc, m_cycles);
    m_paneCommands.RunAction (MemoryActions::GetEnterZ80Word (entry->address, typed, m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::PushByte
//
//  PUSH of a byte typed in a dialog, run directly.
//
////////////////////////////////////////////////////////////////////////////////

void StackPane::PushByte()
{
    std::optional<Byte>  value = m_paneDialogs.RunByteDialog (L"Push byte", L"Byte", {});



    if (value.has_value())
    {
        m_paneCommands.RunAction (MemoryActions::GetPushByte (*value, m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::AddMenuItems
//
//  PUSH, POP and PPOP write the machine, so only while it is stopped. They
//  are the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

bool StackPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    if (list != m_list)
    {
        return false;
    }

    if (row >= 0 && row < (int) m_stack.size())
    {
        const DebuggerViewSnapshot::StackLine  & entry = *GetEntry (row);

        if (entry.memory.has_value())
        {
            m_memory.AddShowInItems (std::format (L"${:04X}", entry.address), std::format ("{:04X}", *entry.memory), items);
        }

        items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });

        if (m_isPaused)
        {
            items.push_back ({ L"Edit value", [this, row] { BeginEdit (row); } });
        }
    }

    if (m_isPaused && m_processor == DebugProcessor::M6502)
    {
        items.push_back ({ L"Push byte...", [this] { PushByte(); } });
        items.push_back ({ L"Pop byte",     [this] { m_paneCommands.RunAction (MemoryActions::GetPopByte (m_latest.GetMode())); } });
        items.push_back ({ L"Pop word",     [this] { m_paneCommands.RunAction (MemoryActions::GetPopWord (m_latest.GetMode())); } });
    }

    AddUndoItems (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::RouteListKey
//
//  Ctrl+Z and Ctrl+Y undo and redo the pane's edits; F2 edits the selected
//  byte.
//
////////////////////////////////////////////////////////////////////////////////

bool StackPane::RouteListKey (const DxuiKeyEvent & ev)
{
    if (ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt && (ev.vk == 'Z' || ev.vk == 'Y'))
    {
        Undo (ev.vk == 'Y');
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt && ev.vk == VK_F2)
    {
        BeginEdit (m_list->GetSelectedRow());
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::CanUndo
//
////////////////////////////////////////////////////////////////////////////////

bool StackPane::CanUndo (bool redo) const
{
    return redo ? m_history.CanRedo() : m_history.CanUndo();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::GetUndoText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring StackPane::GetUndoText (bool redo) const
{
    return redo ? m_history.GetRedoText() : m_history.GetUndoText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StackPane::Undo
//
////////////////////////////////////////////////////////////////////////////////

void StackPane::Undo (bool redo)
{
    std::optional<DebuggerAction>  action = redo ? m_history.TryRedo (m_latest.GetMode()) : m_history.TryUndo (m_latest.GetMode());



    if (action.has_value())
    {
        m_paneCommands.RunAction (*action);
    }
}
