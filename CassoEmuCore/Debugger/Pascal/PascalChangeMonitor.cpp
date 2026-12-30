#include "Pch.h"

#include "Debugger/Pascal/PascalChangeMonitor.h"

#include "Debugger/BreakpointTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalChangeMonitor::IsArmed
//
////////////////////////////////////////////////////////////////////////////////

bool PascalChangeMonitor::IsArmed (const BreakpointTable & table)
{
    return std::ranges::any_of (table.GetAll(), [] (const Breakpoint & entry) { return entry.enabled && entry.kind == BreakpointKind::PascalChange; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalChangeMonitor::FindHit
//
////////////////////////////////////////////////////////////////////////////////

const PascalChangeMonitor::Change * PascalChangeMonitor::FindHit (int id) const
{
    auto  found = m_states.find (id);



    return (found != m_states.end() && found->second.hit.has_value()) ? &*found->second.hit : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalChangeMonitor::Poll
//
//  The stack grows down, so a frame below the running procedure's is one that has
//  returned.
//
////////////////////////////////////////////////////////////////////////////////

void PascalChangeMonitor::Poll (const BreakpointTable & table, Word mp, bool isAtStart, const Read & read)
{
    std::erase_if (m_states, [&table] (const auto & each) { return std::ranges::none_of (table.GetAll(), [&each] (const Breakpoint & entry) { return entry.id == each.first && entry.enabled; }); });

    for (const Breakpoint & entry : table.GetAll())
    {
        if (!entry.enabled || entry.kind != BreakpointKind::PascalChange)
        {
            continue;
        }

        auto                [found, isNew] = m_states.try_emplace (entry.id);
        State             & state          = found->second;
        PascalChangeSample  now;



        state.hit.reset();
        state.values.erase (state.values.begin(), state.values.lower_bound (mp));

        if (!isNew && !isAtStart)
        {
            continue;
        }

        if (!read (entry, now))
        {
            state.values.erase (now.mp);
            continue;
        }

        auto  [last, isFirst] = state.values.try_emplace (now.mp, now);

        if (!isFirst && (last->second.text != now.text || last->second.words != now.words))
        {
            state.hit    = Change { last->second.text, now.text };
            last->second = std::move (now);
        }
    }
}
