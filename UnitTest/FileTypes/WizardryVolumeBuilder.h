#pragma once

#include "Pch.h"
#include "FileTypes/WizardryText.h"
#include "FileTypes/WizardryVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "WizardryScenarioBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolumeBuilder
//
//  A 140K disk in DOS order with the parts of Wizardry V's side A that the
//  experience table needs: the side number, the directory of a 1,600-block
//  volume, SYSTEM.RELOC with the game's segments for side A and one for side
//  B, and DRAGON.DATA's header and zone 7. The amounts are the game's.
//  PutItemNames adds item names to any 140K disk.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryVolumeBuilder
{
public:

    static constexpr size_t  kDiskBytes     = 143360;
    static constexpr int     kDirectory     = 2;
    static constexpr int     kReloc         = 6;
    static constexpr int     kHeaderBlock   = 183;     // block 294 of the volume
    static constexpr int     kTableBlock    = 193;     // block 398 of the volume
    static constexpr int     kVolumeBlocks  = 1600;
    static constexpr int     kTableOffset   = 104;
    static constexpr int     kZoneSizesAt   = 78;
    static constexpr int     kZoneBlocksAt  = 96;


    static void PutByte (std::vector<Byte> & disk, int block, size_t at, int value)
    {
        disk[ProDosSkeleton::GetBlockByteOffset (disk.size(), block + (int) (at / WizardryVolume::kBlockBytes), at % WizardryVolume::kBlockBytes)] = (Byte) value;
    }


    static void PutWord (std::vector<Byte> & disk, int block, size_t at, int value)
    {
        PutByte (disk, block, at,     value & 0xFF);
        PutByte (disk, block, at + 1, (value >> 8) & 0xFF);
    }


    static void PutFile (std::vector<Byte> & disk, int entry, const char * name, int first, int next)
    {
        size_t  at = 26 * (size_t) entry;

        PutWord (disk, kDirectory, at,     first);
        PutWord (disk, kDirectory, at + 2, next);
        PutByte (disk, kDirectory, at + 6, (int) strlen (name));

        for (size_t i = 0; i < strlen (name); i++)
        {
            PutByte (disk, kDirectory, at + 7 + i, name[i]);
        }
    }


    static void PutTable (std::vector<Byte> & disk, int block)
    {
        static constexpr int  s_kAmounts[8][13] =
        {
            { 225405,  800, 1666, 2776, 4626,  7710, 12850, 21416, 35693, 59488,  99146, 165243, 275405 },
            { 294388, 1000, 2083, 3471, 5785,  9641, 16068, 26780, 44633, 74388, 123980, 206633, 344388 },
            { 253083,  900, 1833, 3055, 5091,  8485, 14141, 23568, 39280, 65466, 109110, 181850, 303083 },
            { 211693,  750, 1583, 2638, 4396,  7326, 12210, 20350, 33916, 56526,  94210, 157016, 261693 },
            { 349466, 1200, 2416, 4026, 6710, 11183, 18638, 31063, 51771, 86285, 143808, 239680, 399466 },
            { 357346, 1100, 2215, 3579, 6056, 10248, 17342, 29348, 49665, 84048, 142235, 240705, 407346 },
            { 357346, 1100, 2215, 3579, 6056, 10248, 17342, 29348, 49665, 84048, 142235, 240705, 407346 },
            { 379900, 1100, 2284, 3865, 6540, 11067, 18728, 31693, 53634, 90765, 153602, 259941, 439900 },
        };

        for (size_t kind = 0; kind < 8; kind++)
        {
            for (size_t entry = 0; entry < 13; entry++)
            {
                size_t  at = (kind * 13 + entry) * 6;

                PutWord (disk, block, at,     s_kAmounts[kind][entry] % 10000);
                PutWord (disk, block, at + 2, s_kAmounts[kind][entry] / 10000);
            }
        }
    }


    //  A string in the game's text: its length, then its characters, each a
    //  code of 8 bits from the top of its byte.
    static void PutText (std::vector<Byte> & disk, int block, size_t & ioAt, const std::string & text)
    {
        std::string  symbols = (char) text.size() + text;

        for (char symbol : symbols)
        {
            int  code = 0;

            for (int bit = 0; bit < 8; bit++)
            {
                code |= (((Byte) symbol >> bit) & 1) << (7 - bit);
            }

            PutByte (disk, block, ioAt++, code);
        }
    }


    //  Item names, each an unknown name and a true one, in the first text
    //  block, and a tree whose 256 leaves are all 8 levels down.
    static void PutItemNames (std::vector<Byte> & disk, const std::vector<std::pair<std::string, std::string>> & items)
    {
        constexpr int  kNodes = 255;
        size_t         at     = 0;

        for (int node = 0; node < kNodes; node++)
        {
            int   child  = 2 * node + 1;
            bool  isLeaf = child >= kNodes;

            PutByte (disk, WizardryText::kTreeBlock, (size_t) node,                                isLeaf ? 3 : 0);
            PutByte (disk, WizardryText::kTreeBlock, WizardryText::kTableBytes + (size_t) node,     isLeaf ? child + 1 - kNodes : child + 1);
            PutByte (disk, WizardryText::kTreeBlock, 2 * WizardryText::kTableBytes + (size_t) node, isLeaf ? child - kNodes : child);
        }

        for (const auto & [unknown, name] : items)
        {
            PutText (disk, WizardryText::kFirstTextBlock, at, unknown);
            PutText (disk, WizardryText::kFirstTextBlock, at, name);
        }
    }


    static std::vector<Byte> MakeDisk()
    {
        static constexpr int  s_kReloc[] =
        {
            3,
            1, 8,   0, 0, 61,   154, 61, 22,   194, 83, 102,   390, 185, 25,   416, 210, 47,   531, 257, 3,   540, 260, 1,   701, 261, 6,
            2, 1,   61, 7, 93,
            0
        };

        std::vector<Byte>  disk (kDiskBytes, 0);

        PutWord (disk, 1, 510, 1);

        PutWord (disk, kDirectory, 14, kVolumeBlocks);
        PutWord (disk, kDirectory, 16, 2);
        PutFile (disk, 1, "SYSTEM.RELOC", kReloc, kReloc + 4);
        PutFile (disk, 2, "DRAGON.DATA",  294, 700);

        for (size_t i = 0; i < std::size (s_kReloc); i++)
        {
            PutWord (disk, kReloc, 2 * i, s_kReloc[i]);
        }

        PutWord  (disk, kHeaderBlock, kZoneSizesAt  + 14, 624);
        PutWord  (disk, kHeaderBlock, kZoneBlocksAt + 14, kTableOffset);
        PutTable (disk, kTableBlock);

        return disk;
    }
};
