#include "Pch.h"

#include "Ui/Debugger/Panes/SoftRegisterGrid.h"
#include "Ui/Debugger/SoftRegisterLayout.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SoftRegisterLayoutTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MakeRows
    //
    //  RC0-RC31 and then RS0-RS15, as the snapshot has them.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static std::vector<DebuggerViewSnapshot::RegisterRow> MakeRows()
    {
        std::vector<DebuggerViewSnapshot::RegisterRow>  rows;



        for (int i = 0; i < 32; i++)
        {
            rows.push_back ({ std::format ("RC{}", i), std::format ("{:02X}", i + 1) });
        }

        for (int i = 0; i < 16; i++)
        {
            rows.push_back ({ std::format ("RS{}", i), std::format ("{:04X}", 0xBF00 + i) });
        }

        return rows;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SoftRegisterLayoutTests
    //
    //  The registers in each choice of the segmented control, a cell's text,
    //  and the columns that fit a width.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SoftRegisterLayoutTests)
    {
    public:

        TEST_METHOD (RcShowsTheBytesAndThenRs0)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows  = MakeRows();
            std::vector<size_t>                             shown = SoftRegisterLayout::GetShownRows (rows, SoftRegisterLayout::View::Rc);



            Assert::AreEqual ((size_t) 33, shown.size(), L"32 bytes and the soft stack pointer");
            Assert::AreEqual (std::string ("RC0"),  rows[shown.front()].name);
            Assert::AreEqual (std::string ("RC31"), rows[shown[31]].name);
            Assert::AreEqual (std::string ("RS0"),  rows[shown.back()].name);
        }


        TEST_METHOD (RsShowsOnlyTheWords)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows  = MakeRows();
            std::vector<size_t>                             shown = SoftRegisterLayout::GetShownRows (rows, SoftRegisterLayout::View::Rs);



            Assert::AreEqual ((size_t) 16, shown.size());
            Assert::AreEqual (std::string ("RS0"),  rows[shown.front()].name);
            Assert::AreEqual (std::string ("RS15"), rows[shown.back()].name);
        }


        TEST_METHOD (BothShowsEveryRegisterInOrder)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows  = MakeRows();
            std::vector<size_t>                             shown = SoftRegisterLayout::GetShownRows (rows, SoftRegisterLayout::View::Both);



            Assert::AreEqual ((size_t) 48, shown.size());
            Assert::AreEqual ((size_t) 0,  shown.front());
            Assert::AreEqual ((size_t) 47, shown.back());
        }


        TEST_METHOD (Rs0IsNotAddedToTheRcViewWhenTheRowsHaveNone)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows  = { { "RC0", "01" }, { "RS1", "BF01" } };
            std::vector<size_t>                             shown = SoftRegisterLayout::GetShownRows (rows, SoftRegisterLayout::View::Rc);



            Assert::AreEqual ((size_t) 1, shown.size());
        }


        TEST_METHOD (NoRowsShowNothing)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows;



            Assert::IsTrue (SoftRegisterLayout::GetShownRows (rows, SoftRegisterLayout::View::Both).empty());
        }


        TEST_METHOD (TheSegmentsAreRcRsAndBothAndAnUnknownOneIsBoth)
        {
            Assert::IsTrue (SoftRegisterLayout::View::Rc   == SoftRegisterLayout::GetViewAt (0));
            Assert::IsTrue (SoftRegisterLayout::View::Rs   == SoftRegisterLayout::GetViewAt (1));
            Assert::IsTrue (SoftRegisterLayout::View::Both == SoftRegisterLayout::GetViewAt (2));
            Assert::IsTrue (SoftRegisterLayout::View::Both == SoftRegisterLayout::GetViewAt (-1));
            Assert::IsTrue (SoftRegisterLayout::View::Both == SoftRegisterLayout::GetViewAt (7));
            Assert::AreEqual (1, SoftRegisterLayout::GetSegmentOf (SoftRegisterLayout::View::Rs));
        }


        TEST_METHOD (ACellIsTheNameAndTheValueInHex)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows = MakeRows();



            Assert::AreEqual (std::wstring (L"RC5  $06"),    SoftRegisterLayout::GetCellText (rows[5]));
            Assert::AreEqual (std::wstring (L"RS0  $BF00"),  SoftRegisterLayout::GetCellText (rows[32]));
            Assert::AreEqual (std::wstring (L"RS15 $BF0F"),  SoftRegisterLayout::GetCellText (rows[47]));
        }


        TEST_METHOD (TheTipsAreRs0sAndTheChangedOneAndBothOnSeparateLines)
        {
            Assert::AreEqual (std::wstring (L"RS0 (soft stack pointer)"),                    SoftRegisterLayout::GetCellTip ("RS0", false, L"changed"));
            Assert::AreEqual (std::wstring (L"changed"),                                     SoftRegisterLayout::GetCellTip ("RC5", true,  L"changed"));
            Assert::AreEqual (std::wstring (L"RS0 (soft stack pointer)\nchanged"),           SoftRegisterLayout::GetCellTip ("RS0", true,  L"changed"));
            Assert::IsTrue   (SoftRegisterLayout::GetCellTip ("RC5", false, L"changed").empty());
        }


        TEST_METHOD (TheSoftStackPointerTextIsRs0AndItsValueOrNothing)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows = MakeRows();



            Assert::AreEqual (std::wstring (L"RS0 (soft stack pointer): $BF00"), SoftRegisterLayout::GetSoftStackPointerText (rows));
            Assert::IsTrue   (SoftRegisterLayout::GetSoftStackPointerText ({}).empty());
        }


        TEST_METHOD (TheColumnsAreAsManyAsTheWidthHoldsAtLeastOneAndAtMostOneForACell)
        {
            Assert::AreEqual (1,  SoftRegisterLayout::GetColumnCount (50,   100, 48));
            Assert::AreEqual (1,  SoftRegisterLayout::GetColumnCount (0,    100, 48));
            Assert::AreEqual (3,  SoftRegisterLayout::GetColumnCount (350,  100, 48));
            Assert::AreEqual (48, SoftRegisterLayout::GetColumnCount (9000, 100, 48));
            Assert::AreEqual (16, SoftRegisterLayout::GetColumnCount (9000, 100, 16));
        }


        TEST_METHOD (TheRowsAreTheCellsOverTheColumnsRoundedUp)
        {
            Assert::AreEqual (48, SoftRegisterLayout::GetRowCount (48, 1));
            Assert::AreEqual (24, SoftRegisterLayout::GetRowCount (48, 2));
            Assert::AreEqual (16, SoftRegisterLayout::GetRowCount (48, 3));
            Assert::AreEqual (6,  SoftRegisterLayout::GetRowCount (48, 9));
            Assert::AreEqual (1,  SoftRegisterLayout::GetRowCount (48, 48));
            Assert::AreEqual (0,  SoftRegisterLayout::GetRowCount (0, 4));
        }


        TEST_METHOD (TheArrowsMoveWithinAColumnAndAcrossColumns)
        {
            //  Six rows: cell 8 is the third row of the second column.
            Assert::AreEqual (9,  SoftRegisterLayout::GetNeighbor (8, VK_DOWN,  6, 48));
            Assert::AreEqual (7,  SoftRegisterLayout::GetNeighbor (8, VK_UP,    6, 48));
            Assert::AreEqual (14, SoftRegisterLayout::GetNeighbor (8, VK_RIGHT, 6, 48));
            Assert::AreEqual (2,  SoftRegisterLayout::GetNeighbor (8, VK_LEFT,  6, 48));
        }


        TEST_METHOD (TheArrowsStopAtTheEdges)
        {
            Assert::AreEqual (0,  SoftRegisterLayout::GetNeighbor (0,  VK_UP,    6, 48));
            Assert::AreEqual (5,  SoftRegisterLayout::GetNeighbor (5,  VK_DOWN,  6, 48));
            Assert::AreEqual (3,  SoftRegisterLayout::GetNeighbor (3,  VK_LEFT,  6, 48));
            Assert::AreEqual (47, SoftRegisterLayout::GetNeighbor (47, VK_RIGHT, 6, 48));
            Assert::AreEqual (47, SoftRegisterLayout::GetNeighbor (47, VK_DOWN,  6, 48));
        }


        TEST_METHOD (RightFromAShortLastColumnGoesToItsLastCell)
        {
            //  Five rows of 48 cells: the last column has three cells, 45-47.
            Assert::AreEqual (47, SoftRegisterLayout::GetNeighbor (44, VK_RIGHT, 5, 48), L"row 4 of the last column has no cell");
            Assert::AreEqual (45, SoftRegisterLayout::GetNeighbor (40, VK_RIGHT, 5, 48));
        }


        TEST_METHOD (HomeEndAndThePagesGoToTheCornersAndTheColumnsEnds)
        {
            Assert::AreEqual (0,  SoftRegisterLayout::GetNeighbor (20, VK_HOME,  6, 48));
            Assert::AreEqual (47, SoftRegisterLayout::GetNeighbor (20, VK_END,   6, 48));
            Assert::AreEqual (18, SoftRegisterLayout::GetNeighbor (20, VK_PRIOR, 6, 48));
            Assert::AreEqual (23, SoftRegisterLayout::GetNeighbor (20, VK_NEXT,  6, 48));
        }


        TEST_METHOD (AKeyThatDoesNotMoveLeavesThePosition)
        {
            Assert::AreEqual (20, SoftRegisterLayout::GetNeighbor (20, 'A', 6, 48));
            Assert::AreEqual (99, SoftRegisterLayout::GetNeighbor (99, VK_DOWN, 6, 48), L"a position past the cells");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SoftRegisterGridTests
    //
    //  The grid at several widths, and its keys.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SoftRegisterGridTests)
    {
    public:

        static std::vector<SoftRegisterGrid::Cell> MakeCells (SoftRegisterLayout::View view)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows  = MakeRows();
            std::vector<size_t>                             shown = SoftRegisterLayout::GetShownRows (rows, view);
            std::vector<SoftRegisterGrid::Cell>             cells;



            for (size_t index : shown)
            {
                SoftRegisterGrid::Cell  cell;

                cell.index = index;
                cell.text  = SoftRegisterLayout::GetCellText (rows[index]);
                cells.push_back (cell);
            }

            return cells;
        }


        static void Lay (SoftRegisterGrid & grid, int widthPx, int heightPx)
        {
            DxuiDpiScaler  scaler;

            grid.Layout (RECT { 0, 0, widthPx, heightPx }, scaler);
        }


        static DxuiKeyEvent MakeKey (WPARAM vk)
        {
            DxuiKeyEvent  ev;

            ev.vk = vk;
            return ev;
        }


        TEST_METHOD (AllFortyEightRegistersFitAWideEnoughPaneWithoutScrolling)
        {
            SoftRegisterGrid  grid;



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (grid, 800, 120);

            Assert::AreEqual ((size_t) 48, grid.GetCells().size());
            Assert::IsTrue   (grid.GetColumnCount() > 1, L"more than one column");
            Assert::IsTrue   (grid.GetColumnCount() * grid.GetCellWidthPx() <= 800, L"the columns fit the width");
            Assert::IsFalse  (grid.IsScrollable(), L"all the rows are in view");
        }


        TEST_METHOD (ANarrowerPaneHasFewerColumnsAndMoreRows)
        {
            SoftRegisterGrid  wide;
            SoftRegisterGrid  narrow;



            wide.SetCells   (MakeCells (SoftRegisterLayout::View::Both));
            narrow.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (wide,   800, 400);
            Lay (narrow, 300, 400);

            Assert::IsTrue (narrow.GetColumnCount() < wide.GetColumnCount());
            Assert::IsTrue (narrow.GetRowCount()    > wide.GetRowCount());
        }


        TEST_METHOD (APaneTooNarrowForTwoColumnsHasOne)
        {
            SoftRegisterGrid  grid;



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (grid, 40, 100);

            Assert::AreEqual (1,  grid.GetColumnCount());
            Assert::AreEqual (48, grid.GetRowCount());
            Assert::IsTrue   (grid.IsScrollable(), L"48 rows are taller than the pane");
        }


        TEST_METHOD (TheCellsFillDownEachColumnBeforeTheNext)
        {
            SoftRegisterGrid  grid;
            RECT              first  = {};
            RECT              second = {};
            RECT              next   = {};



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (grid, 800, 400);

            Assert::AreEqual ((size_t) 48, grid.GetCells().size());
            Assert::IsTrue   (grid.GetRowCount() > 1);
            Assert::IsTrue   (grid.TryGetCellRect (0, first));
            Assert::IsTrue   (grid.TryGetCellRect (1, second));
            Assert::IsTrue   (grid.TryGetCellRect (grid.GetRowCount(), next));

            Assert::AreEqual (first.left,  second.left, L"the second cell is under the first");
            Assert::IsTrue   (second.top > first.top);
            Assert::AreEqual (first.top,   next.top,    L"the cell after a column's last is at the top of the next");
            Assert::IsTrue   (next.left > first.left);
        }


        TEST_METHOD (TheRcViewHasTheBytesAndRs0AndTheRsViewSixteen)
        {
            SoftRegisterGrid  rc;
            SoftRegisterGrid  rs;



            rc.SetCells (MakeCells (SoftRegisterLayout::View::Rc));
            rs.SetCells (MakeCells (SoftRegisterLayout::View::Rs));
            Lay (rc, 800, 400);
            Lay (rs, 800, 400);

            Assert::AreEqual ((size_t) 33, rc.GetCells().size());
            Assert::AreEqual ((size_t) 16, rs.GetCells().size());
        }


        TEST_METHOD (ACellIsFoundByAPointInIt)
        {
            SoftRegisterGrid  grid;
            RECT              cell = {};



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (grid, 800, 400);

            Assert::IsTrue   (grid.TryGetCellRect (7, cell));
            Assert::AreEqual (7, grid.GetCellAt (POINT { cell.left + 2, cell.top + 2 }));
            Assert::AreEqual (-1, grid.GetCellAt (POINT { 799, 399 }), L"below the last row of the last column");
        }


        TEST_METHOD (TheArrowKeysMoveTheSelectionDownAndAcrossColumns)
        {
            SoftRegisterGrid  grid;
            int               rows = 0;



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (grid, 800, 400);

            Assert::AreEqual ((size_t) 48, grid.GetCells().size());
            rows = grid.GetRowCount();

            grid.SetSelected (0);

            Assert::IsTrue   (grid.OnKey (MakeKey (VK_DOWN)));
            Assert::AreEqual (1, grid.GetSelected());

            Assert::IsTrue   (grid.OnKey (MakeKey (VK_RIGHT)));
            Assert::AreEqual (1 + rows, grid.GetSelected());

            Assert::IsTrue   (grid.OnKey (MakeKey (VK_UP)));
            Assert::AreEqual (rows, grid.GetSelected());

            Assert::IsTrue   (grid.OnKey (MakeKey (VK_LEFT)));
            Assert::AreEqual (0, grid.GetSelected());

            Assert::IsTrue   (grid.OnKey (MakeKey (VK_END)));
            Assert::AreEqual (47, grid.GetSelected());

            Assert::IsTrue   (grid.OnKey (MakeKey (VK_HOME)));
            Assert::AreEqual (0, grid.GetSelected());
        }


        TEST_METHOD (EnterAndF2ActivateTheSelectedRegisterAndEscapeDoesNot)
        {
            SoftRegisterGrid     grid;
            std::vector<size_t>  activated;



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Rs));
            grid.SetOnActivate ([&activated] (size_t index) { activated.push_back (index); });
            Lay (grid, 800, 400);

            Assert::AreEqual ((size_t) 16, grid.GetCells().size());
            grid.SetSelected (2);

            Assert::IsTrue  (grid.OnKey (MakeKey (VK_RETURN)));
            Assert::IsTrue  (grid.OnKey (MakeKey (VK_F2)));
            Assert::IsFalse (grid.OnKey (MakeKey (VK_ESCAPE)));

            Assert::AreEqual ((size_t) 2, activated.size());
            Assert::AreEqual ((size_t) 34, activated[0], L"the third RS register is row 34 of the snapshot");
            Assert::AreEqual ((size_t) 34, activated[1]);
        }


        TEST_METHOD (TheGridTakesFocusAndTabStopsAsAControl)
        {
            SoftRegisterGrid  grid;



            Assert::IsTrue (grid.IsFocusable());
            Assert::IsFalse (grid.IsFocused());

            grid.OnFocusChanged (true);
            Assert::IsTrue (grid.IsFocused());
        }


        TEST_METHOD (ASelectionPastTheNewEndGoesToTheLastCell)
        {
            SoftRegisterGrid  grid;



            grid.SetCells (MakeCells (SoftRegisterLayout::View::Both));
            Lay (grid, 800, 400);
            grid.SetSelected (40);
            grid.SetCells (MakeCells (SoftRegisterLayout::View::Rs));

            Assert::AreEqual (15, grid.GetSelected());
        }
    };
}
