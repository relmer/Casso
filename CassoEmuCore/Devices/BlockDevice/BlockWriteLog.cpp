#include "Pch.h"

#include "Devices/BlockDevice/BlockWriteLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Append
//
//  A replay of history makes the writes the log already has, and later
//  keyframes need the entries after them, so a write that matches its entry
//  changes nothing. A write that differs begins another future: the entries
//  of its stretch from its version on are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Append (uint64_t version, uint32_t block, const Content & content)
{
    auto  stretch = FindStretch (version);



    if (stretch == m_stretches.end() || version <= stretch->second.baseVersion)
    {
        return;
    }

    std::deque<Entry>  & entries = stretch->second.entries;
    auto                 found   = std::lower_bound (entries.begin(), entries.end(), version, [] (const Entry & entry, uint64_t wanted) { return entry.version < wanted; });
    bool                 isSame  = found != entries.end() && found->version == version && found->block == block && *found->content == *content;



    if (isSame)
    {
        return;
    }

    entries.erase (found, entries.end());
    entries.push_back (Entry { version, block, content });
    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Resolve
//
//  The stretches from the one with the version back to the one that begins
//  from written blocks, then their entries forward, each up to where the next
//  one forks.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::Resolve (uint64_t version, WrittenBlocks & outWritten) const
{
    HRESULT                                            hr      = S_OK;
    bool                                               hasIt   = Has (version);
    uint64_t                                           upTo    = version;
    auto                                               stretch = FindStretch (version);
    std::vector<std::pair<const Stretch *, uint64_t>>  path;
    WrittenBlocks                                      written;



    CBREx (hasIt, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    path.emplace_back (&stretch->second, upTo);

    while (path.back().first->forkVersion.has_value())
    {
        upTo    = *path.back().first->forkVersion;
        hasIt   = Has (upTo);
        stretch = FindStretch (upTo);

        CBRAEx (hasIt, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        path.emplace_back (&stretch->second, upTo);
    }

    written = path.back().first->base;

    for (auto step = path.rbegin(); step != path.rend(); ++step)
    {
        for (const Entry & entry : step->first->entries)
        {
            if (entry.version > step->second)
            {
                break;
            }

            written[entry.block] = entry.content;
        }
    }

    outWritten = std::move (written);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Has
//
////////////////////////////////////////////////////////////////////////////////

bool BlockWriteLog::Has (uint64_t version) const
{
    auto  stretch = FindStretch (version);



    return stretch != m_stretches.end() && version >= stretch->second.baseVersion && version <= stretch->second.GetLastVersion();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::FoldTo
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::FoldTo (uint64_t version)
{
    auto  found = FindStretch (version);



    if (found == m_stretches.end() || found->second.forkVersion.has_value() || version <= found->second.baseVersion)
    {
        return;
    }

    Stretch  & stretch = found->second;



    while (!stretch.entries.empty() && stretch.entries.front().version <= version)
    {
        stretch.base[stretch.entries.front().block] = std::move (stretch.entries.front().content);
        stretch.entries.pop_front();
    }

    stretch.baseVersion = version;
    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::DropUnused
//
//  A stretch no version needs goes. One that is needed loses the writes past
//  the last version needed in it, and the first stretch is folded to the
//  first one needed.
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::DropUnused (std::span<const uint64_t> versions)
{
    Uses    uses;
    size_t  dropped = 0;



    FindUses (versions, uses);

    dropped = std::erase_if (m_stretches, [&uses] (const auto & stretch) { return !uses.contains (stretch.first); });

    for (auto & [key, stretch] : m_stretches)
    {
        while (stretch.GetLastVersion() > uses[key].highest)
        {
            stretch.entries.pop_back();
            dropped++;
        }
    }

    if (dropped > 0)
    {
        m_revision++;
    }

    JoinForked (uses);

    for (const auto & [key, use] : uses)
    {
        if (m_stretches.contains (key))
        {
            FoldTo (use.lowest);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::FindUses
//
//  A stretch begins after the one it forks from, so going from the last
//  stretch to the first, each one's uses are all found before it adds its
//  fork to an earlier one's.
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::FindUses (std::span<const uint64_t> versions, Uses & outUses) const
{
    auto  addUse = [this, &outUses] (uint64_t version, bool isFork)
    {
        Use  & use = outUses[FindStretch (version)->first];



        use.lowest    = std::min (use.lowest,  version);
        use.highest   = std::max (use.highest, version);
        use.versions += isFork ? 0 : 1;
        use.forks    += isFork ? 1 : 0;
    };



    for (uint64_t version : versions)
    {
        if (Has (version))
        {
            addUse (version, false);
        }
    }

    for (auto stretch = m_stretches.rbegin(); stretch != m_stretches.rend(); ++stretch)
    {
        if (stretch->second.forkVersion.has_value() && outUses.contains (stretch->first))
        {
            addUse (*stretch->second.forkVersion, true);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::JoinForked
//
//  A first stretch needed only for the one fork from it becomes that
//  stretch's written blocks.
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::JoinForked (Uses & uses)
{
    for (auto & [key, stretch] : m_stretches)
    {
        if (!stretch.forkVersion.has_value())
        {
            continue;
        }

        auto  from = FindStretch (*stretch.forkVersion);
        Use   use  = uses[from->first];



        if (from->second.forkVersion.has_value() || use.versions > 0 || use.forks > 1)
        {
            continue;
        }

        FoldTo (*stretch.forkVersion);

        stretch.base = std::move (from->second.base);
        stretch.forkVersion.reset();

        uses.erase        (from->first);
        m_stretches.erase (from);
        m_revision++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Reset
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Reset (const WrittenBlocks & written, uint64_t baseVersion)
{
    m_stretches.clear();

    Begin (written, baseVersion);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Fork
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Fork (uint64_t forkVersion, uint64_t baseVersion)
{
    Stretch  stretch;



    stretch.baseVersion = baseVersion;
    stretch.forkVersion = forkVersion;

    m_stretches[baseVersion] = std::move (stretch);
    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Begin
//
////////////////////////////////////////////////////////////////////////////////

void BlockWriteLog::Begin (const WrittenBlocks & written, uint64_t baseVersion)
{
    Stretch  stretch;



    stretch.baseVersion = baseVersion;
    stretch.base        = written;

    m_stretches[baseVersion] = std::move (stretch);
    m_revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::GetBaseVersion
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockWriteLog::GetBaseVersion() const
{
    return m_stretches.empty() ? 0 : m_stretches.begin()->second.baseVersion;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::GetLastVersion
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockWriteLog::GetLastVersion() const
{
    return m_stretches.empty() ? 0 : m_stretches.rbegin()->second.GetLastVersion();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::GetEntryCount
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockWriteLog::GetEntryCount() const
{
    size_t  count = 0;



    for (const auto & [key, stretch] : m_stretches)
    {
        count += stretch.entries.size();
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::IsUniform
//
//  No write, and one set of written blocks that every stretch begins from.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockWriteLog::IsUniform() const
{
    auto  begun = std::count_if (m_stretches.begin(), m_stretches.end(), [] (const auto & stretch) { return !stretch.second.forkVersion.has_value(); });



    return begun <= 1 && GetEntryCount() == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::FindStretch
//
////////////////////////////////////////////////////////////////////////////////

BlockWriteLog::Stretches::const_iterator BlockWriteLog::FindStretch (uint64_t version) const
{
    auto  after = m_stretches.upper_bound (version);



    return (after == m_stretches.begin()) ? m_stretches.end() : std::prev (after);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::FindStretch
//
////////////////////////////////////////////////////////////////////////////////

BlockWriteLog::Stretches::iterator BlockWriteLog::FindStretch (uint64_t version)
{
    auto  after = m_stretches.upper_bound (version);



    return (after == m_stretches.begin()) ? m_stretches.end() : std::prev (after);
}
