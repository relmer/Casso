#pragma once

#include "Debugger/IDebugCommandHandler.h"
#include "Debugger/ITraceHistory.h"
#include "Debugger/ProcessorAddress.h"
#include "Debugger/TraceColumns.h"

class DebugSession;
class IDebugTarget;
struct Breakpoint;
class TraceFindProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers
//
//  HISTORY: ON and OFF switch the target's instruction trace, SAVE writes
//  a span of entries, or the window kept in memory, to a file, MARK sets and
//  clears the marks a save can span, and HISTORY [first [count]] reports a
//  window of entries, the newest when no first is given, and FIND searches
//  all of history for text the trace pane's rows have. Each entry is
//  reported with its instruction disassembled and the symbols for its
//  address and the address it accessed.
//
////////////////////////////////////////////////////////////////////////////////

class TraceHandlers : public IDebugCommandHandler
{
public:
    static constexpr uint32_t  kDefaultCount = 20;

    //  The entries HISTORY SAVE rebuilds and writes at a time.
    static constexpr size_t    kSaveChunk    = 100'000;

    //  The most entries HISTORY SAVE puts off writing until a loop ends.
    static constexpr size_t    kMaxHeld      = 1'000'000;

    //  The seconds HISTORY FIND searches for without a LIMIT.
    static constexpr uint32_t  kFindSeconds  = 10;

    //  The multiple of the time limit in the command a search with nothing
    //  searched is followed by.
    static constexpr uint32_t  kLongerFactor = 3;

    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    //  Fills each entry's instruction text and symbols.
    static void       Describe   (DebugSession & session, std::vector<TraceRecord> & entries);

    //  The count entries from the place in the trace first, without the
    //  command.
    static TraceData  MakeWindow (DebugSession & session, size_t first, size_t count, bool isRebuilt = false);

    //  The place in the trace of the first entry at or after cycle; the
    //  trace's size when every entry is before it.
    static size_t     FindCycle  (IDebugTarget & target, uint64_t cycle);

    //  The trace's first cycle when it is after cycle, none otherwise.
    static std::optional<uint64_t>  GetStartAfter (IDebugTarget & target, uint64_t cycle);

    //  The saved text, one line per entry. With isCollapsed, a run of
    //  instructions that repeats straight after itself is written once,
    //  then a line with the number of times it ran again.
    static std::string  FormatLines (const std::vector<TraceRecord> & entries, const TraceColumns & columns, uint64_t base, bool isCollapsed);

    //  FormatLines's text for the entries' first part, added to text, and
    //  the number of entries it covers. Before the last entries, a loop that
    //  can run on past their end is left for the next call.
    static size_t  AppendLines (const std::vector<TraceRecord> & entries, const TraceColumns & columns, uint64_t base, bool isCollapsed, bool isLast, std::string & text);

    static constexpr size_t  kMaxLoopLength = 64;

private:
    static void  Show        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Switch      (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Save        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Mark        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Find        (DebugSession & session, const DebugCommand & command, Reply & reply);

    static HRESULT  GetSaveSpan    (DebugSession & session, const DebugCommand & command, Reply & reply, size_t & outFirst, size_t & outLast);
    static HRESULT  GetHitsSpan    (DebugSession & session, const DebugCommand & command, Reply & reply, size_t & outFirst, size_t & outLast);
    static HRESULT  GetMarksSpan   (DebugSession & session, Reply & reply, size_t & outFirst, size_t & outLast);
    static size_t   GetFramesFirst (IDebugTarget & target, uint64_t frames);

    //  The places in the trace of the newest instructions at an address
    //  breakpoint's addresses, newest first, at most limit of them.
    static std::vector<size_t>  FindHits (IDebugTarget & target, const Breakpoint & breakpoint, size_t limit);

    //  The most entries FindHits reads from the trace at once.
    static constexpr size_t  kHitScanChunk = 65'536;

    //  The progress a search reports to, null for none, and the instructions
    //  searched and matches found before it began.
    struct FindWatch
    {
        TraceFindProgress  * progress = nullptr;
        uint64_t             offset   = 0;
        size_t               found    = 0;
    };

    static TraceSearchStatus  WaitForSearch (IDebugTarget                           & target,
                                             std::chrono::steady_clock::time_point    deadline,
                                             const FindWatch                        & watch,
                                             size_t                                 & outIndex);
    static std::string        GetGoOnText      (const DebugCommand & command, std::optional<uint64_t> cycle);
    static std::string        GetLongerText    (const DebugCommand & command, uint32_t seconds);
    static std::string        GetNoneFoundText (const DebugCommand & command, size_t found, DebugProcessor processor);
    static ProcessorAddress   GetWriteAddress  (const IDebugTarget & target, Word address, DebugProcessor processor);
    static size_t             GetRepeats       (const std::vector<TraceRecord> & entries, size_t first, size_t length);
};
