#include "Pch.h"

#include "Ui/Debugger/Panes/PascalLabelMenu.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/SessionActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelMenu::AddItem
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelMenu::AddItem (PaneMenuItems & items, IPaneDialogs & dialogs, IPaneCommands & commands, const LatestSnapshot & latest, const PascalLabelChoices & choices)
{
    if (!choices.IsEmpty())
    {
        std::string  identifier = choices.GetAll()[choices.GetSelected()].identifier;

        items.push_back ({ L"Label " + TextEncoding::NarrowToWide (identifier) + L"...", [&dialogs, &commands, &latest, choices] { Run (dialogs, commands, latest, choices); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelMenu::Run
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelMenu::Run (IPaneDialogs & dialogs, IPaneCommands & commands, const LatestSnapshot & latest, const PascalLabelChoices & choices)
{
    if (choices.IsEmpty())
    {
        return;
    }

    for (const std::string & command : dialogs.RunPascalLabelDialog (choices))
    {
        commands.RunAction (SessionActions::GetPascalCommand (command, latest.GetMode()));
    }
}
