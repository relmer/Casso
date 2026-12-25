#pragma once

#include "Ui/Debugger/Panes/WatchesPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AutosPane
//
//  What the instruction at the PC and the one just executed touch, what the
//  BASIC statement being run uses, and in C code the variables the source
//  line mentions. It is the Watches pane's Auto rows, on a pane of its own.
//
//  Like the Watches pane, it is in the View menu with or without C debug
//  info, since an assembly program has the registers and addresses the
//  instruction touches.
//
////////////////////////////////////////////////////////////////////////////////

class AutosPane : public WatchesPane
{
public:
    AutosPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~AutosPane() override;
};
