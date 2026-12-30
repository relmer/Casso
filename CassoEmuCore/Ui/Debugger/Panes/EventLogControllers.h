#pragma once

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/EventLogPane.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/SharedLogLanes.h"

class DiskGraphPart;
class DiskLogPane;
class InputLogPane;
class IoLogPane;
class CommGraphNavigator;
class LogGraphPart;
class LogHexPart;
class SoundGraphPart;
class VideoGraphPart;





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController
//
//  An event log pane: its bar over its list, with the list's rows from the
//  log's model. Each pane is closed until the user first opens it; its
//  options text then has "open=1". The machine's thread sends the rows as
//  deltas, which the window takes each frame and passes to each log.
//
////////////////////////////////////////////////////////////////////////////////

class EventLogController : public IDebuggerPane, public ILogLaneSource
{
public:
    //  The least height a log's list opens at: its headings and several rows.
    static constexpr int  kMinListDip = 150;

    EventLogController (const DebuggerPaneParts & parts, std::wstring id, std::wstring title, DebugLogKind kind);
    ~EventLogController() override;

    DxuiToolbar                * GetBar             () const { return m_bar.GetBar(); }

    const std::wstring              & GetId                () const override { return m_id; }
    std::wstring                      GetTitle             () const override { return m_title; }
    bool                              TryGetOpened         (bool & isOpened) const override { isOpened = m_isOpened; return true; }
    void                              Open                 () override;
    IDxuiControl                    * GetContent           () const override;
    std::vector<DxuiListView *>       GetLists             () const override { return { m_list }; }
    std::vector<DxuiToolbar *>        GetBars              () const override { return { m_bar.GetBar() }; }
    IDxuiFindTarget                 * GetFindView          () const override { return m_list; }
    DebuggerPaneFrame               * GetFindFrame         () const override { return m_frame.get(); }
    bool                              HasOwnColumnWidths   () const override { return true; }
    bool                              HasTextLists         () const override { return false; }   // monospace, as the trace is
    void                              Apply                (const DebuggerViewSnapshot & snapshot) override;
    void                              OnProjectSwitched    () override;
    void                              OnWindowClose        () override;
    void                              PlaceBar             () override { m_bar.Place(); }
    bool                              RouteBarMouse        (const DxuiMouseEvent & ev) override { return m_bar.RouteMouse (ev); }
    bool                              RouteEditKey         (const DxuiKeyEvent & ev, IDxuiControl * focused) override;
    bool                              RouteEarlyMouse      (const DxuiMouseEvent & ev) override;
    bool                              RouteContentMouse    (const DxuiMouseEvent & ev) override;
    bool                              RouteMiddleMouse     (const DxuiMouseEvent & ev) override;
    bool                              ZoomContent          (float notches, std::optional<POINT> clientPx) override;
    bool                              ResetContentZoom     () override;
    bool                              AddMenuItems         (DxuiListView * list, int row, PaneMenuItems & items) override;
    void                              AddContentMenuItems  (POINT clientPx, PaneMenuItems & items) override;
    bool                              AddColumnMenuItems   (DxuiListView * list, std::vector<std::shared_ptr<DxuiCommand>> & commands) override;
    std::vector<DxuiPopupMenuItem>    GetColumnFilterItems (DxuiListView * list, size_t column, std::vector<std::shared_ptr<DxuiCommand>> & commands) override;

    //  ILogLaneSource, for a log with a graph.
    ILogLaneSource                  * GetLaneSource        () override;
    void                              SetLaneSources       (const std::vector<ILogLaneSource *> & sources) override;
    const char                      * GetLaneLogName       () const override;
    std::wstring                      GetLaneLogTitle      () const override;
    static std::wstring               GetInSentence        (std::wstring title);
    void                              UseLanes             (const void * user, bool isUsed) override;
    uint64_t                          GetLaneRevision      () const override;
    std::optional<uint64_t>           GetFirstLaneCycle    () const override;
    void                              RequestLanes         (uint64_t first) override;
    void                              BuildLanes           (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) override { (void) first; (void) last; (void) outLanes; }

