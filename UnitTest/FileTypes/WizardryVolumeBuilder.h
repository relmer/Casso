#pragma once

#include "Pch.h"
#include "FileTypes/WizardryItemRecords.h"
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
//  PutItemNames adds item names to any 140K disk, and PutItemRecords adds item
//  records to this one.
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
    static constexpr int     kItemsBlock    = 185;     // block 390 of the volume
    static constexpr int     kItemsOffset   = 96;

    //  An item record's words that aren't 0, by their offset.
    using ItemWords = std::map<size_t, int>;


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


    //  The code of a length and the bytes after it, low bit first: a 1 for 0,
    //  and for any other byte a 0 and its 8 bits, from the top.
    static std::vector<Byte> Encode (const std::vector<Byte> & bytes)
    {
        std::vector<bool>  bits;
        std::vector<Byte>  coded;
        std::vector<Byte>  symbols { (Byte) bytes.size() };

        symbols.insert (symbols.end(), bytes.begin(), bytes.end());

        for (Byte symbol : symbols)
        {
            bits.push_back (symbol == 0);

            for (int bit = 7; symbol != 0 && bit >= 0; bit--)
            {
                bits.push_back (((symbol >> bit) & 1) != 0);
            }
        }

        coded.assign ((bits.size() + 7) / 8, 0);

        for (size_t i = 0; i < bits.size(); i++)
        {
            coded[i / 8] |= (Byte) ((bits[i] ? 1 : 0) << (i % 8));
        }

        return coded;
    }


    static void PutText (std::vector<Byte> & disk, int block, size_t & ioAt, const std::string & text)
    {
        for (Byte code : Encode (std::vector<Byte> (text.begin(), text.end())))
        {
            PutByte (disk, block, ioAt++, code);
        }
    }


    //  The tree of Encode's code: from the root, a leaf for 0, and a node with
    //  256 leaves 8 levels under it.
    static void PutTree (std::vector<Byte> & disk)
    {
        constexpr int  kNodes = 255;

        PutByte (disk, WizardryText::kTreeBlock, 0,                             1);
        PutByte (disk, WizardryText::kTreeBlock, WizardryText::kTableBytes,     0);
        PutByte (disk, WizardryText::kTreeBlock, 2 * WizardryText::kTableBytes, 1);

        for (int node = 0; node < kNodes; node++)
        {
            int     child  = 2 * node + 1;
            bool    isLeaf = child >= kNodes;
            size_t  at     = (size_t) node + 1;

            PutByte (disk, WizardryText::kTreeBlock, at,                                 isLeaf ? 3 : 0);
            PutByte (disk, WizardryText::kTreeBlock, WizardryText::kTableBytes + at,     isLeaf ? child + 1 - kNodes : child + 2);
            PutByte (disk, WizardryText::kTreeBlock, 2 * WizardryText::kTableBytes + at, isLeaf ? child - kNodes     : child + 1);
        }
    }


    //  Every item record, the ones not in `items` all zeros.
    static void PutItemRecords (std::vector<Byte> & disk, const std::map<int, ItemWords> & items)
    {
        using Records = WizardryItemRecords;

        PutTree (disk);
        PutWord (disk, kHeaderBlock, kZoneSizesAt  + 2 * Records::kZone, (int) Records::kCodedBytes);
        PutWord (disk, kHeaderBlock, kZoneBlocksAt + 2 * Records::kZone, kItemsOffset);

        for (int item = 0; item < Records::kItems; item++)
        {
            std::vector<Byte>  record (Records::kRecordBytes, 0);
            std::vector<Byte>  coded;
            auto               found = items.find (item);

            if (found != items.end())
            {
                for (const auto & [at, value] : found->second)
                {
                    WizardryScenarioBuilder::PutWord (record, at, value);
                }
            }

            coded = Encode (record);
            Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (coded.size() <= Records::kCodedBytes);

            for (size_t i = 0; i < coded.size(); i++)
            {
                PutByte (disk, kItemsBlock, (size_t) item * Records::kCodedBytes + i, coded[i]);
            }
        }
    }


    //  The records of the items the characters of the game check had, with
    //  every word the combat fields depend on.
    static std::map<int, ItemWords> MakeGameItems()
    {
        using R = WizardryItemRecords;

        constexpr int  kAll = 255;

        return
        {
            { 4,   { { R::kClassesAt, 235 }, { R::kToHitAt, 1 }, { R::kDamageDiceAt, 1 }, { R::kDamageSidesAt, 3 }, { R::kDamageBonusAt, 1 } } },
            { 14,  { { R::kClassesAt, 233 }, { R::kToHitAt, 1 }, { R::kDamageDiceAt, 1 }, { R::kDamageSidesAt, 5 }, { R::kDamageBonusAt, 1 }, { R::kRangeAt, 2 } } },
            { 15,  { { R::kTypeAt, 1 }, { R::kClassesAt, kAll }, { R::kArmorClassAt, 1 } } },
            { 16,  { { R::kTypeAt, 1 }, { R::kClassesAt, 253 },  { R::kArmorClassAt, 2 } } },
            { 19,  { { R::kTypeAt, 1 }, { R::kClassesAt, 65 },   { R::kArmorClassAt, 5 } } },
            { 20,  { { R::kTypeAt, 2 }, { R::kClassesAt, 233 },  { R::kArmorClassAt, 1 } } },
            { 21,  { { R::kTypeAt, 2 }, { R::kClassesAt, 65 },   { R::kArmorClassAt, 2 } } },
            { 22,  { { R::kTypeAt, 3 }, { R::kClassesAt, 245 },  { R::kArmorClassAt, 1 } } },
            { 23,  { { R::kTypeAt, 4 }, { R::kClassesAt, 253 },  { R::kArmorClassAt, 1 } } },
            { 26,  { { R::kBitsAt, 1 }, { R::kClassesAt, 225 }, { R::kHealingAt, -1 }, { R::kToHitAt, -2 }, { R::kDamageDiceAt, 2 }, { R::kDamageSidesAt, 4 }, { R::kDamageBonusAt, 4 }, { R::kMonsterKindsAt, 4 } } },
            { 31,  { { R::kClassesAt, 225 }, { R::kToHitAt, 1 }, { R::kDamageDiceAt, 2 }, { R::kDamageSidesAt, 4 }, { R::kDamageBonusAt, 5 }, { R::kRangeAt, 1 } } },
            { 34,  { { R::kTypeAt, 1 }, { R::kClassesAt, 245 }, { R::kArmorClassAt, 4 } } },
            { 43,  { { R::kTypeAt, 6 }, { R::kClassesAt, 225 }, { R::kArmorClassAt, 1 } } },
            { 46,  { { R::kClassesAt, 225 }, { R::kResistanceAt, 2 }, { R::kToHitAt, 2 }, { R::kDamageDiceAt, 2 }, { R::kDamageSidesAt, 8 }, { R::kDamageBonusAt, 6 } } },
            { 48,  { { R::kBitsAt, 1 }, { R::kClassesAt, 225 }, { R::kArmorClassAt, -4 }, { R::kToHitAt, 2 }, { R::kDamageDiceAt, 4 }, { R::kDamageSidesAt, 5 }, { R::kDamageBonusAt, 4 }, { R::kMonsterKindsAt, 1 } } },
            { 50,  { { R::kBitsAt, 3 }, { R::kClassesAt, 225 }, { R::kHealingAt, -1 }, { R::kArmorClassAt, -2 }, { R::kToHitAt, 4 }, { R::kDamageDiceAt, 4 }, { R::kDamageSidesAt, 4 }, { R::kDamageBonusAt, 8 } } },
            { 60,  { { R::kTypeAt, 1 }, { R::kAlignmentAt, 3 }, { R::kClassesAt, kAll }, { R::kResistanceAt, 34 }, { R::kArmorClassAt, 4 } } },
            { 68,  { { R::kTypeAt, 1 }, { R::kClassesAt, 225 }, { R::kResistanceAt, 38 }, { R::kArmorClassAt, 8 } } },
            { 69,  { { R::kTypeAt, 2 }, { R::kClassesAt, 225 }, { R::kProtectionAt, 2 }, { R::kResistanceAt, 64 }, { R::kArmorClassAt, 3 }, { R::kBonusesAt, 0x1919 } } },
            { 71,  { { R::kTypeAt, 3 }, { R::kClassesAt, 2 }, { R::kResistanceAt, 64 }, { R::kArmorClassAt, 1 }, { R::kBonusesAt, 0x0A0A } } },
            { 75,  { { R::kBitsAt, 2 }, { R::kClassesAt, 160 }, { R::kToHitAt, 6 }, { R::kDamageDiceAt, 5 }, { R::kDamageSidesAt, 4 }, { R::kDamageBonusAt, 10 }, { R::kSwingsAt, 3 }, { R::kMonsterKindsAt, 16 } } },
            { 77,  { { R::kTypeAt, 1 }, { R::kClassesAt, 225 }, { R::kHealingAt, 1 }, { R::kResistanceAt, 127 }, { R::kArmorClassAt, 10 }, { R::kBonusesAt, 0x1919 } } },
            { 78,  { { R::kTypeAt, 6 }, { R::kClassesAt, 2 }, { R::kResistanceAt, 2 }, { R::kArmorClassAt, 2 }, { R::kBonusesAt, 0x0505 } } },
            { 79,  { { R::kTypeAt, 6 }, { R::kAlignmentAt, 3 }, { R::kClassesAt, kAll }, { R::kProtectionAt, 1024 }, { R::kArmorClassAt, 1 }, { R::kBonusesAt, 0x0A0A } } },
            { 83,  { { R::kTypeAt, 6 }, { R::kClassesAt, kAll }, { R::kHealingAt, 1 }, { R::kArmorClassAt, 1 } } },
            { 90,  { { R::kBitsAt, 3 }, { R::kClassesAt, 22 }, { R::kHealingAt, -1 }, { R::kArmorClassAt, -2 }, { R::kDamageDiceAt, 3 }, { R::kDamageSidesAt, 4 }, { R::kDamageBonusAt, 3 } } },
            { 107, { { R::kTypeAt, 5 }, { R::kClassesAt, kAll }, { R::kProtectionAt, 8 }, { R::kBonusesAt, 0x0A0A } } },
            { 120, { { R::kTypeAt, 6 }, { R::kBitsAt, 1 }, { R::kClassesAt, kAll }, { R::kHealingAt, -1 }, { R::kProtectionAt, 2048 }, { R::kResistanceAt, 70 }, { R::kArmorClassAt, 2 }, { R::kBonusesAt, 0x3232 } } },
            { 122, { { R::kTypeAt, 5 }, { R::kClassesAt, kAll }, { R::kProtectionAt, 1024 } } },
        };
    }


    //  Item names, each an unknown name and a true one, in the first text
    //  block, and the tree.
    static void PutItemNames (std::vector<Byte> & disk, const std::vector<std::pair<std::string, std::string>> & items)
    {
        size_t  at = 0;

        PutTree (disk);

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
