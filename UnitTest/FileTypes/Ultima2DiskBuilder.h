#pragma once

#include "Pch.h"
#include "Machines/Apple2/Common/Ultima2Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima2DiskBuilder
//
//  A player disk with the character sector Ultima II writes to track 4,
//  sector 8: a female dwarf thief at column 18, row 20.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima2DiskBuilder
{
public:

    static std::vector<Byte> MakeDisk()
    {
        static constexpr Byte  kRecord[] =
        {
            0x00, 0x4E, 0x00, 0x01, 0xC3, 0xC1, 0xD3, 0xD3, 0xCF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0xC6, 0x03, 0x02, 0x02, 0x00, 0x25, 0x25, 0x18, 0x22, 0x10, 0x15, 0x04,
            0x00, 0x03, 0x99, 0x02, 0x00, 0x00, 0x04, 0x00, 0x12, 0x14, 0x00, 0xD1,
        };
        std::vector<Byte>  disk (Ultima2Save::kImageBytes, 0);

        std::copy (std::begin (kRecord), std::end (kRecord), disk.begin() + Ultima2Save::kRecordAt);

        return disk;
    }
};
