#pragma once

#include "Pch.h"
#include "FileTypes/WizardryMessages.h"
#include "WizardryVolumeBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessagesBuilder
//
//  Wizardry IV's ASCII.KRN and ASCII.HUFF in memory, with invented text. The
//  tree is a full one of eight levels, so each character has an eight-bit
//  code. Each map is one block's messages by number, and the index is the
//  block after the last.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryMessagesBuilder
{
public:
    using Messages = std::map<int, std::string>;

    static constexpr size_t  kBlockBytes  = 512;
    static constexpr int     kNodes       = 255;
    static constexpr int     kLastNumber  = 32767;
    static constexpr int     kVolumeFirst = 293;      // ASCII.KRN's first block on the volume
    static constexpr int     kSideFirst   = 100;      // and on the side


    static std::vector<Byte> MakeTree()
    {
        std::vector<Byte>  tree (1024, 0);



        for (int node = 0; node < kNodes; node++)
        {
            int   zero   = 2 * node + 1;
            int   one    = 2 * node + 2;
            bool  isLeaf = zero >= kNodes;

            tree[(size_t) node]       = isLeaf ? 3 : 0;
            tree[256 + (size_t) node] = (Byte) (isLeaf ? one  - kNodes : one);
            tree[512 + (size_t) node] = (Byte) (isLeaf ? zero - kNodes : zero);
        }

        return tree;
    }


    //  The bits from the root, low first, are the path up from the leaf in
    //  reverse.
    static Byte EncodeSymbol (int symbol)
    {
        int  node = kNodes + symbol;
        int  code = 0;



        while (node > 0)
        {
            code = (code << 1) | ((node % 2 == 0) ? 1 : 0);
            node = (node - 1) / 2;
        }

        return (Byte) code;
    }


    static std::vector<Byte> MakeBlock (const Messages & messages, size_t textAt)
    {
        std::vector<Byte>               block (kBlockBytes, 0);
        std::vector<std::vector<Byte>>  runs;
        std::vector<int>                steps;
        size_t                          at   = kBlockBytes - 1;
        int                             last = 0;



        for (const auto & [number, text] : messages)
        {
            if (runs.empty() || number != last + 1)
            {
                steps.push_back (number - last);
                runs.emplace_back();
            }

            block[textAt++] = EncodeSymbol ((int) text.size());

            for (char ch : text)
            {
                block[textAt++] = EncodeSymbol ((Byte) ch);
            }

            runs.back().push_back ((Byte) (text.size() + 1));
            last = number;
        }

        block[at--] = (Byte) runs.size();

        for (size_t i = 0; i < runs.size(); i++)
        {
            if (i > 0 && steps[i] >= 0x80)
            {
                block[at--] = (Byte) (0x80 | (steps[i] >> 8));
            }

            if (i > 0)
            {
                block[at--] = (Byte) steps[i];
            }

            block[at--] = (Byte) runs[i].size();

            for (Byte size : runs[i])
            {
                block[at--] = size;
            }
        }

        return block;
    }


    static std::vector<Byte> MakeStrings (const std::vector<Messages> & blocks)
    {
        std::vector<Byte>  bytes;
        std::vector<Byte>  index (kBlockBytes, 0);
        size_t             entry = 0;



        for (const Messages & messages : blocks)
        {
            std::vector<Byte>  block = MakeBlock (messages, bytes.empty() ? 4 : 0);

            bytes.insert (bytes.end(), block.begin(), block.end());
            WizardryScenarioBuilder::PutWord (index, 2 * entry++, messages.begin()->first);
        }

        WizardryScenarioBuilder::PutWord (index, 2 * entry++, kLastNumber);
        WizardryScenarioBuilder::PutWord (bytes, 0, (int) blocks.size());
        WizardryScenarioBuilder::PutWord (bytes, 2, (int) (2 * entry));
        bytes.insert (bytes.end(), index.begin(), index.end());

        return bytes;
    }


    //  Monsters 0 and 11 and items 35 and 36, as in WizardrySaveSlotBuilder's
    //  saved games, spells 1, 2 and 5, the first of a spell level with its
    //  mark, and a block between them for another side of the game.
    static std::vector<Messages> MakeText()
    {
        return { { { 1, "FIRST" }, { 2, "SECOND" }, { 5001, "*ZAP" }, { 5002, "FIZZ" }, { 5005, "*BOOM" }, { 13002, "Rat" }, { 13003, "Rats" }, { 13046, "Bat" }, { 13047, "Bats" } },
                 { { 13500, "ELSEWHERE" } },
                 { { 14071, "ACORN" }, { 14073, "\x0A\x09MILK" } } };
    }


    static WizardryMessages MakeMessages()
    {
        WizardryMessages  messages;
        HRESULT           hr = messages.Open (MakeStrings (MakeText()), MakeTree());



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (SUCCEEDED (hr));

        return messages;
    }


    //  Side A of a volume of 2,048 blocks, without the second block of
    //  ASCII.KRN.
    static std::vector<Byte> MakeDisk()
    {
        using Volume = WizardryVolumeBuilder;

        static constexpr int  s_kReloc[] = { 2,   1, 3,   0, 0, 61,   kVolumeFirst, kSideFirst, 1,   kVolumeFirst + 2, kSideFirst + 1, 4,   0 };

        std::vector<Byte>  disk (Volume::kDiskBytes, 0);
        std::vector<Byte>  strings = MakeStrings (MakeText());
        std::vector<Byte>  tree    = MakeTree();



        Volume::PutWord (disk, 1, 510, 1);
        Volume::PutWord (disk, Volume::kDirectory, 14, 2048);
        Volume::PutWord (disk, Volume::kDirectory, 16, 3);
        Volume::PutFile (disk, 1, "SYSTEM.RELOC", Volume::kReloc, Volume::kReloc + 4);
        Volume::PutFile (disk, 2, "ASCII.KRN",    kVolumeFirst,     kVolumeFirst + 4);
        Volume::PutFile (disk, 3, "ASCII.HUFF",   kVolumeFirst + 4, kVolumeFirst + 6);

        for (size_t i = 0; i < std::size (s_kReloc); i++)
        {
            Volume::PutWord (disk, Volume::kReloc, 2 * i, s_kReloc[i]);
        }

        strings.insert (strings.end(), tree.begin(), tree.end());
        strings.erase  (strings.begin() + kBlockBytes, strings.begin() + 2 * kBlockBytes);

        for (size_t i = 0; i < strings.size(); i++)
        {
            Volume::PutByte (disk, kSideFirst, i, strings[i]);
        }

        return disk;
    }
};
