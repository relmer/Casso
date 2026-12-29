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
//  CommGraphNavigator::RouteDrag
//
//  A press on the graph has the mouse until the button comes up, and the
//  cycles between are the graph's new range. A click with no drag does
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphNavigator::RouteDrag (const DxuiMouseEvent & ev)
{
    bool                isEnd = ev.kind == DxuiMouseEventKind::Up || (ev.kind == DxuiMouseEventKind::Move && ev.button != DxuiMouseButton::Left);
    std::optional<int>  from  = m_dragFromX;
    std::optional<int>  to    = m_dragToX;



    if (!m_dragFromX.has_value())
    {
        if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || !IsOver (ev.positionDip))
        {
            return false;
        }

        m_dragFromX = ev.positionDip.x;
        m_dragToX.reset();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && !isEnd)
    {
        if (m_dragToX.has_value() || std::abs (ev.positionDip.x - *m_dragFromX) >= kDragDip)
        {
            m_dragToX = ev.positionDip.x;
            m_graph->SetDragRange (std::pair (std::min (*m_dragFromX, *m_dragToX), std::max (*m_dragFromX, *m_dragToX)));
            m_onChanged();
        }

        return true;
    }

    if (!isEnd)
    {
        return true;
    }

    m_dragFromX.reset();
    m_dragToX.reset();
    m_graph->SetDragRange (std::nullopt);

    if (to.has_value())
    {
        SetState (CommGraphZoom::FitRange (m_graph->GetCycleAtX (std::min (*from, *to)), m_graph->GetCycleAtX (std::max (*from, *to))), true);
        m_onChanged();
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
