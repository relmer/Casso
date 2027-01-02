#include "Pch.h"

#include "Ui/Debugger/LatestSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LatestSnapshot::UpdateStopChanges
//
////////////////////////////////////////////////////////////////////////////////

void LatestSnapshot::UpdateStopChanges()
{
    StopChanges::Values    values;
    StopChanges::Values  & current = m_processorValues[(size_t) m_snapshot->processor];



    current.clear();

    for (const DebuggerViewSnapshot::RegisterRow & reg : m_snapshot->registers)
    {
        current[GetRegisterKey (m_snapshot->processor, reg.name)] = reg.value;
    }

    for (const DebuggerViewSnapshot::StackLine & entry : m_snapshot->stack)
    {
        current[GetStackKey (m_snapshot->processor, entry.address)] = std::format ("{:02X}", entry.value);
    }

    for (const StopChanges::Values & each : m_processorValues)
    {
        values.insert (each.begin(), each.end());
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

    m_stopChanges.Update (m_snapshot->isPaused, m_snapshot->cycles, std::move (values));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LatestSnapshot::GetRegisterKey
//
////////////////////////////////////////////////////////////////////////////////

std::string LatestSnapshot::GetRegisterKey (DebugProcessor processor, const std::string & name)
{
    return "R:" + DebugProcessorText::GetPrefix (processor) + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LatestSnapshot::GetStackKey
//
////////////////////////////////////////////////////////////////////////////////

std::string LatestSnapshot::GetStackKey (DebugProcessor processor, Word address)
{
    return std::format ("S:{}{:04X}", DebugProcessorText::GetPrefix (processor), address);
}
