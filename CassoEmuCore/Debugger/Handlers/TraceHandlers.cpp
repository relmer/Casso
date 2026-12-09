#include "Pch.h"

#include "Debugger/Handlers/TraceHandlers.h"

#include "Config/IFileSystem.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/HeatAccessJump.h"
#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::ShowHistory: Show   (session, command, reply); return true;
    case DebugVerb::SetHistory:  Switch (session, command, reply); return true;
    case DebugVerb::SaveHistory: Save   (session, command, reply); return true;
    default:                     return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Describe
//
//  The instruction comes from the bytes the entry recorded, not from memory
//  now, which may have changed since the instruction ran. Its operand has
//  the symbol for the address it accesses, as the disassembly's does.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Describe (DebugSession & session, std::vector<TraceRecord> & entries)
{
    const SymbolTable        & symbols           = session.GetSymbols();
    const Microcode          * instructionSet    = session.GetTarget().GetInstructionSet();
    bool                       hasInstructionSet = instructionSet != nullptr;
    Disassembler               disassembler      (instructionSet);
    DisassemblyLine            line;
    SymbolTableId              table             = SymbolTableId::Main;
    HRESULT                    hr                = S_OK;



    for (TraceRecord & record : entries)
    {
        Byte  bytes[Disassembler::kMaxInstructionBytes] = { record.opcode, record.op1, record.op2 };



        if (!record.isAvailable)
        {
            continue;
        }

        if (hasInstructionSet)
        {
            line = DisassemblyLine();

            hr = disassembler.DisassembleOne (record.pc, bytes, line.instruction);
            IGNORE_RETURN_VALUE (hr, S_OK);

            if (line.instruction.hasOperandAddress)
            {
                DataDirectiveHandlers::ChooseOperandSymbol (session, line);
            }

            record.instruction = line.instruction.operand.empty() ? line.instruction.mnemonic
                                                                  : line.instruction.mnemonic + " " + line.GetShownOperand();
            record.length      = (Byte) line.instruction.bytes.size();
        }

        record.symbol.clear();
        record.accessSymbol.clear();
        symbols.TryFindName (record.pc, record.symbol, table);

        if (record.hasAccess)
        {
            symbols.TryFindName (record.accessAddress, record.accessSymbol, table);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Show
//
//  A cycle past the newest entry returns no entries; a window running past
//  the newest is cut at it.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Show (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    size_t     total = session.GetTarget().GetTraceSize();
    size_t     count = (command.count != 0) ? command.count : kDefaultCount;
    size_t     first = 0;
    TraceData  data;



    if (command.fromCycle.has_value())
    {
        first = FindCycle (session.GetTarget(), *command.fromCycle);
    }
    else
    {
        first = (total > count) ? total - count : 0;
    }

    data = MakeWindow (session, first, count);

    if (command.fromCycle.has_value())
    {
        data.historyStart = GetStartAfter (session.GetTarget(), *command.fromCycle);
    }

    reply.data = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetStartAfter
//
//  The first entry's cycle when it is after cycle, so a span from there
//  starts before the trace does; none otherwise.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> TraceHandlers::GetStartAfter (IDebugTarget & target, uint64_t cycle)
{
    std::vector<TraceRecord>  one;



    target.GetTraceWindow (0, 1, one);

    if (one.empty() || !one.front().isAvailable || one.front().cycles <= cycle)
    {
        return std::nullopt;
    }

    return one.front().cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::FindCycle
//
//  The place in the trace of the first entry at or after cycle, or the
//  trace's size when every entry is before it. The cycle count rises from
//  one entry to the next, so the search halves the trace each step.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceHandlers::FindCycle (IDebugTarget & target, uint64_t cycle)
{
    size_t                     low  = 0;
    size_t                     high = target.GetTraceSize();
    size_t                     mid  = 0;
    std::vector<TraceRecord>   one;



    if (target.TryFindTraceCycle (cycle, low))
    {
        return low;
    }

    while (low < high)
    {
        mid = low + (high - low) / 2;
        target.GetTraceWindow (mid, 1, one);

        if (!one.empty() && one.front().cycles < cycle)
        {
            low = mid + 1;
        }
        else
        {
            high = mid;
        }
    }

    return low;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::MakeWindow
//
//  The count entries from first, cut at the end, each described.
//
////////////////////////////////////////////////////////////////////////////////

TraceData TraceHandlers::MakeWindow (DebugSession & session, size_t first, size_t count)
{
    IDebugTarget  & target = session.GetTarget();
    TraceData       data;



    data.isOn  = target.IsTraceOn();
    data.total = target.GetTraceSize();
    target.GetTraceWindow ((std::min) (first, (size_t) data.total), count, data.entries);
    Describe (session, data.entries);

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Switch
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Switch (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget  & target = session.GetTarget();
    bool            isOn   = command.count != 0;



    target.SetTraceOn (isOn);

    reply.data = isOn ? MessageData { { "Trace on." } }
                      : MessageData { { std::format ("Trace off, {} {} retained.", target.GetTraceSize(), target.GetTraceSize() == 1 ? "entry" : "entries") } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Save
//
//  The span's entries, or with none the window in memory,
//  oldest first, one HISTORY line each. Every entry is rebuilt from history
//  first, so none is saved as one being rebuilt. A span longer than
//  kMaxSpan fails.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Save (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    HRESULT                    hr      = S_OK;
    IDebugTarget             & target  = session.GetTarget();
    IFileSystem              * files   = session.GetHostFiles().GetFileSystem();
    size_t                     total   = target.GetTraceSize();
    size_t                     first   = 0;
    size_t                     last    = total;
    bool                       hasSpan = command.isFromLastStop || command.fromCycle.has_value() || command.toCycle.has_value();
    std::vector<TraceRecord>   entries;
    std::string                text;
    std::string                saved;
    MessageData                message;
    std::optional<uint64_t>    start;



    CBRF (files != nullptr, reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files."));
    CBRF (total != 0,       reply.SetError (CommandStatus::Error, "no trace", "The trace is empty. Use HISTORY ON to start one."));

    GetSaveSpan (session, command, first, last);

    if (command.fromCycle.has_value())
    {
        start = GetStartAfter (target, *command.fromCycle);
    }

    CBRF (!hasSpan || last - first <= kMaxSpan,
          reply.SetError (CommandStatus::Error, "span too long",
                          std::format ("HISTORY SAVE writes at most {} instructions, and this span has {}. For a longer run, start Casso with --trace.",
                                       HeatAccessJump::GroupDigits (kMaxSpan), HeatAccessJump::GroupDigits (last - first))));

    target.GetTraceWindowNow (first, last - first, entries);
    Describe (session, entries);

    for (const TraceRecord & record : entries)
    {
        text += AppleWinFormatter::FormatTraceLine (record) + "\n";
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), text);
    CHRF (hr, reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text))));

    saved = (!hasSpan && first > 0) ? std::format ("the newest {} of {}", entries.size(), total) : std::format ("{}", entries.size());

    message.lines.push_back (std::format ("Saved {} trace {}{}.", saved, entries.size() == 1 ? "entry" : "entries", session.GetHostFiles().GetPathEcho (command.text, "to", reply)));

    if (start.has_value())
    {
        message.lines.push_back (std::format ("History starts at cycle {}.", *start));
    }

    reply.data = std::move (message);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetSaveSpan
//
//  The places in the trace HISTORY SAVE writes, [first, last): the span's,
//  from the last stop with LAST, or the newest of the window's length with
//  no span.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::GetSaveSpan (DebugSession & session, const DebugCommand & command, size_t & outFirst, size_t & outLast)
{
    IDebugTarget  & target = session.GetTarget();
    size_t          total  = target.GetTraceSize();
    size_t          window = target.GetTraceWindowLength();



    outFirst = 0;
    outLast  = total;

    if (command.isFromLastStop)
    {
        outFirst = FindCycle (target, session.GetLastRunStart());
    }
    else if (command.fromCycle.has_value())
    {
        outFirst = FindCycle (target, *command.fromCycle);
    }
    else if (!command.toCycle.has_value())
    {
        outFirst = (total > window) ? total - window : 0;
    }

    if (command.toCycle.has_value())
    {
        outLast = FindCycle (target, *command.toCycle);
    }

    outLast = std::max (outFirst, outLast);
}




