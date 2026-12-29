#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphNavigator.h"
#include "Ui/Debugger/Panes/GraphBuildPace.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"

class CommDataSplit;
class CommGraphSplit;
class LogOverview;
class CommHexContent;
class CommLogPane;
class CommSignalGraph;





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController
//
//  The serial log or the network log: the graph across the top, the list
//  under it, and under the list a hex view of the selected rows' bytes or of
//  everything the port or socket sent and received. The bar has a toggle for
//  each of the graph's lanes, Zoom in and Zoom out, the hex view's toggles,
//  and in the serial log one for a modem's commands.
//
//  The graph covers the log's whole timeline until a zoom, and a strip over it
//  has the timeline with the part the graph covers. A zoomed graph is at the
//  row the keyboard is on, or while the list is at its newest row, moves with
//  new rows. The serial graph is of that row's port. The list follows a region
//  selected on the graph, and not the zoom.
//
////////////////////////////////////////////////////////////////////////////////

class CommLogController : public EventLogController
{
public:
    //  The bar's ids for the region's buttons.
    static constexpr int  kZoomToRegion = 26;
    static constexpr int  kClearRegion  = kZoomToRegion + 1;

    CommLogController (const DebuggerPaneParts & parts, DebugLogKind kind);
    ~CommLogController() override;

    CommLogPane                 & GetModel       () const { return *m_model; }
    CommSignalGraph             & GetGraph       () const { return *m_graph; }
    LogOverview                 & GetOverview    () const { return *m_overview; }
    CommHexContent              & GetHexContent  () const { return *m_hexContent; }
    DxuiHexView                 & GetHexView     () const { return *m_hex; }
    uint64_t                      GetSpan        () const;

    const std::optional<CommGraphNavigator::Range>  & GetRegion () const { return m_navigator.GetRegion(); }

    void                          CreateControls  () override;
    void                          Configure       () override;
    void                          SetTextZoom     (float zoom) override;
    bool                          Tick            (int64_t nowMs) override;
    void                          AddToDock       (DxuiDockSite & dock) override;
    std::vector<IDxuiControl *>   GetControls     () const override;
    void                          ApplyLogDeltas  (const DebugLogDeltas & deltas, bool isWindowVisible) override;
    bool                          TryGetTipAt     (POINT clientPx, DxuiTip & tip);
    bool                          TryGetByteTipAt (POINT clientPx, DxuiTip & tip);

    //  The wheel over the graph and the mouse's back and forward buttons;
    //  the graph's drag and its line at the pointer, the splitter and the hex
    //  view; and Alt+Left and Alt+Right.
    bool                          RouteEarlyMouse     (const DxuiMouseEvent & ev) override;
    bool                          RouteContentMouse   (const DxuiMouseEvent & ev) override;
    bool                          RouteMiddleMouse    (const DxuiMouseEvent & ev) override;
    bool                          RouteEditKey        (const DxuiKeyEvent & ev, IDxuiControl * focused) override;
    void                          AddContentMenuItems (POINT clientPx, PaneMenuItems & items) override;

    //  The graph's zoom, apart from the panes' text.
    bool                          ZoomContent      (float notches, std::optional<POINT> clientPx) override;
    bool                          ResetContentZoom () override;

    void                          Zoom           (bool isIn);
    void                          ShowLane       (size_t lane, bool isShown);
    void                          ShowHex        (bool isShown);
    void                          ShowWhole      (bool isWhole);
    void                          ShowModemLines (bool isShown);

    SharedLogLanes              * GetSharedLanes () const override { return m_shared.get(); }
    void                          AddLog         (const ILogLaneSource & source, bool isAdded) override;
    void                          BuildLanes     (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) override;

    std::string                   GetOptionsText () const override;
    void                          SetOptionsText (const std::string & text) override;

protected:
    std::wstring       GetModelText     (bool isSelectedOnly) const override;
    void               SetModelShown    (bool isShown) override;
    size_t             GetTextColumn    () const override;
    void               SetMenus         () override {}
    IEventLogFilter  * GetColumnFilters () const override;
    ILogCycles       * GetCycles        () const override;

