#include "Pch.h"

#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/ProjectLevelText.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/WatchActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PaneMenuRows::AddBookmark
//
////////////////////////////////////////////////////////////////////////////////

void PaneMenuRows::AddBookmark (
    const LatestSnapshot  & latest,
    IPaneCommands         & commands,
    Word                    address,
    PaneMenuItems         & items,
    const std::string     & space,
    DebugProcessor          processor)
{
    auto  isHere = [address, processor, &space] (const DebuggerViewSnapshot::WatchLine & each)
    {
        return each.address == address && each.processor == processor && (space.empty() || each.space.IsCurrentView() || each.space.GetWord() == space);
    };
    auto  found  = (latest.Get() == nullptr) ? std::vector<DebuggerViewSnapshot::WatchLine>::const_iterator()
                                             : std::ranges::find_if (latest.Get()->bookmarks, isHere);



    if (latest.Get() != nullptr && found != latest.Get()->bookmarks.end())
    {
        items.push_back ({ L"Remove bookmark", [&latest, &commands, id = found->id] { commands.RunAction (WatchActions::GetClearBookmark (id, latest.GetMode())); } });
    }
    else
    {
        items.push_back ({ L"Add bookmark", [&latest, &commands, address, processor, space]
        {
            commands.RunAction (DebuggerActions::InSpace (WatchActions::GetAddBookmark (address, latest.GetMode(), processor), space, latest.GetMode()));
        } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaneMenuRows::AddFindWriter
//
////////////////////////////////////////////////////////////////////////////////

void PaneMenuRows::AddFindWriter (const LatestSnapshot & latest, IPaneCommands & commands, Word address, PaneMenuItems & items, DebugProcessor processor)
{
    items.push_back ({ std::format (L"Find what wrote ${:04X}", address), [&latest, &commands, address, processor] { commands.RunAction (SessionActions::GetFindWriter (address, latest.GetMode(), processor)); } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaneMenuRows::AddKeepFor
//
////////////////////////////////////////////////////////////////////////////////

void PaneMenuRows::AddKeepFor (const LatestSnapshot & latest, const std::vector<ProjectLevel> & current, const MoveFn & move, PaneMenuItems & items)
{
    const ProjectData  * projects = (latest.Get() != nullptr) ? latest.Get()->projects.get() : nullptr;



    if (projects == nullptr || projects->levels.size() < 2 || current.empty())
    {
        return;
    }

    for (const ProjectData::Entry & entry : projects->levels)
    {
        ProjectLevel  level = entry.level;
        bool          isAll = std::ranges::all_of (current, [level] (ProjectLevel each) { return each == level; });
        std::wstring  label = ProjectLevelText::GetChoiceText (level);

        items.push_back ({ PaneMenu::MakeInSubmenu (ProjectLevelText::s_kpszKeepFor, isAll ? PaneMenu::MakeChecked (label) : label), [move, level] { move (level); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaneMenuRows::GetOperandAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> PaneMenuRows::GetOperandAddress (const std::string & operand)
{
    constexpr int           kHexBase = 16;
    constexpr size_t        kMaxSize = 5;     // $ and four digits
    const char            * end      = operand.data() + operand.size();
    Word                    address  = 0;
    std::from_chars_result  parsed   = {};



    if (operand.size() < 2 || operand.size() > kMaxSize || operand.front() != '$')
    {
        return std::nullopt;
    }

    parsed = std::from_chars (operand.data() + 1, end, address, kHexBase);

    return (parsed.ec == std::errc() && parsed.ptr == end) ? std::optional<Word> (address) : std::nullopt;
}
