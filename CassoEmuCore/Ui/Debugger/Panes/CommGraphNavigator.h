#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphZoom.h"

class CommSignalGraph;





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator
//
//  The mouse and keyboard zoom of the serial or network log's graph. The
//  wheel zooms around the pointer, or pans with Shift, and a drag zooms to
//  the cycles it crosses. Each zoom is a state that back and forward move
//  through, one turn of the wheel being one state.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraphNavigator
{
public:
    using ChangedFn = std::function<void ()>;
    using State     = CommGraphZoom::State;

    explicit CommGraphNavigator (ChangedFn onChanged) : m_onChanged (std::move (onChanged)) {}

    void                   SetGraph   (CommSignalGraph * graph) { m_graph = graph; }

    CommGraphZoom        & GetZoom    ()       { return m_zoom; }
    const CommGraphZoom  & GetZoom    () const { return m_zoom; }

    bool                   IsOver     (POINT positionPx) const;
    void                   RouteWheel (const DxuiMouseEvent & ev);
    bool                   RouteDrag  (const DxuiMouseEvent & ev);
    bool                   RoutePan   (const DxuiMouseEvent & ev);
    void                   ZoomStep   (bool isIn);
    void                   Reset      () { SetState (m_default, true); }

    //  The span Reset goes back to, which the graph also starts at.
    void  SetDefaultSpan (uint64_t span) { m_default.span = span; m_zoom.Replace (m_default); }
    bool  GoBack         ();
    bool  GoForward      ();

private:
    static constexpr int64_t  kWheelGestureMs = 600;    // a pause in the wheel that starts a new state
    static constexpr int      kDragDip        = 3;      // the move that makes a press on the graph a drag
    static constexpr double   kZoomPerNotch   = 0.8;
    static constexpr double   kPanPerNotch    = 0.1;    // of the span

    State  GetRange () const;
    void   SetState (const State & state, bool isNewState);

    ChangedFn            m_onChanged;
    CommSignalGraph    * m_graph       = nullptr;
    CommGraphZoom        m_zoom;
    State                m_default;
    int64_t              m_lastWheelMs = 0;
    std::optional<int>   m_dragFromX;
    std::optional<int>   m_dragToX;
    std::optional<int>   m_panFromX;             // the middle button's press, and the range then
    State                m_panFrom;
    bool                 m_isPanMoved  = false;
};
