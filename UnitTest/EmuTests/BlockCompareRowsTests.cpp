#include "Pch.h"
#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Ui/DiskInspector/Blocks/BlockCompareRows.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRowsTests
//
//  The block area while comparing, without a window: the hex view's rows
//  and where each byte is, the fields' A and B columns, and the header
//  line's title.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockCompareRowsTests)
{
public:

    static constexpr uint32_t  kBlockBytes = 512;
    static constexpr uint32_t  kRowBytes   = 16;
    static constexpr uint32_t  kBlockRows  = kBlockBytes / kRowBytes;


    TEST_METHOD (Build_ABlockWithNoDifferencesHasEachRowOnce)
    {
        BlockCompareRows  rows;
        bool              isB    = true;
        uint32_t          offset = 0;



        rows.Build (vector<bool> (kBlockBytes, true), kRowBytes);

        Assert::AreEqual ((size_t) kBlockRows, rows.GetRowCount());
        Assert::IsFalse  (rows.GetRow (5).isPair);
        Assert::IsTrue   (rows.ToBlock (5 * kRowBytes + 3, isB, offset));
        Assert::IsFalse  (isB);
        Assert::AreEqual (5 * kRowBytes + 3, offset);
        Assert::AreEqual ((uint64_t) (5 * kRowBytes + 3), rows.ToView (5 * kRowBytes + 3, true), L"B's byte of a row that matches is A's");
        Assert::AreEqual (std::wstring (L" 050"), rows.GetRowLabel (5));
    }


    TEST_METHOD (Build_ADifferingRowIsDrawnTwiceAAboveB)
    {
        BlockCompareRows  rows;
        vector<bool>      isMatch (kBlockBytes, true);
        bool              isB     = false;
        uint32_t          offset  = 0;



        isMatch[2 * kRowBytes + 7] = false;
        rows.Build (isMatch, kRowBytes);

        Assert::AreEqual ((size_t) kBlockRows + 1, rows.GetRowCount());
        Assert::IsTrue   (rows.GetRow (2) == BlockCompareRow { 2 * kRowBytes, kRowBytes, false, true });
        Assert::IsTrue   (rows.GetRow (3) == BlockCompareRow { 2 * kRowBytes, kRowBytes, true, true });
        Assert::IsTrue   (rows.GetRow (4) == BlockCompareRow { 3 * kRowBytes, kRowBytes, false, false }, L"the rows after it move down one");
        Assert::AreEqual (std::wstring (L"A020"), rows.GetRowLabel (2));
        Assert::AreEqual (std::wstring (L"B020"), rows.GetRowLabel (3));

        Assert::IsTrue   (rows.ToBlock (3 * kRowBytes + 7, isB, offset));
        Assert::IsTrue   (isB);
        Assert::AreEqual (2 * kRowBytes + 7, offset);
        Assert::AreEqual ((uint64_t) (4 * kRowBytes), rows.ToView (3 * kRowBytes, false));
        Assert::AreEqual ((uint64_t) (3 * kRowBytes + 7), rows.ToView (2 * kRowBytes + 7, true));
    }


    TEST_METHOD (Build_EveryRowDifferingDoublesTheRows)
    {
        BlockCompareRows  rows;
        bool              isB    = false;
        uint32_t          offset = 0;



        rows.Build (vector<bool> (kBlockBytes, false), kRowBytes);

        Assert::AreEqual ((size_t) kBlockRows * 2, rows.GetRowCount());

        for (size_t row = 0; row < rows.GetRowCount(); row++)
        {
            Assert::IsTrue (rows.GetRow (row).isPair);
            Assert::AreEqual (row % 2 == 1, rows.GetRow (row).isB);
        }

        Assert::IsTrue   (rows.ToBlock (rows.GetRowCount() * kRowBytes - 1, isB, offset));
        Assert::IsTrue   (isB);
        Assert::AreEqual (kBlockBytes - 1, offset);
        Assert::IsFalse  (rows.ToBlock (rows.GetRowCount() * kRowBytes, isB, offset), L"past the rows");
    }


    TEST_METHOD (Fields_AFieldDiffersWhenItsValuesDifferOrBHasNone)
    {
        BlockField          a;
        BlockField          b;
        vector<BlockField>  others;



        a.offset = 4;
        a.label  = L"File count";
        a.value  = L"2";
        b        = a;

        others.push_back (b);
        Assert::IsTrue  (BlockFieldsView::FindOther (others, a) != nullptr);
        Assert::IsFalse (BlockFieldsView::IsDifferent (a, BlockFieldsView::FindOther (others, a)));

        others[0].value = L"3";
        Assert::IsTrue  (BlockFieldsView::IsDifferent (a, BlockFieldsView::FindOther (others, a)));
        Assert::IsTrue  (BlockFieldsView::IsDifferent (a, nullptr), L"a field B doesn't have");
    }


    TEST_METHOD (Title_HasBothBlocksOnlyWhenTheyDiffer)
    {
        SideNames  names = BlockHeaderText::GetSideNames ("C:\\Disks\\before.po", "C:\\Disks\\after.po");



        Assert::AreEqual (std::wstring (L"Block 313"),                               BlockHeaderText::BuildTitle (313, 313, true, names));
        Assert::AreEqual (std::wstring (L"Block 313"),                               BlockHeaderText::BuildTitle (313, 407, false, names));
        Assert::AreEqual (std::wstring (L"Block 313 in before.po, 407 in after.po"), BlockHeaderText::BuildTitle (313, 407, true, names));
    }


    TEST_METHOD (SideNames_AreTheFileNamesWithTheFolderThatTellsThemApart)
    {
        SideNames  differ = BlockHeaderText::GetSideNames ("C:\\Disks\\before.po", "C:\\Disks\\after.po");
        SideNames  same   = BlockHeaderText::GetSideNames ("C:\\Disks\\Old\\game.po", "C:\\Disks\\New\\game.po");



        Assert::AreEqual (std::wstring (L"before.po"), differ.a);
        Assert::AreEqual (std::wstring (L"after.po"),  differ.b);
        Assert::AreNotEqual (same.a, same.b, L"the same file name in two folders");
        Assert::IsTrue (same.a.starts_with (L"game.po") && same.a.find (L"Old") != std::wstring::npos);
        Assert::IsTrue (same.b.starts_with (L"game.po") && same.b.find (L"New") != std::wstring::npos);
    }
};
