#include "Pch.h"
#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareTextTests
//
//  The block area's text while comparing, without a window: the fields' A
//  and B columns, the header line's title and the images' file names.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockCompareTextTests)
{
public:

    static constexpr uint32_t  kBlockBytes = 512;
    static constexpr uint32_t  kRowBytes   = 16;
    static constexpr uint32_t  kBlockRows  = kBlockBytes / kRowBytes;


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
