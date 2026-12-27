#include "Pch.h"
#include "CassoExplorer/WizardrySpellGrid.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGridTests
//
//  The colors of the cells: every idle cell has the text boxes' fill, and
//  only the cell under the pointer has the hover color.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardrySpellGridTests)
{
public:

    static constexpr size_t  kCells = 2 * WizardryCharacter::kSpellLevels;


    static std::vector<uint32_t> PaintCells (WizardrySpellGrid & grid)
    {
        MockDxuiPainter        painter;
        MockDxuiTextRenderer   text;
        MockDxuiTheme          theme;
        std::vector<uint32_t>  fills;



        grid.Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::FillRoundedRect)
            {
                fills.push_back (call.argb);
            }
        }

        return fills;
    }


    static void LayOut (WizardrySpellGrid & grid)
    {
        DxuiDpiScaler  scaler;



        grid.Layout (RECT { 0, 0, WizardrySpellGrid::kLabelWidthDip + 700, grid.GetHeightDip() }, scaler);
    }


    TEST_METHOD (IdleCells_HaveTheTextBoxFill)
    {
        WizardrySpellGrid      grid;
        std::vector<uint32_t>  fills;



        LayOut (grid);
        fills = PaintCells (grid);

        Assert::AreEqual (kCells, fills.size());
        Assert::AreEqual ((ptrdiff_t) kCells, std::ranges::count (fills, MockDxuiTheme::s_kBackgroundElevated));
    }


    TEST_METHOD (CellUnderThePointer_HasTheHoverColor)
    {
        WizardrySpellGrid      grid;
        DxuiMouseEvent         move;
        std::vector<uint32_t>  fills;



        LayOut (grid);

        move.kind        = DxuiMouseEventKind::Move;
        move.positionDip = POINT { WizardrySpellGrid::kLabelWidthDip + 250, WizardrySpellGrid::kRowHeightDip + 10 };
        grid.OnMouse (move);

        fills = PaintCells (grid);

        Assert::AreEqual (kCells, fills.size());
        Assert::AreEqual (MockDxuiTheme::s_kHoverBackground, fills[2], L"Mage, spell level 3");
        Assert::AreEqual ((ptrdiff_t) kCells - 1, std::ranges::count (fills, MockDxuiTheme::s_kBackgroundElevated));
    }
};
