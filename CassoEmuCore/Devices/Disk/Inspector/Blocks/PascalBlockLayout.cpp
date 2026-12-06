#include "Pch.h"

#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/Inspector/Blocks/PascalBlockLayout.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBlockLayout::GetByte
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalBlockLayout::GetByte (const BlockImage & image, size_t at)
{
    return at < image.size() ? image[at] : (Byte) 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBlockLayout::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PascalBlockLayout::GetName (const BlockImage & image, size_t at, uint32_t maxLength)
{
    constexpr Byte  kFirstPrintable = 0x20;
    constexpr Byte  kLastPrintable  = 0x7E;



    std::wstring  name;
    uint32_t      length = std::min<uint32_t> (GetByte (image, at), maxLength);
    uint32_t      i      = 0;
    Byte          ch     = 0;



    for (i = 0; i < length; i++)
    {
        ch    = GetByte (image, at + 1 + i);
        name += (ch >= kFirstPrintable && ch <= kLastPrintable) ? (wchar_t) ch : L'?';
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBlockLayout::IsFound
//
//  A volume entry of first block 0, a last block past the directory's
//  first, kind 0, a name of 1 to 7 characters and a file count no more than
//  kMaxFiles.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalBlockLayout::IsFound (const BlockImage & image, uint32_t & outBlocks)
{
    size_t    at      = kDirectoryBlock * kBlockBytes;
    Byte      length  = GetByte (image, at + kVolumeName);
    Word      last    = GetWord (image, at + kLastBlock);
    bool      isFound = image.size() >= at + kBlockBytes
                     && GetWord (image, at + kFirstBlock) == 0
                     && last > kDirectoryBlock && last <= kDirectoryBlock + kMaxDirectoryBlocks
                     && GetWord (image, at + kKind) == 0
                     && length >= 1 && length <= kVolumeNameMax
                     && GetWord (image, at + kFileCount) <= kMaxFiles;



    outBlocks = isFound ? GetWord (image, at + kVolumeBlocks) : 0;

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBlockLayout::Walk
//
//  An entry with a name of 1 to 15 characters counts toward the directory's
//  file count, and one of them whose blocks don't fit in the volume can't
//  be followed.
//
////////////////////////////////////////////////////////////////////////////////

void PascalBlockLayout::Walk (const BlockImage & image, BlockMap & outMap)
{
    size_t      directory = kDirectoryBlock * kBlockBytes;
    uint32_t    count     = (uint32_t) (image.size() / kBlockBytes);
    uint32_t    last      = std::min<uint32_t> (GetWord (image, directory + kLastBlock), kDirectoryBlock + kMaxDirectoryBlocks);
    uint32_t    recorded  = GetWord (image, directory + kFileCount);
    uint32_t    files     = std::min<uint32_t> (recorded, kMaxFiles);
    uint32_t    total     = GetWord (image, directory + kVolumeBlocks);
    uint32_t    block     = 0;
    uint32_t    i         = 0;
    size_t      at        = 0;
    uint32_t    first     = 0;
    uint32_t    next      = 0;
    uint32_t    end       = 0;
    Byte        length    = 0;
    int         owner     = 0;
    int         entries   = 0;
    BlockCount  mismatch;



    outMap            = BlockMap();
    outMap.fileSystem = BlockFileSystem::Pascal;
    outMap.hasFreeMap = false;
    outMap.volumeName = GetName (image, directory + kVolumeName, kVolumeNameMax);
    outMap.blocks.assign (count, BlockMapEntry());

    for (block = 0; block < std::min<uint32_t> (kDirectoryBlock, count); block++)
    {
        outMap.blocks[block].role      = SectorRole::BootArea;
        outMap.blocks[block].structure = BlockStructure::BootLoader;
        outMap.blocks[block].node      = block;
    }

    for (block = kDirectoryBlock; block < last && block < count; block++)
    {
        outMap.blocks[block].role      = block == kDirectoryBlock ? SectorRole::VtocOrKeyBlock : SectorRole::CatalogOrDirectory;
        outMap.blocks[block].structure = BlockStructure::PascalDirectory;
    }

    for (i = 1; i <= files; i++)
    {
        at     = directory + (size_t) i * kEntryBytes;
        first  = GetWord (image, at + kFirstBlock);
        next   = GetWord (image, at + kLastBlock);
        end    = std::min<uint32_t> (next, count);
        length = GetByte (image, at + kFileName);
        owner  = (int) outMap.files.size();

        if (length >= 1 && length <= kFileNameMax)
        {
            entries++;
            outMap.hasBrokenChains = outMap.hasBrokenChains || next <= first || next > total;
        }

        outMap.files.push_back (GetName (image, at + kFileName, kFileNameMax));
        outMap.entries.push_back (ReadEntry (image, at, kDirectoryBlock + i * kEntryBytes / kBlockBytes));

        for (block = std::max<uint32_t> (first, last); block < end; block++)
        {
            BlockMapEntry  & entry = outMap.blocks[block];

            if (entry.structure == BlockStructure::None)
            {
                entry.role      = SectorRole::FileData;
                entry.structure = BlockStructure::FileData;
                entry.node      = block - first;
            }

            entry.owners.push_back (owner);
        }
    }

    if ((uint32_t) entries != recorded)
    {
        mismatch.keyBlock = kDirectoryBlock;
        mismatch.offset   = kFileCount;
        mismatch.recorded = (int) recorded;
        mismatch.actual   = entries;
        mismatch.what     = L"the directory's file count";
        mismatch.finding  = L"The directory's file count is " + NumberFormat::FormatInteger (recorded) + L", but it has " + NumberFormat::FormatInteger (entries) + (entries == 1 ? L" file" : L" files");

        outMap.counts.push_back (std::move (mismatch));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBlockLayout::ReadEntry
//
//  A file's entry at `at`: its kind as the type, its first block as the key
//  block, its EOF from its blocks and the bytes used in its last block, and
//  its date in Pascal's form.
//
////////////////////////////////////////////////////////////////////////////////

BlockFileEntry PascalBlockLayout::ReadEntry (const BlockImage & image, size_t at, uint32_t entryBlock)
{
    constexpr Word  kKindMask = 0x0F;



    BlockFileEntry  entry;
    uint32_t        first = GetWord (image, at + kFirstBlock);
    uint32_t        next  = GetWord (image, at + kLastBlock);
    uint32_t        last  = GetWord (image, at + kLastByte);



    entry.name       = GetName (image, at + kFileName, kFileNameMax);
    entry.type       = (Byte) (GetWord (image, at + kKind) & kKindMask);
    entry.keyBlock   = first;
    entry.entryBlock = entryBlock;
    entry.blocksUsed = next > first ? next - first : 0;
    entry.eof        = entry.blocksUsed > 0 ? (entry.blocksUsed - 1) * kBlockBytes + std::min (last, kBlockBytes) : 0;
    entry.forkEof[0] = entry.eof;
    entry.date       = GetWord (image, at + kModified);

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBlockLayout::Annotate
//
//  The directory's fields that start in this block. The directory is read
//  as one run from block 2, so an entry that starts in the block before has
//  only its later fields here.
//
////////////////////////////////////////////////////////////////////////////////

void PascalBlockLayout::Annotate (const BlockMap & map, uint32_t block, BlockBytes bytes, vector<BlockField> & outFields)
{
    struct EntryField
    {
        uint32_t  offset;
        uint32_t  length;
        LPCWSTR   label;
        bool      isLink;
        bool      isDate;
    };

    static constexpr EntryField  kVolumeFields[] =
    {
        { kFirstBlock,   2, L"first block",   false, false },
        { kLastBlock,    2, L"directory end", false, false },
        { kKind,         2, L"kind",          false, false },
        { kVolumeName,   8, L"name",          false, false },
        { kVolumeBlocks, 2, L"blocks",        false, false },
        { kFileCount,    2, L"files",         false, false },
        { 18,            2, L"last access",   false, true  },
        { 20,            2, L"last boot",     false, true  },
    };

    static constexpr EntryField  kFileFields[] =
    {
        { kFirstBlock,   2, L"first block",          true,  false },
        { kLastBlock,    2, L"block after the file", false, false },
        { kKind,         2, L"kind",                 false, false },
        { kFileName,    16, L"name",                 false, false },
        { kLastByte,     2, L"bytes in last block",  false, false },
        { kModified,     2, L"modified",             false, true  },
    };

    BlockFieldList         list (bytes, outFields);
    const BlockMapEntry  & entry  = map.blocks[block];
    uint32_t               start  = (block - kDirectoryBlock) * kBlockBytes;
    uint32_t               i      = 0;
    uint32_t               base   = 0;
    uint32_t               files  = 0;
    uint32_t               at     = 0;
    std::wstring           head;



    if (entry.structure == BlockStructure::BootLoader)
    {
        list.AddRun (0, kBlockBytes, entry.node == 0 ? L"Boot loader" : L"Boot loader, second block");
        return;
    }

    if (entry.structure != BlockStructure::PascalDirectory)
    {
        return;
    }

    files = std::min<uint32_t> ((uint32_t) map.files.size(), kMaxFiles);

    for (i = 0; i <= files; i++)
    {
        base = i * kEntryBytes;
        head = i == 0 ? std::wstring (L"Volume: ") : L"Entry " + NumberFormat::FormatInteger (i) + L" " + map.files[i - 1] + L": ";

        for (const EntryField & field : (i == 0 ? std::span<const EntryField> (kVolumeFields) : std::span<const EntryField> (kFileFields)))
        {
            if (base + field.offset < start || base + field.offset >= start + kBlockBytes)
            {
                continue;
            }

            at = base + field.offset - start;

            if (field.isLink)
            {
                list.AddLink (at, head + field.label, map.GetBlockCount());
            }
            else if (field.length == 2)
            {
                list.AddWord (at, head + field.label);

                if (field.isDate)
                {
                    list.MarkLastDate (at);
                }
            }
            else
            {
                list.AddName (at + 1, std::min<uint32_t> (list.GetByte (at), field.length - 1), head + field.label, false);
            }
        }
    }
}
