#include "Pch.h"

#include "Ui/Debugger/Panes/ProfileTimelineNavigator.h"

#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/ProfileTimeline.h"





//  The notches of the wheel that Up and Down on the strip zoom by, to about half
//  or twice as many cycles.
static constexpr float  kStripNotches = 3.0f;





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

void ProfileTimelineNavigator::SetControls (LogOverview * overview, ProfileTimeline * timeline, FlameGraphView * flameGraph)
{
    m_overview   = overview;
    m_timeline   = timeline;
    m_flameGraph = flameGraph;

    m_overview->SetOnWhole  ([this] { ShowWhole(); });
    m_overview->SetOnZoom   ([this] (bool isIn) { (void) ZoomContent (isIn ? kStripNotches : -kStripNotches, std::nullopt); });
    m_overview->SetOnWindow ([this] (const LogOverview::Range & window, bool isNewState)
    {
        if (m_wholeRange.has_value())
        {
            ChangeView (ProfileZoom::Fit ({ (int64_t) window.first, (int64_t) window.second }, *m_wholeRange), isNewState);
        }
    });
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
    m_keyAnchor.reset();
    m_region.reset();
    m_pan.reset();
    m_zoom.Reset();
    m_timeline->ResetView();
    m_timeline->SetSelection (std::nullopt);

    UpdateOverview();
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

    SetTimeline (std::nullopt, std::nullopt);
    SetLists    ({},           std::nullopt);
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
//  The profile of a zoomed view, or of a region, is built once the wheel, the
//  drag, or the key has stopped.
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
//  A whole new profile has no zoom and no region. Any other goes to the
//  timeline, the lists, or both, by its range. Each range's profile is stored in
//  m_built, so a move back or forward doesn't start a build.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::Take (Profiles profiles, ProfileZoom::Target target)
{
    using Target = ProfileZoom::Target;

    std::optional<Range>  range;



    if (target == Target::None || !profiles.byOpcode.has_value())
    {
        return;
    }

    SetByProcedure (profiles);

    if (profiles.byOpcode->historyRange.has_value())
    {
        range = Range { (int64_t) profiles.byOpcode->historyRange->first, (int64_t) profiles.byOpcode->historyRange->second };
    }

    if (target == Target::Whole)
    {
        //  A live profile's colors last through its next snapshots.
        if (range.has_value() || m_wholeRange.has_value())
        {
            m_colors.Reset();
        }

        if (range.has_value())
        {
            range = ProfileZoom::GetExtent (*profiles.byOpcode->historyRange, profiles.byOpcode->frames, profiles.byOpcode->frameCycles);
        }

        m_built.clear();
        m_requestedRange.reset();
        m_wholeRange = range;
        m_isFlameDue = false;
        m_zoomDueMs.reset();
        m_dragFromX.reset();
        m_keyAnchor.reset();
        m_region.reset();
        m_pan.reset();
        m_timeline->ResetView();
        m_timeline->SetSelection (std::nullopt);
    }

    //  A range past the limit takes the place of one that is not on screen;
    //  that one is built again on its next request.
    if (range.has_value() && !m_built.contains (*range) && m_built.size() >= kMaxBuilt)
    {
        auto  spare = std::find_if (m_built.begin(), m_built.end(), [this] (const auto & built)
        {
            return built.first != m_listsRange && built.first != m_timelineRange && built.first != m_wholeRange;
        });

        if (spare != m_built.end())
        {
            m_built.erase (spare);
        }
    }

    if (range.has_value())
    {
        m_built[*range] = profiles;
    }

    if (target == Target::Whole || range == GetViewRange())
    {
        SetTimeline (profiles.byOpcode, range);
    }

    if (target == Target::Whole || range == GetListsRange())
    {
        SetLists (profiles, range);
    }

    UpdateOverview();

    if (target == Target::View && !m_zoomDueMs.has_value())
    {
        RequestDue();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetByProcedure
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetByProcedure (Profiles & ioProfiles) const
{
    for (std::optional<ProfileData> * profile : { &ioProfiles.byOpcode, &ioProfiles.byAddress })
    {
        if (profile->has_value())
        {
            (*profile)->SetByProcedure (m_isByProcedure);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetByProcedure
//
//  The profiles have both lists of routines, so nothing is built again.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetByProcedure (bool isByProcedure)
{
    Profiles  lists;



    if (isByProcedure == m_isByProcedure)
    {
        return;
    }

    m_isByProcedure = isByProcedure;

    for (auto & [range, profiles] : m_built)
    {
        SetByProcedure (profiles);
    }

    SetByProcedure (m_lists);
    lists = m_lists;

    m_colors.Reset();
    SetTimeline (GetTimelineProfile(), m_timelineRange);
    SetLists    (lists,                m_listsRange);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetProcedureNames
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetProcedureNames (const ProfileNames::ProcedureNameFn & getName)
{
    std::vector<Profiles *>  every = { &m_lists };



    for (auto & [range, profiles] : m_built)
    {
        every.push_back (&profiles);
    }

    for (Profiles * profiles : every)
    {
        for (std::optional<ProfileData> * profile : { &profiles->byOpcode, &profiles->byAddress })
        {
            if (profile->has_value())
            {
                ProfileNames::SetProcedures (**profile, getName);
            }
        }
    }

    m_timeline->SetData (GetTimelineProfile());
    ShowColors();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetTimeline
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetTimeline (const std::optional<ProfileData> & profile, const std::optional<Range> & range)
{
    m_timelineRange = range;
    m_timeline->SetData (profile);

    if (profile.has_value())
    {
        m_colors.Add (profile->routines);
    }

    ShowColors();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::GetTimelineProfile
//
////////////////////////////////////////////////////////////////////////////////

const std::optional<ProfileData> & ProfileTimelineNavigator::GetTimelineProfile() const
{
    std::map<Range, Profiles>::const_iterator  found = m_timelineRange.has_value() ? m_built.find (*m_timelineRange) : m_built.end();



    return (found != m_built.end()) ? found->second.byOpcode : m_lists.byOpcode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ShowColors
//
//  A routine that a new profile puts in color is in color in every part of the
//  pane.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ShowColors()
{
    m_timeline->SetColors (m_colors);

    if (m_lists.byOpcode.has_value())
    {
        m_colors.Apply (m_lists.byOpcode->routines);
        m_flameGraph->SetData (m_lists.byOpcode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetLists
//
//  The flame graph zooms to the same routine in the new profile, by its
//  path from Top level, unless a move back or forward sets the state's zoom.
//  Either way the state then has the zoom the flame graph is at.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetLists (const Profiles & profiles, const std::optional<Range> & range)
{
    ProfileZoom::State  state;



    m_lists.byOpcode  = profiles.byOpcode;
    m_lists.byAddress = profiles.byAddress;
    m_listsRange      = range;

    if (m_lists.byOpcode.has_value())
    {
        m_colors.Add (m_lists.byOpcode->routines);
    }
    else
    {
        m_flameGraph->SetData (std::nullopt);
    }

    ShowColors();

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

    //  A second request for the cycles being built would start the build over.
    if (m_owner.IsBuilding() && m_requestedRange == range)
    {
        return;
    }

    m_requestedRange = range;
    m_owner.RunProfile (std::format ("HISTORY CYCLES {} {}", range.first, range.second).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ApplyState
//
//  Brings the timeline, the lists and the flame graph to the zoom's state and
//  the region: the view at once, then their profiles, from those built or built
//  from history.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ApplyState (bool isFlameZoomSet)
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (!m_wholeRange.has_value())
    {
        return;
    }

    SetView (state.view);

    m_isFlameDue = isFlameZoomSet;

    if (m_isFlameDue && m_listsRange == GetListsRange())
    {
        SetFlame (state);
        m_isFlameDue = false;
    }

    RequestDue();

    m_owner.Refresh();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::RequestDue
//
//  One build at a time: the timeline's, and once it is in, the lists'.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::RequestDue()
{
    if (m_timelineRange != GetViewRange())
    {
        Request (GetViewRange());
    }
    else if (m_listsRange != GetListsRange())
    {
        Request (GetListsRange());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::UpdateOverview
//
//  A profile counted as the machine runs has no zoom, so the strip has the
//  timeline's cycles.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::UpdateOverview()
{
    auto                              toStrip = [] (const Range & range) { return LogOverview::Range { (uint64_t) std::max<int64_t> (range.first, 0), (uint64_t) std::max<int64_t> (range.second, 1) }; };
    Range                             view    = m_timeline->GetView();
    std::optional<LogOverview::Range> region;



    if (m_region.has_value())
    {
        region = toStrip (*m_region);
    }

    m_overview->SetTimeline (toStrip (m_wholeRange.value_or (view)), toStrip (view), {});
    m_overview->SetRegion   (region);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ChangeView
//
//  Another view of the timeline, whose profile is built once the views stop
//  changing.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ChangeView (const std::optional<Range> & view, bool isNew)
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (view == state.view)
    {
        return;
    }

    state.view = view;

    StoreState (state, isNew);
    SetView    (view);

    m_zoomDueMs = (int64_t) GetTickCount64() + kZoomSettleMs;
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

    UpdateOverview();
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
    bool                  isNew  = IsNewWheel();
    Range                 view   = m_timeline->GetView();
    double                step   = (double) (view.second - view.first) * kPanPerNotch * (double) ev.wheelDelta;
    int64_t               anchor = m_timeline->GetCycleAt (ev.positionDip.x);
    std::optional<Range>  next;



    if (!m_wholeRange.has_value() || ev.wheelDelta == 0.0f)
    {
        return true;
    }

    if (ev.wheelHorizontal)
    {
        next = ProfileZoom::Pan (view, (int64_t) step, *m_wholeRange);
    }
    else if (ev.shift)
    {
        next = ProfileZoom::Pan (view, (int64_t) -step, *m_wholeRange);
    }
    else
    {
        if (IsOverOverview (ev.positionDip))
        {
            anchor = std::clamp ((int64_t) m_overview->GetCycleAtX (ev.positionDip.x), view.first, view.second);
        }

        next = ProfileZoom::ZoomAround (view, anchor, std::pow (kZoomPerNotch, (double) ev.wheelDelta), *m_wholeRange);
    }

    ChangeView (next, isNew);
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
    if (!IsShown())
    {
        return false;
    }

    if (IsFlameFocused())
    {
        (void) ZoomFlameTo (FlameGraphView::kWholeView, true);
    }
    else
    {
        ShowWhole();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ShowWhole
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::ShowWhole()
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (state.view.has_value())
    {
        state.view.reset();

        m_zoomDueMs.reset();
        PushState (state);
        m_paneLayout.Repaint();
    }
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
//  ProfileTimelineNavigator::IsOverOverview
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::IsOverOverview (POINT positionDip) const
{
    return IsShown() && m_overview->IsOver (positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::SetRegion
//
//  Its profile is built once the drag or the key rests.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::SetRegion (int64_t from, int64_t to)
{
    std::optional<Range>  next = ProfileZoom::GetCyclesBetween (from, to, *m_wholeRange);



    if (next == m_region)
    {
        return;
    }

    m_region    = next;
    m_zoomDueMs = (int64_t) GetTickCount64() + kZoomSettleMs;

    m_timeline->SetSelection (m_region);
    UpdateOverview();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ClearRegion
//
//  The lists and the flame graph are of the timeline's cycles again.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::ClearRegion()
{
    if (!m_region.has_value())
    {
        return false;
    }

    m_region.reset();
    m_dragFromX.reset();
    m_keyAnchor.reset();
    m_zoomDueMs.reset();
    m_timeline->SetSelection (std::nullopt);

    ApplyState (false);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::ZoomToRegion
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::ZoomToRegion()
{
    ProfileZoom::State  state = m_zoom.GetState();



    if (!m_region.has_value())
    {
        return false;
    }

    state.view = ProfileZoom::Fit (*m_region, *m_wholeRange);

    if (state.view != m_zoom.GetState().view)
    {
        m_lastWheelMs = 0;
        m_zoomDueMs.reset();
        PushState (state);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::PressTimeline
//
//  A press near an end of the region is on that end. A press anywhere else
//  is where a new region starts once the pointer moves.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::PressTimeline (const DxuiMouseEvent & ev)
{
    using Edge = ProfileTimeline::Edge;

    std::optional<Edge>  edge = m_timeline->GetSelectionEdgeAt (ev.positionDip);



    m_dragFromX   = ev.positionDip.x;
    m_dragAnchor  = m_timeline->GetCycleAt (ev.positionDip.x);
    m_dragOffset  = 0;
    m_isDragMoved = false;
    m_keyAnchor.reset();

    m_isPressOutside = m_region.has_value() && !edge.has_value() && (m_dragAnchor < m_region->first || m_dragAnchor >= m_region->second);

    if (edge.has_value() && m_region.has_value())
    {
        m_dragAnchor = (*edge == Edge::First) ? m_region->second : m_region->first;
        m_dragOffset = (int) std::lround (m_timeline->GetCycleX ((*edge == Edge::First) ? m_region->first : m_region->second)) - ev.positionDip.x;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::RouteDrag
//
//  A press on the timeline has the mouse until the button comes up, and the
//  region follows the pointer. A click outside the region clears it, and a
//  double-click in it zooms to it.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::RouteDrag (const DxuiMouseEvent & ev)
{
    bool     isEnd = ev.kind == DxuiMouseEventKind::Up || (ev.kind == DxuiMouseEventKind::Move && ev.button != DxuiMouseButton::Left);
    int64_t  cycle = 0;



    if (!m_dragFromX.has_value())
    {
        if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || !m_wholeRange.has_value() || !IsOverTimeline (ev.positionDip))
        {
            return false;
        }

        cycle = m_timeline->GetCycleAt (ev.positionDip.x);

        if (m_double.Press (ev) && m_region.has_value() && cycle >= m_region->first && cycle < m_region->second)
        {
            return ZoomToRegion();
        }

        PressTimeline (ev);
        return true;
    }

    if (isEnd)
    {
        m_dragFromX.reset();

        if (m_isDragMoved)
        {
            m_zoomDueMs.reset();
            ApplyState (false);
        }
        else if (m_isPressOutside && ev.kind == DxuiMouseEventKind::Up)
        {
            (void) ClearRegion();
        }

        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return true;
    }

    m_isDragMoved = m_isDragMoved || std::abs (ev.positionDip.x - *m_dragFromX) >= kDragDip;

    if (m_isDragMoved)
    {
        m_double.Reset();
        SetRegion (m_dragAnchor, m_timeline->GetCycleAt (ev.positionDip.x + m_dragOffset));
    }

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

        m_pan = PanDrag { isFlame, ev.button, ev.positionDip.x, m_timeline->GetView(), m_flameGraph->GetView(), false, false };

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
        ChangeView (view, !m_pan->isStored);
        m_pan->isStored = true;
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

    m_timeline->SetData   (GetTimelineProfile());
    m_flameGraph->SetData (m_lists.byOpcode);
    ShowColors();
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
//  ProfileTimelineNavigator::MoveCursor
//
//  A step is a part of the cycles on the timeline, which moves with a cursor
//  that goes off its end. While selecting, the end of the region at the cursor
//  moves with it, and with no end there the region starts at the cursor.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimelineNavigator::MoveCursor (int steps, bool isBig, bool isSelecting)
{
    Range    view   = m_timeline->GetView();
    int64_t  width  = view.second - view.first;
    int64_t  cursor = m_timeline->GetCursorOrDefault();
    int64_t  step   = std::max<int64_t> (1, width / (isBig ? kCursorBigSteps : kCursorSteps));
    int64_t  next   = std::clamp (cursor + steps * step, m_wholeRange->first, m_wholeRange->second);



    if (next < view.first || next > view.second)
    {
        ChangeView (ProfileZoom::Pan (view, (next < view.first) ? next - view.first : next - view.second, *m_wholeRange), IsNewWheel());
    }

    m_timeline->SetCursor (next);

    if (!isSelecting)
    {
        m_keyAnchor.reset();
    }
    else
    {
        if (!m_keyAnchor.has_value())
        {
            m_keyAnchor = cursor;

            if (m_region.has_value() && (cursor == m_region->first || cursor == m_region->second))
            {
                m_keyAnchor = (cursor == m_region->first) ? m_region->second : m_region->first;
            }
        }

        SetRegion (*m_keyAnchor, next);
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator::RouteKey
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimelineNavigator::RouteKey (const DxuiKeyEvent & ev, const IDxuiControl * focused)
{
    bool  isArrow = ev.vk == VK_LEFT || ev.vk == VK_RIGHT;
    int   step    = (ev.vk == VK_LEFT) ? -1 : 1;
    bool  isTimes = IsShown() && focused == m_timeline && m_wholeRange.has_value();



    if (ev.alt)
    {
        return isArrow && !ev.ctrl && !ev.shift && ((step < 0) ? GoBack() : GoForward());
    }

    if (ev.vk == VK_ESCAPE && !ev.ctrl && !ev.shift)
    {
        return ClearRegion();
    }

    if (ev.vk == VK_RETURN && !ev.ctrl && !ev.shift)
    {
        return isTimes && ZoomToRegion();
    }

    if (!isArrow)
    {
        return false;
    }

    if (isTimes)
    {
        MoveCursor (step, ev.ctrl, ev.shift);
        return true;
    }

    return !ev.ctrl && focused != m_overview && (ev.shift || IsFlameFocused()) && PanFlame ((float) step);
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
