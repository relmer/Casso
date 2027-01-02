#include "Pch.h"
#include "MockDxuiTextRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextLayoutWrapTests
//
//  Where measured text wraps, with each character 7 pixels wide.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiTextLayoutWrapTests)
{
public:

    static constexpr float  kCharPx = 7.0f;


    static std::vector<std::wstring> Wrap (const DxuiTextLayout::Row & row, int characters)
    {
        MockDxuiTextRenderer       renderer;
        DxuiTextLayout             layout;
        std::vector<std::wstring>  lines;



        layout.SetProportional (true);
        layout.SetCellSize     ((int) kCharPx, kCharPx, 16);
        layout.SetRows         ({ row });
        layout.Measure         (renderer, DxuiFontHandle());
        layout.Wrap            ((float) characters * kCharPx, characters, 1.0f);

        for (const DxuiTextLayout::Line & line : layout.GetLines())
        {
            lines.push_back (row.cells.back().substr ((size_t) line.start, (size_t) line.length));
        }

        return lines;
    }


    TEST_METHOD (AList_WrapsBetweenItems)
    {
        DxuiTextLayout::Row  row { { L"Dagger (21), Rope and spikes (24), Axe" } };

        Assert::IsTrue (Wrap (row, 26) == std::vector<std::wstring> ({ L"Dagger (21), Rope and ", L"spikes (24), Axe" }));

        row.isList = true;
        Assert::IsTrue (Wrap (row, 24) == std::vector<std::wstring> ({ L"Dagger (21), ", L"Rope and spikes (24), ", L"Axe" }));
    }


    //  Though the line before it is less than half full.
    TEST_METHOD (AListItemThatFitsOnALine_IsNotSplit)
    {
        DxuiTextLayout::Row  row { { L"Axe, Breast Plate +1, Cloth" } };

        row.isList = true;
        Assert::IsTrue (Wrap (row, 18) == std::vector<std::wstring> ({ L"Axe, ", L"Breast Plate +1, ", L"Cloth" }));
    }


    TEST_METHOD (AListItemLongerThanALine_WrapsBetweenWords)
    {
        DxuiTextLayout::Row  row { { L"Axe, a sword of the longest name" } };

        row.isList = true;
        Assert::IsTrue (Wrap (row, 20) == std::vector<std::wstring> ({ L"Axe, a sword of the ", L"longest name" }));
    }


    TEST_METHOD (BalancedText_HasNoShortLastLine)
    {
        DxuiTextLayout::Row  row { { L"ROB   Dwarf thief, female, level 4" } };

        Assert::IsTrue (Wrap (row, 33) == std::vector<std::wstring> ({ L"ROB   Dwarf thief, female, level ", L"4" }));

        row.isList     = true;
        row.isBalanced = true;
        Assert::IsTrue (Wrap (row, 33) == std::vector<std::wstring> ({ L"ROB   Dwarf thief, ", L"female, level 4" }));
        Assert::AreEqual ((size_t) 1, Wrap (row, 40).size(), L"Text that fits is one line");
    }


    TEST_METHOD (BalancedText_OfManyLines_WrapsInTheFullWidth)
    {
        DxuiTextLayout::Row  row { { L"one two three four five six seven eight nine ten" } };
        auto                 plain = Wrap (row, 13);

        row.isBalanced = true;
        Assert::IsTrue (plain.size() > 3);
        Assert::IsTrue (Wrap (row, 13) == plain);
    }


    TEST_METHOD (BalancedText_DoesNotSplitAWord)
    {
        DxuiTextLayout::Row  row { { L"Extraordinarily it" } };

        row.isBalanced = true;
        Assert::IsTrue (Wrap (row, 17) == std::vector<std::wstring> ({ L"Extraordinarily ", L"it" }));
    }
};
