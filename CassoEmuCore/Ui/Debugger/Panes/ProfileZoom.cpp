#include "Pch.h"

#include "Ui/Debugger/Panes/ProfileZoom.h"

#include "Debugger/RoutineProfile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Reset
//
////////////////////////////////////////////////////////////////////////////////

void ProfileZoom::Reset()
{
    m_states = { State() };
    m_at     = 0;
    m_expected.reset();
    m_requested.clear();
    m_live.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::AddRequested
//
////////////////////////////////////////////////////////////////////////////////

void ProfileZoom::AddRequested (const Range & range)
{
    if (m_requested.size() >= kMaxRequested)
    {
        m_requested.erase (m_requested.begin());
    }

    m_requested.push_back (range);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::RouteLive
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Target ProfileZoom::RouteLive (bool isOn, uint64_t instructions, uint64_t cycles)
{
    LiveTotals  totals = { isOn, instructions, cycles };



    if (m_live.has_value() && *m_live == totals)
    {
        return Target::None;
    }

    Reset();
    m_live = totals;

    return Target::Whole;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::SetRequest
//
////////////////////////////////////////////////////////////////////////////////

void ProfileZoom::SetRequest (const Request & request)
{
    m_expected = request;

    if (std::find (m_requested.begin(), m_requested.end(), request.range) == m_requested.end())
    {
        AddRequested (request.range);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Push
//
////////////////////////////////////////////////////////////////////////////////

void ProfileZoom::Push (const State & state)
{
    m_states.resize (m_at + 1);
    m_states.push_back (state);
    m_at = m_states.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Replace
//
////////////////////////////////////////////////////////////////////////////////

void ProfileZoom::Replace (const State & state)
{
    m_states[m_at] = state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Back
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileZoom::Back()
{
    if (!CanGoBack())
    {
        return false;
    }

    m_at--;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Forward
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileZoom::Forward()
{
    if (!CanGoForward())
    {
        return false;
    }

    m_at++;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Route
//
//  A build already taken goes nowhere. One of the range requested last goes
//  where the request was for: a selection's to the lists while that
//  selection is current, and a view's to the timeline, and to the lists too
//  when nothing is selected. One of a range requested before that goes
//  nowhere, and any other is a whole new profile, the first range of a new
//  stack.
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Target ProfileZoom::Route (const std::optional<CycleRange> & historyRange, uint64_t build)
{
    Range  range;



    if (!historyRange.has_value())
    {
        Reset();
        return Target::Whole;
    }

    if (build <= m_seenBuild)
    {
        return Target::None;
    }

    m_seenBuild = build;
    m_live.reset();
    range       = Range { (int64_t) historyRange->first, (int64_t) historyRange->second };

    if (std::find (m_requested.begin(), m_requested.end(), range) == m_requested.end())
    {
        Reset();
        AddRequested (range);
        return Target::Whole;
    }

    if (!m_expected.has_value() || m_expected->range != range)
    {
        return Target::None;
    }

    return GetTarget (*m_expected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::MatchColors
//
//  A selection's profile lists its routines hottest first within the
//  selection, which is not the timeline's order. Each routine gets the color
//  index of the same routine in the timeline's profile, so a swatch or a
//  flame graph bar has the color of that routine's bars in the timeline. A
//  routine the timeline's profile doesn't have is given the color of the
//  routines the timeline draws together.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileZoom::MatchColors (std::optional<ProfileData> & lists, const std::vector<ProfileRoutineEntry> & timeline)
{
    if (!lists.has_value())
    {
        return;
    }

    for (ProfileRoutineEntry & routine : lists->routines)
    {
        auto  same = std::find_if (timeline.begin(), timeline.end(), [&routine] (const ProfileRoutineEntry & other) { return other.address == routine.address && other.kind == routine.kind; });

        routine.colorIndex = (same != timeline.end()) ? (size_t) (same - timeline.begin()) : SIZE_MAX;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::GetTarget
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Target ProfileZoom::GetTarget (const Request & request) const
{
    if (request.isSelection)
    {
        return (GetState().selection == request.range) ? Target::Lists : Target::None;
    }

    return GetState().selection.has_value() ? Target::Timeline : Target::Both;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::ZoomAround
//
//  The anchor stays where it is across the view, so the cycle under the
//  pointer stays under the pointer. A view wider than the limit, as the
//  default view of a short history is, zooms from the limit's width, so the
//  first notch in narrows it. A limit no wider than the narrowest view has
//  nothing to zoom.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<ProfileZoom::Range> ProfileZoom::ZoomAround (
    const Range  & view,
    int64_t        anchor,
    double         factor,
    const Range  & limit)
{
    int64_t  minWidth   = kMinFrames * (int64_t) RoutineProfile::kCyclesPerFrame;
    int64_t  limitWidth = limit.second - limit.first;
    int64_t  viewWidth  = std::max (view.second - view.first, (int64_t) 1);
    int64_t  width      = std::min (viewWidth, limitWidth);
    int64_t  next       = (int64_t) std::llround ((double) width * factor);
    double   share      = (double) (anchor - view.first) / (double) viewWidth;
    int64_t  from       = 0;



    if (limitWidth <= minWidth)
    {
        return std::nullopt;
    }

    next = std::clamp (next, minWidth, limitWidth);

    if (next >= limitWidth)
    {
        return std::nullopt;
    }

    from = anchor - (int64_t) std::llround (share * (double) next);

    from = std::clamp (from, limit.first, limit.second - next);
    return Range { from, from + next };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::Pan
//
////////////////////////////////////////////////////////////////////////////////

std::optional<ProfileZoom::Range> ProfileZoom::Pan (
    const Range  & view,
    int64_t        by,
    const Range  & limit)
{
    int64_t  width = view.second - view.first;
    int64_t  from  = 0;



    if (width >= limit.second - limit.first)
    {
        return std::nullopt;
    }

    from = std::clamp (view.first + by, limit.first, limit.second - width);
    return Range { from, from + width };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::GetFramesBetween
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Range ProfileZoom::GetFramesBetween (int64_t fromCycle, int64_t toCycle, const Range & limit)
{
    constexpr int64_t  kFrame = (int64_t) RoutineProfile::kCyclesPerFrame;
    int64_t            first  = std::min (fromCycle, toCycle);
    int64_t            last   = std::max (fromCycle, toCycle);



    first = std::max (first - first % kFrame, limit.first);
    last  = std::min (std::max ((last + kFrame - 1) / kFrame * kFrame, first + kFrame), limit.second);

    return Range { first, std::max (last, first + 1) };
}
