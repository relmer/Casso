#pragma once

#include "Debugger/DebugAddress.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/ListValueFilters.h"

class DebuggerPaneFrame;





////////////////////////////////////////////////////////////////////////////////
//
//  ToolListPane
//
//  A tool pane that is one list in a frame: the Symbols, Bookmarks and data
//  ranges panes, and the Profiler, which adds its bar, its timeline and its
//  flame graph.
//
////////////////////////////////////////////////////////////////////////////////

class ToolListPane : public IDebuggerPane
{
public:
    ToolListPane (const DebuggerPaneParts & parts, std::wstring id, std::wstring title);
    ~ToolListPane() override;

    DxuiListView *               GetList        () const { return m_list; }

    const std::wstring         & GetId          () const override { return m_id; }
    std::wstring                 GetTitle       () const override { return m_title; }
    void                         CreateControls () override;
    void                         AddToDock      (DxuiDockSite & dock) override;
    IDxuiControl               * GetContent     () const override;
    std::vector<IDxuiControl *>  GetControls    () const override { return { m_list }; }
    std::vector<DxuiListView *>  GetLists       () const override { return { m_list }; }
    IDxuiFindTarget            * GetFindView    () const override { return m_list; }
    DebuggerPaneFrame          * GetFindFrame   () const override { return m_frame.get(); }

    //  One muted cell across the row.
    static std::vector<DxuiListView::Cell>  MakeNote (const std::wstring & text);

protected:
    //  Copy, for the rows selected in the list.
    void                         AddCopyItem    (PaneMenuItems & items);

    //  The path the user picks to save to; empty when the user backs out or
    //  the window has no file pickers.
    std::wstring                 PickSaveFile   (const wchar_t * filterName, const wchar_t * filter, const wchar_t * extension, const std::wstring & fileName);

    //  Keep for, a submenu of the debug project's levels, for the rows a menu
    //  acts on: each row's item as PROJECT KEEP takes it, and its level.
    using KeptItem = std::pair<std::string, ProjectLevel>;

    void                         AddKeepForItems (const LatestSnapshot & latest, IPaneCommands & commands, const char * kind, const std::vector<KeptItem> & kept, PaneMenuItems & items,
                                                 std::optional<DebugProcessor> processor = {});

    //  Scrolls to a row added since the last call.
    void                         ShowNewListRow ();

    //  The rows a menu's Delete acts on: every selected row when the one
    //  clicked is among them, otherwise the one clicked. With no row given,
    //  the selection.
    std::vector<int>             GetActedRows   (int row) const;

    DxuiWindow                          & m_paneWindow;
    IPaneDialogs                        & m_paneDialogs;
    IPaneRouting                        & m_paneRouting;
    std::wstring                          m_id;
    std::wstring                          m_title;
    DxuiListView                        * m_list        = nullptr;
    std::unique_ptr<DebuggerPaneFrame>    m_frame;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolsPane
//
//  The user's symbol tables or the machine's, each a heading with its name,
//  its count and a check that turns it on or off, and its symbols under it,
//  each with its address. A user table loaded from a file has the file's
//  name. Every heading starts closed. The pane's Find searches the open
//  tables. Activating a symbol moves the disassembly to its address. The rows
//  are built again only when the symbols change.
//
////////////////////////////////////////////////////////////////////////////////

class SymbolsPane : public ToolListPane
{
public:
    //  Which tables the pane lists: those the user loads and adds to, or the
    //  ROMs', the machine's and BASIC's.
    enum class Kind
    {
        User,
        Machine,
    };

    //  One of a table's symbols.
    struct Row
    {
        std::string     table;
        std::string     name;
        Word            address    = 0;
        bool            isConstant = false;
        DebugAddress    space;
        DebugProcessor  processor  = DebugProcessor::M6502;
    };

    //  A table's heading, over the symbols from its first row.
    struct Table
    {
        std::string     name;
        size_t          firstRow  = 0;
        DebugProcessor  processor = DebugProcessor::M6502;
    };

    struct Contents
    {
        std::vector<Table>  tables;
        std::vector<Row>    rows;
    };

    //  The column a table's symbols are sorted by.
    enum class Sort
    {
        Name,
        Address,
    };

    SymbolsPane (const DebuggerPaneParts & parts, Kind kind);

    void                 Configure         () override;
    void                 Apply             (const DebuggerViewSnapshot & snapshot) override;
    bool                 AddMenuItems      (DxuiListView * list, int row, PaneMenuItems & items) override;
    const Row          * GetRow            (int row) const;

    static bool          IsUserTable       (SymbolTableId table);

