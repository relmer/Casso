#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockStripCells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCellsTests
//
//  The file strip's slots for a file, built from a block map made in
//  memory, and the order of A's and B's rows.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockStripCellsTests)
{
public:

    static constexpr uint32_t  kBlocks     = 64;
    static constexpr uint32_t  kBlockBytes = 512;
    static constexpr uint32_t  kGap        = BlockStripSlot::kNoBlock - 1;   // a gap, in GetBlocks

    //  A map of kBlocks free blocks and one file, `eof` bytes in each fork.
    static BlockMap MakeMap (uint32_t eofData, uint32_t eofResource = 0)
    {
        BlockMap        map;
        BlockFileEntry  entry;



        map.blocks.resize (kBlocks);
        map.files.push_back (L"FILE");

        entry.name    = L"FILE";
        entry.forkEof = { eofData, eofResource };
        map.entries.push_back (entry);

        return map;
    }


    static void Mark (BlockMap & map, uint32_t block, BlockStructure structure, uint32_t node = 0, uint32_t fork = BlockMapEntry::kDataFork)
    {
        map.blocks[block].owners    = { 0 };
        map.blocks[block].structure = structure;
        map.blocks[block].node      = node;
        map.blocks[block].tree      = fork;
        map.blocks[block].role      = SectorRole::FileData;
    }


    static vector<uint32_t> GetBlocks (const BlockStripCells::Row & row)
    {
        vector<uint32_t>  blocks;



        for (const BlockStripSlot & slot : row)
        {
            blocks.push_back (slot.isGap ? kGap : slot.block);
        }

        return blocks;
    }


    TEST_METHOD (BuildFileRows_ASeedlingIsItsOneBlock)
    {
        BlockMap                      map = MakeMap (100);
        vector<BlockStripCells::Row>  rows;



        Mark (map, 9, BlockStructure::FileData);
        rows = BlockStripCells::BuildFileRows (FileBlockList::Make (map, 0), 1000, nullptr, 0);

        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (GetBlocks (rows[0]) == vector<uint32_t> { 1009 }, L"in the image's numbers");
    }


    TEST_METHOD (BuildFileRows_ATreeFileHasItsIndexBlocksFirst)
    {
        BlockMap                      map = MakeMap (3 * kBlockBytes);
        vector<BlockStripCells::Row>  rows;



        Mark (map, 20, BlockStructure::ProDosIndex);
        Mark (map, 30, BlockStructure::ProDosMasterIndex);
        Mark (map, 5, BlockStructure::FileData, 2);
        Mark (map, 6, BlockStructure::FileData, 0);
        Mark (map, 7, BlockStructure::FileData, 1);

        rows = BlockStripCells::BuildFileRows (FileBlockList::Make (map, 0), 0, nullptr, 0);

        Assert::IsTrue (GetBlocks (rows[0]) == vector<uint32_t> { 30, 20, 6, 7, 5 }, L"the master index, the index, then the data in file order");
    }


    TEST_METHOD (BuildFileRows_ASparseBlockIsHollow)
    {
        BlockMap                      map = MakeMap (3 * kBlockBytes);
        vector<BlockStripCells::Row>  rows;



        Mark (map, 6, BlockStructure::FileData, 0);
        Mark (map, 8, BlockStructure::FileData, 2);

        rows = BlockStripCells::BuildFileRows (FileBlockList::Make (map, 0), 0, nullptr, 0);

        Assert::AreEqual ((size_t) 3, rows[0].size());
        Assert::IsTrue   (rows[0][1].isSparse && rows[0][1].block == BlockStripSlot::kNoBlock);
        Assert::AreEqual (8u, rows[0][2].block);
    }


    TEST_METHOD (BuildFileRows_TwoForksHaveAGapBetweenThem)
    {
        BlockMap                      map = MakeMap (kBlockBytes, kBlockBytes);
        vector<BlockStripCells::Row>  rows;



        Mark (map, 3, BlockStructure::ProDosExtendedKey);
        Mark (map, 4, BlockStructure::FileData, 0, BlockMapEntry::kDataFork);
        Mark (map, 5, BlockStructure::FileData, 0, BlockMapEntry::kResourceFork);

        rows = BlockStripCells::BuildFileRows (FileBlockList::Make (map, 0), 0, nullptr, 0);

        Assert::IsTrue (GetBlocks (rows[0]) == vector<uint32_t> { 3, 4, kGap, 5 }, L"the key block, the data fork, a gap, the resource fork");
    }


    TEST_METHOD (BuildFileRows_TwoImagesAlignByTheBlocksPlaceInTheFile)
    {
        BlockMap                      a = MakeMap (kBlockBytes);
        BlockMap                      b = MakeMap (3 * kBlockBytes);
        FileBlockList                 listB;
        vector<BlockStripCells::Row>  rows;



        Mark (a, 10, BlockStructure::FileData, 0);
        Mark (b, 40, BlockStructure::FileData, 0);
        Mark (b, 41, BlockStructure::FileData, 1);
        Mark (b, 42, BlockStructure::FileData, 2);

        listB = FileBlockList::Make (b, 0);
        rows  = BlockStripCells::BuildFileRows (FileBlockList::Make (a, 0), 0, &listB, 100);

        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::IsTrue   (GetBlocks (rows[0]) == vector<uint32_t> { 10, BlockStripSlot::kNoBlock, BlockStripSlot::kNoBlock }, L"A is shorter, so its row ends early");
        Assert::IsTrue   (GetBlocks (rows[1]) == vector<uint32_t> { 140, 141, 142 });
    }


    TEST_METHOD (OrderAOverB_AIsOnTopWhicheverImageIsActive)
    {
        vector<BlockStripCells::Row>  activeA = { { { 1 } }, { { 2 } } };
        vector<BlockStripCells::Row>  activeB = { { { 2 } }, { { 1 } } };
        vector<BlockStripCells::Row>  single  = { { { 2 } } };



        BlockStripCells::OrderAOverB (activeA, false);
        BlockStripCells::OrderAOverB (activeB, true);
        BlockStripCells::OrderAOverB (single,  true);

        Assert::AreEqual (1u, activeA[0][0].block);
        Assert::AreEqual (1u, activeB[0][0].block, L"B active: A's row moved to the top");
        Assert::AreEqual (2u, activeB[1][0].block);
        Assert::AreEqual (2u, single[0][0].block, L"one row stays in place");
    }
};
