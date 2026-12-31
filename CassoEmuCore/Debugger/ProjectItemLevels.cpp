#include "Pch.h"
#include "Debugger/ProjectItemLevels.h"

#include "Debugger/DebugCommand.h"
#include "Debugger/DebugSession.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectItemLevels::Assign
//
////////////////////////////////////////////////////////////////////////////////

void ProjectItemLevels::Assign (DebugSession & session, const DebugCommand * command) const
{
    ProjectLevel  level = (command != nullptr && command->level.has_value()) ? *command->level : GetNewItemLevel();



    for (size_t i = 0; i < session.GetBreakpoints().GetAll().size(); i++)
    {
        const Breakpoint  & entry = session.GetBreakpoints().GetAll()[i];

        if (!entry.level.has_value())
        {
            (void) session.GetBreakpoints().TrySetLevel (entry.id, GetBreakpointLevel (session, entry, command));
        }
    }

    for (size_t i = 0; i < session.GetWatchpoints().GetAll().size(); i++)
    {
        const Watchpoint  & entry = session.GetWatchpoints().GetAll()[i];

        if (!entry.level.has_value())
        {
            (void) session.GetWatchpoints().TrySetLevel (entry.id, level);
        }
    }

    for (WatchTable * table : { &session.GetWatches(), &session.GetZeroPage(), &session.GetBookmarks() })
    {
        for (size_t i = 0; i < table->GetAll().size(); i++)
        {
            const WatchItem  & item = table->GetAll()[i];

            if (!item.level.has_value())
            {
                (void) table->TrySetLevel (item.id, level);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectItemLevels::GetBreakpointLevel
//
////////////////////////////////////////////////////////////////////////////////

ProjectLevel ProjectItemLevels::GetBreakpointLevel (DebugSession & session, const Breakpoint & entry, const DebugCommand * command) const
{
    std::optional<SymbolTableId>  table;
    std::optional<ProjectLevel>   level;
    SymbolTableId                 found   = SymbolTableId::User;
    Word                          address = 0;
    MemoryRegion                  region  = MemoryRegion::MainRam;



    if (command != nullptr && command->level.has_value())
    {
        return *command->level;
    }

    if (m_restoring.has_value())
    {
        return *m_restoring;
    }

    if (command != nullptr && command->verb == DebugVerb::SetSourceBreakpoint)
    {
        table = session.GetFiles().GetDebugFileTable();
    }
    else if (!entry.symbol.empty() && session.GetSymbols (entry.processor).TryResolve (entry.symbol, address, found))
    {
        table = found;
    }

    level = table.has_value() ? session.GetFiles (entry.processor).GetTableLevel (*table) : std::nullopt;

    if (level.has_value())
    {
        return *level;
    }

    region = session.GetTarget().GetRegion (entry.first);

    if (entry.kind == BreakpointKind::Address && entry.processor == DebugProcessor::M6502 && (region == MemoryRegion::Rom || region == MemoryRegion::SlotRom))
    {
        return ProjectLevel::Machine;
    }

    return m_newItems;
}
