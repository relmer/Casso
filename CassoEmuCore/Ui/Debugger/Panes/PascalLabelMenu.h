#pragma once

#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/PascalLabelChoices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelMenu
//
//  The row that labels something in the menus of the panes with Pascal, and the
//  dialog it and the key open.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLabelMenu
{
public:
    //  Nothing is added when there is nothing to label.
    static void  AddItem (PaneMenuItems & items, IPaneDialogs & dialogs, IPaneCommands & commands, const LatestSnapshot & latest, const PascalLabelChoices & choices);
    static void  Run     (IPaneDialogs & dialogs, IPaneCommands & commands, const LatestSnapshot & latest, const PascalLabelChoices & choices);
};
