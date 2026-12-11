#include "Pch.h"

#include "Machines/Apple2/Common/CpmDiskParameters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::kFloppy140K
//
//  The Apple II 140K disk: 4K tracks, 1K blocks, a 64-entry directory in
//  blocks 0 and 1, and three reserved tracks.
//
////////////////////////////////////////////////////////////////////////////////

const CpmDiskParameters CpmDiskParameters::kFloppy140K =
{
    .spt     = 32,
    .bsh     = 3,
    .blm     = 7,
    .exm     = 0,
    .dsm     = 127,
    .drm     = 63,
    .al0     = 0xC0,
    .al1     = 0x00,
    .cks     = 16,
    .off     = 3,
    .hasSkew = true,
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::GetBlockBytes
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CpmDiskParameters::GetBlockBytes() const
{
    return kRecordBytes << bsh;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::GetBlockCount
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CpmDiskParameters::GetBlockCount() const
{
    return (uint32_t) dsm + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::GetEntryCount
//
////////////////////////////////////////////////////////////////////////////////

int CpmDiskParameters::GetEntryCount() const
{
    return (int) drm + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::GetDirectoryBlocks
//
//  AL0 and AL1 are a bit map of the blocks the directory reserves, block 0
//  in the high bit of AL0.
//
////////////////////////////////////////////////////////////////////////////////

int CpmDiskParameters::GetDirectoryBlocks() const
{
    constexpr int  kMapBits  = 16;
    constexpr int  kByteBits = 8;
    uint32_t       map       = ((uint32_t) al0 << kByteBits) | al1;
    int            blocks    = 0;



    for (int bit = 0; bit < kMapBits; bit++)
    {
        blocks += (int) ((map >> bit) & 1);
    }

    return blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::HasWideBlockNumbers
//
//  A volume of more than 256 blocks has 16-bit block numbers, eight to a
//  directory entry.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmDiskParameters::HasWideBlockNumbers() const
{
    constexpr Word  kLastNarrowBlock = 0xFF;



    return dsm > kLastNarrowBlock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters::GetDataStartRecord
//
//  The first 128-byte unit of the directory, past OFF reserved tracks.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CpmDiskParameters::GetDataStartRecord() const
{
    return (uint64_t) off * spt;
}
