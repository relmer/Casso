#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockCounterpart.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCounterpartTests
//
//  A block's counterpart in the other image, between block maps made in
//  memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockCounterpartTests)
{
public:

    static constexpr uint32_t  kBlocks     = 64;
    static constexpr uint32_t  kBlockBytes = 512;

    //  A map with one file at `path` whose data blocks are `blocks` in file
    //  order, after an index block at `index`.
    static BlockMap MakeMap (const std::wstring & path, uint32_t index, const vector<uint32_t> & blocks)
    {
        BlockMap        map;
        BlockFileEntry  entry;



        map.blocks.resize (kBlocks);
        map.files.push_back (path);

        entry.name    = path;
        entry.forkEof = { (uint32_t) blocks.size() * kBlockBytes, 0 };
        map.entries.push_back (entry);

        map.blocks[index].owners    = { 0 };
        map.blocks[index].structure = BlockStructure::ProDosIndex;

        for (uint32_t n = 0; n < blocks.size(); n++)
        {
            map.blocks[blocks[n]].owners    = { 0 };
            map.blocks[blocks[n]].structure = BlockStructure::FileData;
            map.blocks[blocks[n]].node      = n;
        }

        return map;
    }


    TEST_METHOD (Find_TheSameLayoutIsTheSameBlock)
    {
        BlockMap  a = MakeMap (L"GAMES/HELLO", 9, { 10, 11 });
        BlockMap  b = MakeMap (L"GAMES/HELLO", 9, { 10, 11 });



        Assert::AreEqual (11u, BlockCounterpart::Find (a, b, 11));
        Assert::AreEqual (9u,  BlockCounterpart::Find (a, b, 9), L"the index block");
        Assert::AreEqual (30u, BlockCounterpart::Find (a, b, 30), L"a block no file covers is the same number");
    }


    TEST_METHOD (Find_AFileAtOtherBlocksIsMatchedByPathAndNumberInTheFile)
    {
        BlockMap  a = MakeMap (L"GAMES/HELLO", 9, { 10, 11 });
        BlockMap  b = MakeMap (L"games/hello", 40, { 50, 41 });



        Assert::AreEqual (41u, BlockCounterpart::Find (a, b, 11), L"the second block of the file, without case");
        Assert::AreEqual (40u, BlockCounterpart::Find (a, b, 9));
        Assert::AreEqual (0,   BlockCounterpart::FindFile (a, 0, b));
    }


    TEST_METHOD (Find_ABlockPastTheOtherFilesEndHasNone)
    {
        BlockMap  a = MakeMap (L"HELLO", 9, { 10, 11, 12 });
        BlockMap  b = MakeMap (L"HELLO", 9, { 20 });



        Assert::AreEqual (20u, BlockCounterpart::Find (a, b, 10));
        Assert::AreEqual (BlockCounterpart::kNoBlock, BlockCounterpart::Find (a, b, 12));
    }


    TEST_METHOD (Find_AFileOnlyInOneImageHasNone)
    {
        BlockMap  a = MakeMap (L"HELLO", 9, { 10 });
        BlockMap  b = MakeMap (L"OTHER", 9, { 10 });



        Assert::AreEqual (BlockCounterpart::kNoBlock, BlockCounterpart::Find (a, b, 10));
        Assert::AreEqual (-1, BlockCounterpart::FindFile (a, 0, b));
    }
};