    //  The Lanes menu has the other logs' lanes, since the bar has a toggle for
    //  each of this log's.
    std::vector<std::wstring>  GetMenuLanes    () const override { return m_addedNames; }
    bool                       IsMenuLaneShown (const std::wstring & name) const override { return !m_hiddenAdded.contains (name); }
    void                       ShowMenuLane    (const std::wstring & name, bool isShown) override;
    bool                       HasHiddenLanes  () const override;
    void                       ShowAllLanes    () override;
    bool                       IsGraphShown    () const override { return true; }

private:
    //  A row, however many rows go in front of it or are dropped.
    struct RowKey
    {
        uint64_t  position = 0;
        uint64_t  cycle    = 0;

        bool  operator== (const RowKey &) const = default;
    };

    bool                   IsNetwork            () const { return m_kind == DebugLogKind::Network; }
    void                   SetBarEntries        ();
    void                   AddHexEntries        (std::vector<DxuiToolbar::Entry> & entries);
    void                   AddLaneMenuItems     (std::optional<size_t> lane, PaneMenuItems & items);
    void                   UpdateGraph          ();
    void                   OnLanesChanged       ();
    void                   AddSharedLanes       (const CommGraphZoom::Range & range, std::vector<CommLane> & lanes, std::vector<bool> & shown);
    void                   FollowRows           (const std::optional<RowKey> & selected, const std::optional<RowKey> & newest);
    void                   UpdateHex            (bool isByteChoice);
    void                   OnByteChosen         (size_t row);
    void                   OnNavigated          ();
    void                   OnRegionChanged      ();
    void                   ShowRegion           ();
    void                   OnSplitterMoved      (int positionDip);
    void                   OnGraphSplitterMoved (int positionDip);
    void                   UpdateMinimum        ();
    std::optional<size_t>  GetSelectedIndex     () const;
    std::vector<size_t>    GetSelectedRows      () const;
    std::optional<RowKey>  GetRowKey            (std::optional<size_t> row) const;

    DxuiWindow                    & m_paneWindow;
    IPaneLayout                   & m_paneLayout;
    IPaneBars                     & m_paneBars;
    IPaneRouting                  & m_paneRouting;
    IPaneFocus                    & m_paneFocus;
    IPaneTips                     & m_paneTips;
    IPanePlaces                   & m_panePlaces;
    std::unique_ptr<CommLogPane>    m_model;
    LogOverview                   * m_overview        = nullptr;
    CommSignalGraph               * m_graph           = nullptr;
    DxuiSplitter                  * m_graphSplitter   = nullptr;
    DxuiSplitter                  * m_splitter        = nullptr;
    DxuiHexView                   * m_hex             = nullptr;
    std::unique_ptr<CommDataSplit>  m_split;
    std::unique_ptr<CommGraphSplit> m_graphSplit;
    std::unique_ptr<CommHexContent> m_hexContent;
    CommGraphNavigator              m_navigator;
    GraphBuildPace                  m_pace;
    std::unique_ptr<SharedLogLanes> m_shared          = std::make_unique<SharedLogLanes>();
    std::vector<std::wstring>       m_addedNames;               // the other logs' lanes in the graph
    std::set<std::wstring>          m_hiddenAdded;              // and the ones the user has hidden
    bool                            m_isGraphDue      = true;   // the lanes, the span or what the graph covers changed
    bool                            m_isAtNewest      = true;   // the graph is at the newest row and not the keyboard's
    std::optional<uint64_t>         m_markedCycle;              // the cycle of the byte clicked in the hex view
    std::optional<RowKey>           m_graphedSelected;          // the keyboard's row when the graph was last built
    std::optional<RowKey>           m_graphedNewest;            // the newest row then
    size_t                          m_graphedCount    = 0;      // the rows then
    uint64_t                        m_graphedBefore   = UINT64_MAX;   // and the position the machine was taken back to
};
