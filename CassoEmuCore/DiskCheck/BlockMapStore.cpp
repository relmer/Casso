#include "Pch.h"

#include "DiskCheck/BlockMapStore.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::BlockMapStore
//
////////////////////////////////////////////////////////////////////////////////

BlockMapStore::BlockMapStore (std::filesystem::path folder) :
    m_folder (std::move (folder))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::GetDefaultFolder
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path BlockMapStore::GetDefaultFolder()
{
    std::filesystem::path  dataFolder = PathResolver::GetDataFolder();



    return dataFolder.empty() ? std::filesystem::path() : dataFolder / L"BlockMaps";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::FindMap
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapStore::FindMap (const std::vector<Byte> & keyBlocks, BlockMap & outMap)
{
    std::filesystem::path  path    = GetCachePath (keyBlocks);
    std::vector<Byte>      bytes;
    bool                   isFound = false;



    if (path.empty())
    {
        return false;
    }

    {
        std::lock_guard  lock (m_lock);

        ReadWholeFile (path, bytes);
    }

    isFound = !bytes.empty() && Decode (bytes, outMap);

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::ReadWholeFile
//
//  One ReadFile call fills a buffer sized to the file. A file that can't be
//  read leaves `outBytes` empty.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::ReadWholeFile (const std::filesystem::path & path, std::vector<Byte> & outBytes)
{
    HRESULT        hr     = S_OK;
    HANDLE         file   = INVALID_HANDLE_VALUE;
    LARGE_INTEGER  size   = {};
    DWORD          read   = 0;
    BOOL           fOk    = FALSE;



    outBytes.clear();

    file = CreateFileW (path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    CBR (file != INVALID_HANDLE_VALUE);

    fOk = GetFileSizeEx (file, &size);
    CBR (fOk);
    CBR (size.QuadPart > 0 && size.QuadPart < MAXDWORD);

    outBytes.resize ((size_t) size.QuadPart);

    fOk = ReadFile (file, outBytes.data(), (DWORD) size.QuadPart, &read, nullptr);
    CBR (fOk && read == (DWORD) size.QuadPart);

Error:
    if (FAILED (hr))
    {
        outBytes.clear();
    }

    if (file != INVALID_HANDLE_VALUE)
    {
        CloseHandle (file);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::StoreMap
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::StoreMap (const std::vector<Byte> & keyBlocks, const BlockMap & map)
{
    std::vector<Byte>  bytes;
    BlockMapSummary    summary;



    Encode (map, bytes);
    WriteWholeFile (GetCachePath (keyBlocks), bytes);

    BlockMapSummary::Summarize (map, summary);
    StoreSummary (keyBlocks, summary);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::FindSummary
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapStore::FindSummary (const std::vector<Byte> & keyBlocks, BlockMapSummary & outSummary)
{
    std::filesystem::path  path  = GetCachePath (keyBlocks, L".sum");
    std::vector<Byte>      bytes;



    if (path.empty())
    {
        return false;
    }

    {
        std::lock_guard  lock (m_lock);

        ReadWholeFile (path, bytes);
    }

    return !bytes.empty() && DecodeSummary (bytes, outSummary);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::StoreSummary
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::StoreSummary (const std::vector<Byte> & keyBlocks, const BlockMapSummary & summary)
{
    std::vector<Byte>  bytes;



    EncodeSummary (summary, bytes);
    WriteWholeFile (GetCachePath (keyBlocks, L".sum"), bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::WriteWholeFile
//
//  Does nothing for an empty path.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::WriteWholeFile (const std::filesystem::path & path, const std::vector<Byte> & bytes)
{
    std::error_code  error;



    if (path.empty())
    {
        return;
    }

    {
        std::lock_guard  lock (m_lock);
        std::ofstream    out;

        std::filesystem::create_directories (m_folder, error);

        out.open (path, std::ios::binary | std::ios::trunc);
        out.write ((const char *) bytes.data(), (std::streamsize) bytes.size());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::EncodeSummary
//
//  The roles are a byte each and the first files a long each, copied whole.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::EncodeSummary (const BlockMapSummary & summary, std::vector<Byte> & outBytes)
{
    size_t  at    = 0;
    size_t  count = summary.roles.size();



    outBytes.clear();

    PutLong (outBytes, s_kSummary);
    PutLong (outBytes, s_kVersion);
    PutLong (outBytes, (uint32_t) summary.fileSystem);
    PutText (outBytes, summary.volumeName);
    PutLong (outBytes, summary.fileCount);
    PutLong (outBytes, (uint32_t) count);

    at = outBytes.size();
    outBytes.resize (at + count + count * sizeof (int32_t));

    for (size_t i = 0; i < count; i++)
    {
        outBytes[at + i] = (Byte) summary.roles[i];
    }

    memcpy (outBytes.data() + at + count, summary.owners.data(), count * sizeof (int32_t));

    PutLong (outBytes, (uint32_t) summary.files.size());

    for (const std::wstring & file : summary.files)
    {
        PutText (outBytes, file);
    }

    PutLong (outBytes, (uint32_t) summary.shared.size());

    for (const auto & [block, text] : summary.shared)
    {
        PutLong (outBytes, block);
        PutText (outBytes, text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::DecodeSummary
//
//  False for bytes of another format or version, or cut short.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapStore::DecodeSummary (const std::vector<Byte> & bytes, BlockMapSummary & outSummary)
{
    Reader    reader { bytes };
    size_t    count  = 0;
    size_t    shared = 0;
    uint32_t  block  = 0;



    outSummary = BlockMapSummary();

    if (GetLong (reader) != s_kSummary || GetLong (reader) != s_kVersion)
    {
        return false;
    }

    outSummary.fileSystem = (BlockFileSystem) GetLong (reader);
    outSummary.volumeName = GetText (reader);
    outSummary.fileCount  = GetLong (reader);
    count                 = GetCount (reader);

    if (!reader.isGood || reader.at + count + count * sizeof (int32_t) > bytes.size())
    {
        return false;
    }

    outSummary.roles.resize  (count);
    outSummary.owners.resize (count);

    for (size_t i = 0; i < count; i++)
    {
        outSummary.roles[i] = (SectorRole) bytes[reader.at + i];
    }

    memcpy (outSummary.owners.data(), bytes.data() + reader.at + count, count * sizeof (int32_t));
    reader.at += count + count * sizeof (int32_t);

    outSummary.files.resize (GetCount (reader));

    for (std::wstring & file : outSummary.files)
    {
        file = GetText (reader);
    }

    shared = GetCount (reader);

    for (size_t i = 0; i < shared && reader.isGood; i++)
    {
        block                    = GetLong (reader);
        outSummary.shared[block] = GetText (reader);
    }

    return reader.isGood && reader.at == bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::Encode
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::Encode (const BlockMap & map, std::vector<Byte> & outBytes)
{
    outBytes.clear();

    PutLong (outBytes, s_kMagic);
    PutLong (outBytes, s_kVersion);
    PutLong (outBytes, (uint32_t) map.fileSystem);
    PutText (outBytes, map.volumeName);
    PutText (outBytes, map.bootLoader);
    PutLong (outBytes, (map.hasFreeMap ? 1u : 0u) | (map.isCatalogComplete ? 2u : 0u) | (map.hasBrokenChains ? 4u : 0u));
    PutLong (outBytes, map.allocationStart);
    PutLong (outBytes, map.blocksPerAllocation);

    PutLong (outBytes, (uint32_t) map.blocks.size());

    for (const BlockMapEntry & entry : map.blocks)
    {
        PutLong (outBytes, ((uint32_t) entry.role << 16) | (uint32_t) entry.structure);
        PutLong (outBytes, entry.tree);
        PutLong (outBytes, entry.node);
        PutLong (outBytes, (uint32_t) entry.owners.size());

        for (int owner : entry.owners)
        {
            PutLong (outBytes, (uint32_t) owner);
        }
    }

    PutLong (outBytes, (uint32_t) map.files.size());

    for (const std::wstring & file : map.files)
    {
        PutText (outBytes, file);
    }

    PutLong (outBytes, (uint32_t) map.entries.size());

    for (const BlockFileEntry & entry : map.entries)
    {
        PutText (outBytes, entry.name);
        PutLong (outBytes, (uint32_t) entry.parent);
        PutLong (outBytes, (entry.isDirectory ? 0x10000u : 0u) | ((uint32_t) entry.storage << 8) | entry.type);
        PutLong (outBytes, entry.aux);
        PutLong (outBytes, entry.eof);
        PutLong (outBytes, entry.keyBlock);
        PutLong (outBytes, entry.entryBlock);
        PutLong (outBytes, entry.blocksUsed);
        PutLong (outBytes, ((uint32_t) entry.date << 16) | entry.time);
    }

    PutLong (outBytes, (uint32_t) map.counts.size());

    for (const BlockCount & count : map.counts)
    {
        PutLong (outBytes, count.keyBlock);
        PutLong (outBytes, count.offset);
        PutLong (outBytes, (uint32_t) count.recorded);
        PutLong (outBytes, (uint32_t) count.actual);
        PutLong (outBytes, count.isFreeCount ? 1u : 0u);
        PutText (outBytes, count.what);
        PutText (outBytes, count.finding);
    }

    PutLongs (outBytes, map.catalogNodes);
    PutLongs (outBytes, map.extentsNodes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::Decode
//
//  False for bytes of another format or version, or cut short.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapStore::Decode (const std::vector<Byte> & bytes, BlockMap & outMap)
{
    Reader    reader { bytes };
    uint32_t  flags  = 0;
    uint32_t  packed = 0;
    size_t    count  = 0;
    size_t    owners = 0;



    outMap = BlockMap();

    if (GetLong (reader) != s_kMagic || GetLong (reader) != s_kVersion)
    {
        return false;
    }

    outMap.fileSystem          = (BlockFileSystem) GetLong (reader);
    outMap.volumeName          = GetText (reader);
    outMap.bootLoader          = GetText (reader);
    flags                      = GetLong (reader);
    outMap.hasFreeMap          = (flags & 1) != 0;
    outMap.isCatalogComplete   = (flags & 2) != 0;
    outMap.hasBrokenChains     = (flags & 4) != 0;
    outMap.allocationStart     = GetLong (reader);
    outMap.blocksPerAllocation = GetLong (reader);

    count = GetCount (reader);
    outMap.blocks.resize (count);

    for (size_t i = 0; i < count && reader.isGood; i++)
    {
        BlockMapEntry &  entry = outMap.blocks[i];

        packed          = GetLong (reader);
        entry.role      = (SectorRole) (packed >> 16);
        entry.structure = (BlockStructure) (packed & 0xFFFF);
        entry.tree      = GetLong (reader);
        entry.node      = GetLong (reader);

        owners = GetCount (reader);

        if (owners != 0)
        {
            entry.owners.resize (owners);

            for (int & owner : entry.owners)
            {
                owner = (int) GetLong (reader);
            }
        }
    }

    outMap.files.resize (GetCount (reader));

    for (std::wstring & file : outMap.files)
    {
        file = GetText (reader);
    }

    outMap.entries.resize (GetCount (reader));

    for (BlockFileEntry & entry : outMap.entries)
    {
        entry.name        = GetText (reader);
        entry.parent      = (int) GetLong (reader);
        packed            = GetLong (reader);
        entry.isDirectory = (packed & 0x10000) != 0;
        entry.storage     = (Byte) (packed >> 8);
        entry.type        = (Byte) packed;
        entry.aux         = GetLong (reader);
        entry.eof         = GetLong (reader);
        entry.keyBlock    = GetLong (reader);
        entry.entryBlock  = GetLong (reader);
        entry.blocksUsed  = GetLong (reader);
        packed            = GetLong (reader);
        entry.date        = (Word) (packed >> 16);
        entry.time        = (Word) packed;
    }

    outMap.counts.resize (GetCount (reader));

    for (BlockCount & each : outMap.counts)
    {
        each.keyBlock    = GetLong (reader);
        each.offset      = GetLong (reader);
        each.recorded    = (int) GetLong (reader);
        each.actual      = (int) GetLong (reader);
        each.isFreeCount = GetLong (reader) != 0;
        each.what        = GetText (reader);
        each.finding     = GetText (reader);
    }

    GetLongs (reader, outMap.catalogNodes);
    GetLongs (reader, outMap.extentsNodes);

    return reader.isGood && reader.at == bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::PutLong
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::PutLong (std::vector<Byte> & ioBytes, uint32_t value)
{
    for (int i = 0; i < 4; i++)
    {
        ioBytes.push_back ((Byte) (value >> (i * 8)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::PutText
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::PutText (std::vector<Byte> & ioBytes, const std::wstring & text)
{
    PutLong (ioBytes, (uint32_t) text.size());

    for (wchar_t ch : text)
    {
        ioBytes.push_back ((Byte) ch);
        ioBytes.push_back ((Byte) (ch >> 8));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::PutLongs
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::PutLongs (std::vector<Byte> & ioBytes, const std::vector<uint32_t> & values)
{
    PutLong (ioBytes, (uint32_t) values.size());

    for (uint32_t value : values)
    {
        PutLong (ioBytes, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::GetLong
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockMapStore::GetLong (Reader & reader)
{
    uint32_t  value = 0;



    if (!reader.isGood || reader.at + 4 > reader.bytes.size())
    {
        reader.isGood = false;
        return 0;
    }

    //  The file is little-endian, as x64 and ARM64 are.
    memcpy (&value, reader.bytes.data() + reader.at, sizeof (value));

    reader.at += 4;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::GetCount
//
//  A count of items that can't be more than the bytes left, so a damaged
//  file doesn't allocate a huge vector.
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockMapStore::GetCount (Reader & reader)
{
    size_t  count = GetLong (reader);



    if (count > reader.bytes.size() - std::min (reader.at, reader.bytes.size()))
    {
        reader.isGood = false;
        count         = 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMapStore::GetText (Reader & reader)
{
    size_t        length = GetCount (reader);
    std::wstring  text;



    if (!reader.isGood || reader.at + length * 2 > reader.bytes.size())
    {
        reader.isGood = false;
        return text;
    }

    text.resize (length);

    for (size_t i = 0; i < length; i++)
    {
        text[i] = (wchar_t) (reader.bytes[reader.at + i * 2] | (reader.bytes[reader.at + i * 2 + 1] << 8));
    }

    reader.at += length * 2;

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::GetLongs
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapStore::GetLongs (Reader & reader, std::vector<uint32_t> & outValues)
{
    outValues.resize (GetCount (reader));

    for (uint32_t & value : outValues)
    {
        value = GetLong (reader);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore::GetCachePath
//
//  Empty with no folder, or when the hash fails.
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path BlockMapStore::GetCachePath (const std::vector<Byte> & keyBlocks, LPCWSTR extension) const
{
    HRESULT      hr = S_OK;
    std::string  hash;



    if (m_folder.empty())
    {
        return std::filesystem::path();
    }

    hr = FullSendDisk::ComputeHash (keyBlocks, hash);

    return SUCCEEDED (hr) ? m_folder / (TextEncoding::NarrowToWide (hash) + extension) : std::filesystem::path();
}
