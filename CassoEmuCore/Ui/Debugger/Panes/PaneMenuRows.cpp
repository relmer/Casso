#include "Pch.h"

#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/WatchActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PaneMenuRows::AddBookmark
//
////////////////////////////////////////////////////////////////////////////////

void PaneMenuRows::AddBookmark (const LatestSnapshot & latest, IPaneCommands & commands, Word address, PaneMenuItems & items, const std::string & space)
{
    auto  isHere = [address, &space] (const DebuggerViewSnapshot::WatchLine & each) { return each.address == address && (space.empty() || each.space.IsCurrentView() || each.space.GetWord() == space); };
    auto  found  = (latest.Get() == nullptr) ? std::vector<DebuggerViewSnapshot::WatchLine>::const_iterator()
                                             : std::ranges::find_if (latest.Get()->bookmarks, isHere);



    if (latest.Get() != nullptr && found != latest.Get()->bookmarks.end())
    {
        items.push_back ({ L"Remove bookmark", [&latest, &commands, id = found->id] { commands.RunAction (WatchActions::GetClearBookmark (id, latest.GetMode())); } });
    }
    else
    {
        items.push_back ({ L"Add bookmark", [&latest, &commands, address, space]
        {
            commands.RunAction (DebuggerActions::InSpace (WatchActions::GetAddBookmark (address, latest.GetMode()), space, latest.GetMode()));
        } });
    }
}
