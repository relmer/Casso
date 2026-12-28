#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommGraphNavigator.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"

class CommGraphSplit;
class CommSignalGraph;
class DebuggerPaneFrame;
class VideoFrameView;
class DebuggerPaneLook;
struct DebuggerPaneParts;





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart
//
//  The graph over the video log's list, with a lane for each display switch, and
//  beside it a picture of one frame's modes. A splitter is between them and the
//  list.
//
//  The graph is centered on the selected row, or ends at the newest one, until
//  a zoom or a pan fixes the cycles it covers, as the serial log's graph does.
//  The picture is of the selected row's frame, or with no row selected of the
//  last whole frame before the newest row, if it has one.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class VideoGraphPart
{
public:
    using ChangeFn = std::function<void ()>;
    using Rows     = std::vector<IoLogRow>;

    static constexpr int  kLabelDip = 92;

    explicit VideoGraphPart (const DebuggerPaneParts & parts);
    ~VideoGraphPart();

    //  Creates the graph, the picture and the splitter as children of the
    //  window. `onChanged` is called when the user moves the splitter or
    //  turns the graph on or off, before the dock is laid out again.
    void                         Create         (DxuiListView * list, int minListDip, ChangeFn onChanged);

    IDxuiControl               * GetContent     () const;
    int                          GetMinimumDip  () const;
    std::vector<IDxuiControl *>  GetControls    () const;
    CommSignalGraph            & GetGraph       () const { return *m_graph; }
    VideoFrameView             & GetFrameView   () const { return *m_picture; }

    bool                         IsShown        () const { return m_isShown; }
    void                         Show           (bool isShown);

    //  The rows, the one selected, the machine's position they are listed up
    //  to, and whether the list is at its newest row.
    void                         Update         (const Rows & rows, std::optional<size_t> selected, uint64_t before, bool isAtBottom);

    //  ";graph=1;laneHeight=18.00", and back from a text with it.
    std::string                  GetOptionsText () const;
    void                         SetOptionsText (const std::string & text);

    bool                         RouteEarlyMouse  (const DxuiMouseEvent & ev, const DebuggerPaneFrame * frame);
    bool                         RouteMouse       (const DxuiMouseEvent & ev);
    bool                         RouteMiddleMouse (const DxuiMouseEvent & ev);
    bool                         RouteKey         (const DxuiKeyEvent & ev);
    bool                         Zoom             (bool isIn);
    bool                         ResetZoom        ();

    //  The lanes over [first, last), from the rows near `anchor`.
    static void                  BuildLanes     (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

private:
    //  A row, however many rows go in front of it or are dropped.
    using RowKey = std::pair<uint64_t, uint64_t>;    // its position and cycle

    bool                         IsUsable        () const;
    bool                         TryGetTipAt     (POINT clientPx, DxuiTip & tip) const;
    bool                         TryGetFrameTip  (POINT clientPx, DxuiTip & tip) const;
    void                         OnSplitterMoved (int positionDip);
    void                         OnNavigated     ();
    void                         Rebuild         ();
    std::optional<size_t>        FindNewest      () const;
    std::optional<size_t>        FindWholeFrame  (std::optional<size_t> newest) const;
    std::optional<RowKey>        GetKey          (std::optional<size_t> row) const;

    DxuiWindow                       & m_window;
    IPaneLayout                      & m_layout;
    IPaneRouting                     & m_routing;
    const DebuggerPaneLook           & m_look;
    ChangeFn                           m_onChanged;
    CommGraphNavigator                 m_navigator;
    DxuiListView                     * m_list         = nullptr;
    CommSignalGraph                  * m_graph        = nullptr;
    VideoFrameView                   * m_picture      = nullptr;
    DxuiSplitter                     * m_splitter     = nullptr;
    std::unique_ptr<CommGraphSplit>    m_split;
    bool                               m_isShown      = true;

    //  What the graph was last built from.
    const Rows                       * m_rows         = nullptr;
    std::optional<size_t>              m_selected;
    uint64_t                           m_before       = UINT64_MAX;
    std::optional<RowKey>              m_selectedKey;
    std::optional<RowKey>              m_newestKey;
    size_t                             m_rowCount     = 0;
    bool                               m_isAtNewest   = true;
    bool                               m_isDue        = true;
};
