#pragma once

#include "Ui/Debugger/PascalLabelChoices.h"
#include "Ui/Debugger/Panes/BasicPanes.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"
#include "Ui/Debugger/WatchHistory.h"
#include "Debugger/CWatchRow.h"

class MemoryWindowGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPane
//
//  The watches the user added, then the zero-page pointers, each section
//  under a heading of its own, and while the machine is stopped in a running
//  Applesoft program, its variables. The last row adds a watch. A watch is
//  edited in place, as in Visual Studio's watch window, on the same editable
//  grid as the heat map's ranges, and the pane's undo is its own, apart from
//  every memory window's.
//
//  The Auto rows, what the instruction or BASIC statement touches and the C
//  variables a source line mentions, are in the Autos pane, and a C frame's
//  parameters and locals are in the Locals pane. Each is this pane with only
//  those rows.
//
////////////////////////////////////////////////////////////////////////////////

class WatchesPane : public UndoListPane
{
public:
    explicit WatchesPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~WatchesPane() override;

    //  The clock the wait after a Tab's add is timed by, the system's
    //  unless a test sets one.
    using Clock = std::function<ULONGLONG()>;

    void                           SetClock       (Clock clock) { m_clock = std::move (clock); }

    WatchHistory                 & GetHistory     () { return m_history; }
    DxuiTextInput                * GetEditor      () const { return &m_grid->GetEditor(); }

    //  The grid's box over a cell, with the cell's text in it, all of it
    //  selected so typing replaces it; Enter commits what was typed, Escape
    //  cancels the edit, and a click anywhere else commits it.
    void                           BeginEdit      (int row, int column);
    void                           EndEdit        (bool commit);

    void                         Configure         () override;
    std::vector<IDxuiControl *>  GetControls       () const override;
    IDxuiFindTarget            * GetFindView       () const override { return m_list; }
    DebuggerPaneFrame          * GetFindFrame      () const override { return m_frame.get(); }
    void                         Apply             (const DebuggerViewSnapshot & snapshot) override;
    bool                         RouteEditKey      (const DxuiKeyEvent & ev, IDxuiControl * focused) override;
    bool                         AddMenuItems      (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool                         OnMappedAction    (DebuggerKeySchemes::Action action, IDxuiControl * focused) override;
    bool                         CanUndo           (bool redo) const override;
    std::wstring                 GetUndoText       (bool redo) const override;
    void                         Undo              (bool redo) override;

    //  The Type column's text for an automatic watch and for a typed one.
    static std::wstring          GetAutoType       (const std::string & key, const std::string & label = {});
    static std::wstring          GetWatchType      (const DebuggerViewSnapshot::WatchLine & watch);

protected:
    //  The rows the pane lists: the user's watches, the Auto rows, a C
    //  frame's parameters and locals, or every BASIC variable.
    enum class Kind { Watches, Autos, Locals, BasicVariables };

    //  The Autos, Locals and BASIC variables panes are this pane showing only their rows, each
    //  with its own id and title.
    WatchesPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory, const wchar_t * pszId, const wchar_t * pszTitle, Kind kind);

    DxuiListView *                 CreateList     () override;
    void                           ApplyRows      (const DebuggerViewSnapshot & snapshot);

private:
    //  The dialog for a zero-page pointer to watch, as Add pointer watch...
    //  opens it.
    void  AddZeroPagePointer ();

    //  What each row is, since the list mixes headings, automatic watches and
    //  the user's own: an automatic row has its index into the snapshot and a
    //  manual one its watch id. A BASIC variable listed under its heading or
    //  as an automatic watch is a BasicItem. The grid's own last row adds a
    //  watch, and has no entry. A C row, a C local or a member, element, or
    //  target under a C value, has its index into m_cRows.
    enum class RowKind { Heading, Automatic, Manual, ZeroPage, BasicItem, CRow, PascalWord };

    struct Row
    {
        RowKind  kind  = RowKind::Heading;
        int      index = 0;
    };

    //  The watch an edit began on. An automatic watch is found again by its
    //  key, since a snapshot taken during the edit can list the automatic
    //  watches in another order.
    struct Edit
    {
        Row                       what;
        std::string               autoKey;
        bool                      isOpen  = false;
        std::optional<CWatchRow>  cRow;   // the C value the edit began on
    };

    static constexpr int  kEditMaxChars     = 64;
    static constexpr int  kFirstFieldColumn = 1;      // the ID cell comes before the watch's cells as rows are built
    static constexpr int  kBankColumn       = 6;      // the list's last column, in the Watches pane alone; the gripper's is 0
    static constexpr int  kAddedWaitMs      = 2000;   // the milliseconds after a Tab's add before its value edit is dropped
    static constexpr int  kDeleteId         = 3;      // the bar's Delete, after UndoBarCommands' ids

    std::vector<DxuiListView::Cell>  MakeHeading      (const std::wstring & title) const;
    DxuiListView::Cell               MakeIdCell       (const std::wstring & text) const;
    DxuiListView::Cell               MakeTypeCell     (const std::wstring & text) const;
    static bool                      IsInRom          (Word pc);
    void                             ApplyLocalRows   (const DebuggerViewSnapshot & snapshot);
    void                             ApplyAutoRows    (const DebuggerViewSnapshot & snapshot);
    void                             AddBasicAutos    (const DebuggerViewSnapshot & snapshot, const std::vector<BasicAutoWatches::Row> & autos, std::vector<DxuiEditableGrid::GridRow> & rows);
    void                             AddExpressions   (const std::vector<DebuggerViewSnapshot::CAutoWatch> & autos, std::set<std::string> & ioListed, std::vector<DxuiEditableGrid::GridRow> & rows);
    void                             AddTouchedRows   (const DebuggerViewSnapshot & snapshot, std::vector<DxuiEditableGrid::GridRow> & rows);
    void                             AddPascalWords   (const DebuggerViewSnapshot & snapshot, std::vector<DxuiEditableGrid::GridRow> & rows);
    void                             ApplyBasicRows   (const DebuggerViewSnapshot & snapshot);
    std::set<std::string>            GetOtherLabels   (const DebuggerViewSnapshot & snapshot) const;
    void                             AddExpanderSlots (std::vector<DxuiEditableGrid::GridRow> & rows) const;
    static void                      AddLastCells     (std::vector<DxuiEditableGrid::GridRow> & rows);