    //  Each table's symbols are sorted by sort, by name ignoring case or by
    //  address, then by the other, in reverse when isReverse. The Z80's tables,
    //  null without a Z80, follow the 6502's.
    static Contents                                      GetContents (const DebuggerViewSnapshot::SymbolsState & symbols, Kind kind, Sort sort = Sort::Name, bool isReverse = false,
                                                                      const DebuggerViewSnapshot::SymbolsState * symbolsZ80 = nullptr);
    static std::vector<std::vector<DxuiListView::Cell>>  GetCells    (const std::vector<Row> & rows, const std::string & name6502 = "6502");
    static std::vector<DxuiListView::Group>              GetGroups   (const DebuggerViewSnapshot::SymbolsState                & symbols, const std::vector<Table> & tables,
                                                                      const std::vector<DebuggerViewSnapshot::SymbolFileRow> & files,
                                                                      const DebuggerViewSnapshot::SymbolsState * symbolsZ80 = nullptr);

private:
    static constexpr size_t  kBankColumn = 2;   // hidden on a machine without banks
    static constexpr size_t  kCpuColumn  = 3;   // hidden on a machine without a Z80

    void  SaveTable     (const Table & table);
    void  AddTableItems (const Table & table, PaneMenuItems & items);

    static void  AddContents (const DebuggerViewSnapshot::SymbolsState & symbols, DebugProcessor processor, Kind kind, Sort sort, bool isReverse, Contents & contents);
    void         RebuildRows ();
    void         SortBy      (int column);
    void         RemoveRows  (const std::vector<int> & rows);

    //  The file a table was loaded from, or empty for a table filled any
    //  other way.
    static std::string  GetFileOf (const DebuggerViewSnapshot::SymbolsState & symbols, const std::string & table);

    IPaneLayout                                                & m_paneLayout;
    IPaneRouting                                               & m_paneRouting;
    IPaneNavigator                                             & m_paneNavigator;
    IPaneCommands                                              & m_paneCommands;
    const LatestSnapshot                                       & m_latest;
    Kind                                                         m_kind;
    std::shared_ptr<const DebuggerViewSnapshot::SymbolsState>    m_symbols;
    std::shared_ptr<const DebuggerViewSnapshot::SymbolsState>    m_symbolsZ80;    // null without a Z80
    std::string                                                  m_name6502;
    std::vector<DebuggerViewSnapshot::SymbolFileRow>             m_files;
    Contents                                                     m_contents;
    Sort                                                         m_sort          = Sort::Name;
    bool                                                         m_isReverse     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BookmarksPane
//
//  The bookmarks, each its number, its address and the symbol there, sorted
//  by the heading last clicked. Activating one moves the disassembly to its
//  address.
//
////////////////////////////////////////////////////////////////////////////////

class BookmarksPane : public ToolListPane
{
public:
    explicit BookmarksPane (const DebuggerPaneParts & parts);

    void  Configure    () override;
    void  Apply        (const DebuggerViewSnapshot & snapshot) override;
    bool  AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool  RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused) override;

    //  The bookmark a row has, none for no such row.
    std::optional<DebuggerViewSnapshot::WatchLine>  GetBookmark (int row) const;

    static std::vector<std::vector<DxuiListView::Cell>>  GetCells (const std::vector<DebuggerViewSnapshot::WatchLine> & bookmarks,
                                                                    const DebuggerViewSnapshot                    * snapshot);

    //  Opens the Pascal source at the line with a bookmark in its p-code, and
    //  moves the disassembly to any other bookmark.
    static void  GoTo (const DebuggerViewSnapshot * snapshot, IPaneNavigator & navigator, const DebuggerViewSnapshot::WatchLine & bookmark);

    //  The bookmark after `from`, or before it with `isBackward`, round
    //  from the last to the first; none when there are none.
    static std::optional<Word>  GetNext (const std::vector<DebuggerViewSnapshot::WatchLine> & bookmarks, Word from, bool isBackward, DebugProcessor processor = DebugProcessor::M6502);

    static std::string  GetSymbolName (const DebuggerViewSnapshot * snapshot, const DebuggerViewSnapshot::WatchLine & bookmark);
    static int          GetPlace      (const DebuggerViewSnapshot::WatchLine & bookmark);

    //  The bookmarks in a column's order: by number, by address, by the
    //  symbol's text ignoring case, or by level from the machine inward; backward with `isReverse`, and as given
    //  for no column. Bookmarks that compare equal stay in the order given.
    static std::vector<DebuggerViewSnapshot::WatchLine>  GetSorted (std::vector<DebuggerViewSnapshot::WatchLine>   bookmarks,
                                                                     const DebuggerViewSnapshot                   * snapshot, int column, bool isReverse);

private:
    void  SortBy     (int column);

