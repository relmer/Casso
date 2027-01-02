#pragma once

#include "Ui/Debugger/Panes/WatchesPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicVariablesPane
//
//  Every simple variable and array element of the Applesoft BASIC program in
//  memory (FR-176). It uses the Watches pane's list, with rows that can't be
//  edited.
//
//  The pane opens behind the other tabs of its group at the first stop in a
//  BASIC program, and stays closed after the user closes it.
//
////////////////////////////////////////////////////////////////////////////////

class BasicVariablesPane : public WatchesPane
{
public:
    BasicVariablesPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~BasicVariablesPane() override;
};