    //  The other logs' lanes in the graph, or null in a log without one; and a
    //  log's lanes added to it or removed.
    virtual SharedLogLanes          * GetSharedLanes       () const;
    virtual void                      AddLog               (const ILogLaneSource & source, bool isAdded);

    //  The graph over the list of a log with one LogGraphPart draws, or null.
    LogGraphPart               * GetLaneGraph       () const { return m_laneGraph.get(); }

protected:
    //  The model's own text, options and visibility, and the column that
    //  is always in the list.
    virtual std::wstring         GetModelText       (bool isSelectedOnly) const = 0;
    virtual std::string          GetOptionsText     () const = 0;
    virtual void                 SetOptionsText     (const std::string & text) = 0;
    virtual void                 SetModelShown      (bool isShown) = 0;
    virtual size_t               GetTextColumn      () const = 0;

    //  Builds the drop-downs' rows again, before each opens.
    virtual void                 SetMenus           () = 0;

    //  The model's column filters, which the headings' chevrons open.
    virtual IEventLogFilter    * GetColumnFilters   () const = 0;

    //  Each filterable heading's chevron and funnel, and a chevron's menu: the
    //  column's values as check boxes, or its comparisons.
    void                         ConfigureColumnFilters ();
    void                         ShowColumnFilter       (size_t column, RECT chevronPx);
    void                         AskComparison          (size_t column, IEventLogFilter::Op op);
    void                         AskTextMatch           (size_t column, bool isExcluded);
    void                         ShowFilterState        ();

    //  Creates the list and then the bar, which paints over it; sets up the
    //  bar as the other panes' bars, its menus built before each press; and
    //  reads the options and whether the pane was ever opened.
    void                         CreateListAndBar   ();
    void                         ConfigureBar       ();
    std::string                  LoadOptions        ();
    void                         SaveOptions        ();

    //  Adds an entry to the bar's list of entries, and its command to the
    //  pane's commands.
    std::shared_ptr<DxuiCommand> AddEntry           (std::vector<DxuiToolbar::Entry> & entries, int id, const wchar_t * label, const wchar_t * tip,
                                                     DxuiToolbar::Kind kind, int group);

    //  A log whose rows open to their entries: the list's arrows, and the
    //  toggle that has every entry on a row apart.
    void                         ConfigureGroups    (ILogGroups & groups);
    void                         AddGroupEntry      (std::vector<DxuiToolbar::Entry> & entries);
    void                         RepaintGroups      ();

    //  The toggle of a log's hex view.
    std::shared_ptr<DxuiCommand> AddHexEntry        (std::vector<DxuiToolbar::Entry> & entries);

    //  The graph's toggle and its zoom, and the pane's least height again once
    //  the graph's changes.
    void                         AddGraphEntries    (std::vector<DxuiToolbar::Entry> & entries, const wchar_t * tip);
    void                         OnGraphChanged     ();

    //  The rows of the Lanes menu, again when the graph has other lanes: a check
    //  box for each lane, and one for each other log whose lanes can be added.
    void                         SetLaneMenu        ();
    void                         AddLaneEntry       (std::vector<DxuiToolbar::Entry> & entries, const wchar_t * tip);

    //  The lanes in the menu, and the ones hidden.
    virtual std::vector<std::wstring>  GetMenuLanes    () const;
    virtual bool                       IsMenuLaneShown (const std::wstring & name) const;
    virtual void                       ShowMenuLane    (const std::wstring & name, bool isShown);
    virtual bool                       HasHiddenLanes  () const;
    virtual void                       ShowAllLanes    ();
    virtual bool                       IsGraphShown    () const;

    //  The model of a log with a graph, or null.
    virtual ILogCycles               * GetCycles       () const { return nullptr; }

    //  Whether the model's rows are used: in its pane, or in another log's graph.
    //  Also marks the logs this one's graph has lanes from as in use.
    bool                         UpdateUse          (bool isWindowVisible, bool isPaneOpen);

    //  A menu row that opens the Profiler with the region selected on the graph.
    void                         AddProfileItem     (const CommGraphNavigator & navigator, PaneMenuItems & items);

    //  The buttons for the region selected on a graph, the first with the id
    //  `firstId`.
    void                         AddRegionEntries   (std::vector<DxuiToolbar::Entry> & entries, int firstId, CommGraphNavigator & navigator);

