#include "Pch.h"

#include "Config/RealSpeedDiskList.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::Match
//
//  True when the disk is marked. A matching entry takes the disk's path and
//  contents as they are now.
//
////////////////////////////////////////////////////////////////////////////////

bool RealSpeedDiskList::Match (
    const std::string  & path,
    const std::string  & sha256)
{
    std::lock_guard<std::mutex>  guard (m_lock);
    size_t                       index = FindLocked (path, sha256);



    if (index == kNotFound)
    {
        return false;
    }

    m_entries[index].path   = path;
    m_entries[index].sha256 = sha256;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::IsMarked
//
////////////////////////////////////////////////////////////////////////////////

bool RealSpeedDiskList::IsMarked (
    const std::string  & path,
    const std::string  & sha256) const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return FindLocked (path, sha256) != kNotFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::SetMarked
//
//  Adds the disk, or removes every entry it matches.
//
////////////////////////////////////////////////////////////////////////////////

void RealSpeedDiskList::SetMarked (
    const std::string  & path,
    const std::string  & sha256,
    bool                 isMarked)
{
    std::lock_guard<std::mutex>  guard (m_lock);
    size_t                       index = FindLocked (path, sha256);



    if (isMarked && index == kNotFound)
    {
        m_entries.push_back ({ path, sha256 });
    }

    while (!isMarked && index != kNotFound)
    {
        m_entries.erase (m_entries.begin() + (ptrdiff_t) index);
        index = FindLocked (path, sha256);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::GetEntries
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RealSpeedDiskEntry> RealSpeedDiskList::GetEntries() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return m_entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::SetEntries
//
////////////////////////////////////////////////////////////////////////////////

void RealSpeedDiskList::SetEntries (std::vector<RealSpeedDiskEntry> entries)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_entries = std::move (entries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::EntriesToJson
//
//  An array of objects with "path" and "sha256".
//
////////////////////////////////////////////////////////////////////////////////

JsonValue RealSpeedDiskList::EntriesToJson (const std::vector<RealSpeedDiskEntry> & entries)
{
    std::vector<JsonValue>  array;



    for (const RealSpeedDiskEntry & entry : entries)
    {
        std::vector<std::pair<std::string, JsonValue>>  object;



        object.emplace_back ("path",   JsonValue (entry.path));
        object.emplace_back ("sha256", JsonValue (entry.sha256));
        array.emplace_back (JsonValue (std::move (object)));
    }

    return JsonValue (std::move (array));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::EntriesFromJson
//
//  An element that isn't an object, or has neither a path nor a hash, is
//  dropped.
//
////////////////////////////////////////////////////////////////////////////////

void RealSpeedDiskList::EntriesFromJson (
    const JsonValue                  & array,
    std::vector<RealSpeedDiskEntry>  & outEntries)
{
    outEntries.clear();

    for (size_t i = 0; i < array.GetArraySize(); i++)
    {
        const JsonValue     & element = array.GetArrayElement (i);
        RealSpeedDiskEntry    entry;
        HRESULT               hrPath  = S_OK;
        HRESULT               hrHash  = S_OK;



        if (element.GetType() != JsonType::Object)
        {
            continue;
        }

        hrPath = element.GetString ("path",   entry.path);
        hrHash = element.GetString ("sha256", entry.sha256);
        IGNORE_RETURN_VALUE (hrPath, S_OK);
        IGNORE_RETURN_VALUE (hrHash, S_OK);

        if (entry.path.empty() && entry.sha256.empty())
        {
            continue;
        }

        outEntries.push_back (std::move (entry));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList::FindLocked
//
//  The first entry with the path or the hash. An empty path or hash matches
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

size_t RealSpeedDiskList::FindLocked (
    const std::string  & path,
    const std::string  & sha256) const
{
    for (size_t i = 0; i < m_entries.size(); i++)
    {
        bool  isPath = !path.empty()   && m_entries[i].path   == path;
        bool  isHash = !sha256.empty() && m_entries[i].sha256 == sha256;



        if (isPath || isHash)
        {
            return i;
        }
    }

    return kNotFound;
}
