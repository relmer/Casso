#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/Inspector/Blocks/CpmBlockLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout::GetByte
//
////////////////////////////////////////////////////////////////////////////////

Byte CpmBlockLayout::GetByte (const BlockImage & image, size_t at)
{
    return at < image.size() ? image[at] : (Byte) 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout::IsWalkable
//
//  A parameter block with in-order sectors whose CP/M blocks are whole
//  512-byte blocks and fit in the volume.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmBlockLayout::IsWalkable (const CpmDiskParameters & dpb, uint64_t volumeBytes)
{
    uint32_t  blockBytes = dpb.GetBlockBytes();



    return !dpb.hasSkew && blockBytes >= kBlockBytes && blockBytes % kBlockBytes == 0
        && dpb.GetDirectoryBlocks() > 0 && (uint64_t) dpb.GetBlockCount() * blockBytes <= volumeBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout::IsFileEntry
//
//  A user number of 0 to 15. An erased entry is $E5, and 16 to 31 and the
//  values past them are other systems' labels and time stamps.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmBlockLayout::IsFileEntry (const Byte * entry)
{
    return entry[kUser] <= kLastUser;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout::GetName
//
//  The name and type, with the attribute bits in their high bits removed, as
//  NAME.TYP, preceded by the user number when it isn't 0.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CpmBlockLayout::GetName (const Byte * entry)
{
    constexpr Byte  kCharMask       = 0x7F;
    constexpr Byte  kFirstPrintable = 0x20;



    std::wstring  name;
    std::wstring  type;
    uint32_t      i  = 0;
    Byte          ch = 0;



    for (i = 0; i < kNameBytes; i++)
    {
        ch    = (Byte) (entry[kName + i] & kCharMask);
        name += ch >= kFirstPrintable ? (wchar_t) ch : L'?';
    }

    for (i = 0; i < kTypeBytes; i++)
    {
        ch    = (Byte) (entry[kType + i] & kCharMask);
        type += ch >= kFirstPrintable ? (wchar_t) ch : L'?';
    }

    name.erase (name.find_last_not_of (L' ') + 1);
    type.erase (type.find_last_not_of (L' ') + 1);

    if (!type.empty())
    {
        name += L"." + type;
    }

    if (entry[kUser] != 0)
    {
        name = NumberFormat::FormatInteger (entry[kUser]) + L":" + name;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout::Walk
//
//  Every extent of a file, by its user number and name, adds its blocks to
//  the one file. A block number past the volume's last block can't be
//  followed.
//
////////////////////////////////////////////////////////////////////////////////

void CpmBlockLayout::Walk (const BlockImage & image, const CpmDiskParameters & dpb, BlockMap & outMap)
{
    std::map<std::wstring, int>  owners;
    uint32_t                     count              = (uint32_t) (image.size() / kBlockBytes);
    uint32_t                     per                = dpb.GetBlockBytes() / kBlockBytes;
    uint32_t                     blocks             = dpb.GetBlockCount();
    uint32_t                     dirBlocks          = (uint32_t) dpb.GetDirectoryBlocks();
    uint32_t                     entries            = (uint32_t) dpb.GetEntryCount();
    bool                         isWide             = dpb.HasWideBlockNumbers();
    uint32_t                     pointers           = isWide ? kAllocBytes / 2 : kAllocBytes;
    uint32_t                     block              = 0;
    uint32_t                     i                  = 0;
    uint32_t                     k                  = 0;
    uint32_t                     cpmBlock           = 0;
    uint32_t                     unit               = 0;
    Byte                         entry[kEntryBytes] = {};
    size_t                       at                 = 0;
    std::wstring                 name;
    int                          owner              = 0;



    outMap                     = BlockMap();
    outMap.fileSystem          = BlockFileSystem::Cpm;
    outMap.hasFreeMap          = false;
    outMap.volumeName          = L"CP/M volume";
    outMap.blocksPerAllocation = per;
    outMap.blocks.assign (count, BlockMapEntry());

    for (block = 0; block < dirBlocks * per && block < count; block++)
    {
        outMap.blocks[block].role      = SectorRole::CatalogOrDirectory;
        outMap.blocks[block].structure = BlockStructure::CpmDirectory;
    }

    for (i = 0; i < entries; i++)
    {
        at = (size_t) i * kEntryBytes;

        for (k = 0; k < kEntryBytes; k++)
        {
            entry[k] = GetByte (image, at + k);
        }

        if (!IsFileEntry (entry))
        {
            continue;
        }

        name = GetName (entry);

        if (auto found = owners.find (name); found != owners.end())
        {
            owner = found->second;
        }
        else
        {
            owner         = (int) outMap.files.size();
            owners[name]  = owner;
            outMap.files.push_back (name);
        }

        for (k = 0; k < pointers; k++)
        {
            cpmBlock = isWide ? (uint32_t) (entry[kAllocation + k * 2] | (entry[kAllocation + k * 2 + 1] << 8))
                              : entry[kAllocation + k];

            if (cpmBlock == 0)
            {
                continue;
            }

            if (cpmBlock >= blocks || cpmBlock < dirBlocks)
            {
                outMap.hasBrokenChains = true;
                continue;
            }

            for (unit = cpmBlock * per; unit < (cpmBlock + 1) * per && unit < count; unit++)
            {
                BlockMapEntry  & mapped = outMap.blocks[unit];

                if (mapped.structure == BlockStructure::None)
                {
                    mapped.role      = SectorRole::FileData;
                    mapped.structure = BlockStructure::FileData;
                    mapped.node      = unit - cpmBlock * per;
                }

                if (std::find (mapped.owners.begin(), mapped.owners.end(), owner) == mapped.owners.end())
                {
                    mapped.owners.push_back (owner);
                }

                if (mapped.owners.size() > 1)
                {
                    mapped.role = SectorRole::CrossLinked;
                }
            }
        }
    }

    outMap.CompleteEntries();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout::Annotate
//
//  The directory entries in this block, 16 of them in each 512-byte block.
//
////////////////////////////////////////////////////////////////////////////////

void CpmBlockLayout::Annotate (const BlockMap & map, uint32_t block, BlockBytes bytes, vector<BlockField> & outFields)
{
    constexpr uint32_t  kEntriesPerBlock = kBlockBytes / kEntryBytes;



    BlockFieldList         list (bytes, outFields);
    const BlockMapEntry  & mapped  = map.blocks[block];
    uint32_t               first   = block * kEntriesPerBlock;
    uint32_t               i       = 0;
    uint32_t               at      = 0;
    std::wstring           head;



    if (mapped.structure != BlockStructure::CpmDirectory)
    {
        return;
    }

    for (i = 0; i < kEntriesPerBlock; i++)
    {
        at   = i * kEntryBytes;
        head = L"Entry " + NumberFormat::FormatInteger (first + i + 1);

        if (list.GetByte (at + kUser) == kErased)
        {
            list.AddRun (at, kEntryBytes, head + L": erased");
            continue;
        }

        head += L": ";

        list.AddByte (at + kUser,      head + L"user");
        list.AddName (at + kName,      kNameBytes, head + L"name", true);
        list.AddName (at + kType,      kTypeBytes, head + L"type", true);
        list.AddByte (at + kExtent,    head + L"extent");
        list.AddByte (at + kExtentHigh, head + L"extent, high");
        list.AddByte (at + kRecords,   head + L"record count");
        list.AddRun  (at + kAllocation, kAllocBytes, head + L"blocks");
    }
}
