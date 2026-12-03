#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"
#include "Ui/DiskInspector/Blocks/BlockStripExtents.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtentsTests
//
//  The file strip's extents: runs of consecutive blocks cut from a row, the
//  caption and tips, each extent's rect and the extent under a point, and
//  the box of blocks the map flies to for an extent.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockStripExtentsTests)
{
public:

    static constexpr uint32_t  kArgb = 0xFF336699u;

    //  Blocks 300-302, a fork's gap, 400-401, a sparse block, and 500.
    static BlockStripCells::Row MakeRow()
    {
        BlockStripCells::Row  row;
        BlockStripSlot        gap;
        BlockStripSlot        sparse;



        gap.isGap       = true;
        sparse.isSparse = true;

        row = { { 300, false, false, kArgb }, { 301 }, { 302 }, gap, { 400 }, { 401 }, sparse, { 500 } };

        return row;
    }


    TEST_METHOD (Build_CutsTheRowIntoRunsOfConsecutiveBlocks)
    {
        BlockStripExtents::Extents  extents = BlockStripExtents::Build (MakeRow());



        Assert::AreEqual ((size_t) 3, extents.size());
        Assert::IsTrue   (extents[0] == BlockStripExtent { 300, 302, kArgb }, L"the first run, in its first block's color");
        Assert::IsTrue   (extents[1] == BlockStripExtent { 400, 401, 0 }, L"the gap between the forks ends a run");
        Assert::IsTrue   (extents[2] == BlockStripExtent { 500, 500, 0 }, L"so does a sparse block");
        Assert::AreEqual (6u, BlockStripExtents::CountBlocks (extents));
        Assert::AreEqual (1,  BlockStripExtents::FindExtent (extents, 401));
        Assert::AreEqual (-1, BlockStripExtents::FindExtent (extents, 303));
    }


    TEST_METHOD (Build_ABlockOutOfOrderStartsAnExtent)
    {
        BlockStripCells::Row        row     = { { 20 }, { 21 }, { 10 }, { 11 } };
        BlockStripExtents::Extents  extents = BlockStripExtents::Build (row);



        Assert::AreEqual ((size_t) 2, extents.size());
        Assert::AreEqual (20u, extents[0].first);
        Assert::AreEqual (10u, extents[1].first, L"the extents are in file order");
    }


    TEST_METHOD (Marks_AreOnTheExtentWithTheirBlock)
    {
        BlockStripCells::Row        row     = MakeRow();
        BlockStripExtents::Extents  extents;
        vector<BlockStripMark>      marks;



        row[1].markArgb = 0xFFFF0000u;
        row[5].markArgb = 0xFF00FF00u;
        row[7].markArgb = 0xFF0000FFu;

        extents = BlockStripExtents::Build (row);
        marks   = BlockStripExtents::FindMarks (row, extents);

        Assert::AreEqual ((size_t) 3, marks.size());
        Assert::IsTrue   (marks[0] == BlockStripMark { 0, 301, 0xFFFF0000u });
        Assert::IsTrue   (marks[1] == BlockStripMark { 1, 401, 0xFF00FF00u });
        Assert::IsTrue   (marks[2] == BlockStripMark { 2, 500, 0xFF0000FFu });
    }


    TEST_METHOD (Caption_CountsExtentsAndBlocksInTheSingularAndPlural)
    {
        BlockStripExtents::Extents  one = { { 9, 9, 0 } };



        Assert::AreEqual (std::wstring (L"FILE\n3 extents, 6 blocks"), BlockStripExtents::FormatCaption (L"FILE", BlockStripExtents::Build (MakeRow())));
        Assert::AreEqual (std::wstring (L"ONE\n1 extent, 1 block"), BlockStripExtents::FormatCaption (L"ONE", one));
    }


    TEST_METHOD (Tip_GivesTheExtentsBlocksAndCount)
    {
        BlockStripExtents::Extents  extents = BlockStripExtents::Build (MakeRow());



        Assert::AreEqual (std::wstring (L"Extent 2"), BlockStripExtents::FormatLabel (1));
        Assert::AreEqual (std::wstring (L"Extent 1: blocks 300-302 (3 blocks)"), BlockStripExtents::FormatTip (0, extents[0]));
        Assert::AreEqual (std::wstring (L"Extent 3: block 500 (1 block)"),       BlockStripExtents::FormatTip (2, extents[2]));
    }


    TEST_METHOD (Place_OneExtentFillsTheRow)
    {
        BlockStripExtents::Extents  extents = { { 7, 70, 0 } };
        RECT                        area    = { 100, 0, 500, 20 };
        vector<RECT>                rects   = BlockStripExtents::Place (extents, area, 14, 8);



        Assert::AreEqual ((size_t) 1, rects.size());
        Assert::IsTrue   (EqualRect (&rects[0], &area) != FALSE);
    }


    TEST_METHOD (Place_WidthsFollowTheBlocksWithALeastWidthAndLinksBetween)
    {
        BlockStripExtents::Extents  extents = { { 0, 99, 0 }, { 200, 200, 0 }, { 300, 399, 0 } };
        RECT                        area    = { 0, 0, 416, 20 };
        vector<RECT>                rects   = BlockStripExtents::Place (extents, area, 20, 8);



        Assert::AreEqual ((size_t) 3, rects.size());
        Assert::IsTrue   (rects[1].right - rects[1].left >= 20, L"a one-block extent is at least the least width");
        Assert::IsTrue   (rects[0].right - rects[0].left > 4 * (rects[1].right - rects[1].left), L"a larger extent is wider");
        Assert::AreEqual (8L, rects[1].left - rects[0].right, L"a link between the extents");
        Assert::AreEqual (area.right, rects[2].right, L"the last extent ends at the row's right");

        Assert::AreEqual (1,  BlockStripExtents::HitTest (rects, { rects[1].left + 2, 10 }));
        Assert::AreEqual (-1, BlockStripExtents::HitTest (rects, { rects[0].right + 2, 10 }), L"a link is no extent");
    }


    TEST_METHOD (Place_ExtentsKeepTheLeastWidthAndRunPastTheRowWhenTheyDontFit)
    {
        BlockStripExtents::Extents  extents (10, BlockStripExtent { 1, 1, 0 });
        RECT                        area    = { 0, 0, 100, 20 };
        vector<RECT>                rects   = BlockStripExtents::Place (extents, area, 20, 2);



        Assert::AreEqual ((size_t) 10, rects.size());
        Assert::AreEqual (20L, rects[0].right - rects[0].left, L"every extent has the least width");
        Assert::AreEqual (2L,  rects[1].left - rects[0].right, L"with a link between");
        Assert::AreEqual (218L, rects[9].right, L"and the last runs past the row");
    }


    TEST_METHOD (Place_ThousandsOfExtentsEachHaveTheLeastWidth)
    {
        BlockStripExtents::Extents  extents (50000, BlockStripExtent { 1, 1, 0 });
        RECT                        area    = { 100, 0, 900, 20 };
        vector<RECT>                rects   = BlockStripExtents::Place (extents, area, 14, 8);



        Assert::AreEqual ((size_t) 50000, rects.size());

        for (const RECT & rect : rects)
        {
            Assert::IsTrue (rect.left >= area.left && rect.right - rect.left == 14, L"every rect has the least width");
        }

        Assert::AreEqual ((LONG) (100 + 22 * 49999 + 14), rects.back().right, L"the last starts a link past the one before it");
    }


    TEST_METHOD (BlockX_MarksTheBlocksShareOfItsExtent)
    {
        BlockStripExtent  extent = { 10, 13, 0 };
        RECT              rect   = { 0, 0, 40, 20 };



        Assert::AreEqual (5,  BlockStripExtents::GetBlockX (extent, rect, 10));
        Assert::AreEqual (35, BlockStripExtents::GetBlockX (extent, rect, 13));
    }


    TEST_METHOD (BlockAt_IsTheBlockWhoseShareHasThePoint)
    {
        BlockStripExtent  extent = { 10, 13, 0 };
        RECT              rect   = { 0, 0, 40, 20 };



        Assert::AreEqual (10u, BlockStripExtents::GetBlockAt (extent, rect, 0));
        Assert::AreEqual (11u, BlockStripExtents::GetBlockAt (extent, rect, 10));
        Assert::AreEqual (13u, BlockStripExtents::GetBlockAt (extent, rect, 39));
        Assert::AreEqual (13u, BlockStripExtents::GetBlockAt (extent, rect, 50), L"clamped to the extent");
        Assert::AreEqual (10u, BlockStripExtents::GetBlockAt (extent, rect, -5), L"clamped to the extent");
    }


    TEST_METHOD (MapGrid_ABoxCoversTheBlocksOfAnExtent)
    {
        BlockMapGrid  grid      (1600, 16, 4.0);
        RECT          inRow     = grid.GetBlocksBox (18, 20);
        RECT          rows      = grid.GetBlocksBox (20, 50);
        RECT          wantRow   = { 2, 1, 5, 2 };
        RECT          wantRows  = { 0, 1, 16, 4 };



        Assert::IsTrue (EqualRect (&inRow, &wantRow) != FALSE, L"part of one row");
        Assert::IsTrue (EqualRect (&rows, &wantRows) != FALSE, L"every column of the rows it spans");
    }
};
