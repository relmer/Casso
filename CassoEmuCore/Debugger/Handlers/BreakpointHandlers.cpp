#include "Pch.h"

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/Handlers/BreakpointGroupHandlers.h"
#include "Debugger/Handlers/BrkHandlers.h"

#include "Config/IFileSystem.h"
#include "Debugger/AppleWinParser.h"
#include "Debugger/CommandModeHelp.h"
#include "Debugger/ConditionContext.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DiskBreakSpecText.h"
#include "Debugger/DiskValueSymbols.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/RegisterChangeSpecText.h"
#include "Debugger/Handlers/BasicHandlers.h"
#include "Debugger/Handlers/PascalHandlers.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/VideoTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    BreakpointListData  list;



    switch (command.verb)
    {
    case DebugVerb::SetBreakpoint:               SetAddress                     (session, command, reply);                         return true;
    case DebugVerb::SetSourceBreakpoint:         SetSourceOrPascalLine          (session, command, reply);                         return true;
    case DebugVerb::SetConditionalBreakpoint:
    case DebugVerb::SetRegisterBreakpoint:       SetCondition                   (session, command, reply);                         return true;
    case DebugVerb::SetBreakpointAndWatchpoint:  SetBoth                        (session, command, reply);                         return true;
    case DebugVerb::SetMemoryWatchpoint:         SetWatchpoint                  (session, command, WatchAccess::ReadWrite, reply); return true;
    case DebugVerb::SetReadWatchpoint:           SetWatchpoint                  (session, command, WatchAccess::Read,      reply); return true;
    case DebugVerb::SetWriteWatchpoint:          SetWatchpoint                  (session, command, WatchAccess::Write,     reply); return true;
    case DebugVerb::SetValueBreakpoint:          SetValue                       (session, command, reply);                         return true;
    case DebugVerb::BreakOnBrk:                  BrkHandlers::SetBrk            (session, command, reply);                         return true;
    case DebugVerb::BreakOnOpcode:               BrkHandlers::SetOpcode         (session, command, reply);                         return true;
    case DebugVerb::BreakOnInterrupt:            BrkHandlers::SetInterrupt      (session, command, reply);                         return true;
    case DebugVerb::BreakOnUnwrittenRead:        BrkHandlers::SetUnwritten      (session, command, reply);                         return true;
    case DebugVerb::BreakOnUnstableOpcode:       BrkHandlers::SetUnstable       (session, command, reply);                         return true;
    case DebugVerb::SetDiskBreakpoint:           SetDisk                        (session, command, reply);                         return true;
    case DebugVerb::SetRegisterChangeBreakpoint: SetRegisterChange              (session, command, reply);                         return true;
    case DebugVerb::ClearBreakpoint:             Clear                          (session, command, reply);                         return true;
    case DebugVerb::DisableBreakpoint:           Enable                         (session, command, false, reply);                  return true;
    case DebugVerb::EnableBreakpoint:            Enable                         (session, command, true,  reply);                  return true;
    case DebugVerb::EditBreakpoint:              Edit                           (session, command, reply);                         return true;
    case DebugVerb::ChangeBreakpoint:            Change                         (session, command, reply);                         return true;
    case DebugVerb::SaveBreakpoints:             Save                           (session, command, reply);                         return true;
    case DebugVerb::SetBreakpointName:           SetName                        (session, command, reply);                         return true;
    case DebugVerb::SetBreakpointLog:            SetLog                         (session, command, reply);                         return true;
    case DebugVerb::ListBreakpointLogs:          ListLogs                       (session, command, reply);                         return true;
    case DebugVerb::GroupBreakpoints:            BreakpointGroupHandlers::Group (session, command, reply);                         return true;

    case DebugVerb::ListBreakpoints:
        ListAll (session, list);
        reply.data = list;
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::ListAll
//
//  Both tables, in id order, and the BPV and BPBEAM breaks.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::ListAll (DebugSession & session, BreakpointListData & list)
{
    std::optional<uint32_t>  beam = session.GetStops().GetBeamBreaks().GetBeamBreak();



    for (const Breakpoint & entry : session.GetBreakpoints().GetAll())
    {
        list.breakpoints.push_back (MakeInfo (entry));
    }

    for (const Watchpoint & entry : session.GetWatchpoints().GetAll())
    {
        list.breakpoints.push_back (MakeInfo (entry));
    }

    std::sort (list.breakpoints.begin(), list.breakpoints.end(),
               [] (const BreakpointInfo & a, const BreakpointInfo & b) { return a.id < b.id; });

    list.videoBreak = session.GetStops().GetBeamBreaks().GetVideoBreak();

    if (beam.has_value())
    {
        list.beamBreak = std::make_pair (*beam / VideoTiming::kCyclesPerScanline, *beam % VideoTiming::kCyclesPerScanline);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::MakeInfo (Breakpoint)
//
////////////////////////////////////////////////////////////////////////////////

BreakpointInfo BreakpointHandlers::MakeInfo (const Breakpoint & entry)
{
    BreakpointInfo  info;



    info.id             = entry.id;
    info.kind           = entry.kind;
    info.processor      = entry.processor;
    info.address        = entry.first;
    info.last           = entry.last;
    info.opcode         = entry.opcode;
    info.opcodePrefix   = entry.opcodePrefix;
    info.value          = entry.value;
    info.condition      = entry.condition.text;
    info.enabled        = entry.enabled;
    info.temporary      = entry.temporary;
    info.stops          = entry.stops;
    info.hits           = entry.hits;
    info.symbol         = entry.symbol;
    info.name           = entry.name;
    info.log            = entry.log;
    info.group          = entry.group;
    info.moreAddresses  = entry.moreAddresses;
    info.disk           = entry.disk;
    info.resolved       = entry.resolved;
    info.basicName      = entry.basicName;
    info.pascalSpec     = entry.pascalSpec;
    info.registerChange = entry.registerChange;
    info.space          = entry.space;
    info.level          = entry.level.value_or (ProjectLevel::Machine);
    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::MakeInfo (Watchpoint)
//
////////////////////////////////////////////////////////////////////////////////

BreakpointInfo BreakpointHandlers::MakeInfo (const Watchpoint & entry)
{
    BreakpointInfo  info;



    info.id        = entry.id;
    info.kind      = BreakpointKind::Memory;
    info.processor = entry.processor;
    info.address   = entry.first;
    info.last      = entry.last;
    info.access    = entry.access;
    info.mode      = entry.mode;
    info.condition = entry.condition.text;
    info.enabled   = entry.enabled;
    info.temporary = entry.temporary;
    info.stops     = entry.stops;
    info.hits      = entry.hits;
    info.name      = entry.name;
    info.log       = entry.log;
    info.group     = entry.group;
    info.space     = entry.space;
    info.level     = entry.level.value_or (ProjectLevel::Machine);
    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::MakeDefinition
//
//  A condition is written back as BPR with its register first, so `A=41`
//  becomes `BPR A =41`. An I/O entry has no command of its own and is
//  written as the memory watchpoint it behaves as. An IF expression follows
//  the entry's own arguments. A breakpoint at several addresses is written as
//  one BP with each address, by address rather than symbol. The Z80's is
//  written as Z80:BP 0100, and one with no prefix is the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::MakeDefinition (const BreakpointInfo & info)
{
    static constexpr const char * kAccessNames[] = { "BPMR", "BPMW", "BPM" };
    std::string                   prefix         = info.space.FormatPrefix (DebugAddress::kColon);
    std::string                   range          = (info.last > info.address)
                                                 ? prefix + AppleWinText::FormatAddress (info.address) + ":" + prefix + AppleWinText::FormatAddress (info.last)
                                                 : prefix + AppleWinText::FormatAddress (info.address);
    size_t                        op             = info.condition.find_first_of ("<>=!");
    std::string                   clause         = info.condition.empty() ? std::string() : " IF " + info.condition;
    std::string                   places         = range;
    std::string                   cpu            = DebugProcessorText::GetPrefix (info.processor);



    for (Word address : info.moreAddresses)
    {
        places += " " + AppleWinText::FormatAddress (address);
    }

    switch (info.kind)
    {
    case BreakpointKind::Address:        return cpu + "BP " + (info.symbol.empty() || !info.moreAddresses.empty() ? places : info.symbol) + clause;
    case BreakpointKind::Register:       return cpu + "BPR " + info.condition.substr (0, op) + " " + info.condition.substr (op == std::string::npos ? 0 : op);
    case BreakpointKind::Opcode:         return cpu + "BRKOP " + Z80Opcode { info.opcodePrefix, info.opcode }.Format() + clause;
    case BreakpointKind::Brk:            return "BRK ON" + clause;
    case BreakpointKind::Interrupt:      return "BRKINT ON" + clause;
    case BreakpointKind::MemoryValue:    return cpu + std::format ("BPMV {} {:02X}", range, info.value.value_or (0)) + clause;
    case BreakpointKind::Disk:           return "BPDISK " + DiskBreakSpecText::FormatArguments (info.disk.value_or (DiskBreakSpec {})) + clause;
    case BreakpointKind::BasicLine:      return std::format ("BPBASIC {}", info.address) + clause;
    case BreakpointKind::BasicVariable:  return "BPBASICVAR " + info.basicName + clause;
    case BreakpointKind::BasicError:     return "BRKBASIC ON" + clause;
    case BreakpointKind::PascalCode:
    case BreakpointKind::PascalLine:
    case BreakpointKind::PascalChange:
    case BreakpointKind::PascalError:    return "BP PASCAL " + info.pascalSpec.value_or (PascalBreakSpec()).Format() + clause;
    case BreakpointKind::RegisterChange: return "BPREG " + RegisterChangeSpecText::FormatArguments (info.registerChange.value_or (RegisterChangeSpec {})) + clause;
    default:                             return cpu + std::string (kAccessNames[(int) info.access]) + " " + range + (info.mode == WatchMode::Before ? " BEFORE" : "") + clause;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::FollowSymbols
//
//  A rebuilt program can put a routine somewhere else, in another bank as
//  well as at another address; a breakpoint set by its symbol moves with it,
//  and one whose symbol is gone is left where it is.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::FollowSymbols (DebugSession & session, std::vector<std::string> & lines)
{
    std::vector<Breakpoint>  entries = session.GetBreakpoints().GetAll();
    Word                     address = 0;
    bool                     isMoved = false;
    std::string              from;
    std::string              to;



    for (const Breakpoint & entry : entries)
    {
        DebugAddress  space = entry.space;



        if (entry.kind != BreakpointKind::Address || entry.symbol.empty())
        {
            continue;
        }

        if (!session.TryResolveSymbol (entry.processor, entry.symbol, address))
        {
            lines.push_back (std::format ("Breakpoint #{} is at ${:04X}: {} is no longer a symbol.", entry.id, entry.first, entry.symbol));
            continue;
        }

        (void) session.GetSymbols().TryGetSpace (entry.symbol, space);

        if (address == entry.first && space.IsSameSpace (entry.space))
        {
            continue;
        }

        from = std::format ("{}${:04X}", entry.space.FormatPrefix (DebugAddress::kColon), entry.first);
        to   = std::format ("{}${:04X}", space.FormatPrefix       (DebugAddress::kColon), address);

        session.GetBreakpoints().TryMove (entry.id, DebugAddress::MakeInSpace (space, address));
        lines.push_back (std::format ("Breakpoint #{} moved from {} to {}, the address of {}.", entry.id, from, to, entry.symbol));
        isMoved = true;
    }

    if (isMoved)
    {
        session.OnStopConditionsChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Describe
//
//  A few words for a removal's confirmation: what the entry stopped on, such
//  as "exec C000" or "write 0400:04FF".
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::Describe (const BreakpointInfo & info)
{
    static constexpr const char * kAccessWords[] = { "read", "write", "read/write" };
    std::string                   prefix         = info.space.FormatPrefix (DebugAddress::kColon);
    std::string                   cpu            = DebugProcessorText::GetPrefix (info.processor);
    std::string                   range          = (info.last > info.address)
                                                 ? std::format ("{}{}{:04X}:{}{:04X}", cpu, prefix, info.address, prefix, info.last)
                                                 : std::format ("{}{}{:04X}", cpu, prefix, info.address);



    switch (info.kind)
    {
    case BreakpointKind::Address:        return "exec " + range;
    case BreakpointKind::Register:       return "when " + info.condition;
    case BreakpointKind::Opcode:         return "opcode " + Z80Opcode { info.opcodePrefix, info.opcode }.Format() + (cpu.empty() ? "" : " on the Z80");
    case BreakpointKind::Brk:            return "BRK";
    case BreakpointKind::Interrupt:      return "interrupt";
    case BreakpointKind::MemoryValue:    return std::format ("write {}={:02X}", range, info.value.value_or (0));
    case BreakpointKind::Disk:           return "disk " + DiskBreakSpecText::GetDescription (info.disk.value_or (DiskBreakSpec {}));
    case BreakpointKind::BasicLine:      return std::format ("BASIC line {}", info.address);
    case BreakpointKind::BasicVariable:  return "BASIC variable " + info.basicName;
    case BreakpointKind::BasicError:     return "BASIC error";
    case BreakpointKind::PascalCode:
    case BreakpointKind::PascalLine:
    case BreakpointKind::PascalChange:
    case BreakpointKind::PascalError:    return PascalReplyText::DescribeTarget (info);
    case BreakpointKind::RegisterChange: return RegisterChangeSpecText::GetDescription (info.registerChange.value_or (RegisterChangeSpec {}));
    default:                             return std::string (kAccessWords[(int) info.access]) + " " + range;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetAddress
//
//  An execution breakpoint over the same addresses with the same condition
//  as one already set is an error, which has the first one's number.
//
//////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetAddress (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Word               last         = command.hasA2 ? command.a2 : command.a1;
    int                id           = 0;
    Breakpoint         entry;
    std::vector<Word>  places       = command.moreAddresses;
    std::vector<Word>  moreOfPlaces;
    DebugProcessor     processor    = session.GetProcessor();



    if (!TryValidateCondition (session, command.expression, false, false, reply))
    {
        return;
    }

    places.push_back (command.a1);
    std::ranges::sort (places);
    places.erase (std::unique (places.begin(), places.end()), places.end());
    moreOfPlaces.assign (places.begin() + 1, places.end());

    for (const Breakpoint & existing : command.isDuplicateAllowed ? std::vector<Breakpoint>() : session.GetBreakpoints().GetAll())
    {
        //  Two levels of the debug project may have the same breakpoint.
        if (session.GetLevels().GetRestoring().has_value() && existing.level != session.GetLevels().GetRestoring())
        {
            continue;
        }

        if (existing.kind == BreakpointKind::Address && existing.processor == processor && existing.first == places.front() && existing.last == (moreOfPlaces.empty() ? last : places.front()) &&
            existing.condition.text == command.expression.text && existing.moreAddresses == moreOfPlaces &&
            existing.space.IsSameSpace (session.MakeCommandAddress (places.front())))
        {
            reply.SetError (CommandStatus::Error, "breakpoint already set",
                            std::format ("Breakpoint #{} is already set at {}${:04X}.", existing.id, DebugProcessorText::GetPrefix (processor), command.a1));
            return;
        }
    }

    if (command.moreAddresses.empty())
    {
        id = session.GetBreakpoints().AddAddress (session.MakeCommandAddress (command.a1), last, command.expression, processor);
        session.GetBreakpoints().TrySetSymbol (id, command.symbol);
    }
    else
    {
        id = session.GetBreakpoints().AddAddresses (places, command.expression, processor);
    }

    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetSourceLine
//
//  BP file:line. The file is the debug file's record of that name, or of that
//  name without its folders. A line that produced no code moves to the next
//  one that did, and the reply says so. A line that produced code in more
//  than one place, a macro body line or a loop's condition, gets one
//  breakpoint with each address, listed in ascending order on one line. An
//  address that a breakpoint with the same condition already stops at is
//  left out and the reply lists it; a line with every address already set is
//  an error, as a single address is.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetSourceLine (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int                                   line      = (int) command.count;
    int                                   target    = 0;
    int                                   id        = 0;
    std::vector<std::pair<Word, Word>>    ranges;
    std::vector<Word>                     addresses;
    std::vector<Word>                     fresh;
    std::string                           places;
    std::string                           covered;
    int                                   coverId   = -1;
    int                                   firstId   = -1;
    MessageData                           message;



    if (!TryValidateCondition (session, command.expression, false, false, reply) || !TryResolveSourceLine (session, command, target, ranges, reply))
    {
        return;
    }

    for (const std::pair<Word, Word> & range : ranges)
    {
        addresses.push_back (range.first);
    }

    std::ranges::sort (addresses);
    addresses.erase (std::unique (addresses.begin(), addresses.end()), addresses.end());

    if (!command.isDuplicateAllowed)
    {
        for (const Word address : addresses)
        {
            coverId = GetCoveringId (session, address, command.expression);

            if (coverId < 0)
            {
                fresh.push_back (address);
                continue;
            }

            covered += std::format ("{}${:04X} is already set by breakpoint #{}", covered.empty() ? "" : ", ", address, coverId);
            firstId  = (firstId < 0) ? coverId : firstId;
        }

        if (fresh.empty())
        {
            for (const Word address : addresses)
            {
                places += std::format ("${:04X}, ", address);
            }

            reply.SetError (CommandStatus::Error, "breakpoint already set",
                            std::format ("Skipped duplicate breakpoint: #{} at {}{} line {}{}.", firstId, places, command.text, target,
                                         command.expression.IsEmpty() ? std::string() : " if " + command.expression.text));
            return;
        }

        addresses = fresh;
    }

    id = session.GetBreakpoints().AddAddresses (addresses, command.expression);

    for (const Word address : addresses)
    {
        places += std::format ("${:04X}, ", address);
    }

    message.lines.push_back (std::format ("Breakpoint #{} at {}{} line {}{}.", id, places, command.text, target,
                                          command.expression.IsEmpty() ? std::string() : " if " + command.expression.text));

    if (target != line)
    {
        message.lines.push_back (GetNoCodeNotice (line, target));
    }

    if (!covered.empty())
    {
        message.lines.push_back (covered + ".");
    }

    session.OnStopConditionsChanged();
    reply.data = message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetCoveringId
//
//  The id of an execution breakpoint with this condition that already stops at
//  the address, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointHandlers::GetCoveringId (DebugSession & session, Word address, const Expression & condition)
{
    for (const Breakpoint & existing : session.GetBreakpoints().GetAll())
    {
        if (existing.kind == BreakpointKind::Address && existing.processor == DebugProcessor::M6502 && existing.condition.text == condition.text && existing.IsExecutionAt (address))
        {
            return existing.id;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetSourceOrPascalLine
//
//  A line of a Pascal listing is a Pascal breakpoint, since a segment's code
//  moves in memory.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetSourceOrPascalLine (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    DebugCommand  taken = command;



    PascalHandlers::TakeSourceLine (session, taken);

    if (taken.verb == DebugVerb::SetPascalBreakpoint)
    {
        PascalHandlers::SetBreakpoint (session, taken, reply);
    }
    else
    {
        SetSourceLine (session, command, reply);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::TryResolveSourceLine
//
//  A source line definition's file and line as the line with code from that
//  one on, and the ranges of addresses that line produced; false with the
//  reason in the reply.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::TryResolveSourceLine (DebugSession & session, const DebugCommand & command, int & target, std::vector<std::pair<Word, Word>> & ranges, Reply & reply)
{
    std::optional<int>  fileId;
    std::optional<int>  found;
    std::optional<int>  lineCount;



    if (!session.GetFiles().HasDebugFile())
    {
        reply.SetError (CommandStatus::Error, "no debug file", "There is no debug file to set a source breakpoint by. Load one with SYM LOAD.");
        return false;
    }

    fileId = FindSourceFile (session.GetFiles().GetDebugFile().files, command.text);

    if (!fileId.has_value())
    {
        reply.SetError (CommandStatus::Error, "no such file", GetUnknownSourceFileError (command.text, session.GetFiles().GetDebugFilePath()));
        return false;
    }

    lineCount = session.GetFiles().TryGetSourceLineCount (*fileId);

    if (lineCount.has_value() && command.count > (uint32_t) *lineCount)
    {
        reply.SetError (CommandStatus::Error, "invalid line", GetInvalidLineError (command.count, command.text));
        return false;
    }

    if (command.count <= (uint32_t) INT_MAX)
    {
        found = session.GetFiles().GetLineTable().GetNextLineWithCode (*fileId, (int) command.count);
    }

    if (!found.has_value())
    {
        reply.SetError (CommandStatus::Error, "no code", GetPastLastCodeError (command.count, command.text));
        return false;
    }

    target = *found;
    ranges = session.GetFiles().GetLineTable().GetStatementRanges (*fileId, target);

    return !ranges.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetUnknownSourceFileError
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::GetUnknownSourceFileError (const std::string & file, const std::wstring & debugFilePath)
{
    return std::format ("{} has no debug info in {}.", file, TextEncoding::WideToUtf8 (fs::path (debugFilePath).filename().wstring()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetInvalidLineError
//
//  A line beyond the last line of the source file, when the file could be read.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::GetInvalidLineError (uint32_t line, const std::string & file)
{
    return std::format ("Line {} is not a valid line in {}.", line, file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetPastLastCodeError
//
//  A line in the file, or in a file that could not be read, with no code at or
//  after it.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::GetPastLastCodeError (uint32_t line, const std::string & file)
{
    return std::format ("Line {} is past the last generated code in {}.", line, file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetNoCodeNotice
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::GetNoCodeNotice (int line, int target)
{
    return std::format ("Line {} has no code, so the breakpoint was set on line {}.", line, target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::FindSourceFile
//
//  The whole recorded name first, then the name alone; case does not matter.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> BreakpointHandlers::FindSourceFile (const std::vector<DebugSourceFile> & files, const std::string & name)
{
    auto  isSame   = [] (const std::string & a, const std::string & b) { return _stricmp (a.c_str(), b.c_str()) == 0; };
    auto  baseName = [] (const std::string & path)
                     {
                         size_t  slash = path.find_last_of ("/\\");

                         return (slash == std::string::npos) ? path : path.substr (slash + 1);
                     };



    for (const DebugSourceFile & each : files)
    {
        if (isSame (each.name, name))
        {
            return each.id;
        }
    }

    for (const DebugSourceFile & each : files)
    {
        if (isSame (baseName (each.name), baseName (name)))
        {
            return each.id;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetCondition
//
//  BPR and BP with a leading operator: the whole condition is the
//  expression, checked as it is set as an IF clause is.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetCondition (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int         id = 0;
    Breakpoint  entry;



    if (!TryValidateCondition (session, command.expression, false, false, reply))
    {
        return;
    }

    id = session.GetBreakpoints().AddCondition (command.expression, session.GetProcessor());
    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetWatchpoint
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetWatchpoint (DebugSession & session, const DebugCommand & command, WatchAccess access, Reply & reply)
{
    Word        last = command.hasA2 ? command.a2 : command.a1;
    WatchMode   mode = GetMode (command);
    int         id   = 0;
    Watchpoint  entry;



    if (!TryValidateCondition (session, command.expression, true, mode == WatchMode::After, reply))
    {
        return;
    }

    id = session.GetWatchpoints().Add (access, session.MakeCommandAddress (command.a1), last, mode, command.expression, session.GetProcessor());
    session.OnStopConditionsChanged();
    session.GetWatchpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetValue
//
//  BPMV addr[,len|:last] value: a value breakpoint, which stops after a write
//  sets a byte of the range to value, reported as a watchpoint hit is.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetValue (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int         id    = 0;
    Byte        value = command.values.empty() ? (Byte) 0 : command.values[0];
    Breakpoint  entry;



    if (!TryValidateCondition (session, command.expression, true, true, reply))
    {
        return;
    }

    id = session.GetBreakpoints().AddMemoryValue (session.MakeCommandAddress (command.a1), command.hasA2 ? command.a2 : command.a1, value, command.expression, session.GetProcessor());
    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::TryValidateCondition
//
//  An IF expression is evaluated once as it is set, so an unknown symbol or
//  a read of an I/O address is reported now and creates nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::TryValidateCondition (
    DebugSession      & session,
    const Expression  & condition,
    bool                hasAccess,
    bool                hasValue,
    Reply             & reply)
{
    std::string  error;
    HRESULT      hr    = S_OK;



    if (condition.IsEmpty())
    {
        return true;
    }

    hr = ConditionContext::Validate (condition, session, hasAccess, hasValue, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "invalid condition", error);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetBoth
//
//  BPA: a breakpoint on the program counter and a watchpoint on the same
//  range, listed together.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetBoth (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Word                last     = command.hasA2 ? command.a2 : command.a1;
    int                 first    = session.GetBreakpoints().AddAddress (session.MakeCommandAddress (command.a1), last, {}, session.GetProcessor());
    int                 second   = session.GetWatchpoints().Add (WatchAccess::ReadWrite, session.MakeCommandAddress (command.a1), last, WatchMode::After, {}, session.GetProcessor());
    BreakpointListData  list;
    Breakpoint          breakpoint;
    Watchpoint          watchpoint;



    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (first,  breakpoint);
    session.GetWatchpoints().TryFind (second, watchpoint);
    list.breakpoints = { MakeInfo (breakpoint), MakeInfo (watchpoint) };
    reply.data = list;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetDisk
//
//  BPDISK on a machine with a Disk II controller, in the slot given if there
//  is one, with the user's IF alone as the condition.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetDisk (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int         id      = 0;
    bool        hasDisk = !session.GetTarget().GetMachineInfo().disks.empty();
    Breakpoint  entry;



    if (!hasDisk)
    {
        reply.SetError (CommandStatus::Error, "no Disk II controller", DiskBreakSpecText::GetNoControllerText (std::nullopt));
        return;
    }

    if (!CheckDiskSlot (session, command.disk, reply))
    {
        return;
    }

    if (!TryValidateCondition (session, command.expression, false, false, reply))
    {
        return;
    }

    id = session.GetBreakpoints().AddDisk (command.disk.value_or (DiskBreakSpec {}), command.expression);
    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetRegisterChange
//
//  BPREG on a machine with the environment, bank and zero page registers,
//  with the user's IF alone as the condition. An Apple /// in Apple II
//  emulation doesn't list its registers, and a breakpoint set there stops
//  once the machine is out of it.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetRegisterChange (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int                                 id           = 0;
    std::vector<DebugMachineRegister>   registers;
    bool                                hasRegisters = false;
    Breakpoint                          entry;



    session.GetTarget().GetMachineRegisters (registers);
    hasRegisters = !registers.empty() || session.GetTarget().IsApple2Emulation();

    if (!hasRegisters)
    {
        reply.SetError (CommandStatus::Error, "no such register", "This machine has no bank, environment, or zero page register.");
        return;
    }

    if (!TryValidateCondition (session, command.expression, false, false, reply))
    {
        return;
    }

    id = session.GetBreakpoints().AddRegisterChange (command.registerChange.value_or (RegisterChangeSpec {}), command.expression);
    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::CheckDiskSlot
//
//  A slot in a disk breakpoint must have a Disk II card. Without one the
//  reply is the error.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::CheckDiskSlot (DebugSession & session, const std::optional<DiskBreakSpec> & spec, Reply & reply)
{
    std::optional<int>  slot    = spec.has_value() ? spec->slot : std::nullopt;
    std::vector<int>    slots   = slot.has_value() ? DiskValueSymbols::GetCardSlots (session.GetTarget()) : std::vector<int>();
    bool                isFound = !slot.has_value() || std::ranges::contains (slots, *slot);



    if (!isFound)
    {
        reply.SetError (CommandStatus::Error, "no Disk II controller", DiskBreakSpecText::GetNoControllerText (slot));
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Clear
//
//  BPC # or BPC *.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Clear (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int             id      = (int) command.count;
    bool            isFound = false;
    BreakpointInfo  info;



    if (command.text == "*")
    {
        session.ClearAllBreakpoints();
        reply.data = MessageData { { "All breakpoints cleared." } };
        return;
    }

    isFound = TryFindInfo (session, id, info);

    if (isFound)
    {
        isFound = session.GetBreakpoints().TryClear (id) || session.GetWatchpoints().TryClear (id);
    }

    session.OnStopConditionsChanged();

    if (!isFound)
    {
        SetNoSuch (session, reply, id);
        return;
    }

    reply.data = MessageData { { std::format ("Removed breakpoint {} ({})", id, Describe (info)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Enable
//
//  BPD and BPE, with an id or *. The reply shows the entry, or the list.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Enable (DebugSession & session, const DebugCommand & command, bool enabled, Reply & reply)
{
    int                 id = (int) command.count;
    BreakpointListData  list;



    if (command.text == "*")
    {
        for (const Breakpoint & entry : session.GetBreakpoints().GetAll())
        {
            session.GetBreakpoints().TrySetEnabled (entry.id, enabled);
        }

        for (const Watchpoint & entry : session.GetWatchpoints().GetAll())
        {
            session.GetWatchpoints().TrySetEnabled (entry.id, enabled);
        }

        session.OnStopConditionsChanged();
        ListAll (session, list);
        reply.data = list;
        return;
    }

    if (!session.GetBreakpoints().TrySetEnabled (id, enabled) && !session.GetWatchpoints().TrySetEnabled (id, enabled))
    {
        SetNoSuch (session, reply, id);
        return;
    }

    session.OnStopConditionsChanged();
    reply.data = MessageData { { std::format ("Breakpoint #{} {}.", id, enabled ? "enabled" : "disabled") } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Edit
//
//  BPEDIT # definition: the definition is parsed as its own line and must be
//  one of the setting commands. It is for the breakpoint's processor unless it
//  has a prefix. An edit from the debugger window has the definition as a
//  command for the line's processor, and nothing is parsed. A source line's definition
//  is every address its line's statements start at, in the one breakpoint. A
//  line with no code moves to the next one with code, and the reply has a
//  notice saying so. The old entry is removed and the new one takes its id,
//  enabled state and flags, with its hit count at zero.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Edit (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    BreakpointInfo                 old;
    std::optional<DebugProcessor>  outer;



    if ((command.definition == nullptr && command.text == "*") || !TryFindInfo (session, (int) command.count, old))
    {
        SetNoSuch (session, reply, (int) command.count);
        return;
    }

    outer = session.SetLineProcessor ((command.space.empty() && command.definition == nullptr) ? old.processor : session.GetProcessor());
    ReplaceDefinition (session, command, old, reply);
    session.SetLineProcessor (outer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::ReplaceDefinition
//
//  The definition is read with the addresses and registers of the session's
//  current processor, which is then the breakpoint's.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::ReplaceDefinition (DebugSession & session, const DebugCommand & command, const BreakpointInfo & old, Reply & reply)
{
    int                  id           = (int) command.count;
    AppleWinParseResult  parsed;
    Breakpoint           breakpoint;
    Watchpoint           watchpoint;
    bool                 isWatchpoint = false;
    bool                 isValueKind  = false;
    bool                 isValid      = false;
    bool                 isSourceLine = false;
    std::vector<Word>    moreAddresses;
    std::string          notice;
    std::string          entryError;



    if (command.definition != nullptr)
    {
        parsed.command = *command.definition;
    }
    else
    {
        parsed = AppleWinParser::Parse (command.text, session);

        if (parsed.status != ParseStatus::Ok)
        {
            reply.SetError (CommandStatus::Error, "invalid arguments", parsed.error.empty() ? "BPEDIT # takes the breakpoint's new definition." : parsed.error);
            return;
        }
    }

    PascalHandlers::TakeSourceLine (session, parsed.command);

    isSourceLine = parsed.command.verb == DebugVerb::SetSourceBreakpoint;

    if (isSourceLine)
    {
        int                                 target = 0;
        std::vector<std::pair<Word, Word>>  ranges;

        if (!TryResolveSourceLine (session, parsed.command, target, ranges, reply))
        {
            return;
        }

        parsed.command.verb  = DebugVerb::SetBreakpoint;
        parsed.command.a1    = ranges.front().first;
        parsed.command.a2    = ranges.front().first;
        parsed.command.hasA2 = false;

        for (size_t i = 1; i < ranges.size(); i++)
        {
            moreAddresses.push_back (ranges[i].first);
        }

        std::ranges::sort (moreAddresses);

        if (target != (int) parsed.command.count)
        {
            notice = GetNoCodeNotice ((int) parsed.command.count, target);
        }
    }

    breakpoint.processor = session.GetProcessor();

    if (!TryMakeEntry (session, parsed.command, id, old, breakpoint, watchpoint, isWatchpoint, entryError))
    {
        if (!entryError.empty())
        {
            reply.SetError (CommandStatus::Error, "invalid arguments", entryError);
            return;
        }

        if (command.definition != nullptr)
        {
            reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("Breakpoint #{} can't be changed to this type.", id));
            return;
        }

        reply.SetError (CommandStatus::Error, "invalid arguments",
                        "BPEDIT # takes one definition as BP, BPX, BPR, BPM, BPMR, BPMW, BPMV, BPDISK, BPBASIC, BPBASICVAR, BPREG, or BRKOP would take it, "
                        "or BRK ON, BRKINT ON, or BRKBASIC ON.");
        return;
    }

    watchpoint.processor = session.GetProcessor();
    breakpoint.processor = (HasProcessor (breakpoint.kind) && !isSourceLine) ? session.GetProcessor() : DebugProcessor::M6502;

    if (!CheckDiskSlot (session, breakpoint.disk, reply))
    {
        return;
    }

    isValueKind = breakpoint.kind == BreakpointKind::MemoryValue;
    isValid     = isWatchpoint          ? TryValidateCondition (session, watchpoint.condition, true, watchpoint.mode == WatchMode::After, reply)
                : breakpoint.IsPascal() ? PascalHandlers::TryValidateCondition (session, breakpoint.condition, reply)
                                        : TryValidateCondition (session, breakpoint.condition, isValueKind, isValueKind, reply);

    if (!isValid)
    {
        return;
    }

    session.GetBreakpoints().TryClear (id);
    session.GetWatchpoints().TryClear (id);

    if (isWatchpoint)
    {
        session.GetWatchpoints().TryAdopt (watchpoint);
        reply.data = BreakpointSetData { MakeInfo (watchpoint) };
    }
    else
    {
        breakpoint.moreAddresses = moreAddresses;
        session.GetBreakpoints().TryAdopt (breakpoint);
        reply.data = BreakpointSetData { MakeInfo (breakpoint) };
    }

    if (!notice.empty())
    {
        reply.text.push_back (notice);
        reply.hasNotice = true;
    }

    session.OnStopConditionsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::TryMakeEntry
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::TryMakeEntry (
    DebugSession          & session,
    const DebugCommand    & definition,
    int                     id,
    const BreakpointInfo  & old,
    Breakpoint            & breakpoint,
    Watchpoint            & watchpoint,
    bool                  & isWatchpoint,
    std::string           & outError)
{
    Word            last    = definition.hasA2 ? definition.a2 : definition.a1;
    bool            isValid = false;
    BasicReference  reference;



    breakpoint.id        = id;
    breakpoint.enabled   = old.enabled;
    breakpoint.temporary = old.temporary;
    breakpoint.stops     = old.stops;
    breakpoint.name      = old.name;
    breakpoint.log       = old.log;
    breakpoint.group     = old.group;
    breakpoint.level     = old.level;
    watchpoint.id        = id;
    watchpoint.enabled   = old.enabled;
    watchpoint.temporary = old.temporary;
    watchpoint.stops     = old.stops;
    watchpoint.name      = old.name;
    watchpoint.log       = old.log;
    watchpoint.group     = old.group;
    watchpoint.level     = old.level;
    watchpoint.first     = definition.a1;
    watchpoint.last      = last;
    watchpoint.mode      = GetMode (definition);
    watchpoint.condition = definition.expression;
    breakpoint.condition = definition.expression;
    isWatchpoint         = false;

    switch (definition.verb)
    {
    case DebugVerb::SetBreakpoint:
        breakpoint.kind      = BreakpointKind::Address;
        breakpoint.first     = definition.a1;
        breakpoint.last      = last;
        breakpoint.condition = definition.expression;
        breakpoint.symbol    = definition.symbol;
        return true;

    case DebugVerb::SetValueBreakpoint:
        breakpoint.kind      = BreakpointKind::MemoryValue;
        breakpoint.first     = definition.a1;
        breakpoint.last      = last;
        breakpoint.value     = definition.values.empty() ? (Byte) 0 : definition.values[0];
        breakpoint.condition = definition.expression;
        return true;

    case DebugVerb::SetConditionalBreakpoint:
    case DebugVerb::SetRegisterBreakpoint:
        breakpoint.kind      = BreakpointKind::Register;
        breakpoint.condition = definition.expression;
        return true;

    case DebugVerb::BreakOnOpcode:
        breakpoint.kind = BreakpointKind::Opcode;
        return BrkHandlers::TryGetOpcode (definition, breakpoint);

    case DebugVerb::BreakOnBrk:
        breakpoint.kind   = BreakpointKind::Brk;
        breakpoint.opcode = BrkHandlers::kBrkOpcode;
        return BrkHandlers::IsBrkOn (definition.text);

    case DebugVerb::BreakOnInterrupt:
        breakpoint.kind = BreakpointKind::Interrupt;
        return definition.text == "ON";

    case DebugVerb::SetDiskBreakpoint:
        breakpoint.kind      = BreakpointKind::Disk;
        breakpoint.disk      = definition.disk;
        breakpoint.condition = definition.expression;
        return definition.disk.has_value();

    case DebugVerb::SetBasicLineBreakpoint:
        breakpoint.kind = BreakpointKind::BasicLine;
        isValid         = BasicHandlers::TryParseLine (definition.text, breakpoint.first);
        breakpoint.last = breakpoint.first;
        return isValid;

    case DebugVerb::SetBasicVariableBreakpoint:
        breakpoint.kind      = BreakpointKind::BasicVariable;
        breakpoint.basicName = definition.text;
        return BasicProgramFactory::TryParseReference (definition.text, reference);

    case DebugVerb::BreakOnBasicError:
        breakpoint.kind = BreakpointKind::BasicError;
        return definition.text == "ON";

    case DebugVerb::SetPascalBreakpoint:
        return PascalHandlers::TryMakeBreakpoint (session, definition, breakpoint, outError);

    case DebugVerb::SetRegisterChangeBreakpoint:
        breakpoint.kind           = BreakpointKind::RegisterChange;
        breakpoint.registerChange = definition.registerChange;
        breakpoint.condition      = definition.expression;
        return definition.registerChange.has_value();

    case DebugVerb::SetMemoryWatchpoint: watchpoint.access = WatchAccess::ReadWrite; isWatchpoint = true; return true;
    case DebugVerb::SetReadWatchpoint:   watchpoint.access = WatchAccess::Read;      isWatchpoint = true; return true;
    case DebugVerb::SetWriteWatchpoint:  watchpoint.access = WatchAccess::Write;     isWatchpoint = true; return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetName
//
//  BPNAME # "text", for a breakpoint or a watchpoint; no text returns it to
//  the default name.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetName (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int  id = (int) command.count;



    if (!session.GetBreakpoints().TrySetName (id, command.text) && !session.GetWatchpoints().TrySetName (id, command.text))
    {
        SetNoSuch (session, reply, id);
        return;
    }

    reply.data = MessageData { { command.text.empty() ? std::format ("Breakpoint #{}: name cleared.", id)
                                                       : std::format ("Breakpoint #{}: name set to \"{}\".", id, command.text) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetLog
//
//  BPLOG # "text": each hit writes the text to the console, with each
//  {expression} evaluated. GO before the text makes a hit run on rather than
//  stop; CLEAR takes the message off and makes hits stop again.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetLog (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int          id      = (int) command.count;
    std::string  text    = command.text;
    std::string  upper   = text;
    bool         isGo    = false;
    bool         isClear = false;
    bool         isFound = false;



    std::ranges::transform (upper, upper.begin(), [] (char ch) { return (char) toupper ((unsigned char) ch); });

    isClear = upper == "CLEAR" || text.empty();
    isGo    = upper.starts_with ("GO ");

    if (isGo)
    {
        text = text.substr (3);

        if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        {
            text = text.substr (1, text.size() - 2);
        }
    }

    if (isClear)
    {
        text.clear();
    }

    //  The message sets whether a hit stops and nothing else: an entry is
    //  as temporary as it was, and CLEAR with no message to take off changes
    //  nothing.
    for (const Breakpoint & entry : session.GetBreakpoints().GetAll())
    {
        if (entry.id == id)
        {
            isFound = true;
            session.GetBreakpoints().TrySetFlags (id, entry.temporary, (isClear && entry.log.empty()) ? entry.stops : !isGo);
            session.GetBreakpoints().TrySetLog (id, text);
            break;
        }
    }

    for (const Watchpoint & entry : session.GetWatchpoints().GetAll())
    {
        if (!isFound && entry.id == id)
        {
            isFound = true;
            session.GetWatchpoints().TrySetFlags (id, entry.temporary, (isClear && entry.log.empty()) ? entry.stops : !isGo);
            session.GetWatchpoints().TrySetLog (id, text);
            break;
        }
    }

    if (!isFound)
    {
        SetNoSuch (session, reply, id);
        return;
    }

    session.OnStopConditionsChanged();

    reply.data = MessageData { { isClear ? std::format ("Breakpoint #{}: log cleared.", id)
                                         : std::format ("Breakpoint #{}: logs \"{}\" and {}.", id, text, isGo ? "runs on" : "stops") } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::ListLogs
//
//  BPLOGS [n]: the last n messages logging breakpoints wrote, oldest first,
//  for a client that doesn't receive them as they are written.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::ListLogs (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    static constexpr size_t   kDefaultCount = 20;
    std::string               text          = command.text;
    size_t                    count         = kDefaultCount;
    std::vector<std::string>  logs;



    text.erase (0, std::min (text.size(), text.find_first_not_of (" \t")));
    text.erase (text.find_last_not_of (" \t") + 1);

    if (!text.empty() &&
        (std::from_chars (text.data(), text.data() + text.size(), count).ec != std::errc() || count == 0 || count > DebugSession::kRecentHitLogs ||
         text.find_first_not_of ("0123456789") != std::string::npos))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("BPLOGS takes a count from 1 to {}.", DebugSession::kRecentHitLogs));
        return;
    }

    logs       = session.GetRecentHitLogs (count);
    reply.data = BreakpointMessagesData { logs };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Change
//
//  BPCHANGE # flags: E or e for enabled, T or t for temporary, S or s for
//  whether a hit stops the machine.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Change (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    int             id = (int) command.count;
    BreakpointInfo  info;



    if (command.text == "*" || !TryFindInfo (session, id, info))
    {
        SetNoSuch (session, reply, id);
        return;
    }

    for (char flag : command.text)
    {
        switch (flag)
        {
        case 'E': info.enabled   = true;  break;
        case 'e': info.enabled   = false; break;
        case 'T': info.temporary = true;  break;
        case 't': info.temporary = false; break;
        case 'S': info.stops     = true;  break;
        case 's': info.stops     = false; break;
        default:
            reply.SetError (CommandStatus::Error, "invalid arguments", "BPCHANGE # takes flags: E or e, T or t, S or s.");
            return;
        }
    }

    if (!session.GetBreakpoints().TrySetEnabled (id, info.enabled))
    {
        session.GetWatchpoints().TrySetEnabled (id, info.enabled);
        session.GetWatchpoints().TrySetFlags   (id, info.temporary, info.stops);
    }
    else
    {
        session.GetBreakpoints().TrySetFlags (id, info.temporary, info.stops);
    }

    session.OnStopConditionsChanged();
    TryFindInfo (session, id, info);
    reply.data = BreakpointSetData { info };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Save
//
//  BPSAVE file: a script that clears the table and recreates every entry in
//  id order, then disables and flags entries by their new sequential ids.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Save (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem       * files = session.GetHostFiles().GetFileSystem();
    BreakpointListData  list;
    HRESULT             hr    = S_OK;



    if (command.text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "BPSAVE takes a file name.");
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), MakeScript (session));

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text)));
        return;
    }

    ListAll (session, list);
    reply.data = MessageData { { std::format ("Saved {} breakpoint{}{}.", list.breakpoints.size(), list.breakpoints.size() == 1 ? "" : "s", session.GetHostFiles().GetPathEcho (command.text, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::MakeScript
//
//  A clear line, one definition per entry in id order, then name, message,
//  group, disable and flag lines by the sequential ids the replay produces,
//  and BRKUNINIT and BRKUNSTABLE when they are on.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHandlers::MakeScript (DebugSession & session)
{
    BreakpointListData  list;
    std::string         script = "BPC *\n";
    std::string         flags;



    ListAll (session, list);

    for (const BreakpointInfo & info : list.breakpoints)
    {
        script += MakeDefinition (info) + "\n";
    }

    for (size_t i = 0; i < list.breakpoints.size(); ++i)
    {
        flags  = list.breakpoints[i].temporary ? "T" : "";
        flags += list.breakpoints[i].stops     ? ""  : "s";

        if (!list.breakpoints[i].name.empty())
        {
            script += std::format ("BPNAME {} \"{}\"\n", i, list.breakpoints[i].name);
        }

        if (!list.breakpoints[i].log.empty())
        {
            script += std::format ("BPLOG {} {}\"{}\"\n", i, list.breakpoints[i].stops ? "" : "GO ", list.breakpoints[i].log);
        }

        if (!list.breakpoints[i].group.empty())
        {
            script += std::format ("BPGROUP {} {}\n", list.breakpoints[i].group, i);
        }

        if (!list.breakpoints[i].enabled)
        {
            script += std::format ("BPD {}\n", i);
        }

        if (!flags.empty())
        {
            script += std::format ("BPCHANGE {} {}\n", i, flags);
        }
    }

    if (session.GetStops().HasUnwrittenBreak())
    {
        script += "BRKUNINIT ON\n";
    }

    if (session.GetStops().HasUnstableBreak())
    {
        script += "BRKUNSTABLE ON\n";
    }

    return script;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::TrySave
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::TrySave (DebugSession & session, int id, SavedEntry & saved)
{
    saved = {};

    if (session.GetBreakpoints().TryFind (id, saved.breakpoint))
    {
        return true;
    }

    saved.isWatchpoint = session.GetWatchpoints().TryFind (id, saved.watchpoint);
    return saved.isWatchpoint;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Add
//
//  Adds a saved entry back to its table under a new id, with its kind,
//  range, condition, enabled state and When hit setting as they were.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointHandlers::Add (DebugSession & session, const SavedEntry & saved)
{
    int  id = saved.isWatchpoint ? session.GetWatchpoints().AddCopy (saved.watchpoint)
                                 : session.GetBreakpoints().AddCopy (saved.breakpoint);



    session.OnStopConditionsChanged();
    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Replace
//
//  Puts a saved entry in place of breakpoint `id`, under that same id, with
//  the hit count it was saved with.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Replace (DebugSession & session, int id, const SavedEntry & saved)
{
    Breakpoint  breakpoint = saved.breakpoint;
    Watchpoint  watchpoint = saved.watchpoint;



    breakpoint.id = id;
    watchpoint.id = id;

    session.GetBreakpoints().TryClear (id);
    session.GetWatchpoints().TryClear (id);

    if (saved.isWatchpoint)
    {
        session.GetWatchpoints().TryAdopt (watchpoint);
    }
    else
    {
        session.GetBreakpoints().TryAdopt (breakpoint);
    }

    session.OnStopConditionsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetState
//
//  Sets breakpoint `id`'s enabled state, When hit setting and name to
//  those of `info`; its definition and hit count are left alone.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetState (DebugSession & session, int id, const BreakpointInfo & info)
{
    if (session.GetBreakpoints().TrySetEnabled (id, info.enabled))
    {
        session.GetBreakpoints().TrySetFlags (id, info.temporary, info.stops);
        session.GetBreakpoints().TrySetName  (id, info.name);
        session.GetBreakpoints().TrySetGroup (id, info.group);
        session.GetBreakpoints().TrySetLevel (id, info.level);
    }
    else if (session.GetWatchpoints().TrySetEnabled (id, info.enabled))
    {
        session.GetWatchpoints().TrySetFlags (id, info.temporary, info.stops);
        session.GetWatchpoints().TrySetName  (id, info.name);
        session.GetWatchpoints().TrySetGroup (id, info.group);
        session.GetWatchpoints().TrySetLevel (id, info.level);
    }

    session.OnStopConditionsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::Remove
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::Remove (DebugSession & session, int id)
{
    session.GetBreakpoints().TryClear (id);
    session.GetWatchpoints().TryClear (id);
    session.OnStopConditionsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::TryFindInfo
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::TryFindInfo (DebugSession & session, int id, BreakpointInfo & info)
{
    Breakpoint  breakpoint;
    Watchpoint  watchpoint;



    if (session.GetBreakpoints().TryFind (id, breakpoint))
    {
        info = MakeInfo (breakpoint);
        return true;
    }

    if (session.GetWatchpoints().TryFind (id, watchpoint))
    {
        info = MakeInfo (watchpoint);
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::SetNoSuch
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHandlers::SetNoSuch (const DebugSession & session, Reply & reply, int id)
{
    reply.SetError (CommandStatus::Error, "no such breakpoint", std::format ("There is no breakpoint #{}. Use {} to list them.", id, CommandModeHelp::GetTypedName (session.GetLineMode(), "BPL")));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetMode
//
////////////////////////////////////////////////////////////////////////////////

WatchMode BreakpointHandlers::GetMode (const DebugCommand & command)
{
    return command.text == "BEFORE" ? WatchMode::Before : WatchMode::After;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::IsDefinition
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHandlers::IsDefinition (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::SetBreakpoint:
    case DebugVerb::SetConditionalBreakpoint:
    case DebugVerb::SetBreakpointAndWatchpoint:
    case DebugVerb::SetRegisterBreakpoint:
    case DebugVerb::SetMemoryWatchpoint:
    case DebugVerb::SetReadWatchpoint:
    case DebugVerb::SetWriteWatchpoint:
    case DebugVerb::SetValueBreakpoint:
    case DebugVerb::SetSourceBreakpoint:
    case DebugVerb::BreakOnBrk:
    case DebugVerb::BreakOnOpcode:
    case DebugVerb::BreakOnInterrupt:
    case DebugVerb::SetDiskBreakpoint:
    case DebugVerb::SetBasicLineBreakpoint:
    case DebugVerb::SetBasicVariableBreakpoint:
    case DebugVerb::BreakOnBasicError:
    case DebugVerb::SetPascalBreakpoint:
    case DebugVerb::SetRegisterChangeBreakpoint:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetIds
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> BreakpointHandlers::GetIds (DebugSession & session)
{
    BreakpointListData  list;
    std::vector<int>    ids;



    BreakpointHandlers::ListAll (session, list);

    for (const BreakpointInfo & info : list.breakpoints)
    {
        ids.push_back (info.id);
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlers::GetFirstAdded
//
//  The first id in after that is not in before, or -1 when there is none.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointHandlers::GetFirstAdded (
    const std::vector<int>  & before,
    const std::vector<int>  & after)
{
    auto  added = std::ranges::find_if (after, [&before] (int id) { return std::ranges::find (before, id) == before.end(); });



    return (added != after.end()) ? *added : -1;
}
