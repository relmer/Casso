#include "Pch.h"

#include "Ui/Debugger/LatestSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LatestSnapshot::UpdateStopChanges
//
////////////////////////////////////////////////////////////////////////////////

void LatestSnapshot::UpdateStopChanges()
{
    StopChanges::Values  values;



    for (const DebuggerViewSnapshot::RegisterRow & reg : m_snapshot->registers)
    {
        values["R:" + reg.name] = reg.value;
    }

    for (const DebuggerViewSnapshot::RegisterRow & reg : m_snapshot->softRegisters)
    {
        values["R:" + reg.name] = reg.value;
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : m_snapshot->watches)
    {
        values[std::format ("W:{}", watch.id)] = watch.value;
    }

    for (const DebuggerViewSnapshot::AutoWatchLine & line : m_snapshot->autoWatches)
    {
        values["A:" + line.key] = line.value;
    }

    //  Each C row under a watch, an Auto row and a local, by the key
    //  WatchesPane::AddCRows checks.
    for (const DebuggerViewSnapshot::WatchLine & watch : m_snapshot->watches)
    {
        for (const CWatchRow & row : watch.cRows)
        {
            values[std::format ("CW{}:{}", watch.id, row.path)] = row.value;
        }
    }

    for (const DebuggerViewSnapshot::CAutoWatch & watch : m_snapshot->cAutoWatches)
    {
        for (const CWatchRow & row : watch.rows)
        {
            values["CA:" + row.path] = row.value;
        }
    }

    for (const CWatchRow & row : m_snapshot->cLocals)
    {
        values["CL:" + row.path] = row.value;
    }

    for (const auto & entry : m_snapshot->stack)
    {
        values[std::format ("S:{:04X}", entry.address)] = std::format ("{:02X}", entry.value);
    }

    m_stopChanges.Update (m_snapshot->isPaused, m_snapshot->cycles, std::move (values));
}