    virtual int                  GetMinimumDip      () const;
    void                         UpdateMinimum      ();

    //  Its options, or an empty string in a log without one.
    std::string                  GetGraphOptions    () const;
    void                         SetGraphOptions    (const std::string & text);

    bool                         CopyRows           (bool isAll);

    //  The symbol at or before an address, or an empty string.
    std::wstring                 FindSymbol         (Word address) const;

    IDebuggerWindowHost        * GetWindowHost      () const { return m_windowHost; }

    DxuiWindow                                 & m_paneWindow;
    IPaneDialogs                               & m_paneDialogs;
    IPaneLayout                                & m_paneLayout;
    IPaneRouting                               & m_paneRouting;
    IPaneNavigator                             & m_paneNavigator;
    const DebuggerPaneLook                     & m_look;
    IDebuggerWindowHost * const                & m_windowHost;
    std::wstring                                 m_id;
    std::wstring                                 m_title;
    DebugLogKind                                 m_kind;
    PaneBarSlot                                  m_bar;
    DxuiListView                               * m_list           = nullptr;
    std::unique_ptr<DebuggerPaneFrame>           m_frame;
    std::vector<std::shared_ptr<DxuiCommand>>    m_commands;
    ILogGroups                                 * m_groups         = nullptr;
    std::unique_ptr<LogGraphPart>                m_laneGraph;
    std::vector<std::wstring>                    m_menuLanes;        // the lanes in the Lanes menu
    bool                                         m_isLaneMenuDue  = false;
    std::set<const void *>                       m_laneUsers;        // the graphs with this log's lanes
    std::shared_ptr<const SymbolTable>           m_symbols;
    std::vector<std::shared_ptr<DxuiCommand>>    m_filterCommands;   // the open chevron menu's rows
    bool                                         m_isOpened       = false;

    //  From the last snapshot: the position the machine has been taken back
    //  to, none while live; whether the machine is a //c; and whether it has
    //  a disk drive.
    uint64_t                                     m_shownBefore = UINT64_MAX;
    bool                                         m_isTwoC      = false;
    bool                                         m_isApple3    = false;
    bool                                         m_hasDisk     = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController
//
//  The disk log: its columns' chevrons filter its rows, and a line under its
//  bar indicates a machine with no disk drives. Under the list is a hex view of
//  the sectors or blocks its selected rows read or wrote.
//
////////////////////////////////////////////////////////////////////////////////

class DiskLogController : public EventLogController
{
public:
    explicit DiskLogController (const DebuggerPaneParts & parts);
    ~DiskLogController() override;

    DiskLogPane                     & GetModel         () const { return *m_model; }

    void                              CreateControls   () override;
    void                              Configure        () override;
    void                              AddToDock        (DxuiDockSite & dock) override;
    std::vector<IDxuiControl *>       GetControls      () const override;
    void                              ApplyLogDeltas   (const DebugLogDeltas & deltas, bool isWindowVisible) override;
    bool                              AddMenuItems     (DxuiListView * list, int row, PaneMenuItems & items) override;

    LogHexPart                      & GetHexPart          () const { return *m_hex; }
    void                              SetTextZoom         (float zoom) override;
    bool                              Tick                (int64_t nowMs) override;
    bool                              RouteContentMouse   (const DxuiMouseEvent & ev) override;
    void                              AddContentMenuItems (POINT clientPx, PaneMenuItems & items) override;
    void                              BuildLanes          (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) override;

protected:
    ILogCycles                      * GetCycles        () const override;
    std::wstring                      GetModelText     (bool isSelectedOnly) const override;
    std::string                       GetOptionsText   () const override;
    void                              SetOptionsText   (const std::string & text) override;
    void                              SetModelShown    (bool isShown) override;
    size_t                            GetTextColumn    () const override;
    void                              SetMenus         () override {}
    IEventLogFilter                 * GetColumnFilters () const override;

private:
    static constexpr int  kErrorDip = 20;

    void                   SetBarEntries ();
    void                   OnHexChanged  ();
    std::optional<size_t>  GetRowIndex   (int row) const;

