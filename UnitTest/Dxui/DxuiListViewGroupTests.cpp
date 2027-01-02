#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListViewGroupTests
//
//  Group headers in Details view: a header line above each group's first
//  row, row indices unchanged, and the scroll counted in lines.
//
//  Geometry: a 400x300 px rect at 96 DPI with the header hidden, so a line
//  is 30 px and ten fit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiListViewGroupTests)
{
public:

    static void  ConfigureList (DxuiListView & list, int rows)
    {
        DxuiDpiScaler                                  scaler;
        std::vector<DxuiListView::Column>              cols;
        std::vector<std::vector<DxuiListView::Cell>>   cells;
        RECT                                           rect = { 0, 0, 400, 300 };

        scaler.SetDpi (96);

        cols.push_back (DxuiListView::Column{ L"C", 40 });
        list.SetColumns    (std::move (cols));
        list.SetShowHeader (false);
        list.SetMultiSelect (true);
        list.Layout        (rect, scaler);

        for (int i = 0; i < rows; i++)
        {
            cells.push_back ({ DxuiListView::Cell{ L"row", false } });
        }

        list.SetRows (std::move (cells));
    }



    //  Rows 0-2 in A, 3-5 in B: lines are A, 0, 1, 2, B, 3, 4, 5.
    TEST_METHOD (HitTest_HeadersTakeTheirOwnLines)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });

        Assert::AreEqual (-1, list.HitTestRow         (10,  5));
        Assert::AreEqual ( 0, list.HitTestGroupHeader (10,  5));
        Assert::AreEqual ( 0, list.HitTestRow         (10, 35));
        Assert::AreEqual ( 2, list.HitTestRow         (10, 95));
        Assert::AreEqual (-1, list.HitTestRow         (10, 125));
        Assert::AreEqual ( 1, list.HitTestGroupHeader (10, 125));
        Assert::AreEqual ( 3, list.HitTestRow         (10, 155));
        Assert::AreEqual (-1, list.HitTestGroupHeader (10, 155));
    }



    TEST_METHOD (SelectGroup_SelectsItsRows)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SelectGroup (1);

        Assert::AreEqual ((size_t) 3, list.GetSelectedRows().size());
        Assert::IsTrue (list.IsRowSelected (3) && list.IsRowSelected (4) && list.IsRowSelected (5));
        Assert::IsFalse (list.IsRowSelected (2));
    }



    //  A list that selects one row can't select a group's, so its header has
    //  the focus alone.
    TEST_METHOD (SelectGroup_SelectsNoneInASingleSelectList)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetMultiSelect (false);
        list.SetKeyboardColumnNav (true);
        list.OnFocusChanged (true);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SetSelectedRow (2);

        list.OnKey (Key (VK_DOWN));
        Assert::AreEqual (1,  list.GetFocusedGroup());
        Assert::AreEqual (-1, list.GetSelectedRow());

        list.OnKey (Key (VK_DOWN));
        Assert::AreEqual (-1, list.GetFocusedGroup());
        Assert::AreEqual (3,  list.GetSelectedRow());

        list.SelectGroup (0);
        list.SetSelectedRow (4);
        Assert::AreEqual (-1, list.GetFocusedGroup(), L"selecting a row takes the focus from the header");
    }



    TEST_METHOD (Scroll_CountsHeaderLines)
    {
        DxuiListView  list;

        ConfigureList (list, 30);
        list.SetGroups ({ { L"A", 0 }, { L"B", 15 } });

        //  32 lines, ten shown.
        list.SetTopRow (1000);
        Assert::AreEqual (22, list.GetTopRow());
    }



    TEST_METHOD (EnsureVisible_BringsAGroupsHeaderWithItsFirstRow)
    {
        DxuiListView  list;

        ConfigureList (list, 30);
        list.SetGroups ({ { L"A", 0 }, { L"B", 15 } });

        //  Row 15 is on line 17, its header on line 16.
        list.SetTopRow (20);
        list.EnsureVisible (15);
        Assert::AreEqual (16, list.GetTopRow());

        list.SetTopRow (0);
        list.EnsureVisible (15);
        Assert::AreEqual (8, list.GetTopRow());
    }



    TEST_METHOD (NoGroups_LinesAreRows)
    {
        DxuiListView  list;

        ConfigureList (list, 6);

        Assert::AreEqual (0, list.HitTestRow (10, 5));
        Assert::AreEqual (-1, list.HitTestGroupHeader (10, 5));
    }


    static DxuiMouseEvent  Press (int x, int y)
    {
        DxuiMouseEvent  ev;

        ev.kind        = DxuiMouseEventKind::Down;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { x, y };
        return ev;
    }



    static DxuiKeyEvent  Key (WPARAM vk)
    {
        DxuiKeyEvent  ev;

        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = vk;
        return ev;
    }



    //  Collapsed, B keeps its header and hides 3-5: lines are A, 0, 1, 2, B.
    TEST_METHOD (Collapse_HidesRowsAndKeepsTheHeader)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SetGroupCollapsed (1, true);

        Assert::IsTrue   (list.IsGroupCollapsed (1));
        Assert::AreEqual ( 1, list.HitTestGroupHeader (10, 125));
        Assert::AreEqual (-1, list.HitTestRow         (10, 155), L"Nothing below a collapsed last group");

        //  Set again under the same labels, it stays collapsed.
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        Assert::IsTrue   (list.IsGroupCollapsed (1));

        list.SetAllGroupsCollapsed (false);
        Assert::AreEqual ( 3, list.HitTestRow (10, 155));
    }



    //  The y at which a string was last drawn, or -1000 when it was not.
    static float  GetDrawnY (const MockDxuiTextRenderer & text, const std::wstring & s)
    {
        float  y = -1000.0f;

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString && call.text == s)
            {
                y = call.y;
            }
        }

        return y;
    }



    //  A's rows (90 px) slide up under its header over 250 ms on an ease in
    //  and out: halfway through, 45 px of them show, clipped below the header,
    //  and B's header follows their edge.
    TEST_METHOD (Collapse_SlidesTheRowsUnderTheHeader)
    {
        DxuiListView                                   list;
        MockDxuiPainter                                painter;
        MockDxuiTextRenderer                           text;
        MockDxuiTheme                                  theme;
        int64_t                                        now  = 1000;
        std::vector<std::vector<DxuiListView::Cell>>   cells;
        bool                                           clip = false;

        ConfigureList (list, 6);

        for (int i = 0; i < 6; i++)
        {
            cells.push_back ({ DxuiListView::Cell{ L"r" + std::to_wstring (i), false } });
        }

        //  Narrow enough for the 40 px column, so it is drawn rather than elided.
        text.SetCannedMetrics (L"r2", SIZE { 8, 16 });

        list.SetRows   (std::move (cells));
        list.SetClock  ([&now] () { return now; });
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SetGroupCollapsed (0, true);

        list.Paint (painter, text, theme);
        Assert::AreEqual (120.0f, GetDrawnY (text, L"B"), L"At the start nothing has moved");
        Assert::IsTrue   (list.IsGroupSliding());

        now += 125;
        text.Reset();
        list.Paint (painter, text, theme);
        Assert::AreEqual (75.0f,  GetDrawnY (text, L"B"),  0.5f);
        Assert::AreEqual (45.0f,  GetDrawnY (text, L"r2"), 0.5f, L"Lifted by the 45 px out of sight");

        for (const RecordedTextCall & call : text.Calls())
        {
            clip = clip || (call.kind == RecordedTextKind::PushClipRect && call.y == 30.0f && std::abs (call.height - 45.0f) < 0.5f);
        }

        Assert::IsTrue (clip, L"Clipped to the 45 px under A's header");

        now += 125;
        Assert::IsTrue  (list.IsGroupSliding(), L"Once more, for the frame where it rests");
        Assert::IsFalse (list.IsGroupSliding());

        text.Reset();
        list.Paint (painter, text, theme);
        Assert::AreEqual (30.0f,   GetDrawnY (text, L"B"));
        Assert::AreEqual (-1000.0f, GetDrawnY (text, L"r2"));
    }



    //  The chevron at the header's start toggles; the rest of it selects.
    TEST_METHOD (HeaderPress_ChevronTogglesAndLabelSelects)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });

        list.AsControl().OnMouse (Press (15, 125));
        Assert::IsTrue   (list.IsGroupCollapsed (1));
        Assert::AreEqual (1, list.GetFocusedGroup());

        list.AsControl().OnMouse (Press (200, 5));
        Assert::IsFalse  (list.IsGroupCollapsed (0));
        Assert::AreEqual (0, list.GetFocusedGroup());
        Assert::AreEqual ((size_t) 3, list.GetSelectedRows().size());
    }



    //  With headers that don't select, a press on one or the keyboard moving to
    //  it doesn't change the selection.
    TEST_METHOD (HeaderThatDoesNotSelect_TakesTheFocusAlone)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetHeaderSelects (false);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SetSelectedRow (1);

        list.AsControl().OnMouse (Press (200, 125));
        Assert::AreEqual (1, list.GetFocusedGroup());
        Assert::AreEqual ((size_t) 1, list.GetSelectedRows().size());
        Assert::IsTrue   (list.IsRowSelected (1));

        list.AsControl().OnMouse (Press (200, 125));
        Assert::IsTrue   (list.IsGroupCollapsed (1), L"the second press of a double-click");
        Assert::AreEqual ((size_t) 1, list.GetSelectedRows().size());
    }



    //  A header's check box toggles by a press or by Space on the header. The
    //  group stays open and the selection is the same.
    TEST_METHOD (HeaderCheck_TogglesByPressAndSpace)
    {
        DxuiListView                       list;
        DxuiListView::Group                on      { L"A", 0 };
        DxuiListView::Group                fixed   { L"B", 3 };
        std::vector<std::pair<int, bool>>  toggles;
        RECT                               box     = {};

        on.check    = DxuiListView::Cell::Check::On;
        fixed.check = DxuiListView::Cell::Check::OffFixed;

        ConfigureList (list, 6);
        list.SetKeyboardColumnNav   (true);
        list.SetGroups              ({ on, fixed });
        list.SetOnGroupCheckToggled ([&] (int group, bool checked) { toggles.push_back ({ group, checked }); });

        Assert::IsTrue   (list.TryGetGroupCheckRectPx (0, box));
        list.AsControl().OnMouse (Press ((box.left + box.right) / 2, (box.top + box.bottom) / 2));

        Assert::AreEqual ((size_t) 1, toggles.size());
        Assert::IsTrue   (toggles[0] == std::pair<int, bool> { 0, false });
        Assert::IsFalse  (list.IsGroupCollapsed (0));
        Assert::IsTrue   (list.GetSelectedRows().empty());

        list.OnKey (Key (VK_SPACE));
        Assert::AreEqual ((size_t) 2, toggles.size(), L"the header has the keyboard after the press");

        Assert::IsTrue   (list.TryGetGroupCheckRectPx (1, box));
        list.AsControl().OnMouse (Press ((box.left + box.right) / 2, (box.top + box.bottom) / 2));
        Assert::AreEqual ((size_t) 2, toggles.size(), L"a fixed box stays as it is");
    }



    //  A key matches the groups set again, so the group stays open with a new
    //  count in the label.
    TEST_METHOD (SetGroups_MatchesByKey)
    {
        DxuiListView         list;
        DxuiListView::Group  group { L"user (2)", 0, true };

        group.key = L"user";

        ConfigureList (list, 3);
        list.SetGroups ({ group });
        Assert::IsTrue (list.IsGroupCollapsed (0));

        list.SetGroupCollapsed (0, false);
        group.label = L"user (3)";
        list.SetGroups ({ group });
        Assert::IsFalse (list.IsGroupCollapsed (0));
    }



    //  Focus on a list whose groups are all closed goes to the first header, a
    //  tip is the header's, and neither typing nor a search finds a row in a
    //  closed group.
    TEST_METHOD (CollapsedRows_AreNotFocusedOrFound)
    {
        DxuiListView         list;
        DxuiListView::Group  group { L"A", 0, true };
        DxuiTip              tip;
        DxuiKeyEvent         typed;
        int                  index = 0;
        int                  count = 0;

        group.tip = L"In the user table";

        ConfigureList (list, 3);
        list.SetKeyboardColumnNav (true);
        list.SetGroups ({ group });
        list.OnFocusChanged (true);

        Assert::AreEqual (0, list.GetFocusedGroup());
        Assert::IsTrue   (list.TryGetTip (POINT { 100, 5 }, tip));
        Assert::AreEqual (std::wstring (L"In the user table"), tip.text);

        (void) list.SelectMatch (L"row", false, false, false, true, index, count);
        Assert::AreEqual (0, count);

        typed.kind = DxuiKeyEventKind::Char;
        typed.vk   = L'r';
        list.OnKey (typed);
        Assert::AreEqual (0, list.GetFocusedGroup());
    }



    //  Down from the last row of A reaches B's header, selecting B's rows;
    //  Left there collapses B and Right opens it.
    TEST_METHOD (Keys_HeaderIsAStopAndLeftRightToggle)
    {
        DxuiListView  list;

        ConfigureList (list, 6);
        list.SetKeyboardColumnNav (true);
        list.OnFocusChanged (true);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SetSelectedRow (2);

        list.OnKey (Key (VK_DOWN));
        Assert::AreEqual (1, list.GetFocusedGroup());
        Assert::IsTrue   (list.IsRowSelected (3) && list.IsRowSelected (5));

        list.OnKey (Key (VK_LEFT));
        Assert::IsTrue   (list.IsGroupCollapsed (1));

        list.OnKey (Key (VK_RIGHT));
        Assert::IsFalse  (list.IsGroupCollapsed (1));

        list.OnKey (Key (VK_DOWN));
        Assert::AreEqual (-1, list.GetFocusedGroup());
        Assert::AreEqual ( 3, list.GetSelectedRow());
    }


    //  With one row selected at a time, a header is selected with no row, by
    //  key or by click, and every move is reported.
    TEST_METHOD (SingleSelect_AHeaderIsSelectedWithNoRow)
    {
        DxuiListView      list;
        std::vector<int>  reported;

        ConfigureList (list, 6);
        list.SetMultiSelect        (false);
        list.SetKeyboardColumnNav  (true);
        list.SetKeyboardMoveNotify (true);
        list.SetOnSelectionChanged ([&reported] (int row) { reported.push_back (row); });
        list.OnFocusChanged (true);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.SetSelectedRow (2);

        list.OnKey (Key (VK_DOWN));
        Assert::AreEqual ( 1, list.GetFocusedGroup());
        Assert::AreEqual (-1, list.GetSelectedRow());

        list.OnKey (Key (VK_DOWN));
        Assert::AreEqual (-1, list.GetFocusedGroup());
        Assert::AreEqual ( 3, list.GetSelectedRow());

        list.OnKey (Key (VK_END));
        Assert::AreEqual ( 5, list.GetSelectedRow());
        Assert::IsTrue   (reported == std::vector<int> { -1, 3, 5 });

        list.AsControl().OnMouse (Press (15, 5));
        Assert::IsTrue   (list.IsGroupCollapsed (0));
        Assert::AreEqual ( 0, list.GetFocusedGroup());
        Assert::AreEqual (-1, list.GetSelectedRow());

        list.SetSelectedRow (4);
        Assert::AreEqual (-1, list.GetFocusedGroup());
    }



    //  Rows chosen from a header take Ctrl clicks as any selection does,
    //  down to one row left.
    TEST_METHOD (CtrlClick_AfterAHeaderKeepsTheRest)
    {
        DxuiListView    list;
        DxuiMouseEvent  ev = Press (200, 155);

        ConfigureList (list, 6);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.AsControl().OnMouse (Press (200, 125));

        ev.ctrl = true;
        list.AsControl().OnMouse (ev);
        ev.kind = DxuiMouseEventKind::Up;
        list.AsControl().OnMouse (ev);

        Assert::IsFalse  (list.IsRowSelected (3));
        Assert::IsTrue   (list.IsRowSelected (4) && list.IsRowSelected (5));

        ev = Press (200, 185);
        ev.ctrl = true;
        list.AsControl().OnMouse (ev);
        ev.kind = DxuiMouseEventKind::Up;
        list.AsControl().OnMouse (ev);

        Assert::IsFalse  (list.IsRowSelected (4), L"Ctrl took the row off");
        Assert::IsTrue   (list.IsRowSelected (5), L"and the last one stayed");
    }


    //  From a header's selection, Ctrl walks the focus without changing it,
    //  and Ctrl+Space adds the focused row, as in Explorer.
    TEST_METHOD (CtrlKeys_MoveFocusAndSpaceToggles)
    {
        DxuiListView  list;
        DxuiKeyEvent  up    = Key (VK_UP);
        DxuiKeyEvent  space = Key (VK_SPACE);

        ConfigureList (list, 6);
        list.SetKeyboardColumnNav (true);
        list.OnFocusChanged (true);
        list.SetGroups ({ { L"A", 0 }, { L"B", 3 } });
        list.AsControl().OnMouse (Press (200, 125));

        up.ctrl    = true;
        space.ctrl = true;

        list.OnKey (up);
        Assert::AreEqual (-1, list.GetFocusedGroup());
        Assert::AreEqual ( 2, list.GetSelectedRow(), L"Focus on row 2");
        Assert::AreEqual ((size_t) 3, list.GetSelectedRows().size(), L"selection untouched");

        list.OnKey (space);
        Assert::IsTrue   (list.IsRowSelected (2));
        Assert::AreEqual ((size_t) 4, list.GetSelectedRows().size());

        list.OnKey (space);
        Assert::IsFalse  (list.IsRowSelected (2), L"and toggles off again");
    }


    //  Medium icons in 400 px: A's six items take two rows under its header,
    //  and B starts a row of its own under its header.
    TEST_METHOD (ItemsView_HeadersAndRowsStackByGroup)
    {
        DxuiListView  list;
        RECT          item0 = {};
        RECT          item1 = {};
        RECT          item5 = {};
        RECT          item6 = {};

        ConfigureList (list, 8);
        list.SetView   (DxuiListView::View::MediumIcons);
        list.SetGroups ({ { L"A", 0 }, { L"B", 6 } });

        Assert::IsTrue (list.GetItemRectPx (0, item0) && list.GetItemRectPx (1, item1));
        Assert::IsTrue (list.GetItemRectPx (5, item5) && list.GetItemRectPx (6, item6));

        Assert::AreEqual ( 0, list.HitTestGroupHeader (10, item0.top - 5), L"A's header is over its first row");
        Assert::AreEqual ( 0, list.HitTestRow         (item0.left + 2, item0.top + 2));
        Assert::IsTrue   (item5.top > item0.top, L"A's last item is on a second row");
        Assert::AreEqual ( 5, list.HitTestRow         (item5.left + 2, item5.top + 2));
        Assert::AreEqual (-1, list.HitTestRow         (item5.left + (item1.left - item0.left) + 2, item5.top + 2), L"and nothing follows it there");
        Assert::AreEqual ( 1, list.HitTestGroupHeader (10, item6.top - 5), L"B's header is over its first row");
        Assert::AreEqual ( 6, list.HitTestRow         (item6.left + 2, item6.top + 2));

        list.SetGroupCollapsed (0, true);
        Assert::AreEqual ( 1, list.HitTestGroupHeader (10, item0.top + 5), L"B's header moves up under a collapsed A");
    }



    //  Home in a grouped item view selects the first item, past the header
    //  above it, as Explorer's does; Shift selects from the anchor to it, and
    //  Ctrl moves only the focus.
    TEST_METHOD (ItemsView_HomeSelectsTheFirstItem)
    {
        DxuiListView  list;
        DxuiKeyEvent  shiftHome = Key (VK_HOME);
        DxuiKeyEvent  ctrlHome  = Key (VK_HOME);
        int           reported  = -1;

        ConfigureList (list, 8);
        list.SetKeyboardColumnNav (true);
        list.OnFocusChanged (true);
        list.SetView   (DxuiListView::View::MediumIcons);
        list.SetGroups ({ { L"A", 0 }, { L"B", 6 } });
        list.SetSelectedRow (6);
        list.SetOnSelectionChanged ([&reported] (int row) { reported = row; });

        list.OnKey (Key (VK_HOME));

        Assert::AreEqual (-1, list.GetFocusedGroup(),            L"not A's header");
        Assert::AreEqual ( 0, list.GetSelectedRow(),             L"the focus is on the first item");
        Assert::AreEqual ((size_t) 1, list.GetSelectedRows().size(), L"and it alone is selected");
        Assert::IsTrue   (list.IsRowSelected (0));
        Assert::IsFalse  (list.IsRowSelected (6),                L"the old selection is replaced");
        Assert::AreEqual ( 0, list.GetAnchorRow());
        Assert::AreEqual ( 0, reported,                          L"and the move is reported");
        Assert::AreEqual ( 0, list.GetTopRow());

        shiftHome.shift = true;
        list.SetSelectedRow (6);
        list.OnKey (shiftHome);
        Assert::AreEqual ((size_t) 7, list.GetSelectedRows().size(), L"Shift selects from the anchor, 6, to the first item");
        Assert::AreEqual ( 0, list.GetSelectedRow());

        ctrlHome.ctrl = true;
        list.SetSelectedRow (6);
        list.OnKey (ctrlHome);
        Assert::AreEqual ( 0, list.GetSelectedRow(),             L"Ctrl moves the focus");
        Assert::AreEqual ((size_t) 1, list.GetSelectedRows().size());
        Assert::IsTrue   (list.IsRowSelected (6),                L"and leaves the selection alone");
    }



    //  Home from the far end of a grouped item view that scrolls goes to the
    //  very top, so the first group's header shows over the first item.
    TEST_METHOD (ItemsView_HomeScrollsToTheVeryTop)
    {
        DxuiListView  list;

        ConfigureList (list, 40);
        list.SetKeyboardColumnNav (true);
        list.OnFocusChanged (true);
        list.SetView   (DxuiListView::View::MediumIcons);
        list.SetGroups ({ { L"A", 0 }, { L"B", 20 } });
        list.SetSelectedRow (39);
        Assert::IsTrue   (list.GetTopRow() > 0, L"The last item is scrolled to");

        list.OnKey (Key (VK_HOME));

        Assert::AreEqual (0, list.GetSelectedRow());
        Assert::AreEqual (0, list.GetTopRow());
        Assert::AreEqual (0, list.HitTestGroupHeader (10, 10), L"A's header is at the top");
    }



    //  End selects the last item, whatever the focus's place along its line,
    //  with the view at its very end: the last line flush with the bottom.
    TEST_METHOD (ItemsView_EndSelectsTheLastItem)
    {
        DxuiListView  list;
        RECT          cell = {};

        ConfigureList (list, 40);
        list.SetKeyboardColumnNav (true);
        list.OnFocusChanged (true);
        list.SetView   (DxuiListView::View::MediumIcons);
        list.SetGroups ({ { L"A", 0 }, { L"B", 20 } });
        list.SetSelectedRow (1);

        list.OnKey (Key (VK_END));

        Assert::AreEqual (39, list.GetSelectedRow());
        Assert::IsTrue   (list.IsRowSelected (39));
        Assert::IsTrue   (list.GetItemRectPx (39, cell));
        Assert::AreEqual (300, (int) cell.bottom, L"The last line ends at the bottom");
    }

    //  List, 240 px columns of 33 px rows under a 30 px header: A's block is
    //  its label over its items, indented 22 px, and B's block follows it.
    TEST_METHOD (ListView_GroupsAreBlocksOfColumns)
    {
        DxuiListView  list;

        ConfigureList (list, 8);
        list.SetView   (DxuiListView::View::List);
        list.SetGroups ({ { L"A", 0 }, { L"B", 6 } });

        Assert::AreEqual ( 0, list.HitTestGroupHeader (10, 5));
        Assert::AreEqual (-1, list.HitTestRow         (2, 35), L"The indent holds no item");
        Assert::AreEqual ( 0, list.HitTestRow         (30, 35));
        Assert::AreEqual ( 5, list.HitTestRow         (30, 30 + 33 * 5 + 5));
        Assert::AreEqual ( 1, list.HitTestGroupHeader (270, 5));
        Assert::AreEqual ( 6, list.HitTestRow         (290, 35));
    }
};
