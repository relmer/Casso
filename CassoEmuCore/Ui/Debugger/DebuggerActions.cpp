#include "Pch.h"

#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/DebuggerCommandLines.h"

#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerActions::Make
//
//  The echo is the AppleWin line in the words of the mode, as the console
//  shows it. The command's name is the echo's first word, without Monitor
//  mode's `/`, so a reply quotes the command as the echo shows it.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerAction DebuggerActions::Make (DebugVerb verb, const std::string & appleWinLine, CommandMode mode)
{
    DebuggerAction  action;
    std::string     name;
    size_t          start = 0;



    action.echo = DebuggerCommandLines::GetModeLine (appleWinLine, mode);
    start       = action.echo.starts_with ("/") ? 1 : 0;
    name        = action.echo.substr (start, action.echo.find (' ', start) - start);

    action.command.verb       = verb;
    action.command.sourceName = name;

    if (Is6502AddressVerb (verb))
    {
        action.processor = DebugProcessor::M6502;
    }

    return action;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerActions::InSpace
//
//  The echo has the space in front of the command's first address, as it is
//  typed: a symbol's is after the =, and any other command's is its first
//  argument.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerAction DebuggerActions::InSpace (DebuggerAction action, const std::string & space, CommandMode mode)
{
    static constexpr std::string_view  kEquals = " = ";
    size_t                             equals  = action.echo.find (kEquals);
    size_t                             at      = (equals != std::string::npos) ? equals + kEquals.size() - 1 : action.echo.find (' ');



    if (space.empty())
    {
        return action;
    }

    action.command.space = space;

    if (at != std::string::npos)
    {
        action.echo.insert (at + 1, space + BankList::GetSeparator (mode));
    }

    return action;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerActions::Is6502AddressVerb
//
//  The commands the panes run with 6502 addresses unless an action specifies
//  the Z80. The memory panes and the source documents have no others, whichever
//  processor is current.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerActions::Is6502AddressVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::EnterBytes:
    case DebugVerb::EnterWords:
    case DebugVerb::PatchBytes:
    case DebugVerb::FillMemory:
    case DebugVerb::MoveMemory:
    case DebugVerb::CompareMemory:
    case DebugVerb::SearchMemory:
    case DebugVerb::LoadBinary:
    case DebugVerb::SaveBinary:
    case DebugVerb::ReadFile:
    case DebugVerb::WriteFile:
    case DebugVerb::DefineBytes:
    case DebugVerb::DefineWords:
    case DebugVerb::DefineAddress:
    case DebugVerb::DefineText:
    case DebugVerb::DefineFloat:
    case DebugVerb::RemoveData:
    case DebugVerb::AddBookmark:
    case DebugVerb::AddStepFilter:
    case DebugVerb::RemoveStepFilter:
    case DebugVerb::Stopwatch:
    case DebugVerb::CallSubroutine:
    case DebugVerb::PushStack:
    case DebugVerb::PopStack:
    case DebugVerb::PopStackWord:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerActions::GetPrefixedEcho
//
//  The prefix goes after Monitor mode's `/`. Monitor and GSSquared separate it
//  from the command with a slash, and the other modes with a colon.
//
////////////////////////////////////////////////////////////////////////////////

std::string DebuggerActions::GetPrefixedEcho (const std::string & echo, DebugProcessor processor, CommandMode mode)
{
    bool         isSlash = mode == CommandMode::Monitor || mode == CommandMode::GSSquared;
    std::string  word    = (processor == DebugProcessor::Z80) ? DebugMemorySpace::kpszZ80 : DebugMemorySpace::kpszM6502;
    size_t       start   = echo.starts_with ("/") ? 1 : 0;



    return echo.substr (0, start) + word + (isSlash ? '/' : ':') + echo.substr (start);
}
