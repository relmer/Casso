#include "Pch.h"

#include "FileTypes/WizardrySideCache.h"





std::mutex                                      WizardrySideCache::s_lock;
std::map<std::string, WizardrySideCache::Entry> WizardrySideCache::s_entries;
uint64_t                                        WizardrySideCache::s_uses = 0;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySideCache::FindEntry
//
//  The caller has the lock.
//
////////////////////////////////////////////////////////////////////////////////

WizardrySideCache::Entry * WizardrySideCache::FindEntry (const std::string & path, const FileStamp & stamp)
{
    auto  found  = s_entries.find (path);
    bool  isSame = found != s_entries.end() && found->second.stamp.sizeBytes == stamp.sizeBytes && found->second.stamp.modifiedUnix == stamp.modifiedUnix;



    if (!isSame)
    {
        return nullptr;
    }

    found->second.lastUse = ++s_uses;

    return &found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySideCache::Find
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySideCache::Find (const std::string & path, const FileStamp & stamp, std::vector<Byte> & outSectors)
{
    std::lock_guard<std::mutex>    lock  (s_lock);
    Entry                        * entry = FindEntry (path, stamp);



    outSectors.clear();

    if (entry != nullptr)
    {
        outSectors = entry->sectors;
    }

    return entry != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySideCache::Contains
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySideCache::Contains (const std::string & path, const FileStamp & stamp)
{
    std::lock_guard<std::mutex>  lock (s_lock);



    return FindEntry (path, stamp) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySideCache::Store
//
//  The least recently used file is removed past kEntries.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySideCache::Store (const std::string & path, const FileStamp & stamp, const std::vector<Byte> & sectors)
{
    std::lock_guard<std::mutex>  lock (s_lock);



    s_entries[path] = Entry { stamp, sectors, ++s_uses };

    if (s_entries.size() > kEntries)
    {
        s_entries.erase (std::min_element (s_entries.begin(), s_entries.end(), [] (const auto & a, const auto & b) { return a.second.lastUse < b.second.lastUse; }));
    }
}
