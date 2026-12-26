#include "Pch.h"

#include "Devices/BlockDevice/BlockWriteLog.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"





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
    bool                                               hasIt   = HasVersion (version);
    uint64_t                                           upTo    = version;
    auto                                               stretch = FindStretch (version);
    std::vector<std::pair<const Stretch *, uint64_t>>  path;
    WrittenBlocks                                      written;



    CBREx (hasIt, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    path.emplace_back (&stretch->second, upTo);

    while (path.back().first->forkVersion.has_value())
    {
        upTo    = *path.back().first->forkVersion;
        hasIt   = HasVersion (upTo);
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
//  BlockWriteLog::HasVersion
//
////////////////////////////////////////////////////////////////////////////////

bool BlockWriteLog::HasVersion (uint64_t version) const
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
        if (HasVersion (version))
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
//  BlockWriteLog::Export
//
//  Per stretch: its base version, whether it forks and the version it forks
//  from, then the count of its base blocks and each one's number and content,
//  then the count of its entries and each one's version, block and content.
//
//  The attached blocks differ after a load: a file may have the content of
//  the last write by then. So a block that only a later version wrote is in
//  the base too, with its content from before that write.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::Export (const AttachedReader & readAttached, StateWriter & writer) const
{
    HRESULT        hr = S_OK;
    WrittenBlocks  every;



    hr = ReadEveryBlock (readAttached, every);
    CHR (hr);

    writer.WriteUInt32 (static_cast<uint32_t> (m_stretches.size()));

    for (const auto & [key, stretch] : m_stretches)
    {
        WrittenBlocks  base = stretch.base;



        if (!stretch.forkVersion.has_value())
        {
            //  A block the base has already is not replaced.
            base.insert (every.begin(), every.end());
        }

        writer.WriteUInt64 (stretch.baseVersion);
        writer.WriteBool   (stretch.forkVersion.has_value());
        writer.WriteUInt64 (stretch.forkVersion.value_or (0));
        writer.WriteUInt32 (static_cast<uint32_t> (base.size()));

        for (const auto & [block, content] : base)
        {
            writer.WriteUInt32 (block);
            writer.WriteBytes  (content->data(), content->size());
        }

        writer.WriteUInt32 (static_cast<uint32_t> (stretch.entries.size()));

        for (const Entry & entry : stretch.entries)
        {
            writer.WriteUInt64 (entry.version);
            writer.WriteUInt32 (entry.block);
            writer.WriteBytes  (entry.content->data(), entry.content->size());
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::ReadEveryBlock
//
//  The attached content of each block that is anywhere in the log.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::ReadEveryBlock (const AttachedReader & readAttached, WrittenBlocks & outBlocks) const
{
    HRESULT             hr = S_OK;
    std::set<uint32_t>  blocks;



    for (const auto & [key, stretch] : m_stretches)
    {
        for (const auto & [block, content] : stretch.base)
        {
            blocks.insert (block);
        }

        for (const Entry & entry : stretch.entries)
        {
            blocks.insert (entry.block);
        }
    }

    for (uint32_t block : blocks)
    {
        std::vector<Byte>  content (BlockDeviceMedia::kBlockBytes, 0);



        hr = readAttached (block, content);
        CHR (hr);

        outBlocks[block] = std::make_shared<const std::vector<Byte>> (std::move (content));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::Import
//
//  No memory is reserved from a count in the data: a count past the end of
//  the data fails at the first read there.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::Import (StateReader & reader, uint32_t blockCount)
{
    HRESULT        hr    = S_OK;
    uint32_t       count = 0;
    BlockWriteLog  imported;



    reader.ReadUInt32 (count);

    hr = reader.GetResult();
    CHR (hr);

    for (uint32_t i = 0; i < count; i++)
    {
        hr = imported.ImportStretch (reader, blockCount);
        CHR (hr);
    }

    m_stretches = std::move (imported.m_stretches);
    m_revision++;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::ImportStretch
//
//  Adds the next stretch in the data to the log. It begins past every version
//  before it, and a fork is from a version of an earlier stretch.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::ImportStretch (StateReader & reader, uint32_t blockCount)
{
    HRESULT   hr          = S_OK;
    bool      isFork      = false;
    bool      isAscending = false;
    bool      hasSource   = false;
    uint64_t  forkVersion = 0;
    uint32_t  count       = 0;
    Stretch   stretch;



    reader.ReadUInt64 (stretch.baseVersion);
    reader.ReadBool   (isFork);
    reader.ReadUInt64 (forkVersion);
    reader.ReadUInt32 (count);

    hr = reader.GetResult();
    CHR (hr);

    isAscending = m_stretches.empty() || stretch.baseVersion > GetLastVersion();
    CBREx (isAscending, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hasSource = isFork ? (HasVersion (forkVersion) && count == 0) : (forkVersion == 0 && count <= blockCount);
    CBREx (hasSource, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (isFork)
    {
        stretch.forkVersion = forkVersion;
    }

    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t  block = 0;
        Content   content;



        hr = ImportBlock (reader, blockCount, block, content);
        CHR (hr);

        isAscending = stretch.base.empty() || block > stretch.base.rbegin()->first;
        CBREx (isAscending, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        stretch.base[block] = std::move (content);
    }

    reader.ReadUInt32 (count);

    hr = reader.GetResult();
    CHR (hr);

    for (uint32_t i = 0; i < count; i++)
    {
        Entry  entry;



        reader.ReadUInt64 (entry.version);

        hr = ImportBlock (reader, blockCount, entry.block, entry.content);
        CHR (hr);

        isAscending = entry.version > stretch.GetLastVersion();
        CBREx (isAscending, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        stretch.entries.push_back (std::move (entry));
    }

    m_stretches[stretch.baseVersion] = std::move (stretch);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog::ImportBlock
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockWriteLog::ImportBlock (StateReader & reader, uint32_t blockCount, uint32_t & outBlock, Content & outContent)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  bytes (BlockDeviceMedia::kBlockBytes, 0);



    reader.ReadUInt32 (outBlock);
    reader.ReadBytes  (bytes.data(), bytes.size());

    hr = reader.GetResult();
    CHR (hr);

    CBREx (outBlock < blockCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outContent = std::make_shared<const std::vector<Byte>> (std::move (bytes));

Error:
    return hr;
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
