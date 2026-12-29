#include "Pch.h"

#include "Ui/Debugger/Panes/LogRangeMark.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogRangeMark::Clear
//
////////////////////////////////////////////////////////////////////////////////

void LogRangeMark::Clear()
{
    m_range.reset();
    m_isOnGraph = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogRangeMark::OnNavigated
//
////////////////////////////////////////////////////////////////////////////////

void LogRangeMark::OnNavigated (const State & state)
{
    if (state.first.has_value())
    {
        m_range     = Range (*state.first, *state.first + state.span);
        m_isOnGraph = true;
    }
    else if (m_isOnGraph)
    {
        Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogRangeMark::Follow
//
////////////////////////////////////////////////////////////////////////////////

LogRangeMark::State LogRangeMark::Follow (State state, std::optional<uint64_t> cycle)
{
    m_isOnGraph = m_range.has_value() && cycle.has_value() && *cycle >= m_range->first && *cycle < m_range->second;

    state.first.reset();

    if (m_isOnGraph)
    {
        state.first = m_range->first;
        state.span  = m_range->second - m_range->first;
    }

    return state;
}
