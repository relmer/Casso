#include "Pch.h"

#include "Debugger/WatchpointTable.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/ConditionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::WatchpointTable
//
////////////////////////////////////////////////////////////////////////////////

WatchpointTable::WatchpointTable (int & nextId) :
    m_nextId (nextId)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetTarget
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetTarget (IDebugTarget * target)
{
    m_target = target;
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetAccessPc
//
//  Called before each instruction. A suppression covers only the instruction
//  it was set for, so moving on to another ends it.
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetAccessPc (Word pc, DebugProcessor processor)
{
    if (m_suppression.has_value() && !IsSuppressingAfterStopAt (pc, processor))
    {
        m_suppression.reset();
    }

    m_accessPc        = pc;
    m_accessProcessor = processor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetValueBreakpoints
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetValueBreakpoints (BreakpointTable * breakpoints)
{
    m_valueBreakpoints = breakpoints;
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::Add
//
////////////////////////////////////////////////////////////////////////////////

int WatchpointTable::Add (WatchAccess access, const DebugAddress & first, Word last, WatchMode mode, const Expression & condition, DebugProcessor processor)
{
    Watchpoint  entry;



    entry.id        = m_nextId++;
    entry.access    = access;
    entry.processor = processor;
    entry.first     = first.GetAddress();
    entry.space     = first;
    entry.last      = last;
    entry.mode      = mode;
    entry.condition = condition;

    m_entries.push_back (entry);
    Publish();
    return entry.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryClear
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryClear (int id)
{
    size_t  removed = std::erase_if (m_entries, [id] (const Watchpoint & entry) { return entry.id == id; });



    Publish();
    return removed > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::ClearAll
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::ClearAll()
{
    m_entries.clear();
    m_pendingHit.reset();
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TrySetEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TrySetEnabled (int id, bool enabled)
{
    bool  isFound = false;



    for (Watchpoint & entry : m_entries)
    {
        if (entry.id == id)
        {
            entry.enabled         = enabled;
            entry.isFailureLogged = false;
            isFound               = true;
        }
    }

    Publish();
    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TrySetFlags
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TrySetName (int id, const std::string & name)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Watchpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->name = name;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TrySetFlags
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TrySetFlags (int id, bool temporary, bool stops)
{
    bool  isFound = false;



    for (Watchpoint & entry : m_entries)
    {
        if (entry.id == id)
        {
            entry.temporary = temporary;
            entry.stops     = stops;
            isFound         = true;
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TrySetLog
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TrySetGroup (int id, const std::string & group)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Watchpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->group = group;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TrySetLog
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TrySetLog (int id, const std::string & log)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Watchpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->log = log;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TrySetLevel
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TrySetLevel (int id, ProjectLevel level)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Watchpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->level = level;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::NoteLog
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::NoteLog (const Watchpoint & entry)
{
    const IDebugExpressionContext  * context = GetContext (entry.processor);



    if (!entry.log.empty() && context != nullptr)
    {
        m_logs.push_back (BreakpointTable::FormatLog (entry.id, entry.log, *context));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::NoteFailure
//
//  Written once until the breakpoint is enabled again.
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::NoteFailure (Watchpoint & entry, const std::string & error)
{
    if (!error.empty() && !entry.isFailureLogged)
    {
        entry.isFailureLogged = true;
        m_logs.push_back (BreakpointTable::FormatFailure (entry.id, entry.condition.text, error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::AddCopy
//
////////////////////////////////////////////////////////////////////////////////

int WatchpointTable::AddCopy (const Watchpoint & entry)
{
    Watchpoint  copy = entry;



    copy.id              = m_nextId++;
    copy.hits            = 0;
    copy.isFailureLogged = false;

    m_entries.push_back (copy);
    Publish();
    return copy.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryChangeId
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryChangeId (int from, int to)
{
    Watchpoint  existing;
    auto  found = std::ranges::find_if (m_entries, [from] (const Watchpoint & entry) { return entry.id == from; });



    if (found == m_entries.end() || (from != to && TryFind (to, existing)))
    {
        return false;
    }

    found->id = to;
    std::sort (m_entries.begin(), m_entries.end(), [] (const Watchpoint & a, const Watchpoint & b) { return a.id < b.id; });
    Publish();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryAdopt
//
//  Inserts an entry under the id it carries, for BPEDIT. Fails if the id is
//  taken.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryAdopt (const Watchpoint & entry)
{
    Watchpoint  existing;



    if (TryFind (entry.id, existing))
    {
        return false;
    }

    m_entries.push_back (entry);
    std::sort (m_entries.begin(), m_entries.end(), [] (const Watchpoint & a, const Watchpoint & b) { return a.id < b.id; });
    Publish();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryFind
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryFind (int id, Watchpoint & entry) const
{
    for (const Watchpoint & candidate : m_entries)
    {
        if (candidate.id == id)
        {
            entry = candidate;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::HasEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::HasEnabled() const
{
    return std::any_of (m_entries.begin(), m_entries.end(), [] (const Watchpoint & entry) { return entry.enabled; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::HasEnabledBefore
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::HasEnabledBefore() const
{
    return std::any_of (m_entries.begin(), m_entries.end(),
                        [] (const Watchpoint & entry) { return entry.enabled && entry.mode == WatchMode::Before; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryMatchBefore
//
//  A predicted read-modify-write matches a read, write or read-write
//  watchpoint; the hit's access is the watchpoint's own where it is single,
//  and Write for a read-write one.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryMatchBefore (Word pc, const AccessPrediction & prediction, WatchHit & hit, DebugProcessor processor)
{
    for (const PredictedTouch & touch : prediction.touches)
    {
        ProcessorAddress  address = GetTouched (touch, processor);



        for (Watchpoint & entry : m_entries)
        {
            bool                    isInRange = address.IsInRange (entry.processor, entry.first, entry.last) && IsInSpace (entry, address);
            std::optional<int32_t>  conditionValue;
            std::string             error;



            if (!entry.enabled || entry.mode != WatchMode::Before || !isInRange || !IsTouchMatch (entry.access, touch.access))
            {
                continue;
            }

            if (!IsConditionMet (entry, *address.Get (entry.processor), std::nullopt, conditionValue, error))
            {
                NoteFailure (entry, error);
                continue;
            }

            ++entry.hits;
            NoteLog (entry);

            if (!entry.stops)
            {
                continue;
            }

            hit.id             = entry.id;
            hit.address        = *address.Get (entry.processor);
            hit.space          = entry.processor;
            hit.processor      = processor;
            hit.value          = 0;
            hit.previous.reset();
            hit.access         = (entry.access == WatchAccess::ReadWrite)
                               ? (touch.access == PredictedAccess::Read ? WatchAccess::Read : WatchAccess::Write)
                               : entry.access;
            hit.accessPc       = pc;
            hit.mode           = WatchMode::Before;
            hit.conditionValue = conditionValue;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryFindStopBefore
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryFindStopBefore (
    const AccessPrediction  & prediction,
    DebugProcessor            processor,
    WatchHit                & outHit) const
{
    WatchAccess             access = WatchAccess::Write;
    std::optional<int32_t>  conditionValue;
    std::string             error;



    for (const PredictedTouch & touch : prediction.touches)
    {
        ProcessorAddress  address = GetTouched (touch, processor);



        for (const Watchpoint & entry : m_entries)
        {
            bool  isInRange = address.IsInRange (entry.processor, entry.first, entry.last) && IsInSpace (entry, address);



            if (!entry.enabled || !entry.stops || entry.mode != WatchMode::Before || !isInRange || !IsTouchMatch (entry.access, touch.access))
            {
                continue;
            }

            if (IsConditionMet (entry, *address.Get (entry.processor), std::nullopt, conditionValue, error))
            {
                access = (entry.access != WatchAccess::ReadWrite) ? entry.access
                       : (touch.access == PredictedAccess::Read) ? WatchAccess::Read
                       :                                           WatchAccess::Write;
                outHit = WatchHit { entry.id, *address.Get (entry.processor), 0, std::nullopt, access, 0, WatchMode::Before, conditionValue, false, processor, entry.processor };
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryFindStopOnAccess
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryFindStopOnAccess (
    const ProcessorAddress  & address,
    Byte                      value,
    BusAccess                 access,
    std::optional<Byte>       previous,
    WatchHit                & outHit) const
{
    WatchAccess             watched        = (access == BusAccess::Read) ? WatchAccess::Read : WatchAccess::Write;
    std::optional<Byte>     replaced       = (access == BusAccess::Write) ? previous : std::nullopt;
    std::optional<int32_t>  conditionValue;
    std::string             error;
    int                     id             = 0;
    bool                    isHit          = false;
    DebugProcessor          space          = DebugProcessor::M6502;
    Breakpoint              breakpoint;



    for (const Watchpoint & entry : m_entries)
    {
        bool  isInRange = address.IsInRange (entry.processor, entry.first, entry.last) && IsInSpace (entry, address);



        if (!entry.enabled || !entry.stops || entry.mode != WatchMode::After || !isInRange || !IsAccessMatch (entry.access, access))
        {
            continue;
        }

        if (IsConditionMet (entry, *address.Get (entry.processor), value, conditionValue, error))
        {
            id    = entry.id;
            space = entry.processor;
            isHit = true;
            break;
        }
    }

    if (!isHit && access == BusAccess::Write && m_valueBreakpoints != nullptr && m_context != nullptr)
    {
        isHit = m_valueBreakpoints->TryFindStopOnWrite (address, value, *m_context, id, conditionValue);

        if (isHit && m_valueBreakpoints->TryFind (id, breakpoint))
        {
            space = breakpoint.processor;
        }
    }

    if (isHit)
    {
        outHit = WatchHit { id, *address.Get (space), value, replaced, watched, 0, WatchMode::After, conditionValue, false, DebugProcessor::M6502, space };
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SuppressAfterStopFor
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SuppressAfterStopFor (Word pc, Word first, Word last, DebugProcessor processor, DebugProcessor space)
{
    m_suppression = Suppression { pc, first, last, processor, space };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::IsSuppressed
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::IsSuppressed (const ProcessorAddress & address) const
{
    return IsSuppressingAfterStopAt (m_accessPc, m_accessProcessor) &&
           address.IsInRange (m_suppression->space, m_suppression->first, m_suppression->last);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::IsTouchMatch
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::IsTouchMatch (WatchAccess watched, PredictedAccess predicted)
{
    return watched == WatchAccess::ReadWrite                                                                        ||
           predicted == PredictedAccess::ReadWrite                                                                  ||
           (watched == WatchAccess::Read  && predicted == PredictedAccess::Read)                                    ||
           (watched == WatchAccess::Write && predicted == PredictedAccess::Write);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::GetWatchedPages
//
//  Every page an enabled after-mode watchpoint's range touches, and the page
//  of every enabled value breakpoint, the stack page while the stack write
//  sink is set, the I/O log's pages while its sink is, and the disk call
//  vectors' pages, and no other.
//
////////////////////////////////////////////////////////////////////////////////

WatchedPages WatchpointTable::GetWatchedPages() const
{
    WatchedPages             pages       = {};
    WatchedPages             z80Pages    = {};
    std::vector<Breakpoint>  noEntries;
    const auto             & breakpoints = (m_valueBreakpoints != nullptr) ? m_valueBreakpoints->GetAll() : noEntries;



    pages[kStackPage] = m_stackWriteSink != nullptr;

    for (size_t page = 0; m_ioLogSink != nullptr && page < pages.size(); ++page)
    {
        pages[page] = pages[page] || m_ioLogPages[page];
    }

    for (Word address : m_vectorBytes)
    {
        pages[address >> kPageShift] = true;
    }

    for (const Watchpoint & entry : m_entries)
    {
        if (!entry.enabled || entry.mode != WatchMode::After)
        {
            continue;
        }

        MarkPages (entry.processor == DebugProcessor::Z80 ? z80Pages : pages, entry.first, entry.last);
    }

    for (const Breakpoint & entry : breakpoints)
    {
        if (!entry.enabled || entry.kind != BreakpointKind::MemoryValue)
        {
            continue;
        }

        MarkPages (entry.processor == DebugProcessor::Z80 ? z80Pages : pages, entry.first, entry.last);
    }

    if (m_target != nullptr)
    {
        m_target->SetWatchedZ80Pages (z80Pages, pages);
    }

    return pages;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::OnWatchedAccess
//
//  The first matching hit since the last ClearPending is kept, except that a
//  write to the pending hit's address replaces it (see ShouldReplace). Every
//  watchpoint that matches counts the access, and the first that stops
//  reports it; a write is then offered to the value breakpoints, which stop
//  as a watchpoint does, after it. The suppression that follows a
//  before-mode stop covers the watchpoints only, not the value breakpoints.
//  The CPU's fetch of the instruction's own bytes, and an indexed store's read
//  of its target, are not reported at all (see SetCpuOwnReads).
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::OnWatchedAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous)
{
    if (m_stackWriteSink != nullptr && access == BusAccess::Write && (address >> kPageShift) == kStackPage)
    {
        m_stackWriteSink (address, value, previous);
    }

    if (m_ioLogSink != nullptr && m_ioLogPages[address >> kPageShift])
    {
        m_ioLogSink (address, value, access);
    }

    if (m_vectorWriteSink != nullptr && access == BusAccess::Write && std::ranges::find (m_vectorBytes, address) != m_vectorBytes.end())
    {
        m_vectorWriteSink();
    }

    //  The stack page is watched for the call record, so this is the usual case
    //  for a program's pushes.
    if (m_entries.empty() && (m_valueBreakpoints == nullptr || m_valueBreakpoints->GetAll().empty()))
    {
        return;
    }

    OnAccess (GetBothAddresses (address, access, m_accessProcessor == DebugProcessor::Z80 || m_fetchProcessor == DebugProcessor::Z80), value, access, previous);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::OnZ80Access
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::OnZ80Access (Word address, Byte value, BusAccess access, std::optional<Byte> previous)
{
    OnAccess (ProcessorAddress (std::nullopt, address), value, access, previous);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::OnAccess
//
//  An access by the processor of the last SetAccessPc, tested against the
//  watchpoints and, for a write, the value breakpoints.
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::OnAccess (const ProcessorAddress & address, Byte value, BusAccess access, std::optional<Byte> previous)
{
    WatchAccess             watched        = (access == BusAccess::Read) ? WatchAccess::Read : WatchAccess::Write;
    std::optional<Byte>     replaced       = (access == BusAccess::Write) ? previous : std::nullopt;
    std::optional<int32_t>  conditionValue;
    std::string             error;
    int                     hitId          = 0;
    bool                    isHit          = false;
    bool                    isSuppressed   = IsSuppressed (address);



    if (access == BusAccess::Read && TryConsumeCpuOwnRead (address))
    {
        return;
    }

    for (Watchpoint & entry : m_entries)
    {
        if (isSuppressed || !entry.enabled || entry.mode != WatchMode::After || !address.IsInRange (entry.processor, entry.first, entry.last) || !IsAccessMatch (entry.access, access) ||
            !IsInSpace (entry, address))
        {
            continue;
        }

        if (!IsConditionMet (entry, *address.Get (entry.processor), value, conditionValue, error))
        {
            NoteFailure (entry, error);
            continue;
        }

        ++entry.hits;
        NoteLog (entry);

        if (entry.stops && !isHit)
        {
            RecordHit (WatchHit { entry.id, *address.Get (entry.processor), value, replaced, watched, m_accessPc, WatchMode::After, conditionValue, false, m_accessProcessor, entry.processor }, access);
            isHit = true;
        }
    }

    if (access != BusAccess::Write || m_valueBreakpoints == nullptr || m_context == nullptr)
    {
        return;
    }

    //  A Breakpoint is slow to construct, and most writes match none.
    if (m_valueBreakpoints->TryMatchWrite (address, value, *m_context, hitId, conditionValue))
    {
        Breakpoint  breakpoint;



        m_valueBreakpoints->TryFind (hitId, breakpoint);
        RecordHit (WatchHit { hitId, *address.Get (breakpoint.processor), value, replaced, watched, m_accessPc, WatchMode::After, conditionValue, false, m_accessProcessor, breakpoint.processor }, access);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::GetBothAddresses
//
//  Both processors' addresses of the memory the bus accessed at an address. The
//  Z80's is found only when something compares it.
//
////////////////////////////////////////////////////////////////////////////////

ProcessorAddress WatchpointTable::GetBothAddresses (Word address, BusAccess access, bool isZ80Read) const
{
    ProcessorAddress  both       = address;
    bool              isCompared = m_hasZ80Entry || isZ80Read;
    Word              z80Address = 0;



    if (isCompared && m_target != nullptr && m_target->TryGetZ80Address (address, access, z80Address))
    {
        both.z80 = z80Address;
    }

    return both;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::GetTouched
//
//  Both processors' addresses of the memory a predicted access is to.
//
////////////////////////////////////////////////////////////////////////////////

ProcessorAddress WatchpointTable::GetTouched (const PredictedTouch & touch, DebugProcessor processor) const
{
    ProcessorAddress  both;
    Word              address = 0;



    if (processor == DebugProcessor::M6502)
    {
        return GetBothAddresses (touch.address, touch.access == PredictedAccess::Read ? BusAccess::Read : BusAccess::Write, false);
    }

    both.z80 = touch.address;

    if (m_target != nullptr && m_target->TryGet6502Address (touch.address, address))
    {
        both.m6502 = address;
    }

    return both;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::HasZ80Entry
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::HasZ80Entry() const
{
    auto  isZ80 = [] (const auto & entry) { return entry.processor == DebugProcessor::Z80; };



    return std::ranges::any_of (m_entries, isZ80) || (m_valueBreakpoints != nullptr && std::ranges::any_of (m_valueBreakpoints->GetAll(), isZ80));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::MarkPages
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::MarkPages (WatchedPages & pages, Word first, Word last)
{
    for (int page = first >> kPageShift; page <= (last >> kPageShift); ++page)
    {
        pages[page] = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetCpuOwnReads
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetCpuOwnReads (Word pc, Word length, std::optional<Word> storeTarget, DebugProcessor processor)
{
    m_fetchPc        = pc;
    m_fetchProcessor = processor;
    m_fetchesLeft    = (Byte) ((1u << length) - 1);
    m_storeTarget    = storeTarget;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::TryConsumeCpuOwnRead
//
//  Each instruction byte is fetched once, and the store's own read happens
//  once, so a later read of the same address in the same instruction is the
//  program's.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::TryConsumeCpuOwnRead (const ProcessorAddress & address)
{
    static constexpr Word  kMaxLength = 8;
    std::optional<Word>    read       = address.Get (m_fetchProcessor);
    Word                   offset     = read.has_value() ? (Word) (*read - m_fetchPc) : kMaxLength;
    Byte                   bit        = 0;



    if (offset < kMaxLength)
    {
        bit = (Byte) (1u << offset);
    }

    if ((m_fetchesLeft & bit) != 0)
    {
        m_fetchesLeft = (Byte) (m_fetchesLeft & ~bit);
        return true;
    }

    if (m_storeTarget.has_value() && m_storeTarget == read)
    {
        m_storeTarget.reset();
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::RecordHit
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::RecordHit (const WatchHit & hit, BusAccess access)
{
    if (!m_pendingHit.has_value() || ShouldReplace (hit, access))
    {
        m_pendingHit = hit;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::IsConditionMet
//
//  A watchpoint with no IF expression always meets it. One with an
//  expression and no context to evaluate it in never does.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::IsConditionMet (
    const Watchpoint        & entry,
    Word                      address,
    std::optional<Byte>       value,
    std::optional<int32_t>  & conditionValue,
    std::string             & error) const
{
    const IDebugExpressionContext  * context = GetContext (entry.processor);



    conditionValue.reset();
    error.clear();

    if (entry.condition.IsEmpty())
    {
        return true;
    }

    return context != nullptr && ConditionContext::IsMet (entry.condition, *context, address, value, conditionValue, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::ShouldReplace
//
//  A write to the address already pending replaces the pending hit, whether
//  that hit was the pre-read of a store or an earlier write; a read never
//  replaces anything.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::ShouldReplace (const WatchHit & hit, BusAccess access) const
{
    return access == BusAccess::Write && m_pendingHit.has_value() && m_pendingHit->address == hit.address && m_pendingHit->space == hit.space;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::IsAccessMatch
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::IsAccessMatch (WatchAccess watched, BusAccess actual)
{
    return watched == WatchAccess::ReadWrite                                ||
           (watched == WatchAccess::Read  && actual == BusAccess::Read)     ||
           (watched == WatchAccess::Write && actual == BusAccess::Write);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetStackWriteSink
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetStackWriteSink (StackWriteSink sink)
{
    m_stackWriteSink = std::move (sink);
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetIoLogSink
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetIoLogSink (IoLogSink sink, const WatchedPages & pages)
{
    m_ioLogSink  = std::move (sink);
    m_ioLogPages = pages;
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetVectorBytes
//
//  The pages are published again only when the bytes change, since the
//  session sets them at every stop.
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetVectorBytes (const std::vector<Word> & bytes)
{
    if (bytes != m_vectorBytes)
    {
        m_vectorBytes = bytes;
        Publish();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::Publish
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::Publish()
{
    m_hasZ80Entry = HasZ80Entry();

    if (m_target != nullptr)
    {
        m_target->SetWatchedPages (GetWatchedPages());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::IsInSpace
//
//  An entry in the current view matches its addresses in every bank. One in
//  a bank or space matches only when the access resolves there.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::IsInSpace (const Watchpoint & entry, const ProcessorAddress & address) const
{
    if (entry.space.IsCurrentView())
    {
        return true;
    }

    return m_target != nullptr && address.m6502.has_value() && entry.space.IsInScope (m_target->ResolveCurrentView (*address.m6502));
}




