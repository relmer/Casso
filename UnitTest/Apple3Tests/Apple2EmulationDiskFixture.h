#pragma once

#include "Pch.h"

#include "Machines/Apple3/Apple2EmulationImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationDiskFixture
//
//  A made-up Apple II Emulation disk. Each byte is its page number in block
//  order plus its offset in the page, so a test finds the page a byte came
//  from. The loader's pages also have the instructions an image is recognized
//  by, a saved configuration, the configuration's tables, and a reset vector
//  at the end of each language's ROM.
//
////////////////////////////////////////////////////////////////////////////////

struct Apple2EmulationDiskFixture
{
    static constexpr size_t  kPageBytes      = 0x100;
    static constexpr size_t  kTrackBytes     = 0x1000;
    static constexpr size_t  kApplesoftPage  = 102;
    static constexpr size_t  kIntegerPage    = 43;
    static constexpr size_t  kSerialPage     = 91;
    static constexpr size_t  kCommPage       = 32;
    static constexpr size_t  kGlyphOffset    = 0x0A86;
    static constexpr Word    kResetEntry     = 0xFA62;
    static constexpr Byte    kBaudLow        = 0x18;
    static constexpr Byte    kBaudHigh       = 0x10;
    static constexpr Byte    kLineFeedFlag   = 0x80;
    static constexpr Byte    kDelayFlag      = 0x40;
    static constexpr Byte    kWidthFlag      = 0x01;
    static constexpr Byte    kWidth          = 0x28;

    static constexpr Byte GetByte (size_t page, size_t offset) { return (Byte) (page + offset); }


    //  The disk in block order.
    static std::vector<Byte> MakeBlocks (bool isCommCard = false)
    {
        static constexpr Byte  kHandoff[] = { 0xA9, 0x00, 0x8D, 0xD0, 0xFF, 0xA9, 0xFC, 0x8D, 0xDF, 0xFF };

        std::vector<Byte>  blocks (Apple2EmulationImage::kDiskBytes);



        for (size_t i = 0; i < blocks.size(); i++)
        {
            blocks[i] = GetByte (i / kPageBytes, i % kPageBytes);
        }

        std::ranges::copy (kHandoff, blocks.begin() + 0x056F);

        //  The card, then an index into each table.
        blocks[0x0497] = isCommCard ? 1 : 0;
        blocks[0x0498] = 2;
        blocks[0x0499] = 1;
        blocks[0x049A] = 1;
        blocks[0x049B] = 1;

        blocks[0x04A9 + 2] = kBaudLow;
        blocks[0x04B1 + 2] = kBaudHigh;
        blocks[0x04B9 + 1] = kLineFeedFlag;
        blocks[0x04BB + 1] = kWidthFlag;
        blocks[0x04C0 + 1] = kDelayFlag;
        blocks[0x04C2 + 1] = kWidth;

        for (size_t romPage : { kApplesoftPage, kIntegerPage })
        {
            size_t  vector = romPage * kPageBytes + Apple2EmulationImage::kRomBytes - 4;



            blocks[vector]     = (Byte) (kResetEntry & 0xFF);
            blocks[vector + 1] = (Byte) (kResetEntry >> 8);
        }

        return blocks;
    }


    //  The same disk as an image file has it, in DOS 3.3 sector order.
    static std::vector<Byte> MakeDisk (const std::vector<Byte> & blocks)
    {
        static constexpr Byte  kBlockOrder[] = { 0, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 15 };

        std::vector<Byte>  disk (blocks.size());



        for (size_t track = 0; track < blocks.size() / kTrackBytes; track++)
        {
            for (size_t i = 0; i < std::size (kBlockOrder); i++)
            {
                std::copy_n (blocks.begin() + track * kTrackBytes + i * kPageBytes, kPageBytes,
                             disk.begin() + track * kTrackBytes + kBlockOrder[i] * kPageBytes);
            }
        }

        return disk;
    }


    static std::vector<Byte> MakeDisk (bool isCommCard = false)
    {
        return MakeDisk (MakeBlocks (isCommCard));
    }
};
