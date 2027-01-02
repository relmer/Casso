#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphZoom.h"
#include "Ui/Debugger/Panes/DoublePress.h"
#include "Ui/Debugger/Panes/ILogCycles.h"

class CommSignalGraph;
class LogOverview;





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator
//
//  The mouse and keyboard on a log's graph: its zoom, and a region of its
//  cycles, which is apart from the zoom.
//
//  The wheel zooms around the pointer, or pans with Shift. Each zoom is a state
//  that back and forward move through, one turn of the wheel being one state.
//
//  A drag selects the cycles it crosses, and a drag of an end of the region
//  moves that end. The region stays selected through zooms and pans until
//  another replaces it or it is cleared. A click outside it clears it, and a
//  double-click in it zooms to it. The
//  keyboard moves a cursor across the graph, and with Shift one end of the
//  region with it.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraphNavigator
{
public:
    using ChangedFn = std::function<void ()>;
    using State     = CommGraphZoom::State;
    using Extent    = CommGraphZoom::Extent;
    using Range     = ILogCycles::Range;

    //  `onChanged` is called after a change of the cycles on the graph or of the
    //  cursor, and `onRegion` after one of the region.
    CommGraphNavigator (ChangedFn onChanged, ChangedFn onRegion) : m_onChanged (std::move (onChanged)), m_onRegion (std::move (onRegion)) {}

    void                   SetGraph   (CommSignalGraph * graph) { m_graph = graph; }

    CommGraphZoom        & GetZoom    ()       { return m_zoom; }
    const CommGraphZoom  & GetZoom    () const { return m_zoom; }

    //  The strip with the whole timeline, whose mouse and keyboard it takes too.
    void                   SetOverview (LogOverview * overview);

    //  The log's timeline, which every zoom and pan is within.
    void                   SetExtent  (const Extent & extent) { m_extent = extent; }

    //  Whether a point is over the graph's lanes, or over them or the strip.
    bool                   IsOver     (POINT positionPx) const;
    bool                   IsOverAny  (POINT positionPx) const;
    void                   RouteWheel (const DxuiMouseEvent & ev);
    bool                   RouteDrag  (const DxuiMouseEvent & ev);
    bool                   RoutePan   (const DxuiMouseEvent & ev);
    void                   ZoomStep   (bool isIn);

    //  Zooms the graph to a range of cycles, as a new state or in place of the
    //  last one, and to the whole timeline.
    void                   ShowRange  (const Range & range, bool isNewState) { SetState (CommGraphZoom::FitRange (range.first, range.second, m_extent), isNewState); }
    void                   Reset      ()                                     { SetState (State(), true); }

    //  A zoomed graph with the cycle on it, at its middle when the graph has to
    //  move for it. The graph stays there.
    void                   ShowCycle  (uint64_t cycle);

    const std::optional<Range>  & GetRegion () const { return m_region; }

    //  False with no region.
    bool                   ClearRegion  ();
    bool                   ZoomToRegion ();

    //  The region is dropped without a call, for a log with no rows left.
    void                   DropRegion   () { m_region.reset(); m_dragAnchor.reset(); }

    //  Alt+Left and Alt+Right, back and forward through the zooms, from any
    //  control of the pane. With the focus on the graph or the list, Escape
    //  clears the region. With the focus on the graph, Left and Right move the
    //  cursor, Shift selects from it, Ctrl takes bigger steps, and Enter zooms to
    //  the region.
    bool                   RouteKey     (const DxuiKeyEvent & ev, bool isOnGraph, bool isOnList);

    //  The graph after another row was selected at `cycle`, or none was. One
    //  that has the row on it stays where it is, and any other moves to the
    //  row. With a region selected, the graph doesn't move when no row is.
    void                   FollowRow    (std::optional<uint64_t> cycle);

    //  New rows at the end of the log move the graph to them, unless there is a
    //  region.
    bool                   IsFollowingRows () const { return !m_region.has_value(); }

    bool  GoBack         ();
    bool  GoForward      ();

private:
    static constexpr int64_t  kWheelGestureMs = 600;    // a pause in the wheel that starts a new state
    static constexpr int      kDragDip        = 3;      // the move that makes a press on the graph a drag
    static constexpr double   kZoomPerNotch   = 0.8;
    static constexpr double   kPanPerNotch    = 0.1;    // of the span
    static constexpr int      kCursorSteps    = 100;    // of the cursor, across the graph
    static constexpr int      kCursorBigSteps = 10;

    Range  GetRange      () const;
    void   SetState      (const State & state, bool isNewState);
    void   SetRegion     (uint64_t from, uint64_t to);
    void   PressGraph    (const DxuiMouseEvent & ev);
    bool   IsInRegion    (int x) const;
    void   MoveCursor    (int steps, bool isBig, bool isSelecting);

    ChangedFn                  m_onChanged;
    ChangedFn                  m_onRegion;
    CommSignalGraph          * m_graph          = nullptr;
    LogOverview              * m_overview       = nullptr;
    CommGraphZoom              m_zoom;
    Extent                     m_extent;
    int64_t                    m_lastWheelMs    = 0;
    std::optional<Range>       m_region;
    DoublePress                m_double;
    std::optional<int>         m_dragFromX;   // the left button's press
    std::optional<uint64_t>    m_dragAnchor;   // the end of the region that a drag doesn't move
    int                        m_dragOffset     = 0;   // from the pointer to the end being dragged
    bool                       m_isDragMoved    = false;
    bool                       m_isPressOutside = false;   // the press was outside the region, so a click clears it
    std::optional<int>         m_panFromX;   // the middle button's press, and the range then
    Range                      m_panFrom;
    bool                       m_isPanMoved     = false;
};
