#include "Pch.h"

#include "Debugger/DataBlockTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Add
//
////////////////////////////////////////////////////////////////////////////////

DataBlockEntry DataBlockTable::Add (const std::string & name, const DebugAddress & firstAt, Word last, DataBlockKind kind, int perLine, ProjectLevel level)
{
    DataBlockEntry  entry;
    Word            first = firstAt.GetAddress();



    if (last < first)
    {
        return entry;
    }

    entry.name    = name.empty() ? MakeName (kind, first) : name;
    entry.first   = first;
    entry.last    = last;
    entry.space   = firstAt;
    entry.kind    = kind;
    entry.perLine = perLine;
    entry.level   = level;

    Insert (entry);
    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Insert
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::Insert (const DataBlockEntry & entry)
{
    if (entry.last < entry.first)
    {
        return;
    }

    for (auto & entries : std::span (m_levels).subspan ((size_t) entry.level))
    {
        RemoveSameSpace (entries, entry);
    }

    m_levels[(size_t) entry.level].push_back (entry);
    std::ranges::sort (m_levels[(size_t) entry.level], {}, &DataBlockEntry::first);
    Combine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Remove
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::Remove (const DebugAddress & first, Word last)
{
    for (Entries & level : m_levels)
    {
        RemoveFrom (level, first.GetAddress(), last, [this, &first] (const DataBlockEntry & entry)
        {
            return first.IsCurrentView() ? IsShownAt (entry, std::max (first.GetAddress(), entry.first)) : entry.space.IsInScope (first);
        });
    }

    Combine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::RemoveSameSpace
//
//  A block's range, from the blocks in its bank alone.
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::RemoveSameSpace (Entries & entries, const DataBlockEntry & block)
{
    RemoveFrom (entries, block.first, block.last, [&block] (const DataBlockEntry & entry) { return entry.space.IsSameSpace (block.space); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::RemoveFrom
//
//  A block inside the range goes; one straddling an end is trimmed; one
//  that contains the range is split around it, both halves keeping the
//  name. A range that ends before it begins covers nothing. A block in
//  another bank stays.
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::RemoveFrom (Entries & entries, Word first, Word last, const std::function<bool (const DataBlockEntry & entry)> & isInScope)
{
    Entries  kept;



    if (last < first)
    {
        return;
    }

    for (const DataBlockEntry & entry : entries)
    {
        DataBlockEntry  head = entry;
        DataBlockEntry  tail = entry;



        if (entry.last < first || entry.first > last || !isInScope (entry))
        {
            kept.push_back (entry);
            continue;
        }

        if (entry.first < first)
        {
            head.last = (Word) (first - 1);
            kept.push_back (head);
        }

        if (entry.last > last)
        {
            tail.first = (Word) (last + 1);
            kept.push_back (tail);
        }
    }

    entries = std::move (kept);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Combine
//
//  Each level's blocks over the ones of the levels outside it.
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::Combine()
{
    m_entries = m_levels[0];

    for (size_t level = 1; level < m_levels.size(); level++)
    {
        for (const DataBlockEntry & entry : m_levels[level])
        {
            RemoveSameSpace (m_entries, entry);
            m_entries.push_back (entry);
        }
    }

    std::ranges::sort (m_entries, {}, &DataBlockEntry::first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Clear
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::Clear()
{
    m_levels = {};
    m_entries.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::ClearLevel
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::ClearLevel (ProjectLevel level)
{
    m_levels[(size_t) level].clear();
    Combine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::TrySetLevel
//
////////////////////////////////////////////////////////////////////////////////

bool DataBlockTable::TrySetLevel (Word address, ProjectLevel level)
{
    DataBlockEntry  shown;
    Entries         moved;



    if (!TryFindAt (address, shown))
    {
        return false;
    }

    //  The whole block, which an inner level's block may cover part of.
    for (const DataBlockEntry & entry : m_levels[(size_t) shown.level])
    {
        if (address >= entry.first && address <= entry.last && entry.space.IsSameSpace (shown.space))
        {
            moved.push_back (entry);
        }
    }

    for (DataBlockEntry & entry : moved)
    {
        RemoveSameSpace (m_levels[(size_t) shown.level], entry);
        entry.level = level;
        Insert (entry);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::TryFindAt
//
////////////////////////////////////////////////////////////////////////////////

bool DataBlockTable::TryFindAt (Word address, DataBlockEntry & entry) const
{
    for (const DataBlockEntry & candidate : m_entries)
    {
        if (address >= candidate.first && address <= candidate.last && IsShownAt (candidate, address))
        {
            entry = candidate;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::IsShownAt
//
//  The resolver is called only for a block in a bank, so a machine without
//  banks never calls it.
//
////////////////////////////////////////////////////////////////////////////////

bool DataBlockTable::IsShownAt (const DataBlockEntry & entry, Word address) const
{
    return entry.space.IsCurrentView() || !m_view.resolver || entry.space.IsInScope (m_view.resolver (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::MakeName
//
////////////////////////////////////////////////////////////////////////////////

std::string DataBlockTable::MakeName (DataBlockKind kind, Word first)
{
    static constexpr const char  kPrefixes[] = { 'B', 'W', 'A', 'T', 'F' };



    return std::format ("{}_{:04X}", kPrefixes[(int) kind], first);
}