    DxuiWindow                    & m_paneWindow;
    IPaneBars                     & m_paneBars;
    IPaneRouting                  & m_paneRouting;
    IPanePlaces                   & m_panePlaces;
    std::unique_ptr<DiskLogPane>    m_model;
    std::unique_ptr<LogHexPart>     m_hex;
    DxuiLabel                     * m_error       = nullptr;
    DiskGraphPart                 * m_diskGraph   = nullptr;     // m_laneGraph
};





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController
//
//  The input log: its bar has the guest's and the host's input and each
//  paddle pair's view.
//
////////////////////////////////////////////////////////////////////////////////

class InputLogController : public EventLogController
{
public:
    explicit InputLogController (const DebuggerPaneParts & parts);
    ~InputLogController() override;

    InputLogPane                & GetModel       () const { return *m_model; }

    void                          CreateControls () override;
    void                          Configure      () override;
    void                          AddToDock      (DxuiDockSite & dock) override;
    std::vector<IDxuiControl *>   GetControls    () const override;
    void                          ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible) override;


protected:
    std::wstring       GetModelText     (bool isSelectedOnly) const override;
    std::string        GetOptionsText   () const override;
    void               SetOptionsText   (const std::string & text) override;
    void               SetModelShown    (bool isShown) override;
    size_t             GetTextColumn    () const override;
    void               SetMenus         () override;
    IEventLogFilter  * GetColumnFilters () const override;

private:
    void          SetBarEntries    ();
    std::wstring  GetPairLabel     (int pair) const;

    IPaneBars                      & m_paneBars;
    IPanePlaces                    & m_panePlaces;
    std::unique_ptr<InputLogPane>    m_model;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController
//
//  The video log or the sound log (FR-198): its bar has Clear and Save,
//  which run VIDEOLOG or SOUNDLOG CLEAR and SAVE, so the pane and the
//  console agree on what the log holds.
//
////////////////////////////////////////////////////////////////////////////////

class IoLogController : public EventLogController
{
public:
    IoLogController (const DebuggerPaneParts & parts, DebugLogKind kind);
    ~IoLogController() override;

    IoLogPane                   & GetModel       () const { return *m_model; }

    //  The video log's graph and frame picture; null in the sound log.
    VideoGraphPart              * GetGraphPart   () const { return m_videoGraph; }

    void                          CreateControls () override;
    void                          Configure      () override;
    void                          AddToDock      (DxuiDockSite & dock) override;
    std::vector<IDxuiControl *>   GetControls    () const override;
    void                          ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible) override;
    bool                          AddMenuItems   (DxuiListView * list, int row, PaneMenuItems & items) override;

    //  Moves the machine to just after a row's instruction in its history.
    void                          GoToRow        (int row);

    void                          BuildLanes     (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) override;

    //  What Clear and Save run, for the log this pane shows.
    void                          Clear          ();
    void                          Save           ();

protected:
    std::wstring       GetModelText     (bool isSelectedOnly) const override;
    std::string        GetOptionsText   () const override;
    void               SetOptionsText   (const std::string & text) override;
    void               SetModelShown    (bool isShown) override;
    size_t             GetTextColumn    () const override;
    void               SetMenus         () override {}
    ILogCycles       * GetCycles        () const override;
    IEventLogFilter  * GetColumnFilters () const override;

private:
    bool                   IsVideo         () const { return m_kind == DebugLogKind::Video; }
    void                   SetBarEntries   ();
    void                   AddVideoEntries (std::vector<DxuiToolbar::Entry> & entries);
    void                   ShowModelRows   ();
    void                   ShowReadsLane   ();
    void                   OpenRepeats     (int row, bool isOpen);
    std::optional<size_t>  GetRowIndex     (int row) const;

    IPaneDialogs                      & m_paneDialogs;
    IPaneBars                         & m_paneBars;
    IPaneRouting                      & m_paneRouting;
    IPanePlaces                       & m_panePlaces;
    IPaneCommands                     & m_paneCommands;
    IPaneNavigator                    & m_navigator;
    const LatestSnapshot              & m_latest;
    std::unique_ptr<IoLogPane>          m_model;
    VideoGraphPart                    * m_videoGraph = nullptr;     // m_laneGraph, as the log's kind of graph
    SoundGraphPart                    * m_soundGraph = nullptr;
};
