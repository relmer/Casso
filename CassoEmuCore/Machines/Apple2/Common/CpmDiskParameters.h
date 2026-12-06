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
////////////////////////////////////////////////////////////////////////////////

struct CpmDiskParameters
{
    Word  spt = 0;
    Byte  bsh = 0;
    Byte  blm = 0;
    Byte  exm = 0;
    Word  dsm = 0;
    Word  drm = 0;
    Byte  al0 = 0;
    Byte  al1 = 0;
    Word  cks = 0;
    Word  off = 0;
};
