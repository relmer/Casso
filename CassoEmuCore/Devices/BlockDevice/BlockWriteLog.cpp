#include "Pch.h"

#include "Devices/BlockDevice/BlockWriteLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Append
//
//  A replay of history makes the writes the log already has, and later
//  keyframes need the entries after them, so a write that matches its entry
//  changes nothing. A write that differs begins another future: the entries
//  from its version on are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Append (uint64_t version, uint32_t block, const Content & content)
{
    std::lock_guard<std::mutex>  guard (m_lock);
    auto                         found  = std::lower_bound (m_entries.begin(), m_entries.end(), version, [] (const Entry & entry, uint64_t wanted) { return entry.version < wanted; });
    bool                         isSame = found != m_entries.end() && found->version == version && found->block == block && *found->content == *content;



    if (isSame || version <= m_baseVersion)
    {
        return;
    }

    m_entries.erase (found, m_entries.end());
    m_entries.push_back (Entry { version, block, content });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Resolve
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::Resolve (uint64_t version, WrittenBlocks & outWritten) const
{
    HRESULT                      hr     = S_OK;
    std::lock_guard<std::mutex>  guard (m_lock);
    bool                         hasIt  = version >= m_baseVersion && version <= GetLast();
    WrittenBlocks                written;



    CBREx (hasIt, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    written = m_base;

    for (const Entry & entry : m_entries)
    {
        if (entry.version > version)
        {
            break;
        }

        written[entry.block] = entry.content;
    }

    outWritten = std::move (written);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::FoldTo
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::FoldTo (uint64_t version)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    if (version <= m_baseVersion)
    {
        return;
    }

    while (!m_entries.empty() && m_entries.front().version <= version)
    {
        m_base[m_entries.front().block] = std::move (m_entries.front().content);
        m_entries.pop_front();
    }

    m_baseVersion = version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Reset
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Reset (const WrittenBlocks & written, uint64_t baseVersion)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_base        = written;
    m_baseVersion = baseVersion;
    m_entries.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::GetBaseVersion
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockWriteLog::GetBaseVersion() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return m_baseVersion;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::GetLastVersion
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockWriteLog::GetLastVersion() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return GetLast();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::GetEntryCount
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockWriteLog::GetEntryCount() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return m_entries.size();
}
