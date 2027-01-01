#include "Pch.h"

#include "Debugger/Handlers/TraceHandlers.h"

#include "Config/IFileSystem.h"
#include "Debugger/AccessHeatMap.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/TraceFindProgress.h"
#include "Debugger/TraceSaveProgress.h"
#include "Debugger/TraceEntryFilter.h"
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
    case DebugVerb::MarkHistory: Mark   (session, command, reply); return true;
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
    std::shared_ptr<const SymbolTable>  symbols    (std::shared_ptr<const SymbolTable>(), &session.GetSymbols (DebugProcessor::M6502));
    std::shared_ptr<const SymbolTable>  symbolsZ80 (std::shared_ptr<const SymbolTable>(), &session.GetSymbols (DebugProcessor::Z80));
    TraceRowText                        text       (session.GetTarget().GetInstructionSet(), symbols, symbolsZ80);



    text.SetMachine (session.GetTarget().GetDisassemblyMachine (false, session.GetSeparator()));

    for (TraceRecord & record : entries)
    {
        text.Describe (record);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Show
//
//  The reply is empty for a cycle or an index past the newest entry; a
//  window running past the newest is cut at it. Entries rebuilt from history are
//  rebuilt before the reply, since a client reads each one once.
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
    else if (command.firstEntry.has_value())
    {
        first = (size_t) (std::min) (*command.firstEntry, (uint64_t) total);
    }
    else
    {
        first = (total > count) ? total - count : 0;
    }

    data = MakeWindow (session, first, count, true);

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
//  The count entries from first, cut at the end, each with its text. With
//  isRebuilt, an entry history has to replay is rebuilt before this returns.
//
////////////////////////////////////////////////////////////////////////////////

TraceData TraceHandlers::MakeWindow (DebugSession & session, size_t first, size_t count, bool isRebuilt)
{
    IDebugTarget  & target = session.GetTarget();
    TraceData       data;



    data.isOn          = target.IsTraceOn();
    data.isFromHistory = target.HasTraceHistory();
    data.total         = target.GetTraceSize();
    data.first         = (std::min) ((uint64_t) first, data.total);
    data.hasZ80        = target.HasZ80();

    if (isRebuilt)
    {
        target.GetTraceWindowNow ((size_t) data.first, count, data.entries);
    }
    else
    {
        target.GetTraceWindow ((size_t) data.first, count, data.entries);
    }

    Describe (session, data.entries);

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Switch
//
//  HISTORY OFF does not turn the Wayback Machine off, so while it is on, the
//  reply has that in place of a count.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Switch (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget  & target = session.GetTarget();
    bool            isOn   = command.count != 0;



    target.SetTraceOn (isOn);

    if (isOn)
    {
        reply.data = MessageData { { "Trace on." } };
    }
    else if (target.HasTraceHistory())
    {
        reply.data = MessageData { { "Trace off. The Wayback Machine is still recording." } };
    }
    else
    {
        reply.data = MessageData { { std::format ("Trace off, {} {} retained.", target.GetTraceSize(), target.GetTraceSize() == 1 ? "entry" : "entries") } };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Save
//
//  The span's entries, or with none the window in memory, oldest first, one
//  HISTORY line each. The entries are rebuilt from history, formatted,
//  filtered and written kSaveChunk at a time, so a span of any length fits
//  in memory. A loop that runs on past a chunk's end is written with the
//  next chunk, for up to kMaxHeld entries. The columns are the command's,
//  without the cycle column with CYCLES OFF; the cycles count from the first
//  line saved with CYCLES FROM0. A canceled save deletes the file.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Save (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    HRESULT                    hr        = S_OK;
    IDebugTarget             & target    = session.GetTarget();
    IFileSystem              * files     = session.GetHostFiles().GetFileSystem();
    TraceSaveProgress        * progress  = session.GetSaveProgress();
    std::wstring               path      = session.GetHostFiles().ResolvePath (command.text);
    size_t                     total     = target.GetTraceSize();
    size_t                     first     = 0;
    size_t                     last      = total;
    size_t                     at        = 0;
    size_t                     count     = 0;
    size_t                     used      = 0;
    uint64_t                   saved     = 0;
    bool                       hasSpan   = command.isFromLastStop || command.fromCycle.has_value() || command.toCycle.has_value() || command.historyRange != HistoryRange::None;
    bool                       hasBase   = false;
    bool                       isWritten = false;
    bool                       isCancel  = false;
    uint64_t                   base      = 0;
    bool                       isFrom0   = command.cycleColumn == TraceCycleColumn::FromFirstLine;
    TraceColumns               columns   = command.hasColumns ? command.columns : TraceColumns::GetDefault (target.HasZ80());
    TraceEntryFilter           filter (command.traceSkip, command.expression, session);
    bool                       hasCpu    = target.HasZ80() || command.traceSkip.processor != DebugProcessor::Z80;
    std::vector<TraceRecord>   chunk;
    std::vector<TraceRecord>   held;
    std::string                text;
    std::string                described;
    MessageData                message;
    std::optional<uint64_t>    start;



    CBRF (files != nullptr, reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files."));
    CBRF (total != 0,       reply.SetError (CommandStatus::Error, "no trace", "The trace is empty. Use HISTORY ON to start one."));

    CBRF (hasCpu, reply.SetError (CommandStatus::Error, "no Z80", "This machine doesn't have a Z80 card."));

    if (command.cycleColumn == TraceCycleColumn::Off)
    {
        (void) columns.SetShown (TraceColumn::Cycles, false);
    }

    hr = GetSaveSpan (session, command, reply, first, last);
    CHR (hr);

    if (command.fromCycle.has_value())
    {
        start = GetStartAfter (target, *command.fromCycle);
    }

    if (progress != nullptr)
    {
        progress->Begin (path, last - first);
    }

    for (at = first; at < last || !held.empty(); at += count)
    {
        count = std::min (kSaveChunk, last - at);

        if (count != 0)
        {
            target.GetTraceWindowNow (at, count, chunk);
            filter.Filter (chunk);
            Describe (session, chunk);

            for (size_t i = 0; !hasBase && i < chunk.size(); i++)
            {
                hasBase = chunk[i].isAvailable;
                base    = chunk[i].cycles;
            }

            saved += chunk.size();
            held.insert (held.end(), std::make_move_iterator (chunk.begin()), std::make_move_iterator (chunk.end()));
        }

        text.clear();
        used = AppendLines (held, columns, isFrom0 ? base : 0, command.isCollapsed, at + count >= last || held.size() >= kMaxHeld, text);
        held.erase (held.begin(), held.begin() + (ptrdiff_t) used);

        hr = isWritten ? files->AppendAllText (path, text) : files->WriteAllText (path, text);
        CHRF (hr, reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text))));
        isWritten = true;

        if (progress != nullptr)
        {
            progress->Update (at + count - first);
            isCancel = progress->IsCancelRequested();
        }

        CBRF (!isCancel, reply.SetError (CommandStatus::Error, "canceled", "The trace save was canceled, and the file was deleted."));
    }

    described = (!hasSpan && first > 0) ? std::format ("the newest {} of {}", saved, total) : std::format ("{}", saved);

    message.lines.push_back (std::format ("Saved {} trace {}{}.", described, saved == 1 ? "entry" : "entries", session.GetHostFiles().GetPathEcho (command.text, "to", reply)));

    if (start.has_value())
    {
        message.lines.push_back (std::format ("History starts at cycle {}.", *start));
    }

    reply.data = std::move (message);

Error:
    if (isCancel)
    {
        HRESULT  hrDelete = files->Delete (path);



        IGNORE_RETURN_VALUE (hrDelete, S_OK);
    }

    if (progress != nullptr)
    {
        progress->End();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::FormatLines
//
//  A loop is found by its instructions' addresses and opcodes; the shortest
//  run that repeats is taken, up to kMaxLoopLength instructions.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceHandlers::FormatLines (const std::vector<TraceRecord> & entries, const TraceColumns & columns, uint64_t base, bool isCollapsed)
{
    std::string  text;



    (void) AppendLines (entries, columns, base, isCollapsed, true, text);
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::AppendLines
//
//  Before the last entries, a run is written only once it is known to end
//  ahead of the entries' end, since a loop can repeat on into the next
//  chunk; the rest is left for the next call. Save passes isLast once
//  kMaxHeld entries are waiting, so a loop longer than that is written in
//  parts.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceHandlers::AppendLines (const std::vector<TraceRecord> & entries, const TraceColumns & columns, uint64_t base, bool isCollapsed, bool isLast, std::string & text)
{
    size_t  at      = 0;
    size_t  length  = 0;
    size_t  repeats = 0;
    size_t  span    = 0;



    while (at < entries.size())
    {
        repeats = 0;

        for (length = 1; isCollapsed && repeats == 0 && length <= kMaxLoopLength; length++)
        {
            repeats = GetRepeats (entries, at, length);
        }

        length = (repeats != 0) ? length - 1 : 1;
        span   = length * (repeats + 1);

        if (!isLast && (at + span + length > entries.size() || at + 2 * kMaxLoopLength > entries.size()))
        {
            break;
        }

        for (size_t i = at; i < at + length; i++)
        {
            AppleWinFormatter::AppendTraceLine (text, entries[i], columns, base);
            text += '\n';
        }

        if (repeats != 0)
        {
            text += std::format ("; the {} {} above ran {} more {}\n", length, (length == 1) ? "instruction" : "instructions", repeats, (repeats == 1) ? "time" : "times");
        }

        at += span;
    }

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetRepeats
//
//  How many times the length entries from first repeat straight after
//  themselves.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceHandlers::GetRepeats (const std::vector<TraceRecord> & entries, size_t first, size_t length)
{
    size_t  repeats = 0;
    size_t  next    = first + length;
    bool    isSame  = true;



    while (isSame && next + length <= entries.size())
    {
        for (size_t i = 0; isSame && i < length; i++)
        {
            isSame = entries[first + i].pc        == entries[next + i].pc     &&
                     entries[first + i].opcode    == entries[next + i].opcode &&
                     entries[first + i].processor == entries[next + i].processor;
        }

        repeats += isSame ? 1 : 0;
        next    += length;
    }

    return repeats;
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
    std::shared_ptr<const SymbolTable>      symbols  = std::make_shared<const SymbolTable> (session.GetSymbols (DebugProcessor::M6502));
    TraceRowText                            text     (target.GetInstructionSet(), symbols, std::make_shared<const SymbolTable> (session.GetSymbols (DebugProcessor::Z80)));
    TraceFindQuery                          query;
    TraceColumns                            searched = TraceColumns::GetDefault (target.HasZ80());
    TraceSearchStatus                       status;
    MessageData                             message;
    std::vector<TraceRecord>                one;
    size_t                                  from     = 0;
    size_t                                  index    = 0;
    size_t                                  found    = 0;
    size_t                                  start    = 0;
    uint64_t                                offset   = 0;
    std::optional<uint64_t>                 goOnFrom;



    CBRF (total != 0, reply.SetError (CommandStatus::Error, "no trace", "The trace is empty. Use HISTORY ON to start one."));

    query.needle       = TextEncoding::NarrowToWide (command.text);
    query.matchCase    = command.isCaseMatched;

    if (command.writeAddress.has_value())
    {
        query.writeAddress = GetWriteAddress (target, *command.writeAddress, session.GetProcessor());
    }

    //  The default columns, which have every register, so text in a register's
    //  separate column is not a second match.
    for (size_t c = 0; c < TraceColumns::kCount; c++)
    {
        query.columns.push_back (searched.IsShown ((TraceColumn) c));
    }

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
        message.lines.push_back (one.empty() ? std::format ("Match at cycle {}.", status.cycle) : AppleWinFormatter::FormatTraceLine (one.front(), target.HasZ80()));
        found++;

        if (command.isBackward ? index == 0 : index + 1 >= total)
        {
            status.outcome = TraceSearchOutcome::NotFound;
            break;
        }

        from     = command.isBackward ? index : index + 1;
        goOnFrom = command.isBackward ? status.cycle : status.cycle + 1;
    }

    //  With nothing searched since the last match, a search goes on from it.
    if (status.reached != 0)
    {
        goOnFrom = status.reached;
    }

    switch (status.outcome)
    {
    case TraceSearchOutcome::Found:
        if (command.writeAddress.has_value() && command.isBackward)
        {
            message.lines.push_back (std::format ("To find the write before it, use {}.", GetGoOnText (command, status.cycle)));
        }

        break;

    case TraceSearchOutcome::NotFound:
        message.lines.push_back (std::format ("{} {}", GetNoneFoundText (command, found, session.GetProcessor()),
                                              command.isBackward ? "back to the start of history." : "up to the newest instruction."));
        break;

    case TraceSearchOutcome::Running:
        target.CancelTraceSearch();

        if (!goOnFrom.has_value())
        {
            message.lines.push_back (std::format ("Nothing was searched in {} seconds. To allow more time, use {}.", seconds, GetLongerText (command, seconds)));
            break;
        }

        message.lines.push_back (std::format ("Stopped after {} seconds, {}% searched, at cycle {}. To go on, use {}.",
                                              seconds,
                                              (status.total == 0) ? 0 : status.searched * 100 / status.total,
                                              *goOnFrom,
                                              GetGoOnText (command, *goOnFrom)));
        break;

    case TraceSearchOutcome::Canceled:
        if (!goOnFrom.has_value())
        {
            message.lines.push_back ("Search canceled before anything was searched.");
            break;
        }

        message.lines.push_back (std::format ("Search canceled at cycle {}, {} {} found. To go on, use {}.",
                                              *goOnFrom,
                                              found,
                                              (found == 1) ? "match" : "matches",
                                              GetGoOnText (command, *goOnFrom)));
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
//  TraceHandlers::GetWriteAddress
//
//  The address as each processor has it, so a search for the instruction that wrote
//  a byte finds it on either one.
//
////////////////////////////////////////////////////////////////////////////////

ProcessorAddress TraceHandlers::GetWriteAddress (const IDebugTarget & target, Word address, DebugProcessor processor)
{
    Word  other = 0;



    if (processor == DebugProcessor::Z80)
    {
        return target.TryGet6502Address (address, other) ? ProcessorAddress (other, address) : ProcessorAddress (std::nullopt, address);
    }

    return target.TryGetZ80Address (address, BusAccess::Write, other) ? ProcessorAddress (address, other) : ProcessorAddress (address);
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
//  The HISTORY FIND command that searches on from cycle, or with none from
//  where a new search starts, with the same options.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceHandlers::GetGoOnText (const DebugCommand & command, std::optional<uint64_t> cycle)
{
    std::string  text = command.space.empty() ? "HISTORY FIND" : command.space + ":HISTORY FIND";



    text += command.isBackward    ? " BACK" : "";
    text += command.isCaseMatched ? " CASE" : "";
    text += cycle.has_value()     ? std::format (" FROM {}", *cycle) : std::string();
    text += (command.count > 1)           ? std::format (" MAX {}", command.count)       : std::string();
    text += command.timeLimit.has_value() ? std::format (" LIMIT {}", *command.timeLimit) : std::string();
    text += command.writeAddress.has_value() ? std::format (" WRITE ${:04X}", *command.writeAddress) : " " + command.text;

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetLongerText
//
//  The same HISTORY FIND command with a longer LIMIT.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceHandlers::GetLongerText (const DebugCommand & command, uint32_t seconds)
{
    DebugCommand  longer = command;



    longer.timeLimit = (std::max) (seconds, kFindSeconds) * kLongerFactor;

    return GetGoOnText (longer, command.fromCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetNoneFoundText
//
//  The start of the line for a search that got to the end of history. A
//  write by a card or a disk controller is no instruction's, so for WRITE
//  the text is about instructions.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceHandlers::GetNoneFoundText (const DebugCommand & command, size_t found, DebugProcessor processor)
{
    if (command.writeAddress.has_value())
    {
        return std::format ("No {}instruction wrote {}${:04X}. Searched", (found == 0) ? "" : "other ", DebugProcessorText::GetPrefix (processor), *command.writeAddress);
    }

    return (found == 0) ? "No matches" : "No more matches";
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetSaveSpan
//
//  The places in the trace HISTORY SAVE writes, [first, last): the span's,
//  from the last stop with LAST, the span the HITS, FRAMES, COUNT or MARKS
//  option chooses, or the newest of the window's length with no span. The
//  reply has the error when a chosen span cannot be found.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TraceHandlers::GetSaveSpan (DebugSession & session, const DebugCommand & command, Reply & reply, size_t & outFirst, size_t & outLast)
{
    HRESULT         hr     = S_OK;
    IDebugTarget  & target = session.GetTarget();
    size_t          total  = target.GetTraceSize();
    size_t          window = target.GetTraceWindowLength();
    size_t          count  = (size_t) command.rangeArgument.value_or (0);



    outFirst = 0;
    outLast  = total;

    switch (command.historyRange)
    {
    case HistoryRange::Hits:
        hr = GetHitsSpan (session, command, reply, outFirst, outLast);
        break;

    case HistoryRange::Marks:
        hr = GetMarksSpan (session, reply, outFirst, outLast);
        break;

    case HistoryRange::Frames:
        outFirst = GetFramesFirst (target, command.rangeArgument.value_or (0));
        break;

    case HistoryRange::Count:
        outFirst = (total > count) ? total - count : 0;
        break;

    case HistoryRange::None:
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

        break;
    }

    CHR (hr);

    outLast = std::max (outFirst, outLast);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetFramesFirst
//
//  The place in the trace of the first entry in the newest frames video
//  frames: those up to the newest entry's cycle.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceHandlers::GetFramesFirst (IDebugTarget & target, uint64_t frames)
{
    size_t                    total  = target.GetTraceSize();
    uint64_t                  cycles = frames * AccessHeatMap::kCyclesPerFrame;
    std::vector<TraceRecord>  one;



    if (total == 0)
    {
        return 0;
    }

    target.GetTraceWindow (total - 1, 1, one);

    if (one.empty() || one.front().cycles <= cycles)
    {
        return 0;
    }

    return FindCycle (target, one.front().cycles - cycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetHitsSpan
//
//  HITS: the instructions between the last two hits of an address
//  breakpoint, the one given or the one that stopped the machine. A hit is
//  an entry at its address, and the stop at the breakpoint is a hit that has
//  not run yet, so the span then ends at the newest entry. Otherwise it ends
//  before the newest hit. The reply has the error when there is no such
//  breakpoint or it has fewer than two hits.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TraceHandlers::GetHitsSpan (DebugSession & session, const DebugCommand & command, Reply & reply, size_t & outFirst, size_t & outLast)
{
    HRESULT              hr        = S_OK;
    std::optional<int>   id;
    Breakpoint           breakpoint;
    bool                 hasId     = false;
    bool                 isFound   = false;
    bool                 isAddress = false;
    bool                 isPending = false;
    bool                 hasHits   = false;
    size_t               wanted    = 0;
    std::vector<size_t>  hits;



    id = command.rangeArgument.has_value() ? std::optional<int> ((int) *command.rangeArgument) : session.GetLastStopBreakpoint();

    hasId = id.has_value();
    CBRF (hasId, reply.SetError (CommandStatus::Error, "no breakpoint", "No breakpoint has stopped the machine. Give a breakpoint number: HISTORY SAVE file HITS n."));

    isFound = session.GetBreakpoints().TryFind (*id, breakpoint);
    CBRF (isFound, reply.SetError (CommandStatus::Error, "no such breakpoint", std::format ("There is no breakpoint {}.", *id)));

    isAddress = breakpoint.kind == BreakpointKind::Address;
    CBRF (isAddress, reply.SetError (CommandStatus::Error, "not an address breakpoint", std::format ("Breakpoint {} does not stop at an address, so the trace has no hits of it.", *id)));

    isPending = session.GetRunState() == RunState::Paused && session.GetLastStopReason() == StopReason::Breakpoint && session.GetLastStopBreakpoint() == id;
    wanted    = isPending ? 1 : 2;
    hits      = FindHits (session.GetTarget(), breakpoint, wanted);
    hasHits   = hits.size() == wanted;

    CBRF (hasHits, reply.SetError (CommandStatus::Error, "too few hits", std::format ("Breakpoint {} has fewer than two hits in the trace.", *id)));

    outFirst = isPending ? hits[0] : hits[1];
    outLast  = isPending ? session.GetTarget().GetTraceSize() : hits[0];

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::GetMarksSpan
//
//  MARKS: from the start mark to the end mark, as a cycle span is; a mark
//  not set makes that end open. The reply has the error when neither is
//  set, or the end is not after the start.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TraceHandlers::GetMarksSpan (DebugSession & session, Reply & reply, size_t & outFirst, size_t & outLast)
{
    HRESULT                         hr      = S_OK;
    const DebugSession::TraceMarks  marks   = session.GetTraceMarks();
    bool                            hasAny  = marks.start.has_value() || marks.end.has_value();
    bool                            isOrder = true;



    CBRF (hasAny, reply.SetError (CommandStatus::Error, "no marks", "No trace marks are set. Use HISTORY MARK START and HISTORY MARK END."));

    isOrder = !marks.start.has_value() || !marks.end.has_value() || *marks.end > *marks.start;
    CBRF (isOrder, reply.SetError (CommandStatus::Error, "marks out of order", "The end mark is not after the start mark."));

    if (marks.start.has_value())
    {
        outFirst = FindCycle (session.GetTarget(), *marks.start);
    }

    if (marks.end.has_value())
    {
        outLast = FindCycle (session.GetTarget(), *marks.end);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::FindHits
//
//  The places in the trace of the newest entries at the breakpoint's
//  addresses, newest first, at most limit. The trace is read from the
//  newest end in chunks, each rebuilt from history, and no further than
//  the entries needed.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> TraceHandlers::FindHits (IDebugTarget & target, const Breakpoint & breakpoint, size_t limit)
{
    size_t                    end   = target.GetTraceSize();
    size_t                    begin = 0;
    std::vector<size_t>       hits;
    std::vector<TraceRecord>  chunk;



    while (end > 0 && hits.size() < limit)
    {
        begin = (end > kHitScanChunk) ? end - kHitScanChunk : 0;
        target.GetTraceWindowNow (begin, end - begin, chunk);

        for (size_t i = chunk.size(); i > 0 && hits.size() < limit; i--)
        {
            if (chunk[i - 1].isAvailable && chunk[i - 1].processor == breakpoint.processor && breakpoint.IsExecutionAt (chunk[i - 1].pc))
            {
                hits.push_back (begin + i - 1);
            }
        }

        end = begin;
    }

    return hits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers::Mark
//
//  START and END set a mark at the cycle given, or with none at the newest
//  entry; CLEAR clears both. The end mark must be after the start mark.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHandlers::Mark (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    HRESULT                     hr       = S_OK;
    DebugSession::TraceMarks  & marks    = session.GetTraceMarks();
    IDebugTarget              & target   = session.GetTarget();
    size_t                      total    = target.GetTraceSize();
    bool                        isClear  = command.historyMark == HistoryMark::Clear;
    bool                        isStart  = command.historyMark == HistoryMark::Start;
    bool                        hasCycle = command.fromCycle.has_value();
    bool                        hasTrace = total != 0;
    bool                        isOrder  = true;
    uint64_t                    cycle    = 0;
    std::vector<TraceRecord>    one;



    if (isClear)
    {
        marks      = DebugSession::TraceMarks();
        reply.data = MessageData { { "Trace marks cleared." } };
    }
    else
    {
        CBRF (hasCycle || hasTrace, reply.SetError (CommandStatus::Error, "no trace", "The trace is empty. Give a cycle: HISTORY MARK START cycle."));

        if (hasCycle)
        {
            cycle = *command.fromCycle;
        }
        else
        {
            target.GetTraceWindow (total - 1, 1, one);
            cycle = one.empty() ? 0 : one.front().cycles;
        }

        isOrder = isStart ? (!marks.end.has_value() || cycle < *marks.end) : (!marks.start.has_value() || cycle > *marks.start);
        CBRF (isOrder, reply.SetError (CommandStatus::Error, "marks out of order", "The end mark must be after the start mark."));

        (isStart ? marks.start : marks.end) = cycle;

        reply.data = MessageData { { std::format ("Trace {} mark set at cycle {}.", isStart ? "start" : "end", cycle) } };
    }

Error:
    return;
}





