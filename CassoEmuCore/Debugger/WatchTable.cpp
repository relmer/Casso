#include "Pch.h"

#include "Debugger/WatchTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchItem::SplitWidth
//
////////////////////////////////////////////////////////////////////////////////

int WatchItem::SplitWidth (const std::string & text, std::string & base)
{
    char  last  = text.empty() ? '\0' : (char) std::tolower ((unsigned char) text.back());
    bool  isCut = text.size() > 2 && text[text.size() - 2] == '.' && (last == 'b' || last == 'w' || last == 's');



    base = isCut ? text.substr (0, text.size() - 2) : text;

    return !isCut ? 0 : (last == 'b') ? 1 : (last == 'w') ? 2 : kTextWidth;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchItem::SplitProcessor
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugProcessor> WatchItem::SplitProcessor (const std::string & text, std::string & base)
{
    static constexpr std::pair<std::string_view, DebugProcessor>  kPrefixes[] = { { "Z80:", DebugProcessor::Z80 }, { "M6502:", DebugProcessor::M6502 } };
    size_t                                                        first       = std::min (text.size(), text.find_first_not_of (" \t"));



    base = text;

    for (const auto & [prefix, processor] : kPrefixes)
    {
        if (_strnicmp (text.c_str() + first, prefix.data(), prefix.size()) == 0)
        {
            base = text.substr (first + prefix.size());
            return processor;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::Add
//
////////////////////////////////////////////////////////////////////////////////

bool WatchTable::TryChangeId (int from, int to)
{
    WatchItem  existing;
    auto       found = std::ranges::find_if (m_items, [from] (const WatchItem & item) { return item.id == from; });



    if (found == m_items.end() || (from != to && TryFind (to, existing)))
    {
        return false;
    }

    found->id = to;
    std::sort (m_items.begin(), m_items.end(), [] (const WatchItem & a, const WatchItem & b) { return a.id < b.id; });
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::Add
//
////////////////////////////////////////////////////////////////////////////////

int WatchTable::Add (const DebugAddress & address, DebugProcessor processor)
{
    WatchItem  item;



    item.id        = m_nextId++;
    item.address   = address.GetAddress();
    item.space     = address;
    item.processor = processor;
    m_items.push_back (item);
    return item.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::AddBasic
//
////////////////////////////////////////////////////////////////////////////////

int WatchTable::AddBasic (const std::string & name)
{
    WatchItem  item;



    item.id        = m_nextId++;
    item.basicName = name;
    item.kind      = WatchItem::Kind::Basic;
    m_items.push_back (item);
    return item.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::AddTyped
//
//  The item as resolved, given the next id.
//
////////////////////////////////////////////////////////////////////////////////

int WatchTable::AddTyped (WatchItem item)
{
    item.id = m_nextId++;
    m_items.push_back (item);
    return item.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::AddAt
//
////////////////////////////////////////////////////////////////////////////////

int WatchTable::AddAt (int id, const DebugAddress & address)
{
    WatchItem  item;



    for (WatchItem & existing : m_items)
    {
        if (existing.id == id)
        {
            existing.address = address.GetAddress();
            existing.space   = address;
            existing.enabled = true;
            return id;
        }
    }

    item.id      = id;
    item.address = address.GetAddress();
    item.space   = address;
    m_items.push_back (item);
    std::sort (m_items.begin(), m_items.end(), [] (const WatchItem & a, const WatchItem & b) { return a.id < b.id; });
    m_nextId = std::max (m_nextId, id + 1);
    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::TryClear
//
////////////////////////////////////////////////////////////////////////////////

bool WatchTable::TryClear (int id)
{
    size_t  removed = std::erase_if (m_items, [id] (const WatchItem & item) { return item.id == id; });



    return removed > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::ClearAll
//
////////////////////////////////////////////////////////////////////////////////

void WatchTable::ClearAll()
{
    m_items.clear();
    m_nextId = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::TrySetEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool WatchTable::TrySetEnabled (int id, bool enabled)
{
    bool  isFound = false;



    for (WatchItem & item : m_items)
    {
        if (item.id == id)
        {
            item.enabled = enabled;
            isFound      = true;
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::TrySetLevel
//
////////////////////////////////////////////////////////////////////////////////

bool WatchTable::TrySetLevel (int id, ProjectLevel level)
{
    auto  found = std::ranges::find_if (m_items, [id] (const WatchItem & item) { return item.id == id; });



    if (found != m_items.end())
    {
        found->level = level;
    }

    return found != m_items.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable::TryFind
//
////////////////////////////////////////////////////////////////////////////////

bool WatchTable::TryFind (int id, WatchItem & item) const
{
    for (const WatchItem & candidate : m_items)
    {
        if (candidate.id == id)
        {
            item = candidate;
            return true;
        }
    }

    return false;
}
