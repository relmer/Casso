#include "Pch.h"

#include "Ui/Debugger/Panes/WatchesPane.h"
#include "Ui/Debugger/BankColumnText.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/WatchEdits.h"
#include "Ui/Debugger/WatchActions.h"
#include "Ui/Debugger/ProjectLevelText.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/ByteDialog.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/WatchTable.h"
#include "Ui/Debugger/UndoBarCommands.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/Panes/BasicPanes.h"
#include "Ui/Debugger/Panes/PascalLabelMenu.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::WatchesPane
//
////////////////////////////////////////////////////////////////////////////////

WatchesPane::WatchesPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory) :
    WatchesPane (parts, memory, DebuggerLayout::kWatches, L"Watches", Kind::Watches)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::WatchesPane
//
////////////////////////////////////////////////////////////////////////////////

WatchesPane::WatchesPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory, const wchar_t * pszId, const wchar_t * pszTitle, Kind kind) :
    UndoListPane (parts, pszId, pszTitle, ColorLegend::Pane::Watch),
    m_paneWindow (parts.window),
    m_paneLayout (parts.layout),
    m_paneRouting (parts.routing),
    m_paneFocus (parts.focus),
    m_paneCommands (parts.commands),
    m_paneDialogs (parts.dialogs),
    m_paneViews (parts.views),
    m_memory (memory),
    m_latest (parts.latest),
    m_look (parts.look),
    m_kind (kind)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::~WatchesPane
//
////////////////////////////////////////////////////////////////////////////////

