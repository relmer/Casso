#include "Pch.h"

#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/GoToAddressText.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/ProjectLevelText.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/SymbolActions.h"
#include "Ui/Debugger/WatchActions.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/BankColumnText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/SymbolTable.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FindSymbolName
//
//  The first symbol at an address, or empty.
//
////////////////////////////////////////////////////////////////////////////////

static std::string FindSymbolName (const DebuggerViewSnapshot::SymbolsState * symbols, Word address)
{
    if (symbols == nullptr)
    {
        return {};
    }

    for (const SymbolInfo & symbol : symbols->symbols)
    {
        if (symbol.address == address && !symbol.isConstant)
        {
            return symbol.name;
        }
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::ToolListPane
//
////////////////////////////////////////////////////////////////////////////////

ToolListPane::ToolListPane (const DebuggerPaneParts & parts, std::wstring id, std::wstring title) :
    m_paneWindow  (parts.window),
    m_paneDialogs (parts.dialogs),
    m_paneRouting (parts.routing),
    m_id          (std::move (id)),
    m_title       (std::move (title))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::~ToolListPane
//
////////////////////////////////////////////////////////////////////////////////

ToolListPane::~ToolListPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void ToolListPane::CreateControls()
{
    m_list = m_paneWindow.CreateChild<DxuiListView>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::AddToDock
//
//  The pane is its list, with its commands on its rows' menus.
//
////////////////////////////////////////////////////////////////////////////////

void ToolListPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->AddPart (m_list);

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * ToolListPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::MakeNote
//
//  One muted cell across the row.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Cell> ToolListPane::MakeNote (const std::wstring & text)
{
    std::vector<DxuiListView::Cell>  cells (1, DxuiListView::Cell { text, true });



    cells[0].spansRow = true;
    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::AddCopyItem
//
////////////////////////////////////////////////////////////////////////////////

void ToolListPane::AddCopyItem (PaneMenuItems & items)
{
    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::PickSaveFile
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ToolListPane::PickSaveFile (const wchar_t * filterName, const wchar_t * filter, const wchar_t * extension, const std::wstring & fileName)
{
    HRESULT                hr      = S_OK;
    IHostDialogs         * dialogs = m_paneDialogs.GetHostDialogs();
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked  = false;



    BAIL_OUT_IF (dialogs == nullptr, S_OK);

    spec.filters          = { { filterName, filter }, { L"All files", L"*.*" } };
    spec.defaultExtension = extension;
    spec.defaultFileName  = fileName;

    hr = dialogs->PickFileToSave (m_paneRouting.GetOwnerHwnd(), spec, chosen, picked);
    CHR (hr);

Error:
    return picked ? chosen.wstring() : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::SymbolsPane
//
////////////////////////////////////////////////////////////////////////////////

SymbolsPane::SymbolsPane (const DebuggerPaneParts & parts, Kind kind) :
    ToolListPane (parts, (kind == Kind::User) ? DebuggerLayout::kSymbols : DebuggerLayout::kMachineSymbols,
                        (kind == Kind::User) ? L"User symbols" : L"Machine symbols"),
    m_paneLayout (parts.layout),
    m_paneRouting (parts.routing),
    m_paneNavigator (parts.navigator),
    m_paneCommands (parts.commands),
    m_latest (parts.latest),
    m_kind       (kind)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::Configure()
{
    m_list->SetColumns ({ { L"Symbol",  0, false, DxuiTextHAlign::Left },
                          { L"Address", 0, true,  DxuiTextHAlign::Left },
                          { L"Bank",    0, false, DxuiTextHAlign::Left, false },
                          { L"CPU",     0, false, DxuiTextHAlign::Left, false } });

    m_list->SetActivateOnDoubleClick (true);
    m_list->SetMultiSelect           (true);
    m_list->SetHeaderSelects         (false);
    m_list->SetSortIndicator         ((int) m_sort, m_isReverse);
    m_list->SetOnSortColumn          ([this] (int column) { SortBy (column); });

    //  Enter on a heading opens or closes it.
    m_list->SetOnActivateRow ([this] (int row)
    {
        const Row  * each    = GetRow (row);
        int          heading = m_list->GetFocusedGroup();



        if (heading >= 0)
        {
            m_list->SetGroupCollapsed (heading, !m_list->IsGroupCollapsed (heading));
            m_paneLayout.Repaint();
        }
        else if (each != nullptr)
        {
            m_paneNavigator.GoToCodeInBank (DebugAddress::MakeInSpace (each->space, each->address), each->processor);
        }
    });

    m_list->SetOnGroupCheckToggled ([this] (int heading, bool checked)
    {
        if (heading >= 0 && heading < (int) m_contents.tables.size())
        {
            m_paneCommands.RunAction (SymbolActions::GetEnableSymbols (SymbolTable::ToUpper (m_contents.tables[(size_t) heading].name), checked, m_latest.GetMode(), m_contents.tables[(size_t) heading].processor));
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::ShowNewListRow
//
//  A row's key is the text of its first two cells.
//
////////////////////////////////////////////////////////////////////////////////

void ToolListPane::ShowNewListRow()
{
    std::vector<std::wstring>  keys;



    for (int row = 0; row < m_list->GetRowCount(); row++)
    {
        const std::vector<DxuiListView::Cell>  & cells = m_list->GetCellsOfRow (row);

        keys.push_back (std::format (L"{}\t{}", cells.empty() ? L"" : cells[0].text, cells.size() < 2 ? L"" : cells[1].text));
    }

    m_list->ShowNewRow (keys);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::GetActedRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> ToolListPane::GetActedRows (int row) const
{
    std::vector<int>  selected = m_list->GetSelectedRows();



    if (row < 0 || std::ranges::find (selected, row) != selected.end())
    {
        return selected;
    }

    return { row };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane::AddKeepForItems
//
////////////////////////////////////////////////////////////////////////////////

void ToolListPane::AddKeepForItems (const LatestSnapshot & latest, IPaneCommands & commands, const char * kind, const std::vector<KeptItem> & kept, PaneMenuItems & items,
                                    std::optional<DebugProcessor> processor)
{
    std::vector<std::string>   words;
    std::vector<ProjectLevel>  current;



    for (const auto & [word, level] : kept)
    {
        words.push_back   (word);
        current.push_back (level);
    }

    PaneMenuRows::AddKeepFor (latest, current, [&latest, &commands, kind, words, processor] (ProjectLevel level)
    {
        DebuggerAction  action = SessionActions::GetKeep (level, kind, words, latest.GetMode());



        action.processor = processor;
        commands.RunAction (action);
    }, items);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    if (m_list->IsColumnVisible (kBankColumn) != snapshot.hasBanks)
    {
        m_list->SetColumnVisible (kBankColumn, snapshot.hasBanks);
    }

    if (snapshot.symbols == nullptr || (snapshot.symbols == m_symbols && snapshot.symbolsZ80 == m_symbolsZ80 && snapshot.symbolFiles == m_files))
    {
        return;
    }

    m_symbols    = snapshot.symbols;
    m_symbolsZ80 = snapshot.symbolsZ80;
    m_name6502   = snapshot.name6502;
    m_files      = snapshot.symbolFiles;
    m_list->SetColumnVisible (kCpuColumn, m_symbolsZ80 != nullptr);
    RebuildRows();
    ShowNewListRow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::RebuildRows
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::RebuildRows()
{
    if (m_symbols == nullptr)
    {
        return;
    }

    m_contents = GetContents (*m_symbols, m_kind, m_sort, m_isReverse, m_symbolsZ80.get());
    m_list->SetRows   (GetCells (m_contents.rows, m_name6502));
    m_list->SetGroups (GetGroups (*m_symbols, m_contents.tables, m_files, m_symbolsZ80.get()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::SortBy
//
//  A click on a heading sorts by that column, and a second click on the
//  same heading reverses the order. The rows of a table all have the same
//  CPU, so that column has no order.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::SortBy (int column)
{
    Sort  sort = (column == 1) ? Sort::Address : Sort::Name;



    if (column == (int) kCpuColumn)
    {
        return;
    }

    m_isReverse = (sort == m_sort) && !m_isReverse;
    m_sort      = sort;
    m_list->SetSortIndicator ((int) m_sort, m_isReverse);
    RebuildRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::GetRow
//
////////////////////////////////////////////////////////////////////////////////

const SymbolsPane::Row * SymbolsPane::GetRow (int row) const
{
    return (row >= 0 && row < (int) m_contents.rows.size()) ? &m_contents.rows[(size_t) row] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::AddMenuItems
//
//  A symbol's rows and its table's, or the table's alone on its heading.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolsPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    const Row  * each    = GetRow (row);
    int          heading = (row < 0) ? m_list->GetFocusedGroup() : -1;



    if (list != m_list)
    {
        return false;
    }

    if (each != nullptr)
    {
        items.push_back ({ L"Go to",  [this, at = DebugAddress::MakeInSpace (each->space, each->address), processor = each->processor] { m_paneNavigator.GoToCodeInBank (at, processor); } });
        items.push_back ({ L"Remove", [this, rows = GetActedRows (row)] { RemoveRows (rows); } });
    }

    if (each != nullptr)
    {
        AddTableItems ({ each->table, 0, each->processor }, items);
    }
    else if (heading >= 0 && heading < (int) m_contents.tables.size())
    {
        AddTableItems (m_contents.tables[(size_t) heading], items);
    }

    AddCopyItem (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::AddTableItems
//
//  A table loaded from a file unloads it; any other is cleared.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::AddTableItems (const Table & table, PaneMenuItems & items)
{
    const DebuggerViewSnapshot::SymbolsState  * symbols = (table.processor == DebugProcessor::Z80) ? m_symbolsZ80.get() : m_symbols.get();
    std::string                                 file    = (symbols != nullptr) ? GetFileOf (*symbols, table.name) : std::string();
    std::wstring                                label   = file.empty() ? std::wstring (L"Clear table") : L"Unload " + TextEncoding::NarrowToWide (file);
    std::string                                 upper   = SymbolTable::ToUpper (table.name);



    items.push_back ({ label,            [this, upper, processor = table.processor] { m_paneCommands.RunAction (SymbolActions::GetClearSymbols (upper, m_latest.GetMode(), processor)); } });
    items.push_back ({ L"Save table...", [this, table] { SaveTable (table); } });

    for (const DebuggerViewSnapshot::SymbolFileRow & loaded : m_files)
    {
        if (loaded.processor == table.processor && table.name == ReplyJson::GetSymbolTableName (loaded.table))
        {
            AddKeepForItems (m_latest, m_paneCommands, "SYM", { { upper, loaded.level } }, items, table.processor);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::RemoveRows
//
//  The symbols are found first: each removal builds the rows again.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::RemoveRows (const std::vector<int> & rows)
{
    std::vector<Row>  symbols;



    for (int row : rows)
    {
        if (GetRow (row) != nullptr)
        {
            symbols.push_back (*GetRow (row));
        }
    }

    for (const Row & symbol : symbols)
    {
        m_paneCommands.RunAction (SymbolActions::GetRemoveSymbol (SymbolTable::ToUpper (symbol.table), symbol.name, m_latest.GetMode(), symbol.processor));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::SaveTable
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::SaveTable (const Table & table)
{
    std::wstring  path = PickSaveFile (L"Symbol files", L"*.sym", L"sym", TextEncoding::NarrowToWide (table.name) + L".sym");



    if (!path.empty())
    {
        m_paneCommands.RunAction (SymbolActions::GetSaveSymbols (SymbolTable::ToUpper (table.name), TextEncoding::WideToNarrow (path), m_latest.GetMode(), table.processor));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::GetContents
//
//  The tables the pane lists, and each one's symbols in the order chosen.
//
////////////////////////////////////////////////////////////////////////////////

SymbolsPane::Contents SymbolsPane::GetContents (const DebuggerViewSnapshot::SymbolsState & symbols, Kind kind, Sort sort, bool isReverse, const DebuggerViewSnapshot::SymbolsState * symbolsZ80)
{
    Contents  contents;



    AddContents (symbols, DebugProcessor::M6502, kind, sort, isReverse, contents);

    if (symbolsZ80 != nullptr)
    {
        AddContents (*symbolsZ80, DebugProcessor::Z80, kind, sort, isReverse, contents);
    }

    return contents;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::AddContents
//
////////////////////////////////////////////////////////////////////////////////

void SymbolsPane::AddContents (const DebuggerViewSnapshot::SymbolsState & symbols, DebugProcessor processor, Kind kind, Sort sort, bool isReverse, Contents & contents)
{
    std::vector<Row>  & rows  = contents.rows;
    size_t              first = 0;



    for (const DebuggerViewSnapshot::SymbolTableRow & table : symbols.tables)
    {
        if (IsUserTable (table.id) != (kind == Kind::User))
        {
            continue;
        }

        //  USER2, SRC and SRC2 are AppleWin's spare tables, listed only once a
        //  SYMUSER2, SYMSRC or SYMSRC2 command has put something in one.
        if (table.id != SymbolTableId::User && IsUserTable (table.id) && table.count == 0 && table.origins.empty())
        {
            continue;
        }

        //  Few of the Z80's tables have any symbols.
        if (processor == DebugProcessor::Z80 && table.count == 0 && table.origins.empty())
        {
            continue;
        }

        first = rows.size();
        contents.tables.push_back ({ table.name, first, processor });

        for (const SymbolInfo & symbol : symbols.symbols)
        {
            if (symbol.table == table.id)
            {
                rows.push_back ({ table.name, symbol.name, symbol.address, symbol.isConstant, symbol.space, processor });
            }
        }

        std::stable_sort (rows.begin() + (std::ptrdiff_t) first, rows.end(), [sort, isReverse] (const Row & left, const Row & right)
        {
            int  byName    = _stricmp (left.name.c_str(), right.name.c_str());
            int  byAddress = (left.address == right.address) ? 0 : (left.address < right.address) ? -1 : 1;
            int  order     = (sort == Sort::Name) ? (byName != 0 ? byName : byAddress) : (byAddress != 0 ? byAddress : byName);



            return isReverse ? order > 0 : order < 0;
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::IsUserTable
//
//  The tables SYM LOAD and SYM add to: USER, USER2, SRC and SRC2. A BASIC
//  program in memory doesn't have symbols in any table; the BASIC table is
//  Applesoft's, so it is the machine's.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolsPane::IsUserTable (SymbolTableId table)
{
    return table == SymbolTableId::User || table == SymbolTableId::User2 || table == SymbolTableId::Src || table == SymbolTableId::Src2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::GetFileOf
//
//  A load replaces its table, so the table's last origin is the file whose
//  symbols it has.
//
////////////////////////////////////////////////////////////////////////////////

std::string SymbolsPane::GetFileOf (const DebuggerViewSnapshot::SymbolsState & symbols, const std::string & table)
{
    auto  found = std::ranges::find_if (symbols.tables, [&table] (const DebuggerViewSnapshot::SymbolTableRow & each) { return each.name == table; });



    return (found == symbols.tables.end() || found->origins.empty()) ? std::string() : found->origins.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::GetCells
//
//  A constant's value is marked as one, since it is not an address.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DxuiListView::Cell>> SymbolsPane::GetCells (const std::vector<Row> & rows, const std::string & name6502)
{
    std::vector<std::vector<DxuiListView::Cell>>  cells;



    for (const Row & row : rows)
    {
        cells.push_back ({ { TextEncoding::NarrowToWide (row.name) },
                           { row.isConstant ? std::format (L"{:04X} (constant)", row.address) : std::format (L"${:04X}", row.address) },
                           { row.isConstant ? std::wstring() : TextEncoding::NarrowToWide (BankColumnText::Format (row.space, row.address, row.address)) },
                           { (row.processor == DebugProcessor::Z80) ? std::wstring (L"Z80") : TextEncoding::NarrowToWide (name6502) } });
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane::GetGroups
//
//  A heading has the table's check, the name of the file the table was loaded
//  from, or the table's name for one filled any other way, its count, and the
//  debug project level the file is kept for.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Group> SymbolsPane::GetGroups (const DebuggerViewSnapshot::SymbolsState                & symbols, const std::vector<Table> & tables,
                                                         const std::vector<DebuggerViewSnapshot::SymbolFileRow> & files,
                                                         const DebuggerViewSnapshot::SymbolsState                * symbolsZ80)
{
    std::vector<DxuiListView::Group>  groups;



    for (const Table & each : tables)
    {
        bool                                        isZ80 = each.processor == DebugProcessor::Z80 && symbolsZ80 != nullptr;
        const DebuggerViewSnapshot::SymbolsState  & state = isZ80 ? *symbolsZ80 : symbols;
        auto                 table = std::ranges::find_if (state.tables, [&each] (const DebuggerViewSnapshot::SymbolTableRow & row) { return row.name == each.name; });
        std::string          file  = GetFileOf (state, each.name);
        std::wstring         name  = TextEncoding::NarrowToWide (each.name);
        auto                 from  = std::ranges::find_if (files, [&table, &each] (const DebuggerViewSnapshot::SymbolFileRow & row) { return row.table == table->id && row.processor == each.processor; });
        std::wstring         path  = (from != files.end()) ? from->path : std::wstring();
        DxuiListView::Group  group;



        group.label     = std::format (L"{}{} ({}){}", isZ80 ? L"Z80 " : L"", file.empty() ? name : TextEncoding::NarrowToWide (file), table->count,
                                       (from != files.end()) ? std::wstring (L", ") + ProjectLevelText::GetKeptText (from->level) : std::wstring());
        group.key       = isZ80 ? L"Z80:" + name : name;
        group.firstRow  = (int) each.firstRow;
        group.collapsed = true;
        group.check     = DxuiListView::Cell::GetCheck (table->enabled);
        group.tip       = file.empty()        ? std::wstring()
                        : path.empty()        ? std::format (L"In the {} table", name)
                        :                       std::format (L"{}\nIn the {} table", path, name);

        groups.push_back (std::move (group));
    }

    return groups;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::BookmarksPane
//
////////////////////////////////////////////////////////////////////////////////

BookmarksPane::BookmarksPane (const DebuggerPaneParts & parts) :
    ToolListPane (parts, DebuggerLayout::kBookmarks, L"Bookmarks"),
    m_paneLayout (parts.layout),
    m_paneNavigator (parts.navigator),
    m_paneCommands (parts.commands),
    m_latest (parts.latest)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void BookmarksPane::Configure()
{
    m_list->SetColumns ({ { L"Bookmark", 0, false, DxuiTextHAlign::Left },
                          { L"Address",  0, false, DxuiTextHAlign::Left },
                          { L"Symbol",   0, false, DxuiTextHAlign::Left },
                          { ProjectLevelText::s_kpszKeepFor, 0, true, DxuiTextHAlign::Left },
                          { L"Bank",     0, false, DxuiTextHAlign::Left, false } });

    m_list->SetMultiSelect           (true);
    m_list->SetActivateOnDoubleClick (true);
    m_list->SetOnSortColumn          ([this] (int column) { SortBy (column); });

    m_list->SetOnActivateRow ([this] (int row)
    {
        std::optional<DebuggerViewSnapshot::WatchLine>  bookmark = GetBookmark (row);



        if (bookmark.has_value())
        {
            GoTo (m_latest.Get(), m_paneNavigator, *bookmark);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void BookmarksPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    if (m_list->IsColumnVisible (kBankColumn) != snapshot.hasBanks)
    {
        m_list->SetColumnVisible (kBankColumn, snapshot.hasBanks);
    }

    m_bookmarks = GetSorted (snapshot.bookmarks, &snapshot, m_sort, m_isReverse);
    m_list->SetRows (GetCells (m_bookmarks, &snapshot));
    ShowNewListRow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::SortBy
//
//  A click on a heading sorts by that column, and a second click on the
//  same heading reverses the order. The selected bookmark is selected in
//  its new row.
//
////////////////////////////////////////////////////////////////////////////////

void BookmarksPane::SortBy (int column)
{
    const DebuggerViewSnapshot                      * snapshot = m_latest.Get();
    std::optional<DebuggerViewSnapshot::WatchLine>    selected = GetBookmark (m_list->GetSelectedRow());



    m_isReverse = (column == m_sort) && !m_isReverse;
    m_sort      = column;
    m_list->SetSortIndicator (m_sort, m_isReverse);

    if (snapshot == nullptr)
    {
        return;
    }

    Apply (*snapshot);

    for (size_t row = 0; selected.has_value() && row < m_bookmarks.size(); row++)
    {
        if (m_bookmarks[row].id == selected->id)
        {
            m_list->SetSelectedRow ((int) row);
        }
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GetSorted
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerViewSnapshot::WatchLine> BookmarksPane::GetSorted (std::vector<DebuggerViewSnapshot::WatchLine>   bookmarks,
                                                                      const DebuggerViewSnapshot                   * snapshot, int column, bool isReverse)
{
    if (column < 0 || column > 3)
    {
        return bookmarks;
    }

    std::ranges::stable_sort (bookmarks, [snapshot, column, isReverse] (const DebuggerViewSnapshot::WatchLine & left, const DebuggerViewSnapshot::WatchLine & right)
    {
        int  order = (column == 0) ? left.id - right.id
                   : (column == 1) ? GetPlace (left) - GetPlace (right)
                   : (column == 3) ? (int) left.level - (int) right.level
                   :                 _stricmp (GetSymbolName (snapshot, left).c_str(), GetSymbolName (snapshot, right).c_str());



        return isReverse ? order > 0 : order < 0;
    });

    return bookmarks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GetBookmark
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebuggerViewSnapshot::WatchLine> BookmarksPane::GetBookmark (int row) const
{
    if (row < 0 || row >= (int) m_bookmarks.size())
    {
        return std::nullopt;
    }

    return m_bookmarks[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool BookmarksPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::optional<DebuggerViewSnapshot::WatchLine>  bookmark = GetBookmark (row);
    std::vector<KeptItem>                           kept;



    if (list != m_list)
    {
        return false;
    }

    if (bookmark.has_value())
    {
        items.push_back ({ L"Go to",  [this, at = *bookmark] { GoTo (m_latest.Get(), m_paneNavigator, at); } });
        items.push_back ({ L"Delete", [this, rows = GetActedRows (row)] { DeleteRows (rows); } });

        for (int each : GetActedRows (row))
        {
            bookmark = GetBookmark (each);

            if (bookmark.has_value())
            {
                kept.push_back ({ std::to_string (bookmark->id), bookmark->level });
            }
        }

        AddKeepForItems (m_latest, m_paneCommands, "BM", kept, items);
    }

    AddCopyItem (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::RouteEditKey
//
////////////////////////////////////////////////////////////////////////////////

bool BookmarksPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    if (focused != m_list || ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt || ev.vk != VK_DELETE)
    {
        return false;
    }

    DeleteRows (GetActedRows (-1));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::DeleteRows
//
////////////////////////////////////////////////////////////////////////////////

void BookmarksPane::DeleteRows (const std::vector<int> & rows)
{
    std::vector<int>  ids;



    for (int row : rows)
    {
        std::optional<DebuggerViewSnapshot::WatchLine>  bookmark = GetBookmark (row);

        if (bookmark.has_value())
        {
            ids.push_back (bookmark->id);
        }
    }

    std::ranges::sort (ids, std::greater<>());

    for (int id : ids)
    {
        m_paneCommands.RunAction (WatchActions::GetClearBookmark (id, m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GetCells
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DxuiListView::Cell>> BookmarksPane::GetCells (const std::vector<DebuggerViewSnapshot::WatchLine> & bookmarks,
                                                                     const DebuggerViewSnapshot                    * snapshot)
{
    std::vector<std::vector<DxuiListView::Cell>>  cells;



    for (const DebuggerViewSnapshot::WatchLine & bookmark : bookmarks)
    {
        cells.push_back ({ { std::format (L"#{}", bookmark.id) }, { TextEncoding::NarrowToWide (std::format ("{}${:04X}", DebugProcessorText::GetPrefix (bookmark.processor), bookmark.address)) },
                           { TextEncoding::NarrowToWide (GetSymbolName (snapshot, bookmark)) }, { ProjectLevelText::GetColumnText (bookmark.level) },
                           { TextEncoding::NarrowToWide (BankColumnText::Format (bookmark.space, bookmark.address, bookmark.address)) } });
    }

    if (cells.empty())
    {
        cells.push_back (MakeNote (L"No bookmarks. Add one from a disassembly row's menu, or with Ctrl+K, K."));
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GoTo
//
////////////////////////////////////////////////////////////////////////////////

void BookmarksPane::GoTo (const DebuggerViewSnapshot * snapshot, IPaneNavigator & navigator, const DebuggerViewSnapshot::WatchLine & bookmark)
{
    std::vector<PascalSourcePlaces::Line>  lines;



    if (snapshot != nullptr && bookmark.processor == DebugProcessor::M6502)
    {
        lines = PascalSourcePlaces::FindLinesAt (*snapshot, DebugAddress::MakeInSpace (bookmark.space, bookmark.address));
    }

    if (!lines.empty())
    {
        navigator.OpenSource (lines.front().file, lines.front().line);
        return;
    }

    navigator.GoToCode (bookmark.address, bookmark.processor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GetSymbolName
//
////////////////////////////////////////////////////////////////////////////////

std::string BookmarksPane::GetSymbolName (const DebuggerViewSnapshot * snapshot, const DebuggerViewSnapshot::WatchLine & bookmark)
{
    return (snapshot == nullptr) ? std::string() : FindSymbolName (snapshot->GetSymbols (bookmark.processor).get(), bookmark.address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GetPlace
//
//  Its place in address order, with the Z80's addresses after the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

int BookmarksPane::GetPlace (const DebuggerViewSnapshot::WatchLine & bookmark)
{
    static constexpr int  kAddresses = 0x10000;



    return (int) bookmark.address + ((bookmark.processor == DebugProcessor::Z80) ? kAddresses : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane::GetNext
//
//  Among the bookmarks of one processor.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> BookmarksPane::GetNext (const std::vector<DebuggerViewSnapshot::WatchLine> & bookmarks, Word from, bool isBackward, DebugProcessor processor)
{
    std::vector<Word>  addresses;



    for (const DebuggerViewSnapshot::WatchLine & bookmark : bookmarks)
    {
        if (bookmark.processor == processor)
        {
            addresses.push_back (bookmark.address);
        }
    }

    if (addresses.empty())
    {
        return std::nullopt;
    }

    std::ranges::sort (addresses);

    if (isBackward)
    {
        auto  before = std::ranges::find_if (addresses.rbegin(), addresses.rend(), [from] (Word each) { return each < from; });



        return (before != addresses.rend()) ? *before : addresses.back();
    }

    auto  after = std::ranges::find_if (addresses, [from] (Word each) { return each > from; });



    return (after != addresses.end()) ? *after : addresses.front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::DataBlocksPane
//
////////////////////////////////////////////////////////////////////////////////

DataBlocksPane::DataBlocksPane (const DebuggerPaneParts & parts) :
    ToolListPane    (parts, DebuggerLayout::kDataBlocks, L"Data ranges"),
    m_paneDialogs   (parts.dialogs),
    m_paneLayout    (parts.layout),
    m_paneNavigator (parts.navigator),
    m_paneCommands  (parts.commands),
    m_latest        (parts.latest),
    m_filters       (parts)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void DataBlocksPane::Configure()
{
    m_list->SetColumns ({ { L"Name",  0, false, DxuiTextHAlign::Left },
                          { L"Range", 0, false, DxuiTextHAlign::Left },
                          { L"Kind",  0, false, DxuiTextHAlign::Left },
                          { ProjectLevelText::s_kpszKeepFor, 0, true, DxuiTextHAlign::Left },
                          { L"Bank",  0, false, DxuiTextHAlign::Left, false } });

    m_list->SetMultiSelect           (true);
    m_list->SetActivateOnDoubleClick (true);
    m_list->SetOnSortColumn          ([this] (int column) { SortBy (column); });

    m_filters.Attach (m_list, { kKindColumn }, [this]
    {
        if (m_latest.Get() != nullptr)
        {
            Apply (*m_latest.Get());
        }
    });

    m_list->SetOnActivateRow ([this] (int row)
    {
        std::optional<DataBlockEntry>  block = GetBlock (row);



        if (block.has_value())
        {
            m_paneNavigator.GoToCodeInBank (DebugAddress::MakeInSpace (block->space, block->first), DebugProcessor::M6502);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void DataBlocksPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    std::vector<std::wstring>  kinds;



    for (const DataBlockEntry & block : snapshot.dataBlocks)
    {
        kinds.push_back (GetKindText (block.kind));
    }

    m_filters.SetValues (kKindColumn, kinds);

    if (m_list->IsColumnVisible (kBankColumn) != snapshot.hasBanks)
    {
        m_list->SetColumnVisible (kBankColumn, snapshot.hasBanks);
    }

    m_blocks = GetSorted (snapshot.dataBlocks, m_sort, m_isReverse);
    std::erase_if (m_blocks, [this] (const DataBlockEntry & block) { return !m_filters.IsShown (kKindColumn, GetKindText (block.kind)); });

    if (m_blocks.empty() && !snapshot.dataBlocks.empty())
    {
        m_list->SetRows ({ MakeNote (L"No data ranges match the filter.") });
    }
    else
    {
        m_list->SetRows (GetCells (m_blocks));
    }

    ShowNewListRow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::SortBy
//
//  A click on a heading sorts by that column, and a second click on the
//  same heading reverses the order. The selected block is selected in its
//  new row.
//
////////////////////////////////////////////////////////////////////////////////

void DataBlocksPane::SortBy (int column)
{
    const DebuggerViewSnapshot     * snapshot = m_latest.Get();
    std::optional<DataBlockEntry>    selected = GetBlock (m_list->GetSelectedRow());



    m_isReverse = (column == m_sort) && !m_isReverse;
    m_sort      = column;
    m_list->SetSortIndicator (m_sort, m_isReverse);

    if (snapshot == nullptr)
    {
        return;
    }

    Apply (*snapshot);

    for (size_t row = 0; selected.has_value() && row < m_blocks.size(); row++)
    {
        if (m_blocks[row].first == selected->first)
        {
            m_list->SetSelectedRow ((int) row);
        }
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::GetSorted
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DataBlockEntry> DataBlocksPane::GetSorted (std::vector<DataBlockEntry> blocks, int column, bool isReverse)
{
    if (column < 0 || column > 3)
    {
        return blocks;
    }

    std::ranges::stable_sort (blocks, [column, isReverse] (const DataBlockEntry & left, const DataBlockEntry & right)
    {
        int  order = (column == 0) ? _stricmp (left.name.c_str(), right.name.c_str())
                   : (column == 1) ? (int) left.first - (int) right.first
                   : (column == 3) ? (int) left.level - (int) right.level
                   :                 _wcsicmp (GetKindText (left.kind), GetKindText (right.kind));



        return isReverse ? order > 0 : order < 0;
    });

    return blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::GetKindText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DataBlocksPane::GetKindText (DataBlockKind kind)
{
    static constexpr const wchar_t *  s_kKinds[] = { L"Bytes", L"Words", L"Addresses", L"Text", L"Floats" };



    return s_kKinds[(size_t) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::GetBlock
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DataBlockEntry> DataBlocksPane::GetBlock (int row) const
{
    if (row < 0 || row >= (int) m_blocks.size())
    {
        return std::nullopt;
    }

    return m_blocks[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool DataBlocksPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::optional<DataBlockEntry>  block = GetBlock (row);
    std::vector<KeptItem>          kept;



    if (list != m_list)
    {
        return false;
    }

    if (block.has_value())
    {
        items.push_back ({ L"Go to",     [this, at = DebugAddress::MakeInSpace (block->space, block->first)] { m_paneNavigator.GoToCodeInBank (at, DebugProcessor::M6502); } });
        items.push_back ({ L"Rename...", [this, renamed = *block] { Rename (renamed); } });
        items.push_back ({ L"Delete",    [this, rows = GetActedRows (row)] { DeleteRows (rows); } });

        for (int each : GetActedRows (row))
        {
            block = GetBlock (each);

            if (block.has_value())
            {
                kept.push_back ({ std::format ("{:04X}", block->first), block->level });
            }
        }

        AddKeepForItems (m_latest, m_paneCommands, "DATA", kept, items);
    }

    AddCopyItem (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::RouteEditKey
//
//  Delete removes the selected ranges, and F2 renames the one selected.
//
////////////////////////////////////////////////////////////////////////////////

bool DataBlocksPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    std::optional<DataBlockEntry>  block;



    if (focused != m_list || ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt || (ev.vk != VK_DELETE && ev.vk != VK_F2))
    {
        return false;
    }

    if (ev.vk == VK_DELETE)
    {
        DeleteRows (GetActedRows (-1));
        return true;
    }

    block = GetBlock (m_list->GetSelectedRow());

    if (block.has_value())
    {
        Rename (*block);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::Rename
//
//  The range is marked again, as the kind it is, under the name typed.
//
////////////////////////////////////////////////////////////////////////////////

void DataBlocksPane::Rename (const DataBlockEntry & block)
{
    std::optional<std::wstring>  typed = m_paneDialogs.RunTextDialog (L"Rename data range", L"Name", TextEncoding::NarrowToWide (block.name), [] (const std::wstring & text, std::wstring & error)
    {
        error = L"Type a name of letters, digits, _ and ., starting with a letter.";
        return !text.empty() && iswalpha (text[0]) && std::ranges::all_of (text, [] (wchar_t ch) { return iswalnum (ch) || ch == L'_' || ch == L'.'; });
    });



    if (typed.has_value() && TextEncoding::WideToNarrow (*typed) != block.name)
    {
        m_paneCommands.RunAction (DebuggerActions::InSpace (SymbolActions::GetMarkData (GetDirective (block), block.first, block.last, m_latest.GetMode(), TextEncoding::WideToNarrow (*typed)),
                                                            block.space.GetWord(), m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::GetDirective
//
//  The directive that marks a range of the block's kind, a digit after DB
//  or DW for how many to a line.
//
////////////////////////////////////////////////////////////////////////////////

std::string DataBlocksPane::GetDirective (const DataBlockEntry & block)
{
    constexpr int  kMaxPerLineDigit = 9;
    bool           hasDigit         = block.perLine >= 1 && block.perLine <= kMaxPerLineDigit;



    switch (block.kind)
    {
    case DataBlockKind::Text:    return "ASC";
    case DataBlockKind::Address: return "DA";
    case DataBlockKind::Float:   return "DF";
    case DataBlockKind::Words:   return hasDigit ? std::format ("DW{}", block.perLine) : std::string ("DW");
    default:                     return hasDigit ? std::format ("DB{}", block.perLine) : std::string ("DB");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::DeleteRows
//
////////////////////////////////////////////////////////////////////////////////

void DataBlocksPane::DeleteRows (const std::vector<int> & rows)
{
    std::vector<DataBlockEntry>  blocks;



    for (int row : rows)
    {
        std::optional<DataBlockEntry>  block = GetBlock (row);

        if (block.has_value())
        {
            blocks.push_back (*block);
        }
    }

    for (const DataBlockEntry & block : blocks)
    {
        m_paneCommands.RunAction (DebuggerActions::InSpace (SymbolActions::GetClearData (block.first, block.last, m_latest.GetMode()), block.space.GetWord(), m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane::GetCells
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DxuiListView::Cell>> DataBlocksPane::GetCells (const std::vector<DataBlockEntry> & blocks)
{
    std::vector<std::vector<DxuiListView::Cell>>  cells;



    for (const DataBlockEntry & block : blocks)
    {
        cells.push_back ({ { TextEncoding::NarrowToWide (block.name) }, { std::format (L"${:04X}-${:04X}", block.first, block.last) },
                           { GetKindText (block.kind) }, { ProjectLevelText::GetColumnText (block.level) },
                           { TextEncoding::NarrowToWide (BankColumnText::Format (block.space, block.first, block.last)) } });
    }

    if (cells.empty())
    {
        cells.push_back (MakeNote (L"No data ranges. Mark one from a disassembly row's menu."));
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::StepFiltersPane
//
////////////////////////////////////////////////////////////////////////////////

StepFiltersPane::StepFiltersPane (const DebuggerPaneParts & parts) :
    ToolListPane (parts, DebuggerLayout::kStepFilters, L"Step filters"),
    m_paneLayout (parts.layout),
    m_paneNavigator (parts.navigator),
    m_paneCommands (parts.commands),
    m_latest (parts.latest)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void StepFiltersPane::Configure()
{
    m_list->SetColumns ({ { L"Routine", 0, false, DxuiTextHAlign::Left },
                          { L"Address", 0, false, DxuiTextHAlign::Left },
                          { ProjectLevelText::s_kpszKeepFor, 0, true, DxuiTextHAlign::Left } });

    m_list->SetMultiSelect           (true);
    m_list->SetActivateOnDoubleClick (true);
    m_list->SetOnSortColumn          ([this] (int column) { SortBy (column); });

    m_list->SetOnActivateRow ([this] (int row)
    {
        std::optional<StepFilterEntry>  entry = GetEntry (row);



        if (entry.has_value())
        {
            m_paneNavigator.GoToCode (entry->first, DebugProcessor::M6502);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void StepFiltersPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    m_entries = GetSorted (snapshot.stepFilters, m_sort, m_isReverse);
    m_list->SetRows (GetCells (m_entries));
    ShowNewListRow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::SortBy
//
//  A click on a heading sorts by that column, and a second click on the
//  same heading reverses the order. The selected entry is selected in its
//  new row.
//
////////////////////////////////////////////////////////////////////////////////

void StepFiltersPane::SortBy (int column)
{
    const DebuggerViewSnapshot      * snapshot = m_latest.Get();
    std::optional<StepFilterEntry>    selected = GetEntry (m_list->GetSelectedRow());



    m_isReverse = (column == m_sort) && !m_isReverse;
    m_sort      = column;
    m_list->SetSortIndicator (m_sort, m_isReverse);

    if (snapshot == nullptr)
    {
        return;
    }

    Apply (*snapshot);

    for (size_t row = 0; selected.has_value() && row < m_entries.size(); row++)
    {
        if (m_entries[row].first == selected->first && m_entries[row].last == selected->last)
        {
            m_list->SetSelectedRow ((int) row);
        }
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::GetSorted
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StepFilterEntry> StepFiltersPane::GetSorted (std::vector<StepFilterEntry> entries, int column, bool isReverse)
{
    if (column < 0 || column > 2)
    {
        return entries;
    }

    std::ranges::stable_sort (entries, [column, isReverse] (const StepFilterEntry & left, const StepFilterEntry & right)
    {
        int  order = (column == 0) ? _stricmp (left.name.c_str(), right.name.c_str())
                   : (column == 1) ? (int) left.first - (int) right.first
                   :                 (int) left.level - (int) right.level;



        return isReverse ? order > 0 : order < 0;
    });

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::GetEntry
//
////////////////////////////////////////////////////////////////////////////////

std::optional<StepFilterEntry> StepFiltersPane::GetEntry (int row) const
{
    if (row < 0 || row >= (int) m_entries.size())
    {
        return std::nullopt;
    }

    return m_entries[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::AddMenuItems
//
//  Below the rows, Add step filter... alone.
//
////////////////////////////////////////////////////////////////////////////////

bool StepFiltersPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::optional<StepFilterEntry>  entry = GetEntry (row);
    std::vector<KeptItem>           kept;



    if (list != m_list)
    {
        return false;
    }

    if (entry.has_value())
    {
        items.push_back ({ L"Go to",  [this, at = entry->first] { m_paneNavigator.GoToCode (at, DebugProcessor::M6502); } });
        items.push_back ({ L"Delete", [this, rows = GetActedRows (row)] { DeleteRows (rows); } });

        for (int each : GetActedRows (row))
        {
            entry = GetEntry (each);

            if (entry.has_value())
            {
                kept.push_back ({ std::format ("{:04X}.{:04X}", entry->first, entry->last), entry->level });
            }
        }

        AddKeepForItems (m_latest, m_paneCommands, "SKIP", kept, items);
        AddCopyItem (items);
    }

    items.push_back ({ L"Add step filter...", [this] { AddFilter(); } });
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::RouteEditKey
//
////////////////////////////////////////////////////////////////////////////////

bool StepFiltersPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    if (focused != m_list || ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt || ev.vk != VK_DELETE)
    {
        return false;
    }

    DeleteRows (GetActedRows (-1));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::AddFilter
//
//  A name is added by the symbol's name, which SKIP finds again, and a range
//  as it is typed. A word that is both, such as FADD, is the symbol.
//
////////////////////////////////////////////////////////////////////////////////

void StepFiltersPane::AddFilter()
{
    std::optional<std::wstring>  typed;
    std::optional<Word>          address;
    Word                         first   = 0;
    Word                         last    = 0;



    typed = m_paneDialogs.RunTextDialog (L"Add step filter", L"Routine", L"COUT or FC00.FCFF", [this] (const std::wstring & text, std::wstring & error)
    {
        Word  from = 0;
        Word  to   = 0;
        bool  isOk = TryParseRange (text, from, to) || FindSymbol (text).has_value();



        error = isOk ? std::wstring() : std::format (L"{} is not a symbol, an address, or a range.", text);
        return isOk;
    });

    if (!typed.has_value())
    {
        return;
    }

    address = FindSymbol (*typed);

    if (address.has_value())
    {
        m_paneCommands.RunAction (RunActions::GetSkipRoutine (TextEncoding::WideToNarrow (*typed), *address, m_latest.GetMode()));
    }
    else if (TryParseRange (*typed, first, last))
    {
        m_paneCommands.RunAction (RunActions::GetSkipRange (first, last, m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::FindSymbol
//
//  A symbol's address by its name, ignoring case.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> StepFiltersPane::FindSymbol (const std::wstring & name) const
{
    return GoToAddressText::FindSymbol (TextEncoding::WideToNarrow (name), m_latest.Get(), DebugProcessor::M6502);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::DeleteRows
//
////////////////////////////////////////////////////////////////////////////////

void StepFiltersPane::DeleteRows (const std::vector<int> & rows)
{
    std::vector<StepFilterEntry>  removed;



    for (int row : rows)
    {
        std::optional<StepFilterEntry>  entry = GetEntry (row);

        if (entry.has_value())
        {
            removed.push_back (*entry);
        }
    }

    for (const StepFilterEntry & entry : removed)
    {
        m_paneCommands.RunAction (RunActions::GetRemoveSkip (entry, m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::GetCells
//
//  A routine's name, or for a range the range; then its first address, or
//  its first and last.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DxuiListView::Cell>> StepFiltersPane::GetCells (const std::vector<StepFilterEntry> & entries)
{
    std::vector<std::vector<DxuiListView::Cell>>  cells;



    if (entries.empty())
    {
        cells.push_back (MakeNote (L"No step filters. Right-click to add one."));
        return cells;
    }

    for (const StepFilterEntry & entry : entries)
    {
        std::wstring  range = (entry.first == entry.last) ? std::format (L"${:04X}", entry.first) : std::format (L"${:04X}-${:04X}", entry.first, entry.last);

        cells.push_back ({ { entry.name.empty() ? range : TextEncoding::NarrowToWide (entry.name) }, { range }, { ProjectLevelText::GetColumnText (entry.level) } });
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane::TryParseRange
//
////////////////////////////////////////////////////////////////////////////////

bool StepFiltersPane::TryParseRange (const std::wstring & text, Word & first, Word & last)
{
    static const std::wregex  s_kRange (LR"(^\$?([0-9A-Fa-f]{1,4})(\.\$?([0-9A-Fa-f]{1,4}))?$)");
    std::wsmatch              match;



    if (!std::regex_match (text, match, s_kRange))
    {
        return false;
    }

    first = (Word) std::stoul (match[1].str(), nullptr, 16);
    last  = match[3].matched ? (Word) std::stoul (match[3].str(), nullptr, 16) : first;

    return last >= first;
}
