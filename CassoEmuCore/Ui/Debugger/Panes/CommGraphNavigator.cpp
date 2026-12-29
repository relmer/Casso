#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphNavigator.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::IsOver
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::IsOver (POINT positionPx) const
{
    return m_graph != nullptr && m_graph->GetCycleAt (positionPx).has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::GetRange
//
//  The cycles on the graph now, whether or not the zoom's state has a fixed
//  start.
//
////////////////////////////////////////////////////////////////////////////////

CommGraphNavigator::State CommGraphNavigator::GetRange() const
{
    return { m_graph->GetLast() - m_graph->GetFirst(), m_graph->GetFirst() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::SetState
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::SetState (const State & state, bool isNewState)
{
    if (state == m_zoom.GetState())
    {
        return;
    }

    if (isNewState)
    {
        m_zoom.Push (state);
    }
    else
    {
        m_zoom.Replace (state);
    }

    m_onChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::RouteWheel
//
//  A notch zooms around the cycle at the pointer, and a horizontal notch, or
//  one with Shift, pans.
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::RouteWheel (const DxuiMouseEvent & ev)
{
    int64_t                  now          = (int64_t) GetTickCount64();
    bool                     isNewGesture = now - m_lastWheelMs > kWheelGestureMs;
    State                    range        = GetRange();
    double                   notches      = (double) ev.wheelDelta;
    double                   step         = (double) range.span * kPanPerNotch * notches;
    std::optional<uint64_t>  cycle        = m_graph->GetCycleAt (ev.positionDip);



    m_lastWheelMs = now;

    if (notches == 0.0 || !cycle.has_value())
    {
        return;
    }

    if (ev.wheelHorizontal || ev.shift)
    {
        SetState (CommGraphZoom::Pan (range, ev.wheelHorizontal ? step : -step), isNewGesture);
    }
    else
    {
        SetState (CommGraphZoom::ZoomAround (range, *cycle, std::pow (kZoomPerNotch, notches)), isNewGesture);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::SetRegion
//
//  The graph stays at its cycles from then on, so the region doesn't move
//  under the pointer as rows are added.
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::SetRegion (uint64_t from, uint64_t to)
{
    State                 state = m_zoom.GetState();
    std::optional<Range>  next  = Range (std::min (from, to), std::max (from, to));



    if (next->first == next->second)
    {
        next.reset();
    }

    if (next == m_region)
    {
        return;
    }

    if (next.has_value() && !state.first.has_value())
    {
        m_zoom.Replace (GetRange());
    }

    m_region = next;
    m_onRegion();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::ClearRegion
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::ClearRegion()
{
    bool  isCleared = m_region.has_value();



    DropRegion();

    if (isCleared)
    {
        m_onRegion();
    }

    return isCleared;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::ZoomToRegion
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::ZoomToRegion()
{
    if (!m_region.has_value())
    {
        return false;
    }

    SetState (CommGraphZoom::FitRange (m_region->first, m_region->second), true);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::IsDoubleClick
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::IsDoubleClick (const DxuiMouseEvent & ev)
{
    const DxuiSystemSettings  & settings = DxuiSystemSettings::Instance();
    ULONGLONG                   now      = GetTickCount64();
    bool                        isDouble = m_lastPress.has_value() && now - m_lastPress->time <= (ULONGLONG) settings.GetDoubleClickMs() &&
                                           std::abs (ev.positionDip.x - m_lastPress->at.x) <= settings.GetDoubleClickSizePx().cx &&
                                           std::abs (ev.positionDip.y - m_lastPress->at.y) <= settings.GetDoubleClickSizePx().cy;



    m_lastPress.reset();

    if (!isDouble)
    {
        m_lastPress = Press { now, ev.positionDip };
    }

    return isDouble;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::PressGraph
//
//  A press near an end of the region is on that end. A press anywhere else
//  is where a new region starts once the pointer moves.
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::PressGraph (const DxuiMouseEvent & ev)
{
    using Edge = CommSignalGraph::Edge;

    std::optional<Edge>  edge = m_graph->GetRegionEdgeAt (ev.positionDip);



    m_dragFromX   = ev.positionDip.x;
    m_dragAnchor  = m_graph->GetCycleAtX (ev.positionDip.x);
    m_dragOffset  = 0;
    m_isDragMoved = false;

    if (edge.has_value() && m_region.has_value())
    {
        m_dragAnchor = (*edge == Edge::First) ? m_region->second : m_region->first;
        m_dragOffset = m_graph->GetXOf ((*edge == Edge::First) ? m_region->first : m_region->second) - ev.positionDip.x;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::RouteDrag
//
//  A press on the graph has the mouse until the button comes up, and the
//  region follows the pointer. A click with no drag does nothing, and a
//  double-click in the region zooms to it.
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::RouteDrag (const DxuiMouseEvent & ev)
{
    bool  isPress = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left;
    bool  isEnd   = ev.kind == DxuiMouseEventKind::Up || (ev.kind == DxuiMouseEventKind::Move && ev.button != DxuiMouseButton::Left);



    if (!m_dragFromX.has_value())
    {
        if (!isPress || !IsOver (ev.positionDip))
        {
            return false;
        }

        if (IsDoubleClick (ev) && m_region.has_value() && IsInRegion (ev.positionDip.x))
        {
            return ZoomToRegion();
        }

        PressGraph (ev);
        return true;
    }

    if (isEnd)
    {
        m_dragFromX.reset();
        m_dragAnchor.reset();
        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Move || !m_dragAnchor.has_value())
    {
        return true;
    }

    m_isDragMoved = m_isDragMoved || std::abs (ev.positionDip.x - *m_dragFromX) >= kDragDip;

    if (m_isDragMoved)
    {
        m_lastPress.reset();
        SetRegion (*m_dragAnchor, m_graph->GetCycleAtX (ev.positionDip.x + m_dragOffset));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::RoutePan
//
//  A drag with the middle button moves the graph with the pointer, as one new
//  state however far it goes.
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::RoutePan (const DxuiMouseEvent & ev)
{
    if (!m_panFromX.has_value())
    {
        if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Middle || !IsOver (ev.positionDip) || m_dragFromX.has_value())
        {
            return false;
        }

        m_panFromX   = ev.positionDip.x;
        m_panFrom    = GetRange();
        m_isPanMoved = false;
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up || (ev.kind == DxuiMouseEventKind::Move && ev.button != DxuiMouseButton::Middle))
    {
        m_panFromX.reset();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && (m_isPanMoved || std::abs (ev.positionDip.x - *m_panFromX) >= kDragDip))
    {
        SetState (CommGraphZoom::Pan (m_panFrom, (double) (*m_panFromX - ev.positionDip.x) * m_graph->GetCyclesPerPx()), !m_isPanMoved);
        m_isPanMoved = true;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::ZoomStep
//
//  To half or twice as many cycles, around the graph's middle, or around the
//  row the graph moves with.
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::ZoomStep (bool isIn)
{
    constexpr double  kIn    = 0.5;
    constexpr double  kOut   = 2.0;
    State             state  = m_zoom.GetState();
    State             range  = GetRange();
    double            scale  = isIn ? kIn : kOut;



    if (state.first.has_value())
    {
        state = CommGraphZoom::ZoomAround (range, *range.first + range.span / 2, scale);
    }
    else
    {
        state.span = CommGraphZoom::ZoomAround (state, 0, scale).span;
    }

    SetState (state, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::GoBack
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::GoBack()
{
    bool  isMoved = m_zoom.GoBack();



    if (isMoved)
    {
        m_onChanged();
    }

    return isMoved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::GoForward
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::GoForward()
{
    bool  isMoved = m_zoom.GoForward();



    if (isMoved)
    {
        m_onChanged();
    }

    return isMoved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::IsInRegion
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::IsInRegion (int x) const
{
    uint64_t  cycle = m_graph->GetCycleAtX (x);



    return m_region.has_value() && cycle >= m_region->first && cycle < m_region->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::FollowRow
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::FollowRow (std::optional<uint64_t> cycle)
{
    State  state     = m_zoom.GetState();
    bool   isOnGraph = cycle.has_value() && state.first.has_value() && *cycle >= *state.first && *cycle < *state.first + state.span;
    bool   isKept    = !cycle.has_value() && m_region.has_value();



    if (!isOnGraph && !isKept)
    {
        state.first.reset();
        m_zoom.Replace (state);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::MoveCursor
//
//  A step is a part of the cycles on the graph. The graph moves with a cursor
//  that goes off its end. While selecting, the end of the region at the cursor
//  moves with it, and with no end there the region starts at the cursor.
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphNavigator::MoveCursor (int steps, bool isBig, bool isSelecting)
{
    State                    range  = GetRange();
    uint64_t                 cursor = m_graph->GetCursorOrDefault();
    uint64_t                 anchor = cursor;
    uint64_t                 step   = std::max<uint64_t> (1, range.span / (uint64_t) (isBig ? kCursorBigSteps : kCursorSteps));
    uint64_t                 next   = (steps < 0) ? cursor - std::min (cursor, step) : cursor + step;
    std::optional<uint64_t>  first;



    if (m_region.has_value() && (cursor == m_region->first || cursor == m_region->second))
    {
        anchor = (cursor == m_region->first) ? m_region->second : m_region->first;
    }

    if (next < *range.first)
    {
        first = next;
    }
    else if (next >= *range.first + range.span)
    {
        first = next + 1 - range.span;
    }

    if (first.has_value())
    {
        m_zoom.Replace ({ range.span, first });
    }

    m_graph->SetCursor (next);

    if (isSelecting)
    {
        SetRegion (anchor, next);
    }

    m_onChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigator::RouteKey
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::RouteKey (const DxuiKeyEvent & ev, bool isOnGraph, bool isOnList)
{
    bool  isArrow = ev.vk == VK_LEFT || ev.vk == VK_RIGHT;
    int   step    = (ev.vk == VK_LEFT) ? -1 : 1;



    if (ev.kind != DxuiKeyEventKind::Down)
    {
        return false;
    }

    if (ev.alt)
    {
        return isArrow && !ev.ctrl && !ev.shift && ((step < 0) ? GoBack() : GoForward());
    }

    if (ev.vk == VK_ESCAPE && !ev.ctrl && !ev.shift)
    {
        return (isOnGraph || isOnList) && ClearRegion();
    }

    if (ev.vk == VK_RETURN && !ev.ctrl && !ev.shift)
    {
        return isOnGraph && ZoomToRegion();
    }

    if (!isOnGraph || !isArrow)
    {
        return false;
    }

    MoveCursor (step, ev.ctrl, ev.shift);
    return true;
}
