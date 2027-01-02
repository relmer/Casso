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

void ProfileZoom::SetRequest (const Range & range)
{
    m_expected = range;

    if (std::find (m_requested.begin(), m_requested.end(), range) == m_requested.end())
    {
        AddRequested (range);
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
//  A build already taken is passed over. One of the range requested last is
//  the view's, one of a range requested before that is passed over, and any
//  other is a whole new profile, the first range of a new stack.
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

    return (m_expected == range) ? Target::View : Target::None;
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
    int64_t  limitWidth = limit.second - limit.first;
    int64_t  viewWidth  = std::max (view.second - view.first, (int64_t) 1);
    int64_t  minWidth   = std::min (kMinCycles, viewWidth);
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
//  ProfileZoom::Fit
//
////////////////////////////////////////////////////////////////////////////////

std::optional<ProfileZoom::Range> ProfileZoom::Fit (const Range & range, const Range & limit)
{
    Range  fitted = GetCyclesBetween (range.first, range.second, limit);



    return (fitted != limit) ? std::optional<Range> (fitted) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::GetExtent
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Range ProfileZoom::GetExtent (const CycleRange & period, const std::vector<ProfileFrameEntry> & frames, uint64_t frameCycles)
{
    uint64_t  first = period.first;
    uint64_t  last  = period.second;



    if (!frames.empty())
    {
        first = std::max (first, frames.front().index * frameCycles);
        last  = std::max (first, std::min (last, (frames.back().index + frames.back().count) * frameCycles));
    }

    return Range { (int64_t) first, (int64_t) last };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom::GetCyclesBetween
//
////////////////////////////////////////////////////////////////////////////////

ProfileZoom::Range ProfileZoom::GetCyclesBetween (int64_t fromCycle, int64_t toCycle, const Range & limit)
{
    int64_t  first = std::clamp (std::min (fromCycle, toCycle), limit.first, limit.second);
    int64_t  last  = std::clamp (std::max (fromCycle, toCycle), limit.first, limit.second);



    if (last - first < kMinCycles)
    {
        last  = std::min (first + kMinCycles, limit.second);
        first = std::max (last  - kMinCycles, limit.first);
    }

    return Range { first, last };
}