WatchesPane::~WatchesPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::Configure
//
//  The ID column has "Auto" for what the instruction touches, a watch's
//  number, or ZPn for a zero-page pointer, with the check that enables or
//  disables a watch or pointer. A click on a watch's cell edits it in place:
//  the expression, then the value, which runs to the pane's edge, as Visual
//  Studio's does.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::Configure()
{
    std::vector<DxuiToolbar::Entry>            entries;
    DxuiToolbar::Entry                         remove;
    std::vector<DxuiEditableGrid::GridColumn>  columns;



    UndoListPane::Configure();

    //  Delete, then the pane's Undo and Redo. The other kinds of
    //  pane have no watch to delete.
    if (m_kind == Kind::Watches)
    {
        m_deleteCommand            = std::make_shared<DxuiCommand>();
        m_deleteCommand->id        = kDeleteId;
        m_deleteCommand->label     = L"Delete";
        m_deleteCommand->glyph     = s_kpszMdl2Delete;
        m_deleteCommand->tip       = L"Delete the selected watches";
        m_deleteCommand->dispatch  = [this] { RemoveSelected(); m_paneLayout.Repaint(); };
        m_deleteCommand->isEnabled = [this] { return !GetRemovableSelection().empty(); };

        remove.command  = m_deleteCommand;
        remove.kind     = DxuiToolbar::Kind::Command;
        remove.iconOnly = true;

        entries = m_commands->BuildEntries();
        entries.insert (entries.begin(), std::move (remove));
        m_bar.GetBar()->SetEntries (std::move (entries));
    }

    m_list->SetMultiSelect (true);

    m_list->SetOnActivateRow ([this] (int row)
    {
        const DebuggerViewSnapshot  * snapshot = m_latest.Get();

        //  A double-click edits the cell it is on.
        bool  isMouse = DxuiInputState::IsKeyDown (VK_LBUTTON);



        if (!isMouse && snapshot != nullptr && TryToggleC (row))
        {
            ApplyRows (*snapshot);
        }
    });

    m_list->SetOnTreeToggled ([this] (int row, bool)
    {
        const DebuggerViewSnapshot  * snapshot = m_latest.Get();



        if (snapshot != nullptr && TryToggleC (row))
        {
            ApplyRows (*snapshot);
            m_paneLayout.Repaint();
        }
    });

    //  Every column fits its text and the last takes the room left, so Type
    //  is beside the values rather than at the pane's far edge. Only a
    //  manual watch has an ID.
    columns = { { { L"ID",                                         0, false, DxuiTextHAlign::Left }, false, false },
                { { m_kind != Kind::Watches ? L"Name" : L"Watch", 0, false, DxuiTextHAlign::Left }, true,  true  },
                { { L"Value",                                      0, false, DxuiTextHAlign::Left }, true,  false },
                { { L"Type",                                       0, true,  DxuiTextHAlign::Left }, false, false } };

    if (m_kind != Kind::Watches)
    {
        columns.erase (columns.begin());
    }
    else
    {
        columns.back().column.stretch = false;
        columns.push_back ({ { ProjectLevelText::s_kpszKeepFor, 0, true, DxuiTextHAlign::Left }, false, false });
        columns.push_back ({ { L"Bank", 0, false, DxuiTextHAlign::Left, false }, false, false });
    }

    m_grid->SetGridColumns (std::move (columns));

    m_grid->SetHasAddRow       (m_kind == Kind::Watches);
    m_grid->SetAddRowText      (L"Add new watch");
    m_grid->SetAddsOnFirstField (true);
    m_grid->SetReopensAddRow    (true);
    m_grid->SetEditorHwnd      (m_paneRouting.GetOwnerHwnd());
    m_grid->SetEditorMaxLength (kEditMaxChars);
    m_grid->SetOnCommitCell    ([this] (int row, int column, const std::wstring & text, std::wstring & outError) { return CommitCell (row, column - GetFirstGridField(), text, outError); });
    m_grid->SetOnAddRow        ([this] (const std::vector<std::wstring> & texts, std::wstring & outError) { return AddWatch (texts[kFirstFieldColumn], outError); });
    m_grid->SetOnError         ([this] (const std::wstring & text) { SetError (text); });
    m_grid->SetOnDeleteRow     ([this] (int) { RemoveSelected(); });
    m_grid->SetOnBeginEdit     ([this] (int row, int) { NoteEditBegun (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::CreateList
//
//  An editable grid, its rows fixed in place, since the watches are in the
//  engine's order.
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView * WatchesPane::CreateList()
{
    m_grid = m_paneWindow.CreateChild<DxuiEditableGrid>();
    m_grid->SetRowsMovable (false);
    m_grid->SetCutTextTips (true);

    return m_grid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> WatchesPane::GetControls() const
{
    return { m_bar.GetSlot(), m_list, m_bar.GetBar() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::Apply
//
//  The rows, then the undo history's view of the snapshot, which finds a
//  moved watch again by its new id.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    ApplyRows (snapshot);
    m_history.OnSnapshot (snapshot);
    RecordAdded (snapshot);
    EditAddedValue (snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RecordAdded
//
//  An add from the add row is an undoable step once a snapshot lists its
//  watch: the one whose id was not there before the add. Its undo removes
//  that watch, and its redo adds it back under the same id. An add that
//  failed in the engine doesn't list a watch, so past kAddedWaitMs the step
//  is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RecordAdded (const DebuggerViewSnapshot & snapshot)
{
    WatchEdits::WatchUndo  undo;



    if (m_addedText.empty())
    {
        return;
    }

    if (m_clock() > m_addedBy)
    {
        m_addedText.clear();
        return;
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot.watches)
    {
        if (std::ranges::find (m_idsBeforeAdd, watch.id) != m_idsBeforeAdd.end())
        {
            continue;
        }

        undo.actions = { WatchActions::GetClearWatch (watch.id, m_latest.GetMode()) };
        m_history.Record (std::move (undo), { WatchActions::GetAddWatchAt (watch.id, m_addedText, m_latest.GetMode(), watch.level, watch.processor) }, std::format (L"add watch {}", watch.id));
        m_addedText.clear();
        return;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::EditAddedValue
//
//  After a Tab added a watch, its value is edited once a snapshot lists it:
//  the watch whose id was not there before the add. An add that failed in
//  the engine lists no watch, so past kAddedWaitMs the edit is dropped; a
//  watch added later, from anywhere, is not edited for it.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::EditAddedValue (const DebuggerViewSnapshot & snapshot)
{
    if (m_isValueEditAfterAdd && m_clock() > m_addedBy)
    {
        m_isValueEditAfterAdd = false;
    }

    if (!m_isValueEditAfterAdd)
    {
        return;
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot.watches)
    {
        if (std::ranges::find (m_idsBeforeAdd, watch.id) != m_idsBeforeAdd.end())
        {
            continue;
        }

        m_isValueEditAfterAdd = false;

        for (size_t row = 0; row < m_rows.size(); row++)
        {
            if (m_rows[row].kind == RowKind::Manual && m_rows[row].index == watch.id)
            {
                BeginEdit ((int) row, 1);
                break;
            }
        }

        return;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::ApplyRows
//
//  A value that changed since the last stop is drawn in the changed color;
//  one the instruction touched and left as it was is shown plainly, since it
//  was an input or an output all the same.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::ApplyRows (const DebuggerViewSnapshot & snapshot)
{
    const StopChanges                             & changes     = m_latest.GetStopChanges();
    uint32_t                                        changed     = m_look.GetTextColors().changed;
    std::vector<DxuiEditableGrid::GridRow>          rows;
    std::set<std::string>                           otherLabels = GetOtherLabels (snapshot);



    if (m_kind == Kind::Locals)
    {
        ApplyLocalRows (snapshot);
        return;
    }

    if (m_kind == Kind::Autos)
    {
        ApplyAutoRows (snapshot);
        return;
    }

    if (m_kind == Kind::BasicVariables)
    {
        ApplyBasicRows (snapshot);
        return;
    }

    if (m_list->IsColumnVisible (kBankColumn) != snapshot.hasBanks)
    {
        m_list->SetColumnVisible (kBankColumn, snapshot.hasBanks);
    }

    m_rows.clear();
    m_cRows.clear();
    m_cKeys.clear();

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot.watches)
    {
        DxuiListView::Cell  id    = MakeIdCell (std::to_wstring (watch.id));
        std::wstring        cpu   = TextEncoding::NarrowToWide (DebugProcessorText::GetPrefix (watch.processor));
        DxuiListView::Cell  name  = !watch.basicName.empty()  ? BasicWatches::MakeNameCell (watch.basicName, otherLabels)
                                  : !watch.expression.empty() ? DxuiListView::Cell { cpu + TextEncoding::NarrowToWide (watch.expression) }
                                  :                             DxuiListView::Cell { std::format (L"{}${:04X}", cpu, watch.address) };
        DxuiListView::Cell  value = { TextEncoding::NarrowToWide (watch.value) };
        DxuiListView::Cell  bank;

        //  A C value that expands has its expander before its name.
        if (!watch.cRows.empty())
        {
            name.text      = TextEncoding::NarrowToWide (watch.cRows[0].name);
            name.twisty    = GetTwisty (watch.cRows[0], std::format ("W{}:", watch.id));
            name.treeDepth = GetTreeDepth (watch.cRows[0], name.twisty);
        }

        //  A symbol's address follows its name, as an automatic watch's does.
        if (watch.basicName.empty() && watch.error.empty() && GetWatchType (watch) == L"Symbol")
        {
            name.text += std::format (L" ${:04X}", watch.address);
        }

        //  A watch the console disabled is dimmed, as a disabled breakpoint
        //  is; an enabled one's address is in the color the code pane draws
        //  addresses in. The grid has no check box: a watch costs nothing
        //  noticeable to update.
        id.dim    = !watch.enabled;
        name.dim  = !watch.enabled;
        value.dim = !watch.enabled;
        name.tip  = watch.enabled ? L"" : ColorLegend::GetText (ColorLegend::Meaning::DisabledWatch);

        if (watch.enabled && watch.basicName.empty())
        {
            name.colorRanges = DebuggerTextColors::GetOperandRanges (name.text, m_look.GetTextColors());
        }

        if (changes.IsChanged (std::format ("W:{}", watch.id)))
        {
            value.argb = changed;
        }

        //  A symbol not yet loaded, or an expression that does not evaluate,
        //  has why in place of a value.
        if (!watch.error.empty())
        {
            value.text = TextEncoding::NarrowToWide (watch.error);
            value.argb = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->ErrorForeground() : 0;
        }

        value.tip = ColorLegend::JoinLines ({ watch.enabled ? L"" : ColorLegend::GetText (ColorLegend::Meaning::DisabledWatch),
                                              value.argb == 0 ? L"" : ColorLegend::GetText (ColorLegend::Meaning::Changed) });

        //  A C value that is not there is dimmed. Where it is live is in the
        //  tip.
        if (!watch.cRows.empty() && watch.cRows[0].isMissing)
        {
            SetMissingCell (watch.cRows[0], value);
        }

        //  The expression edits as its address or BASIC name; a BASIC watch's
        //  value is the program's to change.
        bank.text = watch.basicName.empty() ? TextEncoding::NarrowToWide (BankColumnText::Format (watch.space, watch.address, watch.address)) : std::wstring();
        bank.dim  = !watch.enabled;

        rows.push_back ({ { id, name, value, MakeTypeCell (GetWatchType (watch)), MakeTypeCell (ProjectLevelText::GetColumnText (watch.level)), bank },
                          { std::wstring(),
                            !watch.basicName.empty()  ? TextEncoding::NarrowToWide (watch.basicName)
                            :                           TextEncoding::NarrowToWide (WatchEdits::GetTypedText (watch)),
                            TextEncoding::NarrowToWide (watch.value) },
                          false, { true, false, !watch.basicName.empty() || !watch.isValueEditable || (!watch.error.empty() && watch.cRows.empty()), true, true, true } });
        m_rows.push_back ({ RowKind::Manual, watch.id });

        if (!watch.cRows.empty())
        {
            AddCRows (watch.cRows, 1, std::format ("W{}:", watch.id), rows);
        }
    }

    //  The zero-page pointers under their own heading: each the zero-page
    //  address, then the address its two bytes form and the bytes there.
    if (!snapshot.zeroPagePointers.empty())
    {
        rows.push_back ({ MakeHeading (L"Zero-page pointers"), {}, true });
        m_rows.push_back ({ RowKind::Heading, 0 });

        for (const DebuggerViewSnapshot::WatchLine & pointer : snapshot.zeroPagePointers)
        {
            DxuiListView::Cell  id    = MakeIdCell (std::format (L"ZP{}", pointer.id));
            DxuiListView::Cell  name  = { std::format (L"${:02X}", pointer.address) };
            DxuiListView::Cell  value = { TextEncoding::NarrowToWide (pointer.value) };

            id.dim    = !pointer.enabled;
            name.dim  = !pointer.enabled;
            value.dim = !pointer.enabled;
            rows.push_back ({ { id, name, value, MakeTypeCell (L"Pointer"), MakeTypeCell (ProjectLevelText::GetColumnText (pointer.level)) }, {}, true });
            m_rows.push_back ({ RowKind::ZeroPage, pointer.id });
        }
    }

    AddExpanderSlots (rows);
    AddLastCells     (rows);

    //  As in Visual Studio, the grid's last row adds a watch: an expression
    //  typed into it in place becomes one.
    m_grid->SetGridRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_grid, snapshot.isPaused, m_fittedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddLastCells
//
//  Adds empty cells for the Keep for and Bank columns to each row without
//  them, a heading's in the heading's color.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddLastCells (std::vector<DxuiEditableGrid::GridRow> & rows)
{
    for (DxuiEditableGrid::GridRow & row : rows)
    {
        while (row.cells.size() < kBankColumn)
        {
            DxuiListView::Cell  blank = { L"" };

            blank.background = row.cells.back().background;
            row.cells.push_back (std::move (blank));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetOtherLabels
//
//  The labels a BASIC variable's name can be mistaken for: the registers and
//  flags, listed or not, and every other watch's.
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> WatchesPane::GetOtherLabels (const DebuggerViewSnapshot & snapshot) const
{
    std::set<std::string>  labels = { "A", "X", "Y", "S", "P", "PC", "C", "Z", "I", "D", "B", "V", "N" };



    for (const DebuggerViewSnapshot::AutoWatchLine & line : snapshot.autoWatches)
    {
        labels.insert (line.label);
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot.watches)
    {
        if (watch.basicName.empty())
        {
            labels.insert (watch.expression);
        }
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::ApplyAutoRows
//
//  The rows of each kind of code on screen that the machine is stopped in: the
//  variables of a BASIC statement or of a source line, what a p-code
//  instruction touches, and what the processor's touches. A disassembly view with
//  its source lines lists a C line's variables too; the one of a Pascal program
//  is of the interpreter, which has no source lines. Stopped in none of the code
//  on screen, as in a ROM routine with a source file in front, the pane lists what
//  the processor's instruction touches.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::ApplyAutoRows (const DebuggerViewSnapshot & snapshot)
{
    std::vector<DxuiEditableGrid::GridRow>  rows;
    const CodeOnScreen                    & code          = m_paneViews.GetCodeOnScreen();
    bool                                    isInBasic     = BasicWatches::IsStoppedInProgram (snapshot.basic) && IsInRom (snapshot.pc);
    bool                                    isMixed       = code.isSourceInDisassembly && !snapshot.isAtPCode;
    bool                                    isBasicShown  = isInBasic               && (code.isBasic  || code.IsNone());
    bool                                    isSourceShown = snapshot.isAtSourceLine && (code.isSource || code.IsNone() || isMixed);
    bool                                    isPCodeShown  = snapshot.isAtPCode      && code.isPCode;
    std::vector<BasicAutoWatches::Row>      basicAutos    = isInBasic ? m_basicAutos.Update (*snapshot.basic, snapshot.cycles) : std::vector<BasicAutoWatches::Row>();
    std::set<std::string>                   listed;



    m_rows.clear();
    m_cRows.clear();
    m_cKeys.clear();

    if (isBasicShown)
    {
        AddBasicAutos (snapshot, basicAutos, rows);
    }

    if (isSourceShown)
    {
        AddExpressions (snapshot.cAutoWatches, listed, rows);
    }

    if (isPCodeShown)
    {
        AddExpressions (snapshot.pcodeAutoWatches, listed, rows);
    }

    if (code.isDisassembly || !(isBasicShown || isSourceShown || isPCodeShown))
    {
        AddTouchedRows (snapshot, rows);
    }

    AddExpanderSlots (rows);
    RemoveIdCells    (rows);

    m_grid->SetGridRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_grid, snapshot.isPaused, m_fittedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddBasicAutos
//
//  The variables the BASIC statement being run uses, and those the one before it
//  used.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddBasicAutos (const DebuggerViewSnapshot & snapshot, const std::vector<BasicAutoWatches::Row> & autos, std::vector<DxuiEditableGrid::GridRow> & rows)
{
    uint32_t               changed     = m_look.GetTextColors().changed;
    std::set<std::string>  otherLabels = GetOtherLabels (snapshot);



    for (const BasicAutoWatches::Row & used : autos)
    {
        DxuiListView::Cell  name  = BasicWatches::MakeNameCell (used.item.name, otherLabels);
        DxuiListView::Cell  value = { TextEncoding::NarrowToWide (used.item.value) };

        if (used.isChanged)
        {
            value.argb = changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        rows.push_back ({ { MakeIdCell (L""), name, value, MakeTypeCell (L"BASIC") }, {}, true });
        m_rows.push_back ({ RowKind::BasicItem, 0 });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddExpressions
//
//  A struct, union, array or pointer starts closed, with what is in it under it
//  once opened, as in Locals. The rows down to what the previous statement
//  assigned are red. A variable that the source line and the p-code instruction
//  both use is listed once.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddExpressions (const std::vector<DebuggerViewSnapshot::CAutoWatch> & autos, std::set<std::string> & ioListed, std::vector<DxuiEditableGrid::GridRow> & rows)
{
    for (const DebuggerViewSnapshot::CAutoWatch & watch : autos)
    {
        if (ioListed.insert (watch.key).second)
        {
            AddCRows (watch.rows, 0, "A:", rows, &watch.assignedPaths);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddTouchedRows
//
//  The registers, flags, and memory an instruction touches.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddTouchedRows (const DebuggerViewSnapshot & snapshot, std::vector<DxuiEditableGrid::GridRow> & rows)
{
    const StopChanges  & changes = m_latest.GetStopChanges();
    uint32_t             changed = m_look.GetTextColors().changed;



    for (size_t i = 0; i < snapshot.autoWatches.size(); i++)
    {
        const DebuggerViewSnapshot::AutoWatchLine & line  = snapshot.autoWatches[i];
        DxuiListView::Cell                          name  = { TextEncoding::NarrowToWide (line.label) };
        DxuiListView::Cell                          value = { TextEncoding::NarrowToWide (line.value) };

        //  A memory watch's symbol and address in the colors the code
        //  pane draws them in.
        if (line.key.starts_with ("M:"))
        {
            name.colorRanges = DebuggerTextColors::GetOperandRanges (name.text, m_look.GetTextColors());
        }

        if (changes.IsChanged ("A:" + line.key))
        {
            value.argb = changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        //  What the instruction touches is not the user's to change, so
        //  only the value edits.
        rows.push_back ({ { MakeIdCell (L""), name, value, MakeTypeCell (GetAutoType (line.key, line.label)) }, {}, false, { true, true, false, true } });
        m_rows.push_back ({ RowKind::Automatic, (int) i });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::ApplyLocalRows
//
//  The Locals pane: the C frame's parameters and locals, each struct, union,
//  array, and pointer expanding to what is in it.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::ApplyLocalRows (const DebuggerViewSnapshot & snapshot)
{
    std::vector<DxuiEditableGrid::GridRow>  rows;



    m_rows.clear();
    m_cRows.clear();
    m_cKeys.clear();

    AddCRows         (snapshot.cLocals, 0, "L:", rows);
    AddPascalWords   (snapshot, rows);
    AddExpanderSlots (rows);
    RemoveIdCells    (rows);

    m_grid->SetGridRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_grid, snapshot.isPaused, m_fittedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddPascalWords
//
//  With no listing of the selected Pascal procedure, its parameter and local
//  words, by number, as a listing counts them.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddPascalWords (const DebuggerViewSnapshot & snapshot, std::vector<DxuiEditableGrid::GridRow> & rows)
{
    const StopChanges      & changes = m_latest.GetStopChanges();
    const PascalFrameView  * frame   = (snapshot.pascalView != nullptr && snapshot.pascalFrame < snapshot.pascalView->frames.size())
                                     ? &snapshot.pascalView->frames[snapshot.pascalFrame] : nullptr;



    if (frame == nullptr || snapshot.isPascalDeclared)
    {
        return;
    }

    for (const PascalFrameWord & word : frame->words)
    {
        DxuiListView::Cell  value = { std::format (L"{} (${:04X})", (int16_t) word.value, word.value) };



        if (changes.IsChanged (std::format ("PL:{:04X}:{}", frame->frame.mp, word.number)))
        {
            value.argb = m_look.GetTextColors().changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        rows.push_back ({ { MakeIdCell (L""), { std::format (L"word {}", word.number) }, value, MakeTypeCell (word.isParameter ? L"Parameter" : L"Local") }, {}, true });
        m_rows.push_back ({ RowKind::PascalWord, word.number });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::ApplyBasicRows
//
//  The BASIC variables pane: every simple variable, then every array element.
//  They are in memory until RUN, NEW or CLEAR, so they are listed after the
//  program ends as well. With no values read, as while the program runs, the
//  list is empty.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::ApplyBasicRows (const DebuggerViewSnapshot & snapshot)
{
    std::vector<DxuiEditableGrid::GridRow>  rows;
    uint32_t                                changed   = m_look.GetTextColors().changed;
    bool                                    hasValues = snapshot.basic.has_value() && snapshot.basic->isApplesoft && snapshot.basic->hasValues;
    std::vector<BasicAutoWatches::Row>      variables = hasValues ? m_basicVariables.Update (*snapshot.basic, snapshot.cycles) : std::vector<BasicAutoWatches::Row>();



    m_rows.clear();
    m_cRows.clear();
    m_cKeys.clear();

    for (const BasicAutoWatches::Row & variable : variables)
    {
        DxuiListView::Cell  value = { TextEncoding::NarrowToWide (variable.item.value) };

        if (variable.isChanged)
        {
            value.argb = changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        rows.push_back ({ { MakeIdCell (L""), BasicWatches::MakeNameCell (variable.item.name), value, MakeTypeCell (L"BASIC") }, {}, true });
        m_rows.push_back ({ RowKind::BasicItem, 0 });
    }

    RemoveIdCells (rows);

    m_grid->SetGridRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_grid, snapshot.isPaused, m_fittedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddExpanderSlots
//
//  A list with a row that expands has the expander's slot in every row's name
//  cell, so the names at one depth start at one x. A list with no such row has
//  no slot, and its names start at the column's left edge.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddExpanderSlots (std::vector<DxuiEditableGrid::GridRow> & rows) const
{
    bool  hasExpander = false;



    for (const DxuiEditableGrid::GridRow & row : rows)
    {
        if (row.cells.size() > (size_t) kFirstFieldColumn && row.cells[kFirstFieldColumn].twisty != DxuiListView::Cell::Twisty::None)
        {
            hasExpander = true;
            break;
        }
    }

    if (!hasExpander)
    {
        return;
    }

    for (size_t i = 0; i < rows.size() && i < m_rows.size(); i++)
    {
        bool  isHeading = m_rows[i].kind == RowKind::Heading;



        if (!isHeading && rows[i].cells.size() > (size_t) kFirstFieldColumn && rows[i].cells[kFirstFieldColumn].treeDepth < 0)
        {
            rows[i].cells[kFirstFieldColumn].treeDepth = 0;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RemoveIdCells
//
//  Rows are built with the Watches pane's ID cell first. The other kinds of
//  pane have no ID column, so the cell, its edit text and its read-only flag
//  are removed.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RemoveIdCells (std::vector<DxuiEditableGrid::GridRow> & rows) const
{
    if (m_kind == Kind::Watches)
    {
        return;
    }

    for (DxuiEditableGrid::GridRow & row : rows)
    {
        if (!row.cells.empty())
        {
            row.cells.erase (row.cells.begin());
        }

        if (!row.editTexts.empty())
        {
            row.editTexts.erase (row.editTexts.begin());
        }

        if (!row.readOnlyCells.empty())
        {
            row.readOnlyCells.erase (row.readOnlyCells.begin());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddCRows
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddCRows (const std::vector<CWatchRow> & cRows, size_t first, const std::string & key, std::vector<DxuiEditableGrid::GridRow> & rows,
                            const std::set<std::string> * pAssigned)
{
    constexpr int        kShown    = INT_MAX;
    int                  hideBelow = kShown;
    uint32_t             error     = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->ErrorForeground() : 0;
    uint32_t             changed   = m_look.GetTextColors().changed;
    const StopChanges  & changes   = m_latest.GetStopChanges();



    //  The first row is the manual watch's row, already listed.
    if (first > 0 && !cRows.empty() && !(cRows[0].isExpandable && m_cExpanded.contains (key + cRows[0].path)))
    {
        return;
    }

    for (size_t i = first; i < cRows.size(); i++)
    {
        const CWatchRow     & row   = cRows[i];
        DxuiListView::Cell    name;
        DxuiListView::Cell    value = { TextEncoding::NarrowToWide (row.value) };



        if (row.depth > hideBelow)
        {
            continue;
        }

        hideBelow = (row.isExpandable && !m_cExpanded.contains (key + row.path)) ? row.depth : kShown;
        name           = { TextEncoding::NarrowToWide (row.name) };
        name.twisty    = GetTwisty (row, key);
        name.treeDepth = GetTreeDepth (row, name.twisty);

        if (row.isMissing)
        {
            SetMissingCell (row, value);
        }
        else if (row.isError)
        {
            value.argb = error;
        }
        else if (changes.IsChanged ("C" + key + row.path) || (pAssigned != nullptr && pAssigned->contains (row.path)))
        {
            value.argb = changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        rows.push_back ({ { MakeIdCell (L""), name, value, MakeTypeCell (TextEncoding::NarrowToWide (row.typeName)) },
                          { std::wstring(), std::wstring(), TextEncoding::NarrowToWide (row.value) },
                          false, { true, true, !CWatchEvaluator::IsValueEditable (row), true } });
        m_rows.push_back ({ RowKind::CRow, (int) m_cRows.size() });
        m_cRows.push_back (row);
        m_cKeys.push_back (key + row.path);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::SetMissingCell
//
//  A value that is not there reads as a short dimmed placeholder, and where
//  it is live at other addresses is the cell's tip.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::SetMissingCell (const CWatchRow & row, DxuiListView::Cell & value)
{
    value.argb = 0;
    value.dim  = true;
    value.tip  = row.detail.empty() ? L"" : std::format (L"Not live here. It is {}.", TextEncoding::NarrowToWide (row.detail));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetTreeDepth
//
//  A member's depth. A row at the first depth has the slot only when it has an
//  expander; AddExpanderSlots adds it to the others when the list has one.
//
////////////////////////////////////////////////////////////////////////////////

int WatchesPane::GetTreeDepth (const CWatchRow & row, DxuiListView::Cell::Twisty twisty)
{
    if (row.depth > 0 || twisty != DxuiListView::Cell::Twisty::None)
    {
        return row.depth;
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetTwisty
//
//  The expander a C row has before its name: open or closed when the row
//  expands, none when it does not.
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView::Cell::Twisty WatchesPane::GetTwisty (const CWatchRow & row, const std::string & key) const
{
    using Twisty = DxuiListView::Cell::Twisty;



    if (!row.isExpandable)
    {
        return Twisty::None;
    }

    return m_cExpanded.contains (key + row.path) ? Twisty::Expanded : Twisty::Collapsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetCRowAt
//
//  The C value a list row shows, with its expansion key: a C row, or a manual
//  watch with C rows. Null for any other row.
//
////////////////////////////////////////////////////////////////////////////////

const CWatchRow * WatchesPane::GetCRowAt (int row, std::string & key) const
{
    const CWatchRow  * cRow = nullptr;



    if (row < 0 || row >= (int) m_rows.size())
    {
        return nullptr;
    }

    if (m_rows[(size_t) row].kind == RowKind::CRow && m_rows[(size_t) row].index < (int) m_cRows.size())
    {
        cRow = &m_cRows[(size_t) m_rows[(size_t) row].index];
        key  = m_cKeys[(size_t) m_rows[(size_t) row].index];
    }
    else if (m_rows[(size_t) row].kind == RowKind::Manual)
    {
        cRow = FindManualC (m_rows[(size_t) row].index, key);
    }

    return cRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::TryToggleC
//
//  Expands or collapses a C row that expands.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::TryToggleC (int row)
{
    const CWatchRow  * cRow = nullptr;
    std::string        key;



    cRow = GetCRowAt (row, key);

    if (cRow == nullptr || !cRow->isExpandable)
    {
        return false;
    }

    if (!m_cExpanded.erase (key))
    {
        m_cExpanded.insert (key);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::FindManualC
//
//  A manual watch's C value, with its expansion key.
//
////////////////////////////////////////////////////////////////////////////////

const CWatchRow * WatchesPane::FindManualC (int id, std::string & key) const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (snapshot == nullptr)
    {
        return nullptr;
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot->watches)
    {
        if (watch.id == id && !watch.cRows.empty())
        {
            key = std::format ("W{}:", watch.id) + watch.cRows[0].path;
            return &watch.cRows[0];
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::MakeHeading
//
//  A row that divides the pane rather than listing a watch: its title in the
//  heading color and the proportional face of a list's column headings, on a
//  fill a little way from the pane's background toward the hover color,
//  enough to mark the row without a strong band.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Cell> WatchesPane::MakeHeading (const std::wstring & title) const
{
    constexpr float     kTint = 0.35f;
    const DxuiTheme   * theme = m_look.GetTheme();
    DxuiListView::Cell  label = { title };
    DxuiListView::Cell  blank = { L"" };
    uint32_t            fill  = DxuiColor::Mix (theme->ContentBackground(), theme->HoverBackground(), kTint);



    label.argb       = theme->HeadingForeground();
    label.face       = DxuiTheme::kBodyFace;
    label.background = fill;
    label.spansRow   = true;
    blank.background = fill;

    return { label, blank, blank, blank };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::MakeIdCell
//
//  The ID column's text in the muted color, so the watch itself reads first.
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView::Cell WatchesPane::MakeIdCell (const std::wstring & text) const
{
    DxuiListView::Cell  cell = { text };



    cell.argb = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->ForegroundMuted() : 0;
    return cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::MakeTypeCell
//
//  The Type column's text, muted as the ID column's is.
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView::Cell WatchesPane::MakeTypeCell (const std::wstring & text) const
{
    return MakeIdCell (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetAutoType
//
//  An automatic watch's kind, from its key in the snapshot: memory shown
//  by a symbol is a symbol, as a watch typed by the symbol's name is. A
//  symbol has its address after it, and an address alone has no space.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WatchesPane::GetAutoType (const std::string & key, const std::string & label)
{
    return key.starts_with ("R:")                    ? L"Register"
         : key.starts_with ("F:")                    ? L"Flag"
         : label.find (' ') != std::string::npos     ? L"Symbol"
         :                                             L"Memory";
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetWatchType
//
//  A watch's kind: a BASIC variable, a register, a symbol by name, an
//  address, or an expression evaluated at each read.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WatchesPane::GetWatchType (const DebuggerViewSnapshot::WatchLine & watch)
{
    std::string  base;
    bool         isName = false;
    bool         isHex  = false;



    if (!watch.basicName.empty())
    {
        return L"BASIC";
    }

    if (WatchEdits::IsRegisterWatch (watch))
    {
        return L"Register";
    }

    if (!watch.cRows.empty())
    {
        return TextEncoding::NarrowToWide (watch.cRows[0].typeName);
    }

    (void) WatchItem::SplitWidth (watch.expression, base);
    base   = base.starts_with ("$") ? base.substr (1) : base;
    isHex  = !base.empty() && base.find_first_not_of ("0123456789ABCDEFabcdef") == std::string::npos;
    isName = !base.empty() && !isHex && (isalpha ((unsigned char) base[0]) || base[0] == '_') &&
             base.find_first_not_of ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.") == std::string::npos;

    return (base.empty() || isHex)      ? std::wstring (L"Memory")
         : isName                        ? std::wstring (L"Symbol")
         :                                 std::wstring (L"Expression");
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::IsInRom
//
//  Whether the PC is in ROM or a slot's firmware, where Applesoft runs a
//  statement and the Monitor and firmware routines it calls are; a PC moved
//  to machine code in RAM is outside the program's statement.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::IsInRom (Word pc)
{
    //  From the slots' firmware up: the //c's and an enhanced //e's 80-column
    //  firmware at $C300 and $C800 run inside a PRINT.
    constexpr Word  kRomFirst = 0xC100;



    return pc >= kRomFirst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::BeginEdit
//
//  The add row has only an expression to type, wherever it was opened.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::BeginEdit (int row, int column)
{
    if (m_grid->IsAddRow (row))
    {
        column = 0;
    }

    if (m_grid->BeginEdit (row, column + GetFirstGridField()))
    {
        m_paneFocus.FocusControl (m_grid);
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::EndEdit
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::EndEdit (bool commit)
{
    (void) m_grid->EndEdit (commit);
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::CommitCell
//
//  The undo record is taken from the snapshot as it is, before the edit
//  runs.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::CommitCell (int row, int column, const std::wstring & typed, std::wstring & outError)
{
    const DebuggerViewSnapshot            * snapshot = m_latest.Get();
    Edit                                    edit     = m_edit;
    std::optional<int>                      watchId;
    std::optional<int>                      autoAt;
    std::optional<WatchEdits::WatchUndo>    undo;
    std::vector<DebuggerAction>             actions;
    std::string                             error;



    (void) row;

    //  A watch's expression erased removes the watch, as an undoable step.
    if (edit.isOpen && column == 0 && edit.what.kind == RowKind::Manual && typed.find_first_not_of (L" \t") == std::wstring::npos)
    {
        m_edit = Edit {};
        RemoveWatch (edit.what.index);
        return true;
    }

    //  For an expression that cannot be watched, the edit stays open and the
    //  watch it would replace remains.
    if (snapshot != nullptr && edit.isOpen && column == 0 && edit.what.kind == RowKind::Manual)
    {
        error = WatchEdits::GetWatchError (*snapshot, TextEncoding::WideToNarrow (typed));

        if (!error.empty())
        {
            outError = TextEncoding::NarrowToWide (error);
            return false;
        }
    }

    m_edit = Edit {};

    if (snapshot == nullptr || !edit.isOpen)
    {
        return true;
    }

    //  A C value's edit writes its bytes where they are now; text that isn't
    //  a value of its type, or a value with nowhere to write to, fails, and
    //  the edit stays open with the reason.
    if (column == 1 && edit.cRow.has_value())
    {
        actions = WatchEdits::GetCEditActions (*edit.cRow, TextEncoding::WideToNarrow (typed), m_latest.GetMode(), error);

        if (actions.empty())
        {
            m_edit   = edit;
            outError = TextEncoding::NarrowToWide (error);
            return false;
        }

        for (const DebuggerAction & action : actions)
        {
            m_paneCommands.RunAction (action);
        }

        return true;
    }

    if (edit.what.kind == RowKind::Manual)
    {
        watchId = edit.what.index;
    }

    for (size_t i = 0; edit.what.kind == RowKind::Automatic && i < snapshot->autoWatches.size(); i++)
    {
        if (snapshot->autoWatches[i].key == edit.autoKey)
        {
            autoAt = (int) i;
            break;
        }
    }

    //  An automatic watch no longer listed takes no edit.
    if (!watchId.has_value() && !autoAt.has_value())
    {
        return true;
    }

    actions = WatchEdits::GetWatchEditActions (*snapshot, watchId, autoAt, column, TextEncoding::WideToNarrow (typed), m_latest.GetMode());
    undo    = actions.empty() ? std::nullopt : WatchEdits::GetWatchUndo (*snapshot, watchId, autoAt, column, m_latest.GetMode());

    if (undo.has_value())
    {
        m_history.Record (std::move (*undo), actions, WatchHistory::GetEditText (*snapshot, watchId, autoAt, column));
    }

    for (const DebuggerAction & action : actions)
    {
        m_paneCommands.RunAction (action);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::NoteEditBegun
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::NoteEditBegun (int row)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    m_edit = Edit {};

    if (snapshot == nullptr || row < 0 || row >= (int) m_rows.size())
    {
        return;
    }

    m_edit.what   = m_rows[(size_t) row];
    m_edit.isOpen = true;

    if (m_edit.what.kind == RowKind::Automatic && m_edit.what.index < (int) snapshot->autoWatches.size())
    {
        m_edit.autoKey = snapshot->autoWatches[(size_t) m_edit.what.index].key;
    }

    if (m_edit.what.kind == RowKind::CRow && m_edit.what.index < (int) m_cRows.size())
    {
        m_edit.cRow = m_cRows[(size_t) m_edit.what.index];
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot->watches)
    {
        if (m_edit.what.kind == RowKind::Manual && watch.id == m_edit.what.index && !watch.cRows.empty())
        {
            m_edit.cRow = watch.cRows[0];
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddWatch
//
//  The expression typed into the add row, less the spaces around it.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::AddWatch (const std::wstring & typed, std::wstring & outError)
{
    const DebuggerViewSnapshot  * snapshot   = m_latest.Get();
    std::string                   expression = TextEncoding::WideToNarrow (typed);
    std::string                   error;



    expression.erase (0, std::min (expression.size(), expression.find_first_not_of (" \t")));
    expression.erase (expression.find_last_not_of (" \t") + 1);

    if (expression.empty())
    {
        return true;
    }

    error = (snapshot != nullptr) ? WatchEdits::GetWatchError (*snapshot, expression) : std::string();

    if (!error.empty())
    {
        outError = TextEncoding::NarrowToWide (error);
        return false;
    }

    //  A Tab goes on to the new watch's value once a snapshot lists it.
    m_idsBeforeAdd.clear();

    for (const DebuggerViewSnapshot::WatchLine & watch : (snapshot != nullptr) ? snapshot->watches : std::vector<DebuggerViewSnapshot::WatchLine>())
    {
        m_idsBeforeAdd.push_back (watch.id);
    }

    m_isValueEditAfterAdd = m_grid->IsTabCommit();
    m_addedBy             = m_clock() + kAddedWaitMs;
    m_addedText           = expression;
    SetError ({});
    m_paneCommands.RunAction (WatchActions::GetAddWatch (expression, m_latest.GetMode()));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::SetError
//
//  The reason an entry cannot be watched, in the add row's Value cell.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::SetError (const std::wstring & text)
{
    uint32_t  error = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->ErrorForeground() : 0;



    m_grid->SetAddRowNote (kFirstFieldColumn + 1, text, error);
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetRemovableSelection
//
//  Automatic watches come and go with the instruction, so there is nothing
//  of theirs to remove; nor of a heading or a BASIC variable.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<WatchesPane::Row> WatchesPane::GetRemovableSelection() const
{
    std::vector<int>  selected = m_list->GetSelectedRows();
    std::vector<Row>  rows;



    if (selected.empty() && m_list->GetSelectedRow() >= 0)
    {
        selected.push_back (m_list->GetSelectedRow());
    }

    for (int row : selected)
    {
        if (row >= 0 && row < (int) m_rows.size() && (m_rows[(size_t) row].kind == RowKind::Manual || m_rows[(size_t) row].kind == RowKind::ZeroPage))
        {
            rows.push_back (m_rows[(size_t) row]);
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RemoveSelected
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RemoveSelected()
{
    RemoveRows (GetRemovableSelection());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RemoveRows
//
//  One row is removed as RemoveWatch or RemovePointer removes it. Several are
//  one step: the clears run from the highest id and slot down, so no clear
//  moves a row another one is for, and the undo adds them back from the
//  lowest up, each where it was.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RemoveRows (const std::vector<Row> & rows)
{
    const DebuggerViewSnapshot   * snapshot = m_latest.Get();
    std::vector<int>               ids;
    std::vector<int>               slots;
    std::vector<DebuggerAction>    clears;
    WatchEdits::WatchUndo          undo;



    if (rows.size() == 1 && rows[0].kind == RowKind::Manual)
    {
        RemoveWatch (rows[0].index);
        return;
    }

    if (rows.size() == 1)
    {
        RemovePointer (rows[0].index);
        return;
    }

    if (rows.empty() || snapshot == nullptr)
    {
        return;
    }

    for (const Row & row : rows)
    {
        (row.kind == RowKind::Manual ? ids : slots).push_back (row.index);
    }

    std::ranges::sort (ids);
    std::ranges::sort (slots);

    for (const DebuggerViewSnapshot::WatchLine & watch : snapshot->watches)
    {
        if (std::ranges::binary_search (ids, watch.id))
        {
            undo.actions.push_back (WatchActions::GetAddWatchAt (watch.id, WatchEdits::GetTypedText (watch), m_latest.GetMode(), watch.level, DebugProcessor::M6502));
        }
    }

    for (const DebuggerViewSnapshot::WatchLine & pointer : snapshot->zeroPagePointers)
    {
        if (std::ranges::binary_search (slots, pointer.id))
        {
            undo.actions.push_back (WatchActions::GetAddZeroPagePointerAt (pointer.id, (Byte) pointer.address, m_latest.GetMode(), pointer.level));
        }
    }

    for (auto id = ids.rbegin(); id != ids.rend(); ++id)
    {
        clears.push_back (WatchActions::GetClearWatch (*id, m_latest.GetMode()));
    }

    for (auto slot = slots.rbegin(); slot != slots.rend(); ++slot)
    {
        clears.push_back (WatchActions::GetClearZeroPagePointer (*slot, m_latest.GetMode()));
    }

    m_history.Record (std::move (undo), clears, L"remove watches");

    for (const DebuggerAction & clear : clears)
    {
        m_paneCommands.RunAction (clear);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RemoveFromMenu
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RemoveFromMenu (const Row & row)
{
    RemoveRows (GetActedRows (row));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetActedRows
//
//  The rows a menu acts on: every selected watch and pointer when the one
//  clicked is among them, otherwise the one clicked.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<WatchesPane::Row> WatchesPane::GetActedRows (const Row & row) const
{
    std::vector<Row>  selected = GetRemovableSelection();
    bool              isIn     = std::ranges::any_of (selected, [&row] (const Row & each) { return each.kind == row.kind && each.index == row.index; });



    return isIn ? selected : std::vector<Row> { row };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddKeepForItems
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddKeepForItems (const Row & row, PaneMenuItems & items)
{
    std::vector<Row>           acted   = GetActedRows (row);
    std::vector<ProjectLevel>  current;



    for (const auto & [level, moved] : GetKeptRows (acted))
    {
        current.push_back (level);
    }

    PaneMenuRows::AddKeepFor (m_latest, current, [this, acted] (ProjectLevel level) { KeepFor (acted, level); }, items);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetKeptRows
//
//  The rows' items by the level each is kept for: the watches' numbers, then
//  the pointers' slots.
//
////////////////////////////////////////////////////////////////////////////////

std::map<ProjectLevel, WatchesPane::KeptRows> WatchesPane::GetKeptRows (const std::vector<Row> & rows) const
{
    const DebuggerViewSnapshot        * snapshot = m_latest.Get();
    std::map<ProjectLevel, KeptRows>    kept;



    if (snapshot == nullptr)
    {
        return kept;
    }

    for (const Row & row : rows)
    {
        bool                                                   isWatch = row.kind == RowKind::Manual;
        const std::vector<DebuggerViewSnapshot::WatchLine>   & lines   = isWatch ? snapshot->watches : snapshot->zeroPagePointers;
        auto                                                   found   = std::ranges::find_if (lines, [&row] (const DebuggerViewSnapshot::WatchLine & each) { return each.id == row.index; });

        if (found != lines.end())
        {
            (isWatch ? kept[found->level].watches : kept[found->level].pointers).push_back (std::to_string (row.index));
        }
    }

    return kept;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetKeepActions
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerAction> WatchesPane::GetKeepActions (const KeptRows & rows, ProjectLevel level) const
{
    std::vector<DebuggerAction>  actions;



    if (!rows.watches.empty())
    {
        actions.push_back (SessionActions::GetKeep (level, "W", rows.watches, m_latest.GetMode()));
    }

    if (!rows.pointers.empty())
    {
        actions.push_back (SessionActions::GetKeep (level, "ZP", rows.pointers, m_latest.GetMode()));
    }

    return actions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::KeepFor
//
//  The rows moved to a level, as one step that undo takes back to the level
//  each row had.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::KeepFor (const std::vector<Row> & rows, ProjectLevel level)
{
    std::vector<DebuggerAction>  moves;
    WatchEdits::WatchUndo        undo;



    for (const auto & [from, kept] : GetKeptRows (rows))
    {
        if (from != level)
        {
            std::ranges::move (GetKeepActions (kept, level), std::back_inserter (moves));
            std::ranges::move (GetKeepActions (kept, from),  std::back_inserter (undo.actions));
        }
    }

    if (moves.empty())
    {
        return;
    }

    m_history.Record (std::move (undo), moves, L"change Keep for");

    for (const DebuggerAction & move : moves)
    {
        m_paneCommands.RunAction (move);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RemoveWatch
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RemoveWatch (int id)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    WatchEdits::WatchUndo         undo;
    DebuggerAction                clear    = WatchActions::GetClearWatch (id, m_latest.GetMode());



    for (const DebuggerViewSnapshot::WatchLine & watch : (snapshot != nullptr) ? snapshot->watches : std::vector<DebuggerViewSnapshot::WatchLine>())
    {
        if (watch.id == id)
        {
            undo.actions = { WatchActions::GetAddWatchAt (id, WatchEdits::GetTypedText (watch), m_latest.GetMode(), watch.level, DebugProcessor::M6502) };
            m_history.Record (std::move (undo), { clear }, std::format (L"remove watch {}", id));
            break;
        }
    }

    m_paneCommands.RunAction (clear);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RemovePointer
//
//  The undo puts the pointer back in the slot it had.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::RemovePointer (int slot)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    WatchEdits::WatchUndo         undo;
    DebuggerAction                clear    = WatchActions::GetClearZeroPagePointer (slot, m_latest.GetMode());



    for (const DebuggerViewSnapshot::WatchLine & pointer : (snapshot != nullptr) ? snapshot->zeroPagePointers : std::vector<DebuggerViewSnapshot::WatchLine>())
    {
        if (pointer.id == slot)
        {
            undo.actions = { WatchActions::GetAddZeroPagePointerAt (slot, (Byte) pointer.address, m_latest.GetMode(), pointer.level) };
            m_history.Record (std::move (undo), { clear }, std::format (L"remove zero-page pointer {}", slot));
            break;
        }
    }

    m_paneCommands.RunAction (clear);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::RouteEditKey
//
//  The grid has every key while a watch is edited. In the list, Delete
//  removes the selected watches and F2 edits the selected one's value, as in
//  Visual Studio's watch window; the Right and Left arrows expand and collapse
//  a C row; Ctrl+Z undoes the pane's own last edit, and
//  nothing of any memory window's.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    if (focused != m_list)
    {
        return false;
    }

    if (m_grid->IsEditing())
    {
        (void) m_grid->OnKey (ev);
        m_paneLayout.RepaintLater();
        return true;
    }

    if (ev.kind != DxuiKeyEventKind::Down || ev.alt)
    {
        return false;
    }

    if (!ev.ctrl && ev.vk == VK_DELETE)
    {
        RemoveSelected();
        return true;
    }

    if (!ev.ctrl && ev.vk == VK_F2)
    {
        BeginEdit (m_list->GetSelectedRow(), 1);
        return true;
    }

    if (ev.ctrl && (ev.vk == 'Z' || ev.vk == 'Y'))
    {
        Undo (ev.vk == 'Y');
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddMenuItems
//
//  The row map indicates what the row is: the pane mixes headings, automatic
//  watches and the user's own, so a row number is not an index into any one
//  of them. Below the rows, the menu has the rows that act on the pane.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    Row                           what;



    if (list != m_list)
    {
        return false;
    }

    if (snapshot == nullptr)
    {
        return true;
    }

    //  The rows of the other kinds of pane have Copy alone.
    if (m_kind != Kind::Watches)
    {
        if (row >= 0 && row < (int) m_rows.size())
        {
            PascalLabelMenu::AddItem (items, m_paneDialogs, m_paneCommands, m_latest, FindLabels (row));
            items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
        }

        return true;
    }

    //  Below the rows, or on the add row, the pane's rows alone.
    if (row < 0 || row >= (int) m_rows.size())
    {
        items.push_back ({ L"Add pointer watch...", [this] { AddZeroPagePointer(); } });
        AddUndoItems (items);
        return true;
    }

    what = m_rows[(size_t) row];

    if (what.kind == RowKind::Manual)
    {
        auto  found = std::find_if (snapshot->watches.begin(), snapshot->watches.end(),
                                    [&what] (const DebuggerViewSnapshot::WatchLine & w) { return w.id == what.index; });

        if (found != snapshot->watches.end())
        {
            const DebuggerViewSnapshot::WatchLine  watch = *found;

            //  A Z80 address has an item for the Apple's address of the byte.
            if (watch.memory.has_value())
            {
                m_memory.AddShowInItems (std::format (L"${:04X}", *watch.memory), std::format ("{:04X}", *watch.memory), items);
            }

            items.push_back ({ L"Remove", [this, id = watch.id] { RemoveFromMenu ({ RowKind::Manual, id }); } });
            AddKeepForItems (what, items);
        }
    }
    else if (what.kind == RowKind::ZeroPage)
    {
        items.push_back ({ L"Remove", [this, what] { RemoveFromMenu (what); } });
        AddKeepForItems (what, items);
    }
    else if (what.kind == RowKind::Automatic && what.index < (int) snapshot->autoWatches.size() &&
             snapshot->autoWatches[(size_t) what.index].key.starts_with ("M:"))
    {
        const DebuggerViewSnapshot::AutoWatchLine  & line = snapshot->autoWatches[(size_t) what.index];
        std::string                                  hex  = line.memory.has_value() ? std::format ("{:04X}", *line.memory) : line.key.substr (2);

        //  Memory that only the Z80 has is not in a memory pane.
        if (line.memory.has_value() || line.processor == DebugProcessor::M6502)
        {
            m_memory.AddShowInItems (((hex.find (DebugAddress::kColon) == std::string::npos) ? L"$" : L"") + TextEncoding::NarrowToWide (hex), hex, items);
        }
    }

    if (what.kind != RowKind::Heading)
    {
        items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
    }

    items.push_back ({ L"Add pointer watch...", [this] { AddZeroPagePointer(); } });
    AddUndoItems (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::FindLabels
//
//  The variable of a row of the Locals pane, in an Apple Pascal program.
//
////////////////////////////////////////////////////////////////////////////////

PascalLabelChoices WatchesPane::FindLabels (int row) const
{
    std::string        key;
    const CWatchRow  * variable = (row >= 0 && row < (int) m_rows.size()) ? GetCRowAt (row, key) : nullptr;
    bool               isKnown  = m_kind == Kind::Locals && variable != nullptr && variable->declarations != nullptr && m_latest.Get() != nullptr;



    return isKnown ? PascalLabelChoices::FindVariable (*m_latest.Get(), variable->path) : PascalLabelChoices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::OnMappedAction
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl * focused)
{
    PascalLabelChoices  choices;



    if (focused != m_list || action != DebuggerKeySchemes::Action::LabelPascal)
    {
        return false;
    }

    choices = FindLabels (m_list->GetSelectedRow());

    if (choices.IsEmpty())
    {
        return false;
    }

    PascalLabelMenu::Run (m_paneDialogs, m_paneCommands, m_latest, choices);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::CanUndo
//
////////////////////////////////////////////////////////////////////////////////

bool WatchesPane::CanUndo (bool redo) const
{
    return redo ? m_history.CanRedo() : m_history.CanUndo();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::GetUndoText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WatchesPane::GetUndoText (bool redo) const
{
    return redo ? m_history.GetRedoText() : m_history.GetUndoText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::Undo
//
//  The last watch edit, put back, or with `redo` made again. A moved watch
//  is found by being the one whose id did not exist before the move, since
//  the engine numbered it only once the move ran.
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::Undo (bool redo)
{
    const DebuggerViewSnapshot                  * snapshot = m_latest.Get();
    std::optional<std::vector<DebuggerAction>>    actions;



    if (snapshot == nullptr)
    {
        return;
    }

    actions = redo ? m_history.TryRedo() : m_history.TryUndo (*snapshot, m_latest.GetMode());

    if (!actions.has_value())
    {
        return;
    }

    for (const DebuggerAction & action : *actions)
    {
        m_paneCommands.RunAction (action);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane::AddZeroPagePointer
//
////////////////////////////////////////////////////////////////////////////////

void WatchesPane::AddZeroPagePointer()
{
    std::optional<Byte>  address = ByteDialog::RunModal (m_paneRouting.GetOwnerHwnd(), m_look.GetTheme(), L"Add pointer watch", L"Zero-page address", ByteDialog::kPointerWatchText,
                                                         [this] (Byte value) { return ByteDialog::FormatPointerExample (value, (m_latest.Get() != nullptr) ? m_latest.Get()->memoryImage.get() : nullptr); });



    if (address.has_value())
    {
        m_paneCommands.RunAction (WatchActions::GetAddZeroPagePointer (*address, m_latest.GetMode()));
    }
}
