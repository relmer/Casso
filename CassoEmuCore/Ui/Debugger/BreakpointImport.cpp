#include "Pch.h"

#include "Debugger/AppleWinParser.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DebugSession.h"
#include "Debugger/GSSquaredParser.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/BrkHandlers.h"
#include "Debugger/WinDbgParser.h"
#include "Ui/Debugger/BreakpointImport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::IsClearAll
//
//  BPC * in AppleWin's words, or BC * in WinDbg's, in either case.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointImport::IsClearAll (const std::string & line)
{
    std::string  text;



    for (char c : line)
    {
        if (c != ' ' && c != '\t')
        {
            text += (char) toupper ((unsigned char) c);
        }
    }

    return text == "BPC*" || text == "BC*";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::IsStopSetting
//
//  BRKUNINIT ON or BRKUNSTABLE ON, the stops BPSAVE writes that have no
//  breakpoint number. OFF is not one, since an import only adds stops.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointImport::IsStopSetting (const DebugCommand & command)
{
    bool  isSetting = command.verb == DebugVerb::BreakOnUnwrittenRead || command.verb == DebugVerb::BreakOnUnstableOpcode;



    return isSetting && command.text == "ON";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::Run
//
//  Each line is read in the script's current dialect first, then in
//  AppleWin's, WinDbg's and GSSquared's. The first dialect that reads it as
//  setting a breakpoint runs it; only when none does is it read as a change
//  to one, so GSSquared's `bpd 400 r` is a read breakpoint rather than
//  AppleWin's disable of breakpoint 400. Each definition line's new
//  breakpoint is found as the first id that was not there before it, so the
//  script's numbers map onto them; a line that added none takes its number
//  all the same, so no later number moves onto another breakpoint. A line
//  that turns on a stop with no number runs too, and isn't counted. The
//  Monitor's only breakpoint command is a Casso command after its slash
//  (/bpdisk), read without the slash.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointImport::Run (DebugSession & session, const std::string & script, const LineRunner & run)
{
    std::istringstream  lines (script);
    std::string         line;
    std::vector<int>    created;
    CommandMode         mode    = CommandMode::AppleWin;
    int                 skipped = 0;



    while (std::getline (lines, line))
    {
        size_t                    first = line.find_first_not_of (" \t\r");
        size_t                    last  = line.find_last_not_of  (" \t\r");
        std::vector<CommandMode>     order;
        DebugCommand                 command;
        std::optional<CommandMode>   setter;
        std::optional<DebugCommand>  change;
        CommandMode                  changeMode = mode;
        std::vector<int>             before;
        std::vector<int>             after;
        Reply                        reply;



        if (first == std::string::npos)
        {
            continue;
        }

        line = line.substr (first, last - first + 1);
        line = line.starts_with ("/") ? line.substr (1) : line;

        if (TryReadMode (line, mode))
        {
            continue;
        }

        //  BPSAVE starts its script by clearing every breakpoint. A load adds
        //  to the breakpoints there are, so the line is passed over, and not
        //  counted as a line that isn't a breakpoint. Neither is a break that
        //  this machine's CPU can't have.
        if (IsClearAll (line) || BrkHandlers::IsUnavailable (session, line))
        {
            continue;
        }

        order = { mode, CommandMode::AppleWin, CommandMode::WinDbg, CommandMode::GSSquared };

        for (CommandMode candidate : order)
        {
            if (setter.has_value() || !TryParse (session, line, candidate, command))
            {
                continue;
            }

            if (BreakpointHandlers::IsDefinition (command.verb))
            {
                setter = candidate;
            }
            else if (!change.has_value())
            {
                change     = command;
                changeMode = candidate;
            }
        }

        if (setter.has_value())
        {
            before = BreakpointHandlers::GetIds (session);
            reply  = run (line, *setter);
            after  = BreakpointHandlers::GetIds (session);

            //  An execution breakpoint's handler doesn't set a copy of one that
            //  is set; the other kinds' copies are removed once they are added.
            created.push_back (reply.error.label == "breakpoint already set" ? kDuplicate
                                                                              : RemoveCopy (session, BreakpointHandlers::GetFirstAdded (before, after)));
            continue;
        }

        if (change.has_value() && IsStopSetting (*change))
        {
            run (line, changeMode);
            continue;
        }

        if (!change.has_value() || !TryApply (line, *change, created, run))
        {
            ++skipped;
        }
    }

    return skipped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::RemoveCopy
//
//  The id of a breakpoint the script just added, or kDuplicate after it is
//  removed for having the same definition as another breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointImport::RemoveCopy (DebugSession & session, int added)
{
    BreakpointListData  list;
    std::string         definition;
    bool                isCopy = false;



    if (added < 0)
    {
        return added;
    }

    BreakpointHandlers::ListAll (session, list);

    for (const BreakpointInfo & info : list.breakpoints)
    {
        if (info.id == added)
        {
            definition = BreakpointHandlers::MakeDefinition (info);
        }
    }

    for (const BreakpointInfo & info : list.breakpoints)
    {
        isCopy = isCopy || (info.id != added && !definition.empty() && BreakpointHandlers::MakeDefinition (info) == definition);
    }

    if (!isCopy)
    {
        return added;
    }

    if (!session.GetBreakpoints().TryClear (added))
    {
        (void) session.GetWatchpoints().TryClear (added);
    }

    return kDuplicate;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::TryReadMode
//
//  `MODE name`, bare or behind a dialect's engine marker.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointImport::TryReadMode (const std::string & line, CommandMode & mode)
{
    std::istringstream  words (line);
    std::string         verb;
    std::string         name;
    std::string         extra;
    CommandMode         parsed = CommandMode::AppleWin;



    words >> verb >> name >> extra;

    if (!verb.empty() && (verb[0] == '/' || verb[0] == '!'))
    {
        verb.erase (0, 1);
    }

    std::ranges::transform (verb, verb.begin(), [] (char ch) { return (char) toupper ((unsigned char) ch); });

    if (verb != "MODE" || name.empty() || !extra.empty() || !CommandModeNames::TryParse (name, parsed))
    {
        return false;
    }

    mode = parsed;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::TryParse
//
//  The line's first command in one dialect, without running it. Casso's set
//  reads as AppleWin's, and the Monitor has no breakpoint commands.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointImport::TryParse (DebugSession & session, const std::string & line, CommandMode mode, DebugCommand & command)
{
    bool  isParsed = false;



    switch (mode)
    {
    case CommandMode::AppleWin:
    case CommandMode::Casso:
    {
        AppleWinParseResult  result = AppleWinParser::Parse (line, session);

        isParsed = result.status == ParseStatus::Ok;
        command  = result.command;
        break;
    }

    case CommandMode::WinDbg:
    {
        WinDbgParseResult  result = WinDbgParser::Parse (line, session);

        isParsed = result.status == ParseStatus::Ok;
        command  = result.command;
        break;
    }

    case CommandMode::GSSquared:
    {
        GSSquaredParseResult  result = GSSquaredParser::Parse (line, session);

        isParsed = result.status == ParseStatus::Ok && !result.commands.empty();

        if (isParsed)
        {
            command = result.commands.front();
        }

        break;
    }

    default:
        break;
    }

    return isParsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::TryApply
//
//  A disable or enable of the script's breakpoint n, sent to the breakpoint
//  that number became. A change of flags is read in AppleWin's BPCHANGE
//  form. Anything else, all-breakpoint forms among them, or a number the
//  script never reached, is not applied.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointImport::TryApply (const std::string & line, const DebugCommand & command, const std::vector<int> & created, const LineRunner & run)
{
    const char  * verb = nullptr;



    if (command.verb == DebugVerb::ChangeBreakpoint)
    {
        return TryApplyFlags (line, created, run);
    }

    if (command.verb == DebugVerb::DisableBreakpoint)
    {
        verb = "BPD";
    }
    else if (command.verb == DebugVerb::EnableBreakpoint)
    {
        verb = "BPE";
    }

    if (verb == nullptr || command.text == "*" || command.count >= created.size())
    {
        return false;
    }

    if (created[command.count] == kDuplicate)
    {
        return true;
    }

    if (created[command.count] < 0)
    {
        return false;
    }

    run (std::format ("{} {}", verb, created[command.count]), CommandMode::AppleWin);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport::TryApplyFlags
//
//  BPCHANGE n flags, with n the script's own number for a breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointImport::TryApplyFlags (const std::string & line, const std::vector<int> & created, const LineRunner & run)
{
    std::istringstream  words (line);
    std::string         name;
    std::string         number;
    std::string         flags;
    int                 index  = -1;



    words >> name >> number >> flags;

    if (flags.empty() || number.empty() || !std::ranges::all_of (number, [] (char ch) { return isdigit ((unsigned char) ch) != 0; }))
    {
        return false;
    }

    //  A number too large for an int is no breakpoint's.
    if (std::from_chars (number.data(), number.data() + number.size(), index).ec != std::errc())
    {
        return false;
    }

    if (index < 0 || index >= (int) created.size())
    {
        return false;
    }

    if (created[(size_t) index] == kDuplicate)
    {
        return true;
    }

    if (created[(size_t) index] < 0)
    {
        return false;
    }

    run (std::format ("BPCHANGE {} {}", created[(size_t) index], flags), CommandMode::AppleWin);
    return true;
}