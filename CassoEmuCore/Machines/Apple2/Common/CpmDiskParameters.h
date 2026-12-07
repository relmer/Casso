#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpmDiskParameters
//
//  A CP/M 2.2 disk parameter block. SPT is the number of 128-byte units a
//  track, the block size is 128 shifted left by BSH, the volume has DSM + 1
//  blocks and its directory DRM + 1 entries, and OFF is the number of
//  reserved tracks ahead of the directory.
//
//  `hasSkew` is set for the Apple II 140K floppy, whose CP/M sectors are
//  interleaved on the disk and whose block numbers past the data area wrap
//  to the reserved tracks. A volume without it is its blocks in order from
//  the first byte of its buffer.
//
////////////////////////////////////////////////////////////////////////////////

struct CpmDiskParameters
{
    static constexpr uint32_t  kRecordBytes = 128;

    Word  spt     = 0;
    Byte  bsh     = 0;
    Byte  blm     = 0;
    Byte  exm     = 0;
    Word  dsm     = 0;
    Word  drm     = 0;
    Byte  al0     = 0;
    Byte  al1     = 0;
    Word  cks     = 0;
    Word  off     = 0;
    bool  hasSkew = false;

    static const CpmDiskParameters  kFloppy140K;

    uint32_t  GetBlockBytes        () const;
    uint32_t  GetBlockCount        () const;
    int       GetEntryCount        () const;
    int       GetDirectoryBlocks   () const;
    bool      HasWideBlockNumbers  () const;
    uint64_t  GetDataStartRecord   () const;
};
