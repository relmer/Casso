#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/ProfileTimeline.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoom
//
//  The Profiler pane's zoom of a profile built from history: the range of
//  cycles the timeline spans, zoomed in or not, which the lists and the
//  flame graph are of too; and the flame graph's zoom. Each change is a state
//  on a stack that back and forward move through, as in a browser's history.
//
//  The pane requests a profile of the zoomed range from history, and every
//  paused snapshot has the profile the debugger built last, so a profile is
//  taken once, by its build. A later build the pane didn't request,
//  such as a period from the Show drop-down or one typed in the console, is
//  a whole new profile, and empties the stack.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileZoom
{
public:
    using Range = ProfileTimeline::Range;

    struct State
    {
        std::optional<Range>  view;            // none for the whole profile
        size_t                flameZoom = 0;   // the flame graph's zoomed node

        //  The part of that node's width in view; none for all of it.
        std::optional<std::pair<double, double>>  flameView;
    };

    //  What a profile is of: the zoomed view, or a new profile with no zoom;
    //  None for one that is not taken.
    enum class Target
    {
        None,
        View,
        Whole,
    };

    //  The narrowest view, for a zoom in by steps and for a drag.
    static constexpr int64_t  kMinCycles = 100;

    //  A new profile from the Show drop-down: no zoom, and an empty stack.
    void  Reset ();

    const State &  GetState () const { return m_states[m_at]; }

    //  A new state after the current one, dropping any the current one was
    //  gone back from; Replace changes the current one in place, as each
    //  notch of one turn of the wheel does.
    void  Push         (const State & state);
    void  Replace      (const State & state);
    bool  Back         ();
    bool  Forward      ();
    bool  CanGoBack    () const { return m_at > 0; }
    bool  CanGoForward () const { return m_at + 1 < m_states.size(); }

    //  The range requested, which a later profile is matched against by its
    //  range and its build. A profile counted as the machine ran is Whole.
    void    SetRequest (const Range & range);
    Target  Route      (const std::optional<CycleRange> & historyRange, uint64_t build);

    //  Where a profile counted as the machine ran goes: Whole, or None when
    //  its totals are those of the one taken last, as they are in each
    //  snapshot of a stopped machine.
    Target  RouteLive  (bool isOn, uint64_t instructions, uint64_t cycles);

    //  The most ranges m_requested has; the oldest goes first.
    static constexpr size_t  kMaxRequested = 64;
    bool    IsSeen     (uint64_t build) const { return build <= m_seenBuild; }

    //  The view zoomed by factor around anchor, less than 1 zooming in, and
    //  moved along by some cycles, each within limit; none once it covers
    //  all of limit. A zoom in stops at kMinCycles, or at a narrower
    //  view's width.
    static std::optional<Range>  ZoomAround (const Range & view, int64_t anchor, double factor, const Range & limit);
    static std::optional<Range>  Pan        (const Range & view, int64_t by, const Range & limit);

    //  A new profile's cycles: its period, cut to the cycles its frames cover,
    //  as a period since the start of history is from cycle 0.
    static Range                 GetExtent  (const CycleRange & period, const std::vector<ProfileFrameEntry> & frames, uint64_t frameCycles);

    //  A range within limit, at least kMinCycles of it; none for all of limit.
    static std::optional<Range>  Fit        (const Range & range, const Range & limit);

    //  The cycles from one to another, either way round, at least
    //  kMinCycles of them, within limit.
    static Range                 GetCyclesBetween (int64_t fromCycle, int64_t toCycle, const Range & limit);

private:
    std::vector<State>      m_states    = { State() };
    size_t                  m_at        = 0;
    std::optional<Range>    m_expected;
    std::vector<Range>      m_requested;             // the ranges requested since the stack was emptied
    uint64_t                m_seenBuild = 0;         // the latest build taken

    //  The totals of the live profile taken last.
    struct LiveTotals
    {
        bool      isOn         = false;
        uint64_t  instructions = 0;
        uint64_t  cycles       = 0;

        bool operator== (const LiveTotals &) const = default;
    };

    void  AddRequested (const Range & range);

    std::optional<LiveTotals>  m_live;
};