    //  Only the Watches pane has the ID column. The Autos and Locals panes
    //  list Name, Value and Type, so their rows lose the ID cell, and a grid
    //  column of theirs is one less than the Watches pane's.
    int                              GetFirstGridField () const { return m_kind == Kind::Watches ? kFirstFieldColumn : 0; }
    void                             RemoveIdCells     (std::vector<DxuiEditableGrid::GridRow> & rows) const;

    //  C rows from `first` on, each listed while every row above it at a
    //  lesser depth is expanded; `key` starts each row's expansion key. A
    //  press on a row's expander, Enter on the row, or the Right and Left
    //  arrows expand or collapse it.
    void                             AddCRows       (const std::vector<CWatchRow> & cRows, size_t first, const std::string & key,
                                                     std::vector<DxuiEditableGrid::GridRow> & rows, const std::set<std::string> * pAssigned = nullptr);
    DxuiListView::Cell::Twisty       GetTwisty      (const CWatchRow & row, const std::string & key) const;
    static int                       GetTreeDepth   (const CWatchRow & row, DxuiListView::Cell::Twisty twisty);
    static void                      SetMissingCell (const CWatchRow & row, DxuiListView::Cell & value);
    bool                             TryToggleC     (int row);
    const CWatchRow                * GetCRowAt      (int row, std::string & key) const;
    const CWatchRow                * FindManualC    (int id, std::string & key) const;

    //  The selected rows a user can remove: the watches and the zero-page
    //  pointers. Delete, the bar's Delete and the menu's Remove remove every
    //  one of them, in one undoable step.
    std::vector<Row>                 GetRemovableSelection () const;
    void                             RemoveSelected        ();
    void                             RemoveRows            (const std::vector<Row> & rows);

    //  The menu's Remove and Keep for on a row in a selection act on the
    //  selection; on any other row, that row.
    void                             RemoveFromMenu        (const Row & row);
    std::vector<Row>                 GetActedRows          (const Row & row) const;

    //  Keep for: the watches and pointers moved to a debug project level, as
    //  an undoable step.
    struct KeptRows
    {
        std::vector<std::string>  watches;
        std::vector<std::string>  pointers;
    };

    void                              AddKeepForItems      (const Row & row, PaneMenuItems & items);
    PascalLabelChoices                FindLabels           (int row) const;
    void                              KeepFor              (const std::vector<Row> & rows, ProjectLevel level);
    std::map<ProjectLevel, KeptRows>  GetKeptRows          (const std::vector<Row> & rows) const;
    std::vector<DebuggerAction>       GetKeepActions       (const KeptRows & rows, ProjectLevel level) const;

    //  A watch or a zero-page pointer removed, as an undoable step: the undo
    //  adds it back where it was, and the redo removes it again.
    void                             RemoveWatch    (int id);
    void                             RemovePointer  (int slot);

    //  The text a watch is added back by: its expression, its address in hex,
    //  or BASIC and its variable.

    //  The grid's commit of a watch's cell, column 0 the expression and 1
    //  the value, and of the add row.
    bool                             CommitCell     (int row, int column, const std::wstring & typed, std::wstring & outError);
    bool                             AddWatch       (const std::wstring & typed, std::wstring & outError);
    void                             SetError       (const std::wstring & text);
    void                             NoteEditBegun  (int row);
    void                             EditAddedValue (const DebuggerViewSnapshot & snapshot);
    void                             RecordAdded    (const DebuggerViewSnapshot & snapshot);

    DxuiWindow                    & m_paneWindow;
    IPaneLayout                   & m_paneLayout;
    IPaneRouting                  & m_paneRouting;
    IPaneFocus                    & m_paneFocus;
    IPaneCommands                 & m_paneCommands;
    IPaneDialogs                  & m_paneDialogs;
    IPaneViews                    & m_paneViews;
    MemoryWindowGroup             & m_memory;
    const LatestSnapshot          & m_latest;
    const DebuggerPaneLook        & m_look;
    WatchHistory                    m_history;
    std::shared_ptr<DxuiCommand>    m_deleteCommand;
    DxuiEditableGrid              * m_grid                = nullptr;
    std::vector<int>                m_idsBeforeAdd;
    bool                            m_isValueEditAfterAdd = false;
    ULONGLONG                       m_addedBy             = 0;   // when the value edit after an add is dropped
    std::string                     m_addedText;   // an add whose undo step waits for a snapshot with its id
    Clock                          m_clock                    = [] { return GetTickCount64(); };
    std::vector<Row>               m_rows;
    Edit                           m_edit;
    Kind                           m_kind                     = Kind::Watches;
    BasicAutoWatches               m_basicAutos;
    BasicVariableChanges           m_basicVariables;
    std::vector<CWatchRow>         m_cRows;
    std::vector<std::string>       m_cKeys;
    std::set<std::string>          m_cExpanded;
    std::wstring                   m_fittedText;
};
