#include "Pch.h"

#include "Ui/Debugger/Panes/ProfileTimelineNavigator.h"
#include "Debugger/ProfileNames.h"

#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/ProfileTimeline.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ProfileTimelineNavigator
//
////////////////////////////////////////////////////////////////////////////////

ProfileTimelineNavigator::ProfileTimelineNavigator (const DebuggerPaneParts & parts, IProfileNavigatorOwner & owner) :
    m_paneLayout  (parts.layout),
    m_paneRouting (parts.routing),
    m_paneFocus   (parts.focus),
    m_owner       (owner)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetControls
//
//  The pane creates the timeline and the flame graph after this, so they
//  come in once they exist.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetControls (ProfileTimeline * timeline, FlameGraphView * flameGraph)
{
    m_timeline   = timeline;
    m_flameGraph = flameGraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::TakeSnapshotProfile
//
//  A snapshot's profile goes where the zoom routes it. Returns where it
//  went, or Target::None when the zoom didn't take it.
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Target ProfileTimelineNavigator::TakeSnapshotProfile (const std::optional<ProfileData> & byOpcode, const std::optional<ProfileData> & byAddress)
{
    ProfileZoom::Target  target = ProfileZoom::Target::None;



    if (byOpcode.has_value())
    {
        target = byOpcode->historyRange.has_value()
                     ? m_zoom.Route (byOpcode->historyRange, byOpcode->historyBuild)
                     : m_zoom.RouteLive (byOpcode->isOn, byOpcode->instructions, byOpcode->cycles);

        Take ({ byOpcode, byAddress }, target);
    }

    return target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::Reset
//
//  A new period: the whole timeline and no zoom states.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::Reset()
{
    m_zoomDueMs.reset();
    m_dragFromX.reset();
    m_dragRange.reset();
    m_pan.reset();
    m_zoom.Reset();
    m_timeline->ResetView();
    m_timeline->SetSelection (std::nullopt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ShowSample
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ShowSample (const std::optional<ProfileData> & byOpcode, const std::optional<ProfileData> & byAddress)
{
    Clear();
    Take ({ byOpcode, byAddress }, ProfileZoom::Target::Whole);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::Clear
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::Clear()
{
    Reset();

    m_built.clear();
    m_wholeRange.reset();
    m_isFlameDue = false;

    SetProfiles ({}, std::nullopt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::OnFlameZoom
//
//  A zoom in the flame graph is a new state.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::OnFlameZoom (size_t node)
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (state.flameZoom != node || state.flameView.has_value())
    {
        state.flameZoom = node;
        state.flameView.reset();
        m_zoom.Push (state);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetFlame
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetFlame (const ProfileZoom::State & state)
{
    m_flameGraph->SetZoom (state.flameZoom);
    m_flameGraph->SetView (state.flameView.value_or (FlameGraphView::kWholeView));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ZoomFlameAt
//
//  Zooms or pans the flame graph as the wheel does the timeline, with no
//  build: the bars are of the profile it has.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ZoomFlameAt (const DxuiMouseEvent & ev)
{
    bool                  isNew = IsNewWheel();
    double                step  = kPanPerNotch * (double) ev.wheelDelta;
    FlameGraphView::View  view  = m_flameGraph->GetView();



    if (ev.wheelHorizontal || ev.shift)
    {
        view = m_flameGraph->Pan (ev.wheelHorizontal ? step : -step);
    }
    else
    {
        view = m_flameGraph->ZoomAround (ev.positionDip.x, std::pow (kZoomPerNotch, (double) ev.wheelDelta));
    }

    (void) ZoomFlameTo (view, isNew);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ZoomFlameTo
//
//  False when the flame graph is at that view already.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::ZoomFlameTo (const std::pair<double, double> & view, bool isNew)
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (view == m_flameGraph->GetView())
    {
        return false;
    }

    state.flameZoom = m_flameGraph->GetZoom();
    state.flameView = (view != FlameGraphView::kWholeView) ? std::optional (view) : std::nullopt;

    StoreState (state, isNew);
    SetFlame   (state);
    m_paneLayout.Repaint();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::StoreState
//
//  A new state for the first step of a turn of the wheel or a pan, and that
//  state changed for the rest of it.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::StoreState (const ProfileZoom::State & state, bool isNew)
{
    if (isNew)
    {
        m_zoom.Push (state);
    }
    else
    {
        m_zoom.Replace (state);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::IsNewWheel
//
//  Whether a notch starts a new turn of the wheel, and so a new state.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsNewWheel()
{
    int64_t  now   = (int64_t) GetTickCount64();
    bool     isNew = now - m_lastWheelMs > kWheelGestureMs;



    m_lastWheelMs = now;
    return isNew;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::Tick
//
//  The profile of a zoomed view is built once the wheel has stopped.
//  Returns true while that build waits.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::Tick (int64_t nowMs)
{
    if (!m_zoomDueMs.has_value())
    {
        return false;
    }

    if (nowMs < *m_zoomDueMs)
    {
        return true;
    }

    m_zoomDueMs.reset();
    ApplyState (false);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::Take
//
//  A whole new profile has no zoom. Each range's profile is stored in
//  m_built, so a move back or forward doesn't start a build.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::Take (const Profiles & profiles, ProfileZoom::Target target)
{
    using Target = ProfileZoom::Target;

    std::optional<Range>  range;



    if (target == Target::None || !profiles.byOpcode.has_value())
    {
        return;
    }

    if (profiles.byOpcode->historyRange.has_value())
    {
        range = Range { (int64_t) profiles.byOpcode->historyRange->first, (int64_t) profiles.byOpcode->historyRange->second };
    }

    if (target == Target::Whole)
    {
        m_built.clear();
        m_wholeRange = range;
        m_isFlameDue = false;
        m_zoomDueMs.reset();
        m_dragFromX.reset();
        m_dragRange.reset();
        m_pan.reset();
        m_timeline->SetSelection (std::nullopt);
        m_timeline->ResetView();
        m_timeline->SetSelection (std::nullopt);
    }

    //  A range past the limit takes the place of one that is not on screen;
    //  that one is built again on its next request.
    if (range.has_value() && !m_built.contains (*range) && m_built.size() >= kMaxBuilt)
    {
        auto  spare = std::find_if (m_built.begin(), m_built.end(), [this] (const auto & built) { return built.first != m_listsRange && built.first != m_wholeRange; });

        if (spare != m_built.end())
        {
            m_built.erase (spare);
        }
    }

    if (range.has_value())
    {
        m_built[*range] = profiles;
    }

    SetProfiles (profiles, range);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetProfiles
//
//  The flame graph zooms to the same routine in the new profile, by its
//  path from Top level, unless a move back or forward sets the state's zoom.
//  Either way the state then has the zoom the flame graph is at.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetProfiles (const Profiles & profiles, const std::optional<Range> & range)
{
    ProfileZoom::State  state;



    m_lists.byOpcode  = profiles.byOpcode;
    m_lists.byAddress = profiles.byAddress;
    m_listsRange      = range;

    m_timeline->SetData   (m_lists.byOpcode);
    m_flameGraph->SetData (m_lists.byOpcode);

    if (m_isFlameDue)
    {
        SetFlame (m_zoom.GetState());
        m_isFlameDue = false;
    }

    state = m_zoom.GetState();

    if (state.flameZoom != m_flameGraph->GetZoom())
    {
        state.flameZoom = m_flameGraph->GetZoom();
        state.flameView = (m_flameGraph->GetView() != FlameGraphView::kWholeView) ? std::optional (m_flameGraph->GetView()) : std::nullopt;
        m_zoom.Replace (state);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::Request
//
//  A range's profile, from those built, or built from history.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::Request (const Range & range)
{
    auto      built = m_built.find (range);
    Profiles  profiles;



    m_zoom.SetRequest (range);

    if (built != m_built.end())
    {
        profiles = built->second;
        Take (profiles, ProfileZoom::Target::View);
        return;
    }

    m_owner.RunProfile (std::format ("HISTORY CYCLES {} {}", range.first, range.second).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ApplyState
//
//  Brings the timeline, the lists and the flame graph to the zoom's state:
//  the view at once, then its profile, from those built or built from
//  history.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ApplyState (bool isFlameZoomSet)
{
    ProfileZoom::State  state = m_zoom.GetState();
    Range               view;



    if (!m_wholeRange.has_value())
    {
        return;
    }

    view = state.view.value_or (*m_wholeRange);

    SetView (state.view);

    m_isFlameDue = isFlameZoomSet;

    if (m_listsRange != view)
    {
        Request (view);
    }
    else if (m_isFlameDue)
    {
        SetFlame (state);
        m_isFlameDue = false;
    }

    m_owner.Refresh();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetView
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetView (const std::optional<Range> & view)
{
    if (view.has_value())
    {
        m_timeline->SetView (view->first, view->second);
    }
    else
    {
        m_timeline->ResetView();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::PushState
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::PushState (const ProfileZoom::State & state)
{
    m_zoom.Push (state);
    ApplyState (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::GoBack
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::GoBack()
{
    if (!m_zoom.Back())
    {
        return false;
    }

    ApplyState (true);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::GoForward
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::GoForward()
{
    if (!m_zoom.Forward())
    {
        return false;
    }

    ApplyState (true);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ZoomAt
//
//  A notch of the wheel zooms the timeline around the cycle at the pointer,
//  and a horizontal notch, or one with Shift, pans it. One turn of the wheel
//  is one state, and the view's profile is built once the wheel stops.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::ZoomAt (const DxuiMouseEvent & ev)
{
    int64_t             now          = (int64_t) GetTickCount64();
    bool                isNewGesture = now - m_lastWheelMs > kWheelGestureMs;
    ProfileZoom::State  state        = m_zoom.GetState();
    Range               view         = m_timeline->GetView();
    double              width        = (double) (view.second - view.first);



    m_lastWheelMs = now;

    if (!m_wholeRange.has_value() || ev.wheelDelta == 0.0f)
    {
        return true;
    }

    if (ev.wheelHorizontal)
    {
        state.view = ProfileZoom::Pan (view, (int64_t) (width * ev.wheelDelta / 10.0), *m_wholeRange);
    }
    else if (ev.shift)
    {
        state.view = ProfileZoom::Pan (view, (int64_t) (-width * ev.wheelDelta / 10.0), *m_wholeRange);
    }
    else
    {
        state.view = ProfileZoom::ZoomAround (view, m_timeline->GetCycleAt (ev.positionDip.x), std::pow (kZoomPerNotch, (double) ev.wheelDelta), *m_wholeRange);
    }

    if (state.view == m_zoom.GetState().view)
    {
        return true;
    }

    StoreState (state, isNewGesture);
    SetView    (state.view);

    m_zoomDueMs = now + kZoomSettleMs;
    m_paneLayout.Repaint();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ZoomContent
//
//  Ctrl+wheel over the rest of the pane zooms the timeline as it does over
//  the timeline, around the cycle above the pointer, since the lists span
//  the timeline's width. The keys zoom the flame graph while it has the
//  focus, and otherwise the timeline around the middle of the view.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::ZoomContent (float notches, std::optional<POINT> clientPx)
{
    RECT            bounds = {};
    DxuiMouseEvent  wheel;



    if (!IsShown())
    {
        return false;
    }

    bounds = m_timeline->GetBounds();

    wheel.kind       = DxuiMouseEventKind::Wheel;
    wheel.ctrl       = true;
    wheel.wheelDelta = notches;

    if (!clientPx.has_value() && IsFlameFocused())
    {
        wheel.positionDip = POINT { m_flameGraph->GetZoomX(), m_flameGraph->GetBounds().top };
        ZoomFlameAt (wheel);
        return true;
    }

    wheel.positionDip = clientPx.value_or (POINT { (bounds.left + bounds.right) / 2, bounds.top });

    return ZoomAt (wheel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ResetContentZoom
//
//  The flame graph's whole width again while it has the focus, or else the
//  whole profile in the timeline, as a new state, so the back button and
//  Alt+Left move to the zoom before it.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::ResetContentZoom()
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (!IsShown())
    {
        return false;
    }

    if (IsFlameFocused())
    {
        (void) ZoomFlameTo (FlameGraphView::kWholeView, true);
    }
    else if (state.view.has_value())
    {
        state.view.reset();

        m_zoomDueMs.reset();
        PushState (state);
        m_paneLayout.Repaint();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::IsOverTimeline
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsOverTimeline (POINT positionDip) const
{
    return m_paneRouting.IsRoutable (m_timeline) && m_timeline->IsVisible() && DxuiDockSite::Contains (m_timeline->GetBounds(), positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::RouteDrag
//
//  A press on the timeline starts a drag that marks the cycles it crosses,
//  and has the mouse until the button comes up, which zooms to them. A click
//  with no drag does nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::RouteDrag (const DxuiMouseEvent & ev)
{
    ProfileZoom::State  state = m_zoom.GetState();
    bool                isEnd = ev.kind == DxuiMouseEventKind::Up || (ev.kind == DxuiMouseEventKind::Move && ev.button != DxuiMouseButton::Left);



    if (!m_dragFromX.has_value())
    {
        if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || !m_wholeRange.has_value() || !IsOverTimeline (ev.positionDip))
        {
            return false;
        }

        m_dragFromX = ev.positionDip.x;
        m_dragRange.reset();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && !isEnd)
    {
        if (m_dragRange.has_value() || std::abs (ev.positionDip.x - *m_dragFromX) >= kDragDip)
        {
            m_dragRange = ProfileZoom::GetCyclesBetween (m_timeline->GetCycleAt (*m_dragFromX), m_timeline->GetCycleAt (ev.positionDip.x), *m_wholeRange);
            m_timeline->SetSelection (m_dragRange);
            m_paneLayout.Repaint();
        }

        return true;
    }

    if (!isEnd)
    {
        return true;
    }

    if (m_dragRange.has_value())
    {
        state.view    = m_dragRange;
        m_lastWheelMs = 0;
        m_zoomDueMs.reset();
        m_timeline->SetSelection (std::nullopt);
        PushState (state);
    }

    m_dragFromX.reset();
    m_dragRange.reset();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::RoutePan
//
//  A press of the middle button on the timeline or the flame graph, or of the
//  left one on the flame graph, starts a pan of a part that is zoomed in. The
//  whole drag is one state. A left press that doesn't move is a click on a
//  bar, so its release is not taken.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::RoutePan (const DxuiMouseEvent & ev)
{
    bool  isMiddle  = ev.button == DxuiMouseButton::Middle;
    bool  isFlame   = IsOverFlameGraph (ev.positionDip) && m_flameGraph->GetView() != FlameGraphView::kWholeView;
    bool  isTimes   = isMiddle && IsOverTimeline (ev.positionDip) && m_zoom.GetState().view.has_value();
    bool  isClick   = false;



    if (!m_pan.has_value())
    {
        if (ev.kind != DxuiMouseEventKind::Down || m_dragFromX.has_value() || (!isMiddle && ev.button != DxuiMouseButton::Left) || (!isFlame && !isTimes))
        {
            return false;
        }

        m_pan = PanDrag { isFlame, ev.button, ev.positionDip.x, m_timeline->GetView(), m_zoom.GetState(), m_flameGraph->GetView(), false, false };

        //  A turn of the wheel after the drag is a separate state.
        m_lastWheelMs = 0;
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up || (ev.kind == DxuiMouseEventKind::Move && ev.button != m_pan->button))
    {
        isClick = !m_pan->isMoved && ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Left;
        m_pan.reset();
        return !isClick;
    }

    if (ev.kind == DxuiMouseEventKind::Move && (m_pan->isMoved || std::abs (ev.positionDip.x - m_pan->fromX) >= kDragDip))
    {
        MovePan (ev.positionDip.x);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::MovePan
//
//  The part under the pan's press moves with the pointer, to its edges at
//  most. The timeline's profile is built once the drag rests.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::MovePan (int x)
{
    RECT                  bounds  = m_pan->isFlame ? m_flameGraph->GetBounds() : m_timeline->GetBounds();
    double                share   = (double) (m_pan->fromX - x) / (double) std::max<LONG> (bounds.right - bounds.left, 1);
    double                span    = m_pan->flameView.second - m_pan->flameView.first;
    double                first   = std::clamp (m_pan->flameView.first + share * span, 0.0, 1.0 - span);
    ProfileZoom::State    state   = m_pan->state;
    std::optional<Range>  view;



    m_pan->isMoved = true;

    if (m_pan->isFlame)
    {
        m_pan->isStored = ZoomFlameTo ({ first, first + span }, !m_pan->isStored) || m_pan->isStored;
        return;
    }

    view = ProfileZoom::Pan (m_pan->view, (int64_t) std::llround (share * (double) (m_pan->view.second - m_pan->view.first)), *m_wholeRange);

    if (view.has_value() && view != m_zoom.GetState().view)
    {
        state.view = view;
        StoreState (state, !m_pan->isStored);
        SetView    (view);

        m_pan->isStored = true;
        m_zoomDueMs     = (int64_t) GetTickCount64() + kZoomSettleMs;
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::IsOverFlameGraph
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsOverFlameGraph (POINT positionDip) const
{
    return IsFlameShown() && DxuiDockSite::Contains (m_flameGraph->GetBounds(), positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetSymbols
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetSymbols (const SymbolTable & symbols)
{
    auto  set = [&symbols] (Profiles & profiles)
    {
        for (std::optional<ProfileData> * data : { &profiles.byOpcode, &profiles.byAddress })
        {
            if (data->has_value())
            {
                ProfileNames::Set (**data, symbols);
            }
        }
    };



    for (auto & [range, profiles] : m_built)
    {
        set (profiles);
    }

    set (m_lists);

    m_timeline->SetData   (m_lists.byOpcode);
    m_flameGraph->SetData (m_lists.byOpcode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::IsFlameShown
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsFlameShown() const
{
    return m_paneRouting.IsRoutable (m_flameGraph) && m_flameGraph->IsVisible();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::IsFlameFocused
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsFlameFocused() const
{
    return IsFlameShown() && m_paneFocus.GetFocusedControl() == m_flameGraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::IsShown
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsShown() const
{
    return m_timeline != nullptr && m_paneRouting.IsRoutable (m_timeline) && m_timeline->IsVisible();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::PanFocused
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::PanFocused (float notches)
{
    DxuiMouseEvent  wheel;



    if (IsFlameFocused())
    {
        return PanFlame (notches);
    }

    if (!IsShown() || m_paneFocus.GetFocusedControl() != m_timeline || !m_zoom.GetState().view.has_value())
    {
        return false;
    }

    wheel.kind            = DxuiMouseEventKind::Wheel;
    wheel.wheelHorizontal = true;
    wheel.wheelDelta      = notches;

    return ZoomAt (wheel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::PanFlame
//
//  Shift+Left and Shift+Right, for a flame graph zoomed in.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::PanFlame (float notches)
{
    DxuiMouseEvent  wheel;



    if (!IsFlameShown() || m_flameGraph->GetView() == FlameGraphView::kWholeView)
    {
        return false;
    }

    wheel.kind            = DxuiMouseEventKind::Wheel;
    wheel.wheelHorizontal = true;
    wheel.wheelDelta      = notches;

    ZoomFlameAt (wheel);
    return true;
}
