#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphZoom.h"
#include "Ui/Debugger/Panes/ILogCycles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogRangeMark
//
//  The cycles of a log the user last zoomed or panned its graph to, which are
//  marked in its list. Selecting a row in the range doesn't move the graph.
//  Selecting one outside it moves the graph to the row, without a change to the
//  marks. The graph is back at the range once a row in it is selected again.
//  Another zoom replaces the range, and resetting the zoom removes it.
//
////////////////////////////////////////////////////////////////////////////////

class LogRangeMark
{
public:
    using Range = ILogCycles::Range;
    using State = CommGraphZoom::State;

    const std::optional<Range>  & Get         () const { return m_range; }
    void                          Clear       ();

    //  The user changed the graph's state. One that moves with the list's row
    //  removes the range only when the graph was at the range.
    void                          OnNavigated (const State & state);

    //  The graph's state after a row at `cycle` was selected, or with none,
    //  after the graph goes back to the newest row.
    State                         Follow      (State state, std::optional<uint64_t> cycle);

private:
    std::optional<Range>  m_range;
    bool                  m_isOnGraph = false;    // the graph is at the range
};
