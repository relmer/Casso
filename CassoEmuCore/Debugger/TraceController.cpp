#include "Pch.h"

#include "Debugger/TraceController.h"

#include "Shell/MachineHost.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::~TraceController
//
//  The bus holds this object as its trace sink while the trace is on, so the
//  trace goes off with it.
//
////////////////////////////////////////////////////////////////////////////////

TraceController::~TraceController()
{
    Off();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::On
//
//  Starts a new trace: the ring is emptied and sized, and the bus reports
//  every access here. The bus is switched first, so the first entry already
//  gets its access. A trace already on goes on as it is, entries and all.
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::On()
{
    MemoryBus  & bus = m_host.GetMemoryBus();
    Cpu6502    * cpu = m_host.GetCpu()->GetCpu6502();



    if (m_isOn)
    {
        return;
    }

    bus.SetTraceSink     (this);
    bus.SetTraceAllPages (true);
    cpu->GetTrace().Enable (m_windowLength);

    m_ringFrom   = m_host.GetRunner().GetPosition();
    m_tracedCpu  = cpu;
    m_isOn       = true;
    m_hasEntries = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::Off
//
//  Stops recording and gives the bus back to the watch mask. What the ring
//  holds stays, for HISTORY and HISTORY SAVE.
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::Off()
{
    MemoryBus  & bus = m_host.GetMemoryBus();
    EmuCpu     * cpu = m_host.GetCpu();



    if (!m_isOn)
    {
        return;
    }

    if (cpu != nullptr)
    {
        cpu->GetCpu6502()->GetTrace().Stop();
    }

    bus.SetTraceAllPages (false);
    bus.SetTraceSink     (nullptr);

    m_isOn = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::Clear
//
//  After a machine switch the entries belonged to the old CPU, which went
//  with them. The new CPU's ring is its own -- the --trace capture or a Debug
//  build's look-back -- and is left recording. A state loaded into the same
//  machine has the same CPU, whose ring this trace turned on, so it is
//  stopped here.
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::Clear()
{
    MemoryBus  & bus = m_host.GetMemoryBus();
    EmuCpu     * cpu = m_host.GetCpu();



    if (m_isOn && cpu != nullptr && cpu->GetCpu6502() == m_tracedCpu)
    {
        cpu->GetCpu6502()->GetTrace().Stop();
    }

    m_tracedCpu = nullptr;

    bus.SetTraceAllPages (false);
    bus.SetTraceSink     (nullptr);

    m_isOn       = false;
    m_hasEntries = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::GetSize
//
//  Without history, nothing until the trace has been on: a Debug build has
//  a short ring of its own for the illegal-opcode dump, which is not the
//  debugger's trace.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceController::GetSize() const
{
    std::vector<TraceSpan>  spans;
    uint64_t                total = 0;



    if (m_history == nullptr)
    {
        return m_hasEntries ? m_host.GetCpu()->GetCpu6502()->GetTrace().GetSize() : 0;
    }

    GetSpans (spans);

    for (const TraceSpan & span : spans)
    {
        total += span.to - span.from;
    }

    return (size_t) total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::TryGetRingSpan
//
////////////////////////////////////////////////////////////////////////////////

bool TraceController::TryGetRingSpan (TraceSpan & outSpan) const
{
    const Cpu  * cpu      = (m_host.GetCpu() != nullptr) ? m_host.GetCpu()->GetCpu6502() : nullptr;
    uint64_t     position = m_host.GetRunner().GetPosition();
    bool         isWhole  = false;



    isWhole = m_hasEntries && cpu != nullptr && position >= m_ringFrom && cpu->GetTrace().GetCount() == position - m_ringFrom && cpu->GetTrace().GetSize() > 0;

    if (isWhole)
    {
        outSpan = { position - cpu->GetTrace().GetSize(), position };
    }

    return isWhole;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::GetSpans
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::GetSpans (std::vector<TraceSpan> & outSpans) const
{
    TraceSpan               ring;
    std::vector<TraceSpan>  joined;



    m_history->GetSpans (outSpans);

    if (!TryGetRingSpan (ring))
    {
        return;
    }

    outSpans.push_back (ring);
    std::ranges::sort (outSpans, [] (const TraceSpan & a, const TraceSpan & b) { return a.from < b.from; });

    for (const TraceSpan & span : outSpans)
    {
        if (!joined.empty() && span.from <= joined.back().to)
        {
            joined.back().to = std::max (joined.back().to, span.to);
        }
        else
        {
            joined.push_back (span);
        }
    }

    outSpans = std::move (joined);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::GetWindow
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::GetWindow (size_t first, size_t count, std::vector<TraceRecord> & entries, bool isRebuiltNow) const
{
    const Cpu6502            * cpu    = m_host.GetCpu()->GetCpu6502();
    CpuTrace::Entry            entry  = {};
    std::vector<TraceSpan>     spans;
    uint64_t                   skip   = first;
    uint64_t                   wanted = count;



    entries.clear();

    if (m_history == nullptr)
    {
        size_t  size = GetSize();
        size_t  last = (first < size) ? first + std::min (count, size - first) : first;



        for (size_t index = first; index < last && cpu->GetTrace().TryGetEntry (index, entry); index++)
        {
            entries.push_back (MakeRecord (entry));
        }

        return;
    }

    //  The index counts the instructions the spans cover before it.
    GetSpans (spans);

    for (const TraceSpan & span : spans)
    {
        uint64_t  length = span.to - span.from;
        uint64_t  from   = 0;
        uint64_t  to     = 0;



        if (wanted == 0)
        {
            break;
        }

        if (skip >= length)
        {
            skip -= length;
            continue;
        }

        from   = span.from + skip;
        to     = from + std::min (wanted, length - skip);
        skip   = 0;
        wanted -= to - from;

        AddEntries (from, to, entries, isRebuiltNow);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::AddEntries
//
//  The ring's entries for the positions it has; history's for those before,
//  or entries marked as rebuilding while history's rebuild runs.
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::AddEntries (uint64_t from, uint64_t to, std::vector<TraceRecord> & entries, bool isRebuiltNow) const
{
    const Cpu6502                   * cpu     = m_host.GetCpu()->GetCpu6502();
    TraceSpan                         ring;
    uint64_t                          split   = to;
    std::vector<TraceHistoryEntry>    rebuilt;
    CpuTrace::Entry                   entry   = {};
    uint64_t                          pos     = 0;
    bool                              isReady = false;



    if (TryGetRingSpan (ring))
    {
        split = std::clamp (ring.from, from, to);
    }

    if (split > from)
    {
        isReady = isRebuiltNow ? m_history->TryGetEntriesNow (from, split, rebuilt) : m_history->TryGetEntries (from, split, rebuilt);

        if (isReady)
        {
            for (const TraceHistoryEntry & each : rebuilt)
            {
                TraceRecord  record = MakeRecord (each.entry);



                record.isAvailable = each.isAvailable;
                entries.push_back (record);
            }
        }
        else
        {
            for (pos = from; pos < split; pos++)
            {
                TraceRecord  record;



                record.isAvailable  = false;
                record.isRebuilding = true;
                entries.push_back (record);
            }
        }
    }

    for (pos = split; pos < to && cpu->GetTrace().TryGetEntry ((size_t) (pos - ring.from), entry); pos++)
    {
        entries.push_back (MakeRecord (entry));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::TryFindCycle
//
//  History finds the instruction by its keyframes' cycles, so only the
//  stretch it is in is rebuilt; the ring, newer than history's spans, by a
//  search through its own entries.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceController::TryFindCycle (uint64_t cycle, size_t & outIndex) const
{
    uint64_t                position = UINT64_MAX;
    TraceSpan               ring;



    if (m_history == nullptr)
    {
        return false;
    }

    position = m_history->FindCycle (cycle);

    if (position == UINT64_MAX && TryGetRingSpan (ring))
    {
        const Cpu6502    * cpu   = m_host.GetCpu()->GetCpu6502();
        size_t             low   = 0;
        size_t             high  = (size_t) (ring.to - ring.from);
        CpuTrace::Entry    entry = {};



        while (low < high)
        {
            size_t  mid = low + (high - low) / 2;



            if (cpu->GetTrace().TryGetEntry (mid, entry) && entry.cycles < cycle)
            {
                low = mid + 1;
            }
            else
            {
                high = mid;
            }
        }

        position = (low < (size_t) (ring.to - ring.from)) ? ring.from + low : UINT64_MAX;
    }

    outIndex = GetIndex (position);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::GetIndex
//
//  The place in the trace of the instruction at position: the instructions
//  the spans cover before it. UINT64_MAX, or a position after every span,
//  is the trace's size.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceController::GetIndex (uint64_t position) const
{
    std::vector<TraceSpan>  spans;
    uint64_t                index = 0;



    GetSpans (spans);

    for (const TraceSpan & span : spans)
    {
        if (position < span.to)
        {
            index += (position > span.from) ? position - span.from : 0;
            break;
        }

        index += span.to - span.from;
    }

    return (size_t) index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::GetPosition
//
//  The position of the instruction at a place in the trace; the end of the
//  last span for a place past every one.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t TraceController::GetPosition (size_t index) const
{
    std::vector<TraceSpan>  spans;
    uint64_t                skip     = index;
    uint64_t                position = 0;



    GetSpans (spans);

    for (const TraceSpan & span : spans)
    {
        position = span.to;

        if (skip < span.to - span.from)
        {
            position = span.from + skip;
            break;
        }

        skip -= span.to - span.from;
    }

    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::Search
//
//  History's instructions from first on, rebuilt as the search goes, and
//  then the ring's, newer than history's; without history, the ring's alone.
//
////////////////////////////////////////////////////////////////////////////////

TraceSearchOutcome TraceController::Search (
    size_t                               first,
    const ITraceHistory::MatchFn       & matches,
    const ITraceHistory::ProgressFn    & progress,
    size_t                             & outIndex) const
{
    const Cpu6502       * cpu      = m_host.GetCpu()->GetCpu6502();
    TraceSearchOutcome    outcome  = TraceSearchOutcome::NotFound;
    uint64_t              position = 0;
    uint64_t              found    = 0;
    TraceSpan             ring;
    CpuTrace::Entry       entry    = {};



    if (m_history == nullptr)
    {
        for (size_t index = first; index < GetSize() && cpu->GetTrace().TryGetEntry (index, entry); index++)
        {
            if (matches (entry))
            {
                outIndex = index;
                return TraceSearchOutcome::Found;
            }
        }

        return outcome;
    }

    position = GetPosition (first);
    outcome  = m_history->Search (position, matches, progress, found);

    if (outcome == TraceSearchOutcome::NotFound && TryGetRingSpan (ring))
    {
        for (found = std::max (position, ring.from); found < ring.to && cpu->GetTrace().TryGetEntry ((size_t) (found - ring.from), entry); found++)
        {
            if (matches (entry))
            {
                outcome = TraceSearchOutcome::Found;
                break;
            }
        }
    }

    if (outcome == TraceSearchOutcome::Found)
    {
        outIndex = GetIndex (found);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::StartSearch
//
//  History's stretches, and after them the ring's entries newer than every
//  one, which history searches as one more stretch; without history, the
//  ring's alone.
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::StartSearch (size_t first, bool isForward, const ITraceHistory::MatchFn & matches)
{
    const Cpu6502                  * cpu      = m_host.GetCpu()->GetCpu6502();
    std::vector<TraceSpan>           spans;
    std::vector<CpuTrace::Entry>     tail;
    TraceSpan                        ring;
    uint64_t                         tailFrom = 0;
    uint64_t                         pos      = 0;
    CpuTrace::Entry                  entry    = {};



    if (m_history == nullptr)
    {
        SearchRing (first, isForward, matches);
        return;
    }

    m_history->GetSpans (spans);
    tailFrom = spans.empty() ? 0 : spans.back().to;

    if (TryGetRingSpan (ring) && ring.to > tailFrom)
    {
        tailFrom = std::max (tailFrom, ring.from);

        for (pos = tailFrom; pos < ring.to && cpu->GetTrace().TryGetEntry ((size_t) (pos - ring.from), entry); pos++)
        {
            tail.push_back (entry);
        }
    }

    m_history->StartSearch (GetPosition (first), isForward, matches, std::move (tail), tailFrom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::PollSearch
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::PollSearch (TraceSearchStatus & outStatus, size_t & outIndex)
{
    if (m_history == nullptr)
    {
        outStatus = m_ringSearch;
        outIndex  = (size_t) m_ringSearch.position;
        return;
    }

    m_history->PollSearch (outStatus);

    if (outStatus.outcome == TraceSearchOutcome::Found)
    {
        outIndex = GetIndex (outStatus.position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::CancelSearch
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::CancelSearch()
{
    m_ringSearch = TraceSearchStatus();

    if (m_history != nullptr)
    {
        m_history->CancelSearch();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::SearchRing
//
//  The ring has at most the window length's entries in memory, so the
//  search is done before this returns.
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::SearchRing (size_t first, bool isForward, const ITraceHistory::MatchFn & matches)
{
    const Cpu6502    * cpu   = m_host.GetCpu()->GetCpu6502();
    size_t             size  = GetSize();
    size_t             step  = 0;
    size_t             index = 0;
    CpuTrace::Entry    entry = {};



    m_ringSearch         = TraceSearchStatus();
    m_ringSearch.outcome = TraceSearchOutcome::NotFound;
    m_ringSearch.total   = isForward ? size - std::min (first, size) : std::min (first, size);

    for (step = 0; step < m_ringSearch.total; step++)
    {
        index = isForward ? first + step : first - 1 - step;

        if (cpu->GetTrace().TryGetEntry (index, entry) && matches (entry))
        {
            m_ringSearch.outcome  = TraceSearchOutcome::Found;
            m_ringSearch.position = index;
            m_ringSearch.cycle    = entry.cycles;
            break;
        }
    }

    m_ringSearch.searched = step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::MakeRecord
//
////////////////////////////////////////////////////////////////////////////////

TraceRecord TraceController::MakeRecord (const CpuTrace::Entry & entry)
{
    TraceRecord  record;



    record.cycles        = entry.cycles;
    record.pc            = entry.pc;
    record.opcode        = entry.opcode;
    record.op1           = entry.op1;
    record.op2           = entry.op2;
    record.a             = entry.a;
    record.x             = entry.x;
    record.y             = entry.y;
    record.sp            = entry.sp;
    record.p             = entry.p;
    record.interrupt     = (entry.intr == CpuTrace::kIntrIrq) ? TraceInterrupt::Irq : (entry.intr == CpuTrace::kIntrNmi) ? TraceInterrupt::Nmi : TraceInterrupt::None;
    record.hasAccess     = entry.hasAccess;
    record.accessIsWrite = entry.accessIsWrite;
    record.accessData    = entry.accessData;
    record.accessAddress = entry.accessAddress;
    record.pcSpace       = MakeSpace (entry.pcSpace, entry.pcBank, entry.pc, entry.pcResolved);
    record.accessSpace   = MakeSpace (entry.accessSpace, entry.accessBank, entry.accessAddress, entry.accessResolved);

    return record;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::MakeSpace
//
//  A trace entry's address in its space and bank. An entry from
//  a machine without banks has space 0, the current view.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress TraceController::MakeSpace (Byte space, Byte bank, Word address, Word resolved)
{
    switch ((DebugAddressSpace) space)
    {
    case DebugAddressSpace::System:
        return DebugAddress::MakeSystem (resolved);

    case DebugAddressSpace::Bank:
        return DebugAddress::MakeBank (bank, resolved);

    case DebugAddressSpace::Rom:
        return DebugAddress::MakeRom (resolved);

    default:
        return DebugAddress (address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController::OnWatchedAccess
//
////////////////////////////////////////////////////////////////////////////////

void TraceController::OnWatchedAccess (
    Word                  address,
    Byte                  value,
    BusAccess             access,
    std::optional<Byte>   previous)
{
    UNREFERENCED_PARAMETER (previous);

    if (m_isHostAccess)
    {
        return;
    }

    m_host.GetCpu()->GetCpu6502()->GetTrace().RecordAccess (address, value, access == BusAccess::Write, m_host.GetCpu()->GetPC());
}
