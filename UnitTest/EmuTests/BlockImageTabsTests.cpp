#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabsTests
//
//  The partition bar's segments, the A and B tabs, the hit tests on them,
//  and a thumbnail's cells.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockImageTabsTests)
{
public:

    static int GetWidth (const RECT & r) { return (int) (r.right - r.left); }


    TEST_METHOD (PlanSegments_SharesTheBarByBlocksAboveTheLeastWidth)
    {
        vector<RECT>  rects = BlockImageTabs::PlanSegments ({ 0, 0, 1000, 28 }, { 100, 300, 600 }, 40);



        Assert::AreEqual ((size_t) 3, rects.size());
        Assert::AreEqual (40 + 88, GetWidth (rects[0]), L"the least width, then its share of the rest");
        Assert::AreEqual (40 + 264, GetWidth (rects[1]));
        Assert::AreEqual (1000L, rects[2].right, L"the last segment runs to the bar's end");
        Assert::AreEqual (rects[0].right, rects[1].left, L"the segments touch");
    }


    TEST_METHOD (PlanSegments_ATinyPartitionIsStillWideEnoughToClick)
    {
        vector<RECT>  rects = BlockImageTabs::PlanSegments ({ 0, 0, 1000, 28 }, { 1, 1'000'000 }, 40);



        Assert::IsTrue (GetWidth (rects[0]) >= 40);
    }


    TEST_METHOD (PlanSegments_ANarrowBarIsSharedEqually)
    {
        vector<RECT>  rects = BlockImageTabs::PlanSegments ({ 10, 0, 70, 28 }, { 5, 500, 5000 }, 40);



        Assert::AreEqual (20, GetWidth (rects[0]));
        Assert::AreEqual (20, GetWidth (rects[1]));
        Assert::AreEqual (70L, rects[2].right);
    }


    TEST_METHOD (PlanTabs_AreHalvesAndHitTestFindsEach)
    {
        vector<RECT>  tabs = BlockImageTabs::PlanTabs ({ 0, 0, 400, 56 }, 2);



        Assert::AreEqual (200, GetWidth (tabs[0]));
        Assert::AreEqual (200, GetWidth (tabs[1]));
        Assert::AreEqual (0,  BlockImageTabs::HitTest (tabs, { 10, 10 }));
        Assert::AreEqual (1,  BlockImageTabs::HitTest (tabs, { 390, 10 }));
        Assert::AreEqual (-1, BlockImageTabs::HitTest (tabs, { 10, 60 }));
    }


    TEST_METHOD (BuildThumbnail_ColorsACellByItsMostNotableBlock)
    {
        DiskInspectorPalette  palette = DiskInspectorPalette::MakeFallback (true);
        size_t                count   = (size_t) BlockImageTabs::kThumbColumns * BlockImageTabs::kThumbRows * 4;
        vector<SectorRole>    roles   (count, SectorRole::Free);
        vector<int8_t>        kinds   (count, BlockCellColors::kNoKind);
        vector<uint32_t>      cells;



        roles[1]   = SectorRole::FileData;
        roles[4]   = SectorRole::FileData;
        kinds[5]   = (int8_t) VolumeDifferenceKind::Changed;

        cells = BlockImageTabs::BuildThumbnail (roles, kinds, palette);

        Assert::AreEqual ((size_t) BlockImageTabs::kThumbColumns * BlockImageTabs::kThumbRows, cells.size());
        Assert::AreNotEqual (palette.background, cells[0], L"a block in use makes the cell gray");
        Assert::AreEqual (palette.colors.difference, cells[1], L"a block that differs makes the cell the difference color");
        Assert::AreEqual (BlockCellColors::GetCompareColor (palette, SectorRole::Free, BlockCellColors::kNoKind), cells[2], L"free blocks are a faint gray");
    }
};
