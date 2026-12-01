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

    TEST_METHOD (GetCompareColor_DifferenceThenGrayThenAFainterGrayForFree)
    {
        DiskInspectorPalette  palette = DiskInspectorPalette::MakeFallback (true);
        uint32_t              used    = BlockCellColors::GetCompareColor (palette, SectorRole::FileData, BlockCellColors::kNoKind);
        uint32_t              loose   = BlockCellColors::GetCompareColor (palette, SectorRole::Free, BlockCellColors::kNoKind);



        Assert::AreEqual (palette.colors.difference, BlockCellColors::GetCompareColor (palette, SectorRole::Free, (int8_t) VolumeDifferenceKind::Changed));
        Assert::AreEqual (DxuiColor::Mix (palette.background, palette.text, BlockCellColors::kFreeShare), loose);
        Assert::AreNotEqual (palette.background, loose, L"a free block is drawn, faintly");
        Assert::AreNotEqual (used, loose);
        Assert::AreNotEqual (palette.background, used);
        Assert::AreEqual (used, BlockCellColors::GetCompareColor (palette, SectorRole::VolumeBitmap, BlockCellColors::kNoKind), L"every block in use is the same gray");
    }


    TEST_METHOD (GetMarkPx_IsNeverSmallerThanTheLeastMark)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (144);

        Assert::AreEqual (6,  BlockCellColors::GetMarkPx (1, scaler));
        Assert::AreEqual (20, BlockCellColors::GetMarkPx (20, scaler));
    }


    TEST_METHOD (BuildKinds_ColorsEachImagesBlocksByTheRowThatCoversThem)
    {
        DiskInspectorPalette       palette = DiskInspectorPalette::MakeFallback (true);
        vector<VolumeDifferences>  volumes (1);
        DifferenceRow              changed;
        DifferenceRow              onlyB;
        vector<int8_t>             kindsA;
        vector<int8_t>             kindsB;



        volumes[0].firstA = 10;
        volumes[0].firstB = 20;

        changed.kind    = VolumeDifferenceKind::Changed;
        changed.path    = L"GAME";
        changed.blocksA = { 1, 2 };
        changed.blocksB = { 3 };
        onlyB.kind      = VolumeDifferenceKind::OnlyInB;
        onlyB.path      = L"SAVE";
        onlyB.blocksB   = { 3, 4 };

        volumes[0].rows = { changed, onlyB };

        kindsA = BlockCellColors::BuildKinds (volumes, false, 40);
        kindsB = BlockCellColors::BuildKinds (volumes, true, 40);

        Assert::IsTrue (kindsA[11] == (int8_t) VolumeDifferenceKind::Changed, L"in A's numbers, after the volume's start");
        Assert::IsTrue (kindsA[13] == BlockCellColors::kNoKind);
        Assert::IsTrue (kindsB[23] == (int8_t) VolumeDifferenceKind::Changed, L"the first row that covers a block");
        Assert::IsTrue (kindsB[24] == (int8_t) VolumeDifferenceKind::OnlyInB);
        Assert::AreEqual (BlockCellColors::kOnlyInBArgb, BlockCellColors::GetCompareColor (palette, SectorRole::FileData, kindsB[24]));
    }


    TEST_METHOD (BuildKinds_AVolumeRowIsMarkedOnBothMapsInTheDifferenceColor)
    {
        DiskInspectorPalette       palette = DiskInspectorPalette::MakeFallback (true);
        vector<VolumeDifferences>  volumes (1);
        DifferenceRow              bitmap;
        vector<int8_t>             kindsA;
        vector<int8_t>             kindsB;



        bitmap.kind    = VolumeDifferenceKind::Volume;
        bitmap.blocksA = { 6 };
        bitmap.blocksB = { 6 };

        volumes[0].rows = { bitmap };

        kindsA = BlockCellColors::BuildKinds (volumes, false, 10);
        kindsB = BlockCellColors::BuildKinds (volumes, true, 10);

        Assert::IsTrue   (kindsA[6] == (int8_t) VolumeDifferenceKind::Volume);
        Assert::IsTrue   (kindsB[6] == (int8_t) VolumeDifferenceKind::Volume);
        Assert::AreEqual (palette.colors.difference, BlockCellColors::GetCompareColor (palette, SectorRole::VolumeBitmap, kindsA[6]));
    }
};
