#include "Pch.h"
#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/InspectorHexLook.h"
#include "Core/UnicodeSymbols.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHeaderTextTests
//
//  A box's label and a byte's tip in the hex view, and a block as text for
//  Copy block.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockHeaderTextTests)
{
public:

    //  The separator between a box label's parts.
    static std::wstring Dot()
    {
        return std::wstring (L" ") + s_kpszMiddleDot + L" ";
    }


    TEST_METHOD (ByteTip_WithNoMark_HasNoNote)
    {
        int  noteLine = 0;



        Assert::AreEqual (std::wstring (L"Byte $01F"), BlockHeaderText::BuildByteTip (0x1F, InspectorHexLook::kMarkNone, nullptr, L"", noteLine));
        Assert::AreEqual (-1, noteLine);
    }


    TEST_METHOD (ByteTip_ForALink_ListsTheFieldAndTheBlock)
    {
        BlockField  field;
        int         noteLine = 0;



        field.label = L"Key block";
        field.value = L"2";
        field.link  = 2;

        Assert::AreEqual (std::wstring (L"Byte $004\nKey block: 2\nLinks to block 2. Ctrl+click to open it."),
                          BlockHeaderText::BuildByteTip (4, InspectorHexLook::kMarkLink, &field, L"", noteLine));
        Assert::AreEqual (2, noteLine);
    }


    TEST_METHOD (ByteTip_ForADifference_ListsTheOtherImage)
    {
        int  noteLine = 0;



        Assert::AreEqual (std::wstring (L"Byte $000\nDiffers from other.po"), BlockHeaderText::BuildByteTip (0, InspectorHexLook::kMarkDiffers, nullptr, L"other.po", noteLine));
        Assert::AreEqual (1, noteLine);
    }


    TEST_METHOD (BoxLabel_ForAFilesBlock_DropsTheRoleWhenShortened)
    {
        BlockBoxLabel  label = BlockHeaderText::FormatBoxLabel (90, L"File data", L"BIN/ADTPRO.BIN", L"");



        Assert::AreEqual (L"Block 90" + Dot() + L"File data" + Dot() + L"ADTPRO.BIN", label.full);
        Assert::AreEqual (L"Block 90" + Dot() + L"ADTPRO.BIN",                         label.brief);
    }


    TEST_METHOD (BoxLabel_ForAStructureWithNoFile_HasNoShorterLabel)
    {
        BlockBoxLabel  label = BlockHeaderText::FormatBoxLabel (0, L"Boot blocks", L"", L"");



        Assert::AreEqual (L"Block 0" + Dot() + L"Boot blocks", label.full);
        Assert::IsTrue   (label.brief.empty());
    }


    TEST_METHOD (BoxLabel_ForSeveralFiles_ListsEach)
    {
        BlockBoxLabel  label = BlockHeaderText::FormatBoxLabel (7, L"File data", L"A\nDIR/B", L"");



        Assert::AreEqual (L"Block 7" + Dot() + L"File data" + Dot() + L"A, B", label.full);
    }


    TEST_METHOD (BoxLabel_WithAProblem_HasOnlyTheProblem)
    {
        BlockBoxLabel  label = BlockHeaderText::FormatBoxLabel (11, L"File data", L"ADTPRO.BIN", L"In two or more files");



        Assert::AreEqual (std::wstring (L"Block 11: In two or more files"), label.full);
        Assert::IsTrue   (label.brief.empty());
    }


    TEST_METHOD (BlockText_HasTheOffsetBytesAndText)
    {
        std::array<Byte, 4>  bytes = { 0xC1, 0x42, 0x00, 0x7F };



        Assert::AreEqual (std::wstring (L"0000  C1 42  AB\r\n0002  00 7F  ..\r\n"), BlockHeaderText::BuildBlockText (bytes, 2));
    }
};