    //  The bookmarks of the rows, from the highest number down, so no clear
    //  moves another one's number first.
    void  DeleteRows (const std::vector<int> & rows);

    static constexpr size_t  kBankColumn = 4;   // hidden on a machine without banks

    IPaneLayout                                   & m_paneLayout;
    IPaneNavigator                                & m_paneNavigator;
    IPaneCommands                                 & m_paneCommands;
    const LatestSnapshot                          & m_latest;
    std::vector<DebuggerViewSnapshot::WatchLine>    m_bookmarks;
    int                                             m_sort          = -1;
    bool                                            m_isReverse     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlocksPane
//
//  The ranges marked as data, each its name, its range and its kind, sorted
//  by the heading last clicked and filtered by kind from the Kind heading.
//  Activating one moves the disassembly to its first address.
//
////////////////////////////////////////////////////////////////////////////////

class DataBlocksPane : public ToolListPane
{
public:
    explicit DataBlocksPane (const DebuggerPaneParts & parts);

    void  Configure    () override;
    void  Apply        (const DebuggerViewSnapshot & snapshot) override;
    bool  AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool  RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused) override;

    //  The block a row has, none for no such row.
    std::optional<DataBlockEntry>  GetBlock (int row) const;

    static std::vector<std::vector<DxuiListView::Cell>>  GetCells (const std::vector<DataBlockEntry> & blocks);

    //  The blocks in a column's order: by name ignoring case, by first
    //  address, by the kind's text, or by level; backward with `isReverse`, and as
    //  given for no column. Blocks that compare equal stay in the order given.
    static std::vector<DataBlockEntry>  GetSorted   (std::vector<DataBlockEntry> blocks, int column, bool isReverse);
    static const wchar_t              * GetKindText (DataBlockKind kind);

    //  The directive that marks a range of a block's kind, as DB4 or ASC.
    static std::string                  GetDirective (const DataBlockEntry & block);

    //  The Kind heading's filter.
    ListValueFilters                  & GetFilters  () { return m_filters; }

private:
    static constexpr size_t  kKindColumn = 2;
    static constexpr size_t  kBankColumn = 4;   // hidden on a machine without banks

    void  SortBy     (int column);
    void  DeleteRows (const std::vector<int> & rows);
    void  Rename     (const DataBlockEntry & block);

    IPaneDialogs                 & m_paneDialogs;
    IPaneLayout                  & m_paneLayout;
    IPaneNavigator               & m_paneNavigator;
    IPaneCommands                & m_paneCommands;
    const LatestSnapshot         & m_latest;
    std::vector<DataBlockEntry>    m_blocks;
    ListValueFilters               m_filters;
    int                            m_sort          = -1;
    bool                           m_isReverse     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  StepFiltersPane
//
//  The step filter: the routines and ranges a step into goes over rather
//  than into, each a routine's name or a range, then its addresses. Add step
//  filter... adds a symbol or a range the user types; Delete removes the
//  rows selected. Activating one moves the disassembly to its first address.
//
////////////////////////////////////////////////////////////////////////////////

class StepFiltersPane : public ToolListPane
{
public:
    explicit StepFiltersPane (const DebuggerPaneParts & parts);

    void  Configure    () override;
    void  Apply        (const DebuggerViewSnapshot & snapshot) override;
    bool  AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool  RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused) override;

    //  Add step filter...: SKIP for a symbol's name, an address or a range the
    //  user types; a name must be a symbol.
    void  AddFilter    ();

    //  The entry a row has, none for no such row.
    std::optional<StepFilterEntry>  GetEntry (int row) const;

    static std::vector<std::vector<DxuiListView::Cell>>  GetCells (const std::vector<StepFilterEntry> & entries);

    //  The entries in a column's order: by routine ignoring case, by first
    //  address, or by level; backward with `isReverse`, and as given for no
    //  column. Entries that compare equal stay in the order given.
    static std::vector<StepFilterEntry>  GetSorted (std::vector<StepFilterEntry> entries, int column, bool isReverse);

    //  An address in hex, or two apart at a period, as SKIP takes a range;
    //  false for anything else.
    static bool  TryParseRange (const std::wstring & text, Word & first, Word & last);

private:
    void                 DeleteRows (const std::vector<int> & rows);
    void                 SortBy     (int column);
    std::optional<Word>  FindSymbol (const std::wstring & name) const;

    IPaneLayout                   & m_paneLayout;
    IPaneNavigator                & m_paneNavigator;
    IPaneCommands                 & m_paneCommands;
    const LatestSnapshot          & m_latest;
    std::vector<StepFilterEntry>    m_entries;
    int                             m_sort          = -1;
    bool                            m_isReverse     = false;
};
