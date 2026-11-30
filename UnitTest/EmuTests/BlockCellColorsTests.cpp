#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColorsTests
//
//  The map's colors while comparing, and the least size of a cell that
//  differs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockCellColorsTests)
{
public:

    TEST_METHOD (GetCompareColor_DifferenceThenGrayThenBackground)
    {
        DiskInspectorPalette  palette = DiskInspectorPalette::MakeFallback (true);
        uint32_t              used    = BlockCellColors::GetCompareColor (palette, SectorRole::FileData, false);



        Assert::AreEqual (palette.colors.difference, BlockCellColors::GetCompareColor (palette, SectorRole::Free, true));
        Assert::AreEqual (palette.background,        BlockCellColors::GetCompareColor (palette, SectorRole::Free, false));
        Assert::AreNotEqual (palette.background, used);
        Assert::AreEqual (used, BlockCellColors::GetCompareColor (palette, SectorRole::VolumeBitmap, false), L"every block in use is the same gray");
    }


    TEST_METHOD (GetMarkPx_IsNeverSmallerThanTheLeastMark)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (144);

        Assert::AreEqual (6,  BlockCellColors::GetMarkPx (1, scaler));
        Assert::AreEqual (20, BlockCellColors::GetMarkPx (20, scaler));
    }
};
