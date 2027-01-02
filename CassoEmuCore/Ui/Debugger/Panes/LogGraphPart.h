#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/ILogCycles.h"
#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommGraphNavigator.h"
#include "Ui/Debugger/Panes/GraphBuildPace.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/PaneHostInterfaces.h"
#include "Ui/Debugger/Panes/SharedLogLanes.h"

class CommGraphSplit;
class CommSignalGraph;
class LogOverview;
class DebuggerPaneFrame;
class DebuggerPaneLook;
struct DebuggerPaneParts;





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart
//
//  The graph over a log's list, with a splitter between them, and over the
//  graph a strip with the log's whole timeline. A log's graph is a class
//  derived from this one that builds its lanes.
//
//  The graph covers the whole timeline until a zoom, as the serial log's does.
//  The list scrolls to a region selected on the graph, and the region's rows
//  are marked (CommGraphNavigator).
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class LogGraphPart
{
public:
    using ChangeFn = std::function<void ()>;
    using Rows     = std::vector<IoLogRow>;

    //  Wide enough for the longest lane name, "Scanline at handler start".
    static constexpr int  kLabelDip = 184;

    //  `log` is the log whose entries the graph is built from, and `name` the
    //  graph's accessible name.
    LogGraphPart (const DebuggerPaneParts & parts, IoLogKind log, std::wstring name);
    virtual ~LogGraphPart();

    //  Creates the graph and the splitter as children of the window.
    //  `onChanged` is called when the user moves the splitter or turns the
    //  graph on or off, or when the graph has another number of lanes,
    //  before the dock is laid out again.
    void                         Create         (DxuiListView * list, int minListDip, ChangeFn onChanged);

    //  The same with more than the list under the graph.
    void                         Create         (DxuiListView * list, IDxuiControl * content, std::function<int()> getMinimumDip, ChangeFn onChanged);

    //  The log, whose list follows the region.
    void                         SetLog         (ILogCycles * log) { m_log = log; }

    IDxuiControl               * GetContent     () const;
    int                          GetMinimumDip  () const;
    std::vector<IDxuiControl *>  GetControls    () const;
    CommSignalGraph            & GetGraph       () const { return *m_graph; }
    LogOverview                & GetOverview    () const { return *m_overview; }

    CommGraphNavigator         & GetNavigator   ()       { return m_navigator; }

    bool                         IsShown        () const { return m_isShown; }
    void                         Show           (bool isShown);

    //  The lanes again, after an option of them changed.
    void                         Refresh        () { m_isDue = true; Rebuild(); }

    //  The rows, the one selected, the machine's position they are listed up
    //  to, and whether the list is at its newest row.
    void                         Update         (const Rows & rows, std::optional<size_t> selected, uint64_t before, bool isAtBottom);

    //  The lanes in the log, with the ones the user has hidden, by name. A lane
    //  that is hidden stays hidden when the log is without it for a time.
    const std::vector<std::wstring>  & GetLaneNames   () const { return m_laneNames; }
    bool                               IsLaneShown    (const std::wstring & name) const { return !m_hiddenLanes.contains (name); }
    bool                               HasHiddenLanes () const { return !m_hiddenLanes.empty(); }
    void                               ShowLane       (const std::wstring & name, bool isShown);
    void                               ShowAllLanes   ();

    //  The other logs' lanes; and the graph again after the user adds or removes
    //  some.
    SharedLogLanes             & GetShared      () { return m_shared; }
    void                         AddLog         (const ILogLaneSource & source, bool isAdded);

    //  This log's lanes over [first, last), for another log's graph.
    void                         BuildLanes     (const Rows & rows, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

    //  For a right click on a lane: Hide, and Show all lanes with one hidden.
    void                         AddMenuItems   (POINT clientPx, PaneMenuItems & items);

    //  ";graph=1;laneHeight=18.00;hiddenLanes=TEXT,MIXED;addedLanes=soundlog", and
    //  back from a text with it.
    std::string                  GetOptionsText () const;
    void                         SetOptionsText (const std::string & text);

    bool                         RouteEarlyMouse  (const DxuiMouseEvent & ev, const DebuggerPaneFrame * frame);
    bool                         RouteMouse       (const DxuiMouseEvent & ev);
    bool                         RouteMiddleMouse (const DxuiMouseEvent & ev);
    bool                         RouteKey         (const DxuiKeyEvent & ev, const IDxuiControl * focused);
    bool                         Zoom             (bool isIn);
    bool                         ResetZoom        ();

protected:
    //  The lanes over [first, last), and which of them to show; all of them for
    //  an empty `outShown`.
    virtual void                 AddLanes       (const Rows & rows, uint64_t before, uint64_t first, uint64_t last,
                                                 std::vector<CommLane> & outLanes, std::vector<bool> & outShown) = 0;

    //  Whether the lanes depend on the selected region.
    virtual bool                 HasRegionLanes () const { return false; }

    //  A part at the right end of the graph, for a log with one.
    virtual void                 CreateBeside   (DxuiWindow & window, CommGraphSplit & split) { (void) window; (void) split; }
    virtual IDxuiControl       * GetBeside      () const { return nullptr; }

    //  The part's content, from the selected row or the newest one before the
    //  machine's position; `rows` is null while the graph is off.
    virtual void                 UpdateBeside   (const Rows * rows, std::optional<size_t> selected, std::optional<size_t> newest, uint64_t before)
    {
        (void) rows;
        (void) selected;
        (void) newest;
        (void) before;
    }

    //  The cycle at the pointer on the graph, for the part beside it. It has the
    //  content from UpdateBeside again once the pointer is off the graph.
    virtual void                 PointBeside    (const Rows & rows, uint64_t cycle, uint64_t before) { (void) rows; (void) cycle; (void) before; }

    bool                         IsUsable       () const;

private:
    //  A row, however many rows go in front of it or are dropped.
    using RowKey = std::pair<uint64_t, uint64_t>;    // its position and cycle

    bool                         TryGetTipAt     (POINT clientPx, DxuiTip & tip) const;
    void                         OnSplitterMoved (int positionDip);
    void                         OnNavigated     ();
    void                         OnRegionChanged ();
    void                         ShowRegion      ();

    //  With `isSameLog`, only the selected row is another one: the lanes are
    //  built again only for another range.
    void                         Rebuild         (bool isSameLog = false);

    void                         ShowBeside      ();
    void                         OnLanesChanged  ();
    void                         HideLanes       (const std::vector<CommLane> & lanes, std::vector<bool> & shown);
    std::optional<size_t>        FindOldest      () const;
    std::optional<size_t>        FindNewest      () const;
    std::optional<RowKey>        GetKey          (std::optional<size_t> row) const;

    DxuiWindow                       & m_window;
    IPaneLayout                      & m_layout;
    IPaneRouting                     & m_routing;
    IPaneFocus                       & m_focus;
    const DebuggerPaneLook           & m_look;
    IoLogKind                          m_kind;
    std::wstring                       m_name;
    ChangeFn                           m_onChanged;
    CommGraphNavigator                 m_navigator;
    DxuiListView                     * m_list         = nullptr;
    ILogCycles                       * m_log          = nullptr;
    CommSignalGraph                  * m_graph        = nullptr;
    LogOverview                      * m_overview     = nullptr;
    DxuiSplitter                     * m_splitter     = nullptr;
    std::unique_ptr<CommGraphSplit>    m_split;
    bool                               m_isShown      = true;
    std::vector<std::wstring>          m_laneNames;
    std::set<std::wstring>             m_hiddenLanes;
    SharedLogLanes                     m_shared;

    //  What the graph was last built from.
    const Rows                           * m_rows        = nullptr;
    std::optional<size_t>                  m_selected;
    uint64_t                               m_before      = UINT64_MAX;
    std::optional<RowKey>                  m_selectedKey;
    std::optional<RowKey>                  m_newestKey;
    std::optional<CommGraphZoom::Range>    m_builtRange;
    size_t                                 m_rowCount    = 0;
    uint64_t                               m_builtBefore = UINT64_MAX;
    bool                                   m_isAtNewest  = true;
    bool                                   m_isDue       = true;
    GraphBuildPace                         m_pace;
};
