#include "Pch.h"

#include "Debugger/DataBlockTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Add
//
////////////////////////////////////////////////////////////////////////////////

DataBlockEntry DataBlockTable::Add (const std::string & name, const DebugAddress & firstAt, Word last, DataBlockKind kind, int perLine)
{
    DataBlockEntry  entry;
    Word            first = firstAt.GetAddress();



    if (last < first)
    {
        return entry;
    }

    RemoveWhere (first, last, [&firstAt] (const DataBlockEntry & each) { return each.space.IsSameSpace (firstAt); });

    entry.name    = name.empty() ? MakeName (kind, first) : name;
    entry.first   = first;
    entry.last    = last;
    entry.space   = firstAt;
    entry.kind    = kind;
    entry.perLine = perLine;

    m_entries.push_back (entry);
    std::sort (m_entries.begin(), m_entries.end(), [] (const DataBlockEntry & a, const DataBlockEntry & b) { return a.first < b.first; });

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

    RemoveWhere (entry.first, entry.last, [&entry] (const DataBlockEntry & each) { return each.space.IsSameSpace (entry.space); });
    m_entries.push_back (entry);
    std::sort (m_entries.begin(), m_entries.end(), [] (const DataBlockEntry & a, const DataBlockEntry & b) { return a.first < b.first; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Remove
//
//  A block inside the range goes; one straddling an end is trimmed; one
//  that contains the range is split around it, both halves keeping the
//  name. A range that ends before it begins covers nothing. A block in
//  another bank stays.
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::Remove (const DebugAddress & first, Word last)
{
    RemoveWhere (first.GetAddress(), last, [this, &first] (const DataBlockEntry & entry)
    {
        return first.IsCurrentView() ? IsShownAt (entry, std::max (first.GetAddress(), entry.first)) : entry.space.IsInScope (first);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::RemoveWhere
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::RemoveWhere (Word first, Word last, const std::function<bool (const DataBlockEntry & entry)> & isInScope)
{
    std::vector<DataBlockEntry>  kept;



    if (last < first)
    {
        return;
    }

    for (const DataBlockEntry & entry : m_entries)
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

    m_entries = kept;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable::Clear
//
////////////////////////////////////////////////////////////////////////////////

void DataBlockTable::Clear()
{
    m_entries.clear();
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
