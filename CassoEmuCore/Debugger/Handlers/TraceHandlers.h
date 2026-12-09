#pragma once

#include "Debugger/IDebugCommandHandler.h"
#include "Debugger/ITraceHistory.h"

class DebugSession;
class IDebugTarget;
class TraceFindProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlers
//
//  HISTORY: ON and OFF switch the target's instruction trace, SAVE writes
//  a span of entries, or the window kept in memory, to a file, and HISTORY [first [count]] reports a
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

    //  The most instructions HISTORY SAVE writes for a span; --trace records
    //  a longer run.
    static constexpr size_t    kMaxSpan      = 5'000'000;

    //  The seconds HISTORY FIND searches for without a LIMIT.
    static constexpr uint32_t  kFindSeconds  = 10;

    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    //  Fills each entry's instruction text and symbols.
    static void       Describe   (DebugSession & session, std::vector<TraceRecord> & entries);

    //  The count entries from the place in the trace first, without the
    //  command.
    static TraceData  MakeWindow (DebugSession & session, size_t first, size_t count);

    //  The place in the trace of the first entry at or after cycle; the
    //  trace's size when every entry is before it.
    static size_t     FindCycle  (IDebugTarget & target, uint64_t cycle);

    //  The trace's first cycle when it is after cycle, none otherwise.
    static std::optional<uint64_t>  GetStartAfter (IDebugTarget & target, uint64_t cycle);

private:
    static void  Show        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Switch      (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Save        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  GetSaveSpan (DebugSession & session, const DebugCommand & command, size_t & outFirst, size_t & outLast);
    static void  Find        (DebugSession & session, const DebugCommand & command, Reply & reply);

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
    static std::string        GetGoOnText   (const DebugCommand & command, uint64_t cycle);
};
