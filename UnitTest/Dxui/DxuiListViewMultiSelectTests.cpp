#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListViewMultiSelectTests
//
//  Multiple selection on DxuiListView: a plain click replaces the selection,
//  Ctrl toggles one row, Shift extends from the anchor by click or arrow, and
//  Ctrl+A takes every row. Also the sort and activate callbacks a consumer of
//  a multi-select list relies on. A single-select list keeps its one row in
//  the selected set, so a consumer can always read GetSelectedRows.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiListViewMultiSelectTests)
{
public:

    static void  ConfigureList (DxuiListView & list, int rows)
    {
        DxuiDpiScaler                                 scaler;
        std::vector<DxuiListView::Column>             cols;
        std::vector<std::vector<DxuiListView::Cell>>  data;
        int                                           i = 0;

        scaler.SetDpi (96);

        cols.push_back (DxuiListView::Column { L"Name", 80 });
        cols.push_back (DxuiListView::Column { L"Size", 60 });

        for (i = 0; i < rows; i++)
        {
            data.push_back ({ DxuiListView::Cell { L"row", false }, DxuiListView::Cell { L"1", false } });
        }

        list.SetColumns       (std::move (cols));
        list.SetRows          (std::move (data));
        list.SetMultiSelect   (true);
        list.SetKeyboardColumnNav (true);
        list.Layout           (RECT { 0, 0, 400, 300 }, scaler);
    }


    static DxuiKeyEvent  MakeKey (WPARAM vk, bool shift = false, bool ctrl = false)
    {
        DxuiKeyEvent  ev;

        ev.kind  = DxuiKeyEventKind::Down;
        ev.vk    = vk;
        ev.shift = shift;
        ev.ctrl  = ctrl;
        return ev;
    }


    static std::vector<int>  Rows (std::initializer_list<int> rows)
    {
        return std::vector<int> (rows);
    }


    TEST_METHOD (PlainClick_ReplacesSelection)
    {
        DxuiListView  list;

        ConfigureList (list, 10);

        list.ClickRow (2, false, false);
        list.ClickRow (5, true,  false);
        list.ClickRow (7, false, false);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 7 }));
        Assert::AreEqual (7, list.GetAnchorRow());
    }


    static DxuiMouseEvent  MakeMouse (DxuiMouseEventKind kind, const DxuiListView & list, int row)
    {
        DxuiMouseEvent  ev;
        int             y = 0;

        while (y < 300 && list.HitTestRow (40, y) != row)
        {
            y++;
        }

        ev.kind        = kind;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { 40, y };

        return ev;
    }


    TEST_METHOD (PressOnASelectedRow_KeepsTheSelectionUntilRelease)
    {
        DxuiListView  list;
        int           changes = 0;

        ConfigureList (list, 10);

        list.ClickRow (2, false, false);
        list.ClickRow (5, true,  false);
        list.SetOnSelectionChanged ([&changes] (int) { changes++; });

        list.AsControl().OnMouse (MakeMouse (DxuiMouseEventKind::Down, list, 5));

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 2, 5 }), L"a drag starting here takes both rows");

        list.AsControl().OnMouse (MakeMouse (DxuiMouseEventKind::Up, list, 5));

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 5 }), L"a click without a drag selects only its row");
        Assert::AreEqual (1, changes, L"and the release raises the selection change");
    }

    TEST_METHOD (CtrlClick_TogglesOneRow)
    {
        DxuiListView  list;

        ConfigureList (list, 10);

        list.ClickRow (2, false, false);
        list.ClickRow (5, true,  false);
        list.ClickRow (8, true,  false);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 2, 5, 8 }));

        list.ClickRow (5, true, false);

        Assert::IsTrue  (list.GetSelectedRows() == Rows ({ 2, 8 }));
        Assert::IsFalse (list.IsRowSelected (5));
    }


    //  A press and release on a row, with Ctrl or not.
    static void  Click (DxuiListView & list, int row, bool ctrl)
    {
        DxuiMouseEvent  ev;
        RECT            cell = {};

        Assert::IsTrue (list.GetCellTextRectPx (row, 0, cell));

        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 };
        ev.ctrl        = ctrl;

        ev.kind = DxuiMouseEventKind::Down;
        (void) list.AsControl().OnMouse (ev);

        ev.kind = DxuiMouseEventKind::Up;
        (void) list.AsControl().OnMouse (ev);
    }


    //  A row a Ctrl+click takes out of the selection is out of it after the
    //  button comes up, even when one row is left, or none.
    TEST_METHOD (CtrlClickOffStaysOffOnRelease)
    {
        DxuiListView  list;

        ConfigureList (list, 10);

        Click (list, 2, false);
        Click (list, 4, true);
        Click (list, 4, true);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 2 }), L"the row taken out stays out");

        Click (list, 2, true);

        Assert::IsTrue (list.GetSelectedRows().empty(), L"the only row taken out too");
    }


    TEST_METHOD (ShiftClick_ExtendsFromAnchorInEitherDirection)
    {
        DxuiListView  list;

        ConfigureList (list, 10);

        list.ClickRow (4, false, false);
        list.ClickRow (7, false, true);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 4, 5, 6, 7 }));

        list.ClickRow (2, false, true);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 2, 3, 4 }));
        Assert::AreEqual (4, list.GetAnchorRow());
        Assert::AreEqual (2, list.GetSelectedRow());
    }


    TEST_METHOD (ShiftArrow_ExtendsFromAnchor)
    {
        DxuiListView  list;

        ConfigureList (list, 10);

        list.ClickRow (3, false, false);

        Assert::IsTrue (list.OnKey (MakeKey (VK_TAB)));
        Assert::IsTrue (list.OnKey (MakeKey (VK_DOWN, true)));
        Assert::IsTrue (list.OnKey (MakeKey (VK_DOWN, true)));

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 3, 4, 5 }));

        Assert::IsTrue (list.OnKey (MakeKey (VK_DOWN)));

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 6 }));
    }


    TEST_METHOD (CtrlA_SelectsEveryRow)
    {
        DxuiListView  list;

        ConfigureList (list, 4);

        list.ClickRow (1, false, false);

        Assert::IsTrue (list.OnKey (MakeKey (VK_TAB)));
        Assert::IsTrue (list.OnKey (MakeKey ('A', false, true)));

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 0, 1, 2, 3 }));
    }


    TEST_METHOD (SetSelectedRows_SortsAndDropsOutOfRange)
    {
        DxuiListView  list;

        ConfigureList (list, 5);

        list.SetSelectedRows ({ 4, 1, 9, 1, -2 }, 1);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 1, 4 }));
        Assert::AreEqual (1, list.GetAnchorRow());
    }


    TEST_METHOD (ShrinkingRows_PrunesSelection)
    {
        DxuiListView                                  list;
        std::vector<std::vector<DxuiListView::Cell>>  data;

        ConfigureList (list, 10);

        list.SetSelectedRows ({ 1, 6, 9 }, 1);

        data.assign (5, { DxuiListView::Cell { L"row", false }, DxuiListView::Cell { L"1", false } });
        list.SetRows (std::move (data));

        for (int row : list.GetSelectedRows())
        {
            Assert::IsTrue (row < 5);
        }
    }


    TEST_METHOD (SingleSelect_KeepsOneRowInTheSet)
    {
        DxuiListView  list;

        ConfigureList (list, 10);
        list.SetMultiSelect (false);

        list.ClickRow (2, false, false);
        list.ClickRow (6, true,  true);

        Assert::IsTrue (list.GetSelectedRows() == Rows ({ 6 }));
    }


    //  A single-select list calls the selection callback for a keyboard
    //  move only once it opts in, as the debugger's panes do.
    TEST_METHOD (SingleSelect_KeyboardMoveIsReportedWhenAsked)
    {
        DxuiListView  list;
        int           reported = -1;

        ConfigureList (list, 10);
        list.SetMultiSelect        (false);
        list.SetOnSelectionChanged ([&reported] (int row) { reported = row; });
        list.ClickRow              (2, false, false);
        reported = -1;

        Assert::IsTrue   (list.OnKey (MakeKey (VK_TAB)));
        Assert::IsTrue   (list.OnKey (MakeKey (VK_DOWN)));
        Assert::AreEqual (-1, reported, L"not reported by default");

        list.SetKeyboardMoveNotify (true);

        Assert::IsTrue   (list.OnKey (MakeKey (VK_DOWN)));
        Assert::AreEqual (4, reported, L"reported once asked");
    }


    TEST_METHOD (Enter_ReportsActivateForTheKeyboardRow)
    {
        DxuiListView  list;
        int           activated = -1;

        ConfigureList (list, 10);
        list.SetOnActivateRow ([&activated] (int row) { activated = row; });

        list.ClickRow (3, false, false);

        Assert::IsTrue (list.OnKey (MakeKey (VK_TAB)));
        Assert::IsTrue (list.OnKey (MakeKey (VK_RETURN)));

        Assert::AreEqual (3, activated);
    }


    //  A list without keyboard column navigation, as the debugger's call
    //  stack, activates its selected row on Enter too.
    TEST_METHOD (Enter_ActivatesTheRowWithoutColumnNavigation)
    {
        DxuiListView  list;
        int           activated = -1;

        ConfigureList (list, 10);
        list.SetKeyboardColumnNav (false);
        list.SetOnActivateRow ([&activated] (int row) { activated = row; });

        list.ClickRow (2, false, false);

        Assert::IsTrue   (list.OnKey (MakeKey (VK_RETURN)));
        Assert::AreEqual (2, activated);
    }


    TEST_METHOD (HeaderEnter_ReportsSortColumnWithoutReorderingRows)
    {
        DxuiListView  list;
        int           sorted = -1;

        ConfigureList (list, 3);
        list.SetShowHeader   (true);
        list.SetOnSortColumn ([&sorted] (int column) { sorted = column; });
        list.SetShowHeader   (true);

        list.ClickRow (2, false, false);

        Assert::IsTrue (list.OnKey (MakeKey (VK_TAB)));
        Assert::IsTrue (list.OnKey (MakeKey (VK_TAB)));
        Assert::IsTrue (list.OnKey (MakeKey (VK_RETURN)));

        Assert::AreEqual (0, sorted);
        Assert::AreEqual (2, list.GetSelectedRow());
    }


    TEST_METHOD (CtrlClick_ReportsSelectionChanged)
    {
        DxuiListView  list;
        int           reported = -1;
        int           calls    = 0;

        ConfigureList (list, 10);
        list.SetOnSelectionChanged ([&] (int row) { reported = row; calls++; });

        list.ClickRow (4, true, false);

        Assert::AreEqual (4, reported);
        Assert::AreEqual (1, calls);
    }
};
