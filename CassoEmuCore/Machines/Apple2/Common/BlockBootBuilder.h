#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/DirectBootBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockBootBuilder
//
//  A block device's disk, such as an 800K 3.5-inch disk, that boots a
//  supplied binary with no operating system on it.
//
//  A block device's boot firmware reads block 0 into $0800 and jumps to $0801
//  with the slot times 16 in X, as it does for a ProDOS disk. Block 0 is a
//  loader that reads the payload from block 1 on, one block to two pages,
//  through the slot's ProDOS block driver, whose entry is $Cn00 plus the
//  byte at $CnFF. Then it jumps to the payload's entry. Nothing else is on
//  the disk.
//
////////////////////////////////////////////////////////////////////////////////

class BlockBootBuilder
{
public:
    static constexpr size_t  kBlockSize        = 512;
    static constexpr size_t  k800KBlocks       = 1600;

    //  The loader is in $0800-$08FF while it runs; the rest of block 0, from
    //  $0900, is free for the payload. At $C000, memory ends.
    static constexpr Word    kLowestLoadAddress = 0x0900;
    static constexpr Word    kMemoryCeiling     = 0xC000;

    //  The image, `blocks` blocks in ProDOS order. A payload the loader can't
    //  load fails, with the reason in outRefusal, as DirectBootBuilder::Build
    //  does. outImage is assigned only once every check passes.
    static HRESULT  Build (const std::vector<Byte> & payload,
                           const DirectBootSpec    & spec,
                           size_t                    blocks,
                           std::vector<Byte>       & outImage,
                           std::string             & outRefusal);

    //  Offsets into block 0 that a build fills in.
    static constexpr size_t  kBlockCountOffset = 0xF0;
    static constexpr size_t  kLoadPageOffset   = 0xF1;
    static constexpr size_t  kFirstBlockOffset = 0xF2;
    static constexpr size_t  kEntryLowOffset   = 0x46;
    static constexpr size_t  kEntryHighOffset  = 0x47;
};
