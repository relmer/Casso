#include "Pch.h"

#include "CassoLink/FullSend/FullSendUsedBlocks.h"

#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/Inspector/Blocks/BlockMapBuilder.h"
#include "Devices/Disk/Inspector/Blocks/BootLoaderId.h"
#include "Devices/Disk/Inspector/Blocks/HfsBlockLayout.h"
#include "Devices/Disk/Inspector/Blocks/ProDosBlockLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks::TryFindMap
//
//  A ProDOS volume has to be as many blocks as the disk, with its map inside
//  it and past the volume directory's first block. An HFS volume's map has to
//  be between the master directory block and the first allocation block, and
//  its allocation blocks have to end where the copy of the master directory
//  block begins, less any part of one that doesn't fit.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendUsedBlocks::TryFindMap (const std::vector<Byte> & image, uint32_t & outFirst, uint32_t & outCount)
{
    constexpr uint32_t          kTailBlocks = 2;     // the copy of the master directory block, and one unused block
    BlockImage                  disk        (image);
    uint32_t                    blocks      = (uint32_t) (image.size() / kBlockBytes);
    uint32_t                    total       = 0;
    uint64_t                    end         = 0;
    uint32_t                    unit        = 0;
    BlockFileSystem             system      = BlockMapBuilder::Detect (disk);
    HfsBlockLayout::Allocation  allocation;
    bool                        isFound     = false;



    outFirst = 0;
    outCount = 0;

    if (system == BlockFileSystem::ProDos && ProDosBlockLayout::IsFound (disk, total))
    {
        outFirst = ProDosBlockLayout::GetBitmapBlock (disk);
        outCount = (total + kMapBits - 1) / kMapBits;
        isFound  = total == blocks && outFirst > ProDosBlockLayout::kKeyBlock && outFirst + outCount <= blocks;
    }
    else if (system == BlockFileSystem::Hfs)
    {
        allocation = HfsBlockLayout::GetAllocation (disk);
        unit       = allocation.bytes / kBlockBytes;
        end        = allocation.firstBlock + (uint64_t) allocation.count * unit + kTailBlocks;
        outFirst   = allocation.bitmapBlock;
        outCount   = (allocation.count + kMapBits - 1) / kMapBits;
        isFound    = unit != 0 && allocation.bytes % kBlockBytes == 0 && allocation.count != 0
                  && end <= blocks && blocks - end < unit
                  && outFirst > HfsBlockLayout::kMdbBlock && outFirst + outCount <= allocation.firstBlock;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks::TryFindUsed
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendUsedBlocks::TryFindUsed (const std::vector<Byte> & image, std::vector<bool> & outUsed)
{
    BlockImage  disk     (image);
    uint32_t    mapFirst = 0;
    uint32_t    mapCount = 0;
    bool        isFound  = TryFindMap (image, mapFirst, mapCount);



    outUsed.assign (image.size() / kBlockBytes, true);

    if (isFound)
    {
        isFound = BlockMapBuilder::Detect (disk) == BlockFileSystem::Hfs ? TryFindUsedHfs    (image, mapFirst, outUsed)
                                                                        : TryFindUsedProDos (image, mapFirst, mapCount, outUsed);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks::TryFindUsedProDos
//
//  A set bit is a free block. The boot blocks, the volume directory's first
//  block, and the map's blocks are always in use, so a map with one of them
//  free is damaged.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendUsedBlocks::TryFindUsedProDos (const std::vector<Byte> & image, uint32_t mapFirst, uint32_t mapCount, std::vector<bool> & outUsed)
{
    uint32_t  blocks  = (uint32_t) outUsed.size();
    bool      isSound = true;



    for (uint32_t block = 0; block < blocks; block++)
    {
        bool  isFixed = block <= ProDosBlockLayout::kKeyBlock || (block >= mapFirst && block < mapFirst + mapCount);

        outUsed[block] = !IsBitSet (image, mapFirst, block);
        isSound        = isSound && (outUsed[block] || !isFixed);
    }

    return isSound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks::TryFindUsedHfs
//
//  A set bit is an allocation block in use. Every block outside the
//  allocation blocks is read.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendUsedBlocks::TryFindUsedHfs (const std::vector<Byte> & image, uint32_t mapFirst, std::vector<bool> & outUsed)
{
    HfsBlockLayout::Allocation  allocation = HfsBlockLayout::GetAllocation (BlockImage (image));
    uint32_t                    unit       = allocation.bytes / kBlockBytes;



    for (uint32_t i = 0; i < allocation.count; i++)
    {
        if (!IsBitSet (image, mapFirst, i))
        {
            std::fill_n (outUsed.begin() + (ptrdiff_t) (allocation.firstBlock + i * unit), unit, false);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks::IsBitSet
//
//  Both file systems have the first block in a byte's high bit.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendUsedBlocks::IsBitSet (const std::vector<Byte> & image, uint32_t mapFirst, uint32_t bit)
{
    constexpr Byte  kFirstBit = 0x80;
    size_t          at        = (size_t) mapFirst * kBlockBytes + bit / kBitsPerByte;



    return (image[at] & (kFirstBit >> (bit % kBitsPerByte))) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks::FindDoubt
//
//  The volume's directories are walked, and each block of a file or of the
//  volume's structures has to be one that was read. A directory that can't be
//  followed to its end, or a count that differs from what is on the disk,
//  could mean a file that wasn't found. A boot loader Casso doesn't recognize
//  may read blocks that aren't in any file.
//
////////////////////////////////////////////////////////////////////////////////

std::string FullSendUsedBlocks::FindDoubt (const std::vector<Byte> & image, const std::vector<bool> & used)
{
    BlockMap     map;
    std::string  doubt;
    bool         isWhole = true;



    BlockMapBuilder::Build (BlockImage (image), map);

    isWhole = map.blocks.size() == used.size() && map.isCatalogComplete && !map.hasBrokenChains && map.counts.empty();

    for (size_t block = 0; isWhole && block < used.size(); block++)
    {
        const BlockMapEntry  & entry = map.blocks[block];

        isWhole = used[block] || (entry.structure == BlockStructure::None && entry.owners.empty() && entry.role == SectorRole::Free);
    }

    if (!isWhole)
    {
        doubt = "its directory doesn't match its list of free blocks";
    }
    else if (map.bootLoader == BootLoaderId::kpszUnknown)
    {
        doubt = "its boot loader isn't one Casso recognizes";
    }

    return doubt;
}
