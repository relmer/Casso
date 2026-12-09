#include "Pch.h"

#include "Debugger/Handlers/TraceHandlers.h"

#include "Config/IFileSystem.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/TraceFindProgress.h"
#include "Debugger/TraceRowText.h"
#include "Disassembler.h"
#include "Core/TextEncoding.h"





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
    case DebugVerb::FindHistory: Find   (session, command, reply); return true;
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
    std::shared_ptr<const SymbolTable>  symbols (std::shared_ptr<const SymbolTable>(), &session.GetSymbols());
    TraceRowText                        text    (session.GetTarget().GetInstructionSet(), symbols);



    for (TraceRecord & record : entries)
    {
        text.Describe (record);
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
//  TraceHandlers::Find
//
//  Search all of history for text in the trace pane's columns, from the
//  oldest entry toward newer ones, or with BACK from the newest toward older
//  ones; FROM starts at a cycle instead, and BACK FROM searches before it.
//  Each match starts the next search, up to MAX matches. The search stops
//  after LIMIT seconds, kFindSeconds by default, and the reply has the last
//  cycle searched and the command to go on from there.
//
//  With the session's find progress set, as the console sets it, the search
//  has no time limit unless LIMIT is given. It reports how far it is through
//  the progress, and a cancel there stops it with the matches found so far.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Find (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    HRESULT                                 hr       = S_OK;
    IDebugTarget                          & target   = session.GetTarget();
    size_t                                  total    = target.GetTraceSize();
    size_t                                  wanted   = (command.count != 0) ? command.count : 1;
    TraceFindProgress                     * progress = session.GetFindProgress();
    uint32_t                                seconds  = command.timeLimit.value_or (kFindSeconds);
    auto                                    deadline = std::chrono::steady_clock::now() + std::chrono::seconds (seconds);
    std::shared_ptr<const SymbolTable>      symbols  = std::make_shared<const SymbolTable> (session.GetSymbols());
    TraceRowText                            text     (target.GetInstructionSet(), symbols);
    TraceFindQuery                          query;
    TraceSearchStatus                       status;
    MessageData                             message;
    std::vector<TraceRecord>                one;
    size_t                                  from     = 0;
    size_t                                  index    = 0;
    size_t                                  found    = 0;
    size_t                                  start    = 0;
    uint64_t                                offset   = 0;



    CBRF (total != 0, reply.SetError (CommandStatus::Error, "no trace", "The trace is empty. Use HISTORY ON to start one."));

    query.needle    = TextEncoding::NarrowToWide (command.text);
    query.matchCase = command.isCaseMatched;
    query.columns.assign (TraceRowText::kColumns, true);
    text.SetQuery (query);

    if (command.fromCycle.has_value())
    {
        from = FindCycle (target, *command.fromCycle);
    }
    else
    {
        from = command.isBackward ? total : 0;
    }

    if (progress != nullptr)
    {
        progress->Begin();

        if (!command.timeLimit.has_value())
        {
            deadline = std::chrono::steady_clock::time_point::max();
        }
    }

    start = from;

    while (found < wanted)
    {
        offset = command.isBackward ? start - from : from - start;

        target.StartTraceSearch (from, !command.isBackward, [rowText = text] (const TraceRecord & record) mutable { return rowText.Matches (record); });
        status = WaitForSearch (target, deadline, { progress, offset, found }, index);

        if (status.outcome != TraceSearchOutcome::Found)
        {
            break;
        }

        target.GetTraceWindowNow (index, 1, one);
        Describe (session, one);
        message.lines.push_back (one.empty() ? std::format ("Match at cycle {}.", status.cycle) : AppleWinFormatter::FormatTraceLine (one.front()));
        found++;

        if (command.isBackward ? index == 0 : index + 1 >= total)
        {
            status.outcome = TraceSearchOutcome::NotFound;
            break;
        }

        from = command.isBackward ? index : index + 1;
    }

    switch (status.outcome)
    {
    case TraceSearchOutcome::Found:
        break;

    case TraceSearchOutcome::NotFound:
        message.lines.push_back (std::format ("{} {}", (found == 0) ? "No matches" : "No more matches",
                                              command.isBackward ? "back to the start of history." : "up to the newest instruction."));
        break;

    case TraceSearchOutcome::Running:
        target.CancelTraceSearch();
        message.lines.push_back (std::format ("Stopped after {} seconds, {}% searched, at cycle {}. To go on, use {}.",
                                              seconds,
                                              (status.total == 0) ? 0 : status.searched * 100 / status.total,
                                              status.reached,
                                              GetGoOnText (command, status.reached)));
        break;

    case TraceSearchOutcome::Canceled:
        message.lines.push_back (std::format ("Search canceled at cycle {}, {} {} found. To go on, use {}.",
                                              status.reached,
                                              found,
                                              (found == 1) ? "match" : "matches",
                                              GetGoOnText (command, status.reached)));
        break;

    default:
        CBRF (false, reply.SetError (CommandStatus::Error, "search failed", "The search of history failed."));
    }

    reply.data = std::move (message);

Error:
    if (progress != nullptr)
    {
        progress->End();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::WaitForSearch
//
//  Poll the target's background search until it ends or the deadline
//  passes; at the deadline the status is Running. Each poll updates the
//  watch's progress, counting the instructions searched before this search
//  began, and a cancel there cancels the search.
//
////////////////////////////////////////////////////////////////////////////////

TraceSearchStatus TraceHandlers::WaitForSearch (
    IDebugTarget                           & target,
    std::chrono::steady_clock::time_point    deadline,
    const FindWatch                        & watch,
    size_t                                 & outIndex)
{
    constexpr auto     kPollInterval = std::chrono::milliseconds (5);
    TraceSearchStatus  status;



    target.PollTraceSearch (status, outIndex);

    while (status.outcome == TraceSearchOutcome::Running)
    {
        if (watch.progress != nullptr)
        {
            watch.progress->Update (watch.offset + status.searched, watch.offset + status.total, watch.found);

            if (watch.progress->IsCancelRequested())
            {
                target.CancelTraceSearch();
                status.outcome = TraceSearchOutcome::Canceled;
                break;
            }
        }

        if (std::chrono::steady_clock::now() >= deadline)
        {
            break;
        }

        std::this_thread::sleep_for (kPollInterval);
        target.PollTraceSearch (status, outIndex);
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetGoOnText
//
//  The HISTORY FIND command that searches on from cycle with the same
//  options.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceHandlers::GetGoOnText (const DebugCommand & command, uint64_t cycle)
{
    std::string  text = "HISTORY FIND";



    text += command.isBackward    ? " BACK" : "";
    text += command.isCaseMatched ? " CASE" : "";
    text += std::format (" FROM {}", cycle);
    text += (command.count > 1)           ? std::format (" MAX {}", command.count)       : std::string();
    text += command.timeLimit.has_value() ? std::format (" LIMIT {}", *command.timeLimit) : std::string();

    return text + " " + command.text;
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




