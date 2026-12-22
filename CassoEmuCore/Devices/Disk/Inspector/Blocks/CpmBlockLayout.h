#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Devices/Disk/Inspector/Blocks/BlockMap.h"
#include "Machines/Apple2/Common/CpmDiskParameters.h"

class BlockImage;





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBlockLayout
//
//  The blocks of a CP/M 2.2 volume whose disk parameter block is known, such
//  as a Sider drive's CP/M partitions: CP/M blocks of 1K or more from the
//  volume's first byte, the directory in the first of them. The reserved
//  tracks are outside the volume, ahead of it on the drive.
//  Each 32-byte directory entry is one extent of a file and lists the CP/M
//  blocks of that extent, 16 of a byte each or, on a volume of more than
//  256 blocks, 8 of a word each. CP/M has no free map: a block no extent
//  lists is free.
//
//  The map's units are the volume's 512-byte blocks, and
//  `blocksPerAllocation` is the 512-byte blocks in a CP/M block.
//
//  Only volumes whose sectors are in order are walked: the 140K floppy's
//  interleave is the track inspector's.
//
////////////////////////////////////////////////////////////////////////////////

class CpmBlockLayout
{
public:
    static constexpr uint32_t  kBlockBytes = 512;
    static constexpr uint32_t  kEntryBytes = 32;

    static bool  IsWalkable (const CpmDiskParameters & dpb, uint64_t volumeBytes);
    static void  Walk       (const BlockImage & image, const CpmDiskParameters & dpb, BlockMap & outMap);
    static void  Annotate   (const BlockMap & map, uint32_t block, BlockBytes bytes, vector<BlockField> & outFields);

private:
    static constexpr uint32_t  kUser         = 0;
    static constexpr uint32_t  kName         = 1;
    static constexpr uint32_t  kNameBytes    = 8;
    static constexpr uint32_t  kType         = 9;
    static constexpr uint32_t  kTypeBytes    = 3;
    static constexpr uint32_t  kExtent       = 12;
    static constexpr uint32_t  kExtentHigh   = 14;
    static constexpr uint32_t  kRecords      = 15;
    static constexpr uint32_t  kAllocation   = 16;
    static constexpr uint32_t  kAllocBytes   = 16;
    static constexpr Byte      kErased       = 0xE5;
    static constexpr Byte      kLastUser     = 15;

    static bool          IsFileEntry (const Byte * entry);
    static std::wstring  GetName     (const Byte * entry);
    static Byte          GetByte     (const BlockImage & image, size_t at);
};
