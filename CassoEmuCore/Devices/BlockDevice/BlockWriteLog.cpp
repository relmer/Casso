#include "Pch.h"

#include "Devices/BlockDevice/BlockWriteLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Append
//
//  A replay of history makes the writes the log already has, and later
//  keyframes need the entries after them, so a write that matches its entry
//  changes nothing. A write that differs begins another future: the entries
//  from its version on are dropped. So does one write in place of a group,
//  even one that matches the group's first entry.
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Append (uint64_t version, uint32_t block, const Content & content)
{
    auto  found   = FindVersion (version);
    bool  isGroup = found != m_entries.end() && std::next (found) != m_entries.end() && std::next (found)->version == version;
    bool  isSame  = !isGroup && found != m_entries.end() && found->version == version && found->block == block && *found->content == *content;



    if (isSame || version <= m_baseVersion)
    {
        return;
    }

    m_entries.erase (found, m_entries.end());
    m_entries.push_back (Entry { version, block, content });
    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::AppendGroup
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::AppendGroup (uint64_t version, const WrittenBlocks & written)
{
    if (written.empty() || version <= m_baseVersion)
    {
        return;
    }

    m_entries.erase (FindVersion (version), m_entries.end());

    for (const auto & [block, content] : written)
    {
        m_entries.push_back (Entry { version, block, content });
    }

    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::FindVersion
//
//  The first entry at `version` or past it.
//
////////////////////////////////////////////////////////////////////////////////

std::deque<BlockWriteLog::Entry>::iterator BlockWriteLog::FindVersion (uint64_t version)
{
    return std::lower_bound (m_entries.begin(), m_entries.end(), version, [] (const Entry & entry, uint64_t wanted) { return entry.version < wanted; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Resolve
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::Resolve (uint64_t version, WrittenBlocks & outWritten) const
{
    HRESULT        hr      = S_OK;
    bool           hasIt   = version >= m_baseVersion && version <= GetLastVersion();
    WrittenBlocks  written;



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
    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Reset
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Reset (const WrittenBlocks & written, uint64_t baseVersion)
{
    m_base        = written;
    m_baseVersion = baseVersion;
    m_entries.clear();
    m_revision++;
}
