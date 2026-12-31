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

void WatchpointTable::SetAccessPc (Word pc)
{
    if (m_suppression.has_value() && m_suppression->pc != pc)
    {
        m_suppression.reset();
    }

    m_accessPc = pc;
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

int WatchpointTable::Add (WatchAccess access, Word first, Word last, WatchMode mode, const Expression & condition)
{
    Watchpoint  entry;



    entry.id        = m_nextId++;
    entry.access    = access;
    entry.first     = first;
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
    if (!entry.log.empty() && m_context != nullptr)
    {
        m_logs.push_back (BreakpointTable::FormatLog (entry.id, entry.log, *m_context));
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

bool WatchpointTable::TryMatchBefore (Word pc, const AccessPrediction & prediction, WatchHit & hit)
{
    for (const PredictedTouch & touch : prediction.touches)
    {
        for (Watchpoint & entry : m_entries)
        {
            bool                    isInRange = touch.address >= entry.first && touch.address <= entry.last;
            std::optional<int32_t>  conditionValue;
            std::string             error;



            if (!entry.enabled || entry.mode != WatchMode::Before || !isInRange || !IsTouchMatch (entry.access, touch.access))
            {
                continue;
            }

            if (!IsConditionMet (entry.condition, touch.address, std::nullopt, conditionValue, error))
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
            hit.address        = touch.address;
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
    WatchHit                & outHit) const
{
    WatchAccess             access = WatchAccess::Write;
    std::optional<int32_t>  conditionValue;
    std::string             error;



    for (const PredictedTouch & touch : prediction.touches)
    {
        for (const Watchpoint & entry : m_entries)
        {
            bool  isInRange = touch.address >= entry.first && touch.address <= entry.last;



            if (!entry.enabled || !entry.stops || entry.mode != WatchMode::Before || !isInRange || !IsTouchMatch (entry.access, touch.access))
            {
                continue;
            }

            if (IsConditionMet (entry.condition, touch.address, std::nullopt, conditionValue, error))
            {
                access = (entry.access != WatchAccess::ReadWrite) ? entry.access
                       : (touch.access == PredictedAccess::Read) ? WatchAccess::Read
                       :                                           WatchAccess::Write;
                outHit = WatchHit { entry.id, touch.address, 0, std::nullopt, access, 0, WatchMode::Before, conditionValue };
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
    Word                  address,
    Byte                  value,
    BusAccess             access,
    std::optional<Byte>   previous,
    WatchHit            & outHit) const
{
    WatchAccess             watched        = (access == BusAccess::Read) ? WatchAccess::Read : WatchAccess::Write;
    std::optional<Byte>     replaced       = (access == BusAccess::Write) ? previous : std::nullopt;
    std::optional<int32_t>  conditionValue;
    std::string             error;
    int                     id             = 0;
    bool                    isHit          = false;



    for (const Watchpoint & entry : m_entries)
    {
        bool  isInRange = address >= entry.first && address <= entry.last;



        if (!entry.enabled || !entry.stops || entry.mode != WatchMode::After || !isInRange || !IsAccessMatch (entry.access, access))
        {
            continue;
        }

        if (IsConditionMet (entry.condition, address, value, conditionValue, error))
        {
            id    = entry.id;
            isHit = true;
            break;
        }
    }

    if (!isHit && access == BusAccess::Write && m_valueBreakpoints != nullptr && m_context != nullptr)
    {
        isHit = m_valueBreakpoints->TryFindStopOnWrite (address, value, *m_context, id, conditionValue);
    }

    if (isHit)
    {
        outHit = WatchHit { id, address, value, replaced, watched, 0, WatchMode::After, conditionValue };
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SuppressAfterStopFor
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SuppressAfterStopFor (Word pc, Word first, Word last)
{
    m_suppression = Suppression { pc, first, last };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::IsSuppressed
//
////////////////////////////////////////////////////////////////////////////////

bool WatchpointTable::IsSuppressed (Word address) const
{
    return m_suppression.has_value()          &&
           m_suppression->pc == m_accessPc    &&
           address >= m_suppression->first    &&
           address <= m_suppression->last;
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
    WatchedPages  pages = {};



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

        for (int page = entry.first >> kPageShift; page <= (entry.last >> kPageShift); ++page)
        {
            pages[page] = true;
        }
    }

    if (m_valueBreakpoints == nullptr)
    {
        return pages;
    }

    for (const Breakpoint & entry : m_valueBreakpoints->GetAll())
    {
        if (!entry.enabled || entry.kind != BreakpointKind::MemoryValue)
        {
            continue;
        }

        for (int page = entry.first >> kPageShift; page <= (entry.last >> kPageShift); ++page)
        {
            pages[page] = true;
        }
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
    WatchAccess             watched        = (access == BusAccess::Read) ? WatchAccess::Read : WatchAccess::Write;
    std::optional<Byte>     replaced       = (access == BusAccess::Write) ? previous : std::nullopt;
    std::optional<int32_t>  conditionValue;
    std::string             error;
    int                     hitId          = 0;
    bool                    isHit          = false;
    bool                    isSuppressed   = IsSuppressed (address);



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

    if (access == BusAccess::Read && TryConsumeCpuOwnRead (address))
    {
        return;
    }

    for (Watchpoint & entry : m_entries)
    {
        if (isSuppressed || !entry.enabled || entry.mode != WatchMode::After || address < entry.first || address > entry.last || !IsAccessMatch (entry.access, access))
        {
            continue;
        }

        if (!IsConditionMet (entry.condition, address, value, conditionValue, error))
        {
            NoteFailure (entry, error);
            continue;
        }

        ++entry.hits;
        NoteLog (entry);

        if (entry.stops && !isHit)
        {
            RecordHit (WatchHit { entry.id, address, value, replaced, watched, m_accessPc, WatchMode::After, conditionValue }, access);
            isHit = true;
        }
    }

    if (access != BusAccess::Write || m_valueBreakpoints == nullptr || m_context == nullptr)
    {
        return;
    }

    if (m_valueBreakpoints->TryMatchWrite (address, value, *m_context, hitId, conditionValue))
    {
        RecordHit (WatchHit { hitId, address, value, replaced, watched, m_accessPc, WatchMode::After, conditionValue }, access);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable::SetCpuOwnReads
//
////////////////////////////////////////////////////////////////////////////////

void WatchpointTable::SetCpuOwnReads (Word pc, Word length, std::optional<Word> storeTarget)
{
    m_fetchPc     = pc;
    m_fetchesLeft = (Byte) ((1u << length) - 1);
    m_storeTarget = storeTarget;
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

bool WatchpointTable::TryConsumeCpuOwnRead (Word address)
{
    static constexpr Word  kMaxLength = 8;
    Word                   offset     = (Word) (address - m_fetchPc);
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

    if (m_storeTarget == address)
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
    if (!m_pendingHit.has_value() || ShouldReplace (hit.address, access))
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
    const Expression        & condition,
    Word                      address,
    std::optional<Byte>       value,
    std::optional<int32_t>  & conditionValue,
    std::string             & error) const
{
    conditionValue.reset();
    error.clear();

    if (condition.IsEmpty())
    {
        return true;
    }

    return m_context != nullptr && ConditionContext::IsMet (condition, *m_context, address, value, conditionValue, error);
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

bool WatchpointTable::ShouldReplace (Word address, BusAccess access) const
{
    return access == BusAccess::Write && m_pendingHit.has_value() && m_pendingHit->address == address;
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
    if (m_target != nullptr)
    {
        m_target->SetWatchedPages (GetWatchedPages());
    }
}
