#pragma once

#include "Ui/Debugger/Panes/CInfoVisibility.h"
#include "Ui/Debugger/Panes/PascalPaneVisibility.h"
#include "Ui/Debugger/Panes/WatchesPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LocalsPane
//
//  The parameters and locals of the selected C frame, each struct, union,
//  array, and pointer expanding to what is in it, with a value edited in
//  place. It is the Watches pane's rows for a C frame, on a pane of its own.
//
//  In an Apple Pascal program, the rows are the parameter and local words of
//  the selected procedure.
//
//  The pane appears while llvm-mos debug info is loaded or a Pascal program is
//  in memory, and goes away otherwise. It stays closed after the user closes
//  it until the next ELF file loads or the next Pascal program starts.
//
////////////////////////////////////////////////////////////////////////////////

class LocalsPane : public WatchesPane
{
public:
    LocalsPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~LocalsPane() override;

    std::optional<int>  GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const override;
    bool                TryGetOpened    (bool & isOpened) const override { isOpened = m_visibility.IsShown() || m_pascalVisibility.IsShown(); return true; }
    void                Open            () override { m_visibility.Open(); m_pascalVisibility.Open(); }
    bool                RequestClose    () override;
    bool                IsFixed         () const override { return false; }
    void                Apply           (const DebuggerViewSnapshot & snapshot) override;

private:
    CInfoVisibility       m_visibility;
    PascalPaneVisibility  m_pascalVisibility;
};
