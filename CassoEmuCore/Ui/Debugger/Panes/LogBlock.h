#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlock
//
//  What a block or a sector in a log is on its disk: the structure it has,
//  the path of its file or directory, and for a bitmap's block, its place in
//  the bitmap. A 5.25-inch disk's sector on a ProDOS volume is half of a
//  block, and `other` has the bytes of the other half, or null for a half
//  that wasn't read. `place` is where on the disk it is, as "Block 412".
//
////////////////////////////////////////////////////////////////////////////////

struct LogBlock
{
    static constexpr int       kWhole       = -1;
    static constexpr uint32_t  kSectorBytes = 256;
    static constexpr uint32_t  kBlockBytes  = 512;

    BlockStructure                            structure = BlockStructure::None;
    std::string                               path;
    uint32_t                                  node      = 0;
    int                                       half      = kWhole;
    std::shared_ptr<const std::vector<Byte>>  other;
    std::wstring                              place;

    bool      operator== (const LogBlock &) const = default;

    bool      IsDos33  () const { return structure == BlockStructure::Dos33Vtoc || structure == BlockStructure::Dos33Catalog || structure == BlockStructure::Dos33TsList; }
    uint32_t  GetSize  () const { return (IsDos33() || half != kWhole) ? kSectorBytes : kBlockBytes; }
};
