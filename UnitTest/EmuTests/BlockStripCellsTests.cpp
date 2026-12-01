#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockStripCells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCellsTests
//
//  The file strip's slots for a file, built from a block map made in
//  memory, and where the strip draws them and finds them under a point.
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


    TEST_METHOD (FitAndHitTest_OneSlotACellWhenTheyFit)
    {
        BlockStripCells::View  view = BlockStripCells::Fit (10, 200, 4, 24, 0.0, 1.0);
        RECT                   area = { 0, 0, 200, 40 };
        size_t                 row  = 0;



        Assert::AreEqual ((size_t) 1,  view.perCell);
        Assert::AreEqual ((size_t) 10, view.cells);
        Assert::AreEqual (20,          view.cellPx);
        Assert::AreEqual ((int64_t) 3, BlockStripCells::HitTest (view, area, 2, { 65, 30 }, row));
        Assert::AreEqual ((size_t) 1,  row, L"the lower row");
        Assert::AreEqual ((int64_t) -1, BlockStripCells::HitTest (view, area, 2, { 205, 10 }, row), L"past the cells");
    }


    TEST_METHOD (FitAndHitTest_ACellCoversSeveralSlotsWhenTheyDontFit)
    {
        BlockStripCells::View  view = BlockStripCells::Fit (1000, 100, 4, 24, 0.0, 1.0);
        BlockStripCells::View  zoom = BlockStripCells::Fit (1000, 100, 4, 24, 0.5, 0.01);
        RECT                   area = { 0, 0, 100, 20 };
        size_t                 row  = 0;



        Assert::AreEqual ((size_t) 40, view.perCell, L"25 cells of 4 pixels");
        Assert::AreEqual ((size_t) 25, view.cells);
        Assert::AreEqual ((int64_t) 80, BlockStripCells::HitTest (view, area, 1, { 9, 5 }, row), L"a cell's first slot");

        Assert::AreEqual ((size_t) 1,   zoom.perCell, L"zoomed in to 10 slots");
        Assert::AreEqual ((size_t) 500, zoom.first);
        Assert::AreEqual ((int64_t) 502, BlockStripCells::HitTest (zoom, area, 1, { 25, 5 }, row));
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

    TEST_METHOD (CaptionAndTip_CountTheRowsBlocks)
    {
        BlockStripCells::Row  row = { { 30 }, { 20 }, { BlockStripSlot::kNoBlock, true }, { 6 } };
        BlockStripSlot        gap;



        gap.isGap = true;
        row.insert (row.begin() + 2, gap);

        Assert::AreEqual (std::wstring (L"BRAVO: 3 blocks, 30, 20, 6"),  BlockStripCells::FormatCaption (L"BRAVO", row), L"a sparse slot and a gap aren't blocks");
        Assert::AreEqual (std::wstring (L"Free space: 1 block, 9"),      BlockStripCells::FormatCaption (L"Free space", BlockStripCells::Row { { 9 } }));
        Assert::AreEqual (std::wstring (L"Block 20, 2 of 3"), BlockStripCells::FormatTip (row, 1));
        Assert::AreEqual (std::wstring (L"Block 6, 3 of 3"),  BlockStripCells::FormatTip (row, 4));
        Assert::IsTrue   (BlockStripCells::FormatTip (row, 3).empty(), L"no tip for a sparse slot");
        Assert::IsTrue   (BlockStripCells::FormatTip (row, 9).empty());
    }

    TEST_METHOD (Caption_ListsTheRunsAsFarAsTheyFit)
    {
        BlockStripCells::Row  row;
        std::wstring          ellipsis (1, s_kchEllipsis);



        for (uint32_t block = 313; block <= 320; block++)
        {
            row.push_back ({ block });
        }

        row.push_back ({ 400 });

        for (uint32_t block = 410; block <= 415; block++)
        {
            row.push_back ({ block });
        }

        Assert::AreEqual (std::wstring (L"BRAVO: 15 blocks, 313-320, 400, 410-415"), BlockStripCells::FormatCaption (L"BRAVO", row));
        Assert::AreEqual (L"BRAVO: 15 blocks, 313-320, " + ellipsis,
                          BlockStripCells::FormatCaption (L"BRAVO", row, [] (const std::wstring & text) { return text.size() <= 32; }),
                          L"the runs that don't fit are cut, with an ellipsis after the last run that fits");
        Assert::AreEqual (std::wstring (L"BRAVO: 15 blocks, 313-320, 400, 410-415"),
                          BlockStripCells::FormatCaption (L"BRAVO", row, [] (const std::wstring & text) { return text.size() <= 39; }),
                          L"the whole caption fits, so nothing is cut");
    }
};