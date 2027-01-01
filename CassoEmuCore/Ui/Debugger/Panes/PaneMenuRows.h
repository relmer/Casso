#pragma once

#include "Ui/Debugger/Panes/IDebuggerPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PaneMenuRows
//
//  Context menu rows that several panes add for a code address.
//
////////////////////////////////////////////////////////////////////////////////

class PaneMenuRows
{
public:
    //  Add bookmark for an address, or Remove bookmark when it has one. In a
    //  memory space, by its word, the bookmark is in that space.
    static void  AddBookmark   (const LatestSnapshot & latest, IPaneCommands & commands, Word address, PaneMenuItems & items, const std::string & space = {},
                                DebugProcessor processor = DebugProcessor::M6502);

    //  Find writer: the newest instruction in the trace that wrote the address.
    static void  AddFindWriter (const LatestSnapshot & latest, IPaneCommands & commands, Word address, PaneMenuItems & items, DebugProcessor processor = DebugProcessor::M6502);

    //  Keep for: a submenu of the debug project's levels in effect, the one
    //  every selected item has checked, and a chosen level passed to move. No
    //  rows with only one level in effect.
    using MoveFn = std::function<void (ProjectLevel level)>;

    static void  AddKeepFor    (const LatestSnapshot & latest, const std::vector<ProjectLevel> & current, const MoveFn & move, PaneMenuItems & items);

    //  The address an operand such as $0400 is; none for one with an index
    //  or a pointer, whose address depends on the registers or on memory.
    static std::optional<Word>  GetOperandAddress (const std::string & operand);
};
