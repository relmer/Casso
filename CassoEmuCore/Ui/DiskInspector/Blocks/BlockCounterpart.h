#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCounterpart
//
//  A block's counterpart in the other image while comparing. A block of a
//  file is matched to the block with the same number in the same fork of
//  the file with the same path, without case: its key block, its index
//  blocks in order, or its data block. A block no file covers is matched
//  to the same number. Block numbers are the volume's. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockCounterpart
{
public:
    static constexpr uint32_t  kNoBlock = BlockMap::kNoBlock;

    //  The counterpart in `to` of `block` in `from`, or kNoBlock when its
    //  file isn't in `to` or is shorter there.
    static uint32_t  Find (const BlockMap & from, const BlockMap & to, uint32_t block);

    //  The entry in `to` with the path of `from`'s entry, or -1.
    static int  FindFile (const BlockMap & from, int file, const BlockMap & to);
};
