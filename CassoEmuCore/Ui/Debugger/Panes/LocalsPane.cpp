#include "Pch.h"

#include "Ui/Debugger/Panes/LocalsPane.h"

#include "Ui/Debugger/DebuggerLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LocalsPane::LocalsPane
//
////////////////////////////////////////////////////////////////////////////////

LocalsPane::LocalsPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory) :
    WatchesPane (parts, memory, DebuggerLayout::kLocals, L"Locals", Kind::Locals)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  LocalsPane::~LocalsPane
//
////////////////////////////////////////////////////////////////////////////////

LocalsPane::~LocalsPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  LocalsPane::GetViewMenuRank
//
//  The View menu has a row for the pane while C debug info is loaded or a Pascal
//  program is in memory.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> LocalsPane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    bool  hasInfo = snapshot != nullptr ? snapshot->cInfo != nullptr || snapshot->hasPascal : m_visibility.HasInfo() || m_pascalVisibility.HasProgram();



    return hasInfo ? DebuggerLayout::GetViewMenuRank (GetId()) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LocalsPane::RequestClose
//
//  A closed pane stays closed until the next ELF file loads.
//
////////////////////////////////////////////////////////////////////////////////

bool LocalsPane::RequestClose()
{
    m_visibility.Close();
    m_pascalVisibility.Close();

    UndoListPane::m_paneLayout.RelayoutDock();
    UndoListPane::m_paneLayout.UpdateWindowMenus();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LocalsPane::Apply
//
//  The pane's visibility follows the snapshot's C debug info and whether it
//  has a Pascal program, and the dock
//  lays out again when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void LocalsPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    bool  isCChanged = m_visibility.Apply (snapshot);
    bool  isChanged  = m_pascalVisibility.Apply (snapshot.hasPascal) || isCChanged;



    ApplyRows (snapshot);

    if (isChanged)
    {
        UndoListPane::m_paneLayout.RelayoutDock();
        UndoListPane::m_paneLayout.UpdateWindowMenus();
    }
}





