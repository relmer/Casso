#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMapTests
//
//  The grid and its values, the value-to-color mapping, the cell rectangles
//  and the cell under a point, the selection from the mouse and the keyboard,
//  invalidation, and what Paint draws.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiHeatMapTests)
{
public:
    static constexpr int    kWidthPx   = 200;
    static constexpr int    kHeightPx  = 100;
    static constexpr float  kInsetPx   = 2.0f;
    static constexpr float  kTolerance = 0.001f;


    //  Two rows of four cells in 200 by 100: the plot is 196 by 96, so each
    //  cell is 49 by 48.
    static void  Configure (DxuiHeatMap & map)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (96);
        map.SetGrid (2, 4);
        map.Layout (RECT { 0, 0, kWidthPx, kHeightPx }, scaler);
    }


    static DxuiKeyEvent  MakeKey (WPARAM vk, bool ctrl = false)
    {
        DxuiKeyEvent  ev;



        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = vk;
        ev.ctrl = ctrl;

        return ev;
    }


    static DxuiMouseEvent  MakeClick (int x, int y, DxuiMouseButton button = DxuiMouseButton::Left)
    {
        DxuiMouseEvent  ev;



        ev.kind        = DxuiMouseEventKind::Down;
        ev.button      = button;
        ev.positionDip = POINT { x, y };

        return ev;
    }


    TEST_METHOD (SetGrid_HasNoValuesAndNoSelection)
    {
        DxuiHeatMap  map;



        Configure (map);

        Assert::AreEqual (2, map.GetRows());
        Assert::AreEqual (4, map.GetCols());
        Assert::AreEqual (DxuiHeatMap::kNoCell, map.GetSelectedRow());
        Assert::AreEqual (DxuiHeatMap::kNoCell, map.GetSelectedCol());
        Assert::IsFalse (map.HasValue (0, 0));
        Assert::IsFalse (map.HasValue (1, 3));
    }


    TEST_METHOD (SetGrid_ACountUnderOneIsOne)
    {
        DxuiHeatMap  map;



        map.SetGrid (0, -5);

        Assert::AreEqual (1, map.GetRows());
        Assert::AreEqual (1, map.GetCols());
    }


    TEST_METHOD (SetGrid_ClearsTheValuesAndTheSelection)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetValue (1, 1, 0.5f);
        map.SetSelectedCell (1, 1);
        map.SetGrid (3, 3);

        Assert::IsFalse (map.HasValue (1, 1));
        Assert::AreEqual (DxuiHeatMap::kNoCell, map.GetSelectedRow());
    }


    TEST_METHOD (SetValue_ClampsToZeroThroughOne)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetValue (0, 0, 0.25f);
        map.SetValue (0, 1, 7.0f);
        map.SetValue (0, 2, -3.0f);

        Assert::AreEqual (0.25f, map.GetValue (0, 0), kTolerance);
        Assert::AreEqual (1.0f,  map.GetValue (0, 1), kTolerance);
        Assert::AreEqual (0.0f,  map.GetValue (0, 2), kTolerance);
        Assert::IsTrue (map.HasValue (0, 2), L"zero is a value");
    }


    TEST_METHOD (SetValue_IgnoresACellOutsideTheGrid)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetValue (2, 0, 0.5f);
        map.SetValue (0, 4, 0.5f);
        map.SetValue (-1, 0, 0.5f);

        Assert::AreEqual (DxuiHeatMap::kNoValue, map.GetValue (2, 0));
        Assert::AreEqual (DxuiHeatMap::kNoValue, map.GetValue (0, 4));
        Assert::AreEqual (DxuiHeatMap::kNoValue, map.GetValue (-1, 0));
    }


    TEST_METHOD (ClearValue_AndClearValues_RemoveValues)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetValue (0, 0, 1.0f);
        map.SetValue (1, 3, 1.0f);
        map.ClearValue (0, 0);

        Assert::IsFalse (map.HasValue (0, 0));
        Assert::IsTrue  (map.HasValue (1, 3));

        map.ClearValues();

        Assert::IsFalse (map.HasValue (1, 3));
    }


    TEST_METHOD (GetValueColor_RampsFromTheControlBackgroundToTheAccent)
    {
        MockDxuiTheme  theme;



        Assert::AreEqual (theme.Background(),        DxuiHeatMap::GetValueColor (DxuiHeatMap::kNoValue, theme), L"no value");
        Assert::AreEqual (theme.ControlBackground(), DxuiHeatMap::GetValueColor (0.0f, theme));
        Assert::AreEqual (theme.Accent(),            DxuiHeatMap::GetValueColor (1.0f, theme));
        Assert::AreEqual (DxuiColor::Lerp (theme.ControlBackground(), theme.Accent(), 0.5f), DxuiHeatMap::GetValueColor (0.5f, theme));
        Assert::AreEqual (theme.Accent(),            DxuiHeatMap::GetValueColor (3.0f, theme), L"above 1 is 1");
    }


    TEST_METHOD (GetCellRect_DividesThePlotIntoEqualCells)
    {
        DxuiHeatMap  map;
        RECT         first = {};
        RECT         later = {};



        Configure (map);

        first = map.GetCellRect (0, 0);
        later = map.GetCellRect (1, 2);

        Assert::AreEqual (2,  (int) first.left);
        Assert::AreEqual (2,  (int) first.top);
        Assert::AreEqual (51, (int) first.right);
        Assert::AreEqual (50, (int) first.bottom);

        Assert::AreEqual (100, (int) later.left);
        Assert::AreEqual (50,  (int) later.top);
        Assert::AreEqual (149, (int) later.right);
        Assert::AreEqual (98,  (int) later.bottom);
    }


    TEST_METHOD (GetCellRect_IsEmptyOutsideTheGrid)
    {
        DxuiHeatMap  map;
        RECT         rect = { 1, 1, 1, 1 };



        Configure (map);

        rect = map.GetCellRect (2, 0);

        Assert::AreEqual (0, (int) (rect.right - rect.left));
        Assert::AreEqual (0, (int) (rect.bottom - rect.top));
    }


    TEST_METHOD (GetCellAt_FindsTheCellUnderAPoint)
    {
        DxuiHeatMap  map;
        int          row = -9;
        int          col = -9;



        Configure (map);

        map.GetCellAt (3, 3, row, col);

        Assert::AreEqual (0, row);
        Assert::AreEqual (0, col);

        map.GetCellAt (150, 60, row, col);

        Assert::AreEqual (1, row);
        Assert::AreEqual (3, col);

        map.GetCellAt (50, 49, row, col);

        Assert::AreEqual (0, row, L"the boundary between cells is in the later cell");
        Assert::AreEqual (0, col);

        map.GetCellAt (51, 50, row, col);

        Assert::AreEqual (1, row);
        Assert::AreEqual (1, col);
    }


    TEST_METHOD (GetCellAt_ReturnsNoCellOutsideThePlot)
    {
        DxuiHeatMap  map;
        int          row = 5;
        int          col = 5;



        Configure (map);

        map.GetCellAt (1, 50, row, col);

        Assert::AreEqual (DxuiHeatMap::kNoCell, row, L"the inset is not a cell");
        Assert::AreEqual (DxuiHeatMap::kNoCell, col);

        map.GetCellAt (198, 50, row, col);

        Assert::AreEqual (DxuiHeatMap::kNoCell, row);

        map.GetCellAt (50, 98, row, col);

        Assert::AreEqual (DxuiHeatMap::kNoCell, row);
    }


    TEST_METHOD (SetSelectedCell_CallsTheCallbackOnlyWhenTheSelectionChanges)
    {
        DxuiHeatMap  map;
        int          calls   = 0;
        int          lastRow = -9;
        int          lastCol = -9;



        Configure (map);
        map.SetOnSelect ([&] (int row, int col) { calls++; lastRow = row; lastCol = col; });

        map.SetSelectedCell (1, 2);

        Assert::AreEqual (1, calls);
        Assert::AreEqual (1, lastRow);
        Assert::AreEqual (2, lastCol);

        map.SetSelectedCell (1, 2);

        Assert::AreEqual (1, calls, L"the same cell is no change");

        map.SetSelectedCell (5, 5);

        Assert::AreEqual (2, calls);
        Assert::AreEqual (DxuiHeatMap::kNoCell, lastRow, L"a cell outside the grid clears the selection");
        Assert::AreEqual (DxuiHeatMap::kNoCell, map.GetSelectedCol());
    }


    TEST_METHOD (OnMouse_ALeftPressSelectsTheCellUnderIt)
    {
        DxuiHeatMap  map;



        Configure (map);

        Assert::IsTrue (map.OnMouse (MakeClick (120, 70)));
        Assert::AreEqual (1, map.GetSelectedRow());
        Assert::AreEqual (2, map.GetSelectedCol());
    }


    TEST_METHOD (OnMouse_IgnoresOtherButtonsAndPointsOutsideTheCells)
    {
        DxuiHeatMap  map;



        Configure (map);

        Assert::IsFalse (map.OnMouse (MakeClick (120, 70, DxuiMouseButton::Right)));
        Assert::IsFalse (map.OnMouse (MakeClick (1, 1)));
        Assert::AreEqual (DxuiHeatMap::kNoCell, map.GetSelectedRow());
    }


    TEST_METHOD (OnMouse_DisabledMapIgnoresPresses)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetEnabled (false);

        Assert::IsFalse (map.OnMouse (MakeClick (120, 70)));
        Assert::AreEqual (DxuiHeatMap::kNoCell, map.GetSelectedRow());
    }


    TEST_METHOD (TakesFocus_AndFocusSelectsTheFirstCell)
    {
        DxuiHeatMap  map;



        Configure (map);

        Assert::IsTrue (map.IsFocusable());

        map.OnFocusChanged (true);

        Assert::IsTrue (map.IsFocused());
        Assert::AreEqual (0, map.GetSelectedRow());
        Assert::AreEqual (0, map.GetSelectedCol());
    }


    TEST_METHOD (Focus_WithASelection_DoesNotChangeIt)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetSelectedCell (1, 3);
        map.OnFocusChanged (true);

        Assert::AreEqual (1, map.GetSelectedRow());
        Assert::AreEqual (3, map.GetSelectedCol());
    }


    TEST_METHOD (OnKey_ArrowsMoveOneCellAndStopAtTheEdges)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.OnFocusChanged (true);

        Assert::IsTrue (map.OnKey (MakeKey (VK_RIGHT)));
        Assert::AreEqual (1, map.GetSelectedCol());

        Assert::IsTrue (map.OnKey (MakeKey (VK_DOWN)));
        Assert::AreEqual (1, map.GetSelectedRow());

        Assert::IsTrue (map.OnKey (MakeKey (VK_DOWN)));
        Assert::AreEqual (1, map.GetSelectedRow(), L"stops at the last row");

        Assert::IsTrue (map.OnKey (MakeKey (VK_LEFT)));
        Assert::IsTrue (map.OnKey (MakeKey (VK_LEFT)));
        Assert::AreEqual (0, map.GetSelectedCol(), L"stops at the first column");

        Assert::IsTrue (map.OnKey (MakeKey (VK_UP)));
        Assert::AreEqual (0, map.GetSelectedRow());

        map.SetSelectedCell (0, 3);
        map.OnKey (MakeKey (VK_RIGHT));

        Assert::AreEqual (3, map.GetSelectedCol(), L"stops at the last column");
    }


    TEST_METHOD (OnKey_HomeAndEndGoToTheEndsOfTheRow)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.OnFocusChanged (true);
        map.SetSelectedCell (1, 2);

        Assert::IsTrue (map.OnKey (MakeKey (VK_HOME)));
        Assert::AreEqual (1, map.GetSelectedRow());
        Assert::AreEqual (0, map.GetSelectedCol());

        Assert::IsTrue (map.OnKey (MakeKey (VK_END)));
        Assert::AreEqual (1, map.GetSelectedRow());
        Assert::AreEqual (3, map.GetSelectedCol());
    }


    TEST_METHOD (OnKey_CtrlHomeAndCtrlEndGoToTheEndsOfTheGrid)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.OnFocusChanged (true);
        map.SetSelectedCell (1, 2);

        Assert::IsTrue (map.OnKey (MakeKey (VK_HOME, true)));
        Assert::AreEqual (0, map.GetSelectedRow());
        Assert::AreEqual (0, map.GetSelectedCol());

        Assert::IsTrue (map.OnKey (MakeKey (VK_END, true)));
        Assert::AreEqual (1, map.GetSelectedRow());
        Assert::AreEqual (3, map.GetSelectedCol());
    }


    TEST_METHOD (OnKey_WithNoSelectionAnArrowSelectsTheFirstCell)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.OnFocusChanged (true);
        map.SetSelectedCell (DxuiHeatMap::kNoCell, DxuiHeatMap::kNoCell);

        Assert::IsTrue (map.OnKey (MakeKey (VK_RIGHT)));
        Assert::AreEqual (0, map.GetSelectedRow());
        Assert::AreEqual (0, map.GetSelectedCol());
    }


    TEST_METHOD (OnKey_IgnoresOtherKeysKeyUpsAndAnUnfocusedMap)
    {
        DxuiHeatMap    map;
        DxuiKeyEvent   up = MakeKey (VK_RIGHT);



        Configure (map);

        Assert::IsFalse (map.OnKey (MakeKey (VK_RIGHT)), L"no focus");

        map.OnFocusChanged (true);

        Assert::IsFalse (map.OnKey (MakeKey ('A')));
        Assert::IsFalse (map.OnKey (MakeKey (VK_TAB)));

        up.kind = DxuiKeyEventKind::Up;

        Assert::IsFalse (map.OnKey (up));
        Assert::AreEqual (0, map.GetSelectedCol());
    }


    TEST_METHOD (OnKey_CallsTheSelectionCallbackForEachMove)
    {
        DxuiHeatMap  map;
        int          calls = 0;



        Configure (map);
        map.OnFocusChanged (true);
        map.SetOnSelect ([&] (int, int) { calls++; });

        map.OnKey (MakeKey (VK_RIGHT));
        map.OnKey (MakeKey (VK_RIGHT));
        map.OnKey (MakeKey (VK_UP));

        Assert::AreEqual (2, calls, L"the move up at the top row changes nothing");
    }


    TEST_METHOD (GetCellText_GivesTheRowColumnAndPercentage)
    {
        DxuiHeatMap  map;



        Configure (map);
        map.SetValue (1, 2, 0.75f);

        Assert::AreEqual<std::wstring> (L"Row 2, column 3: 75%", map.GetCellText (1, 2));
        Assert::AreEqual<std::wstring> (L"Row 1, column 1: no data", map.GetCellText (0, 0));
        Assert::IsTrue (map.GetCellText (5, 5).empty());
    }


    TEST_METHOD (GetAccessibleName_IsTheSelectedCellOrTheMap)
    {
        DxuiHeatMap  map;



        Configure (map);

        Assert::AreEqual<std::wstring> (L"Heat map", map.GetAccessibleName());

        map.SetValue (0, 1, 1.0f);
        map.SetSelectedCell (0, 1);

        Assert::AreEqual<std::wstring> (L"Row 1, column 2: 100%", map.GetAccessibleName());
    }


    TEST_METHOD (SetValue_InvalidatesAndPaintClears)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   callbacks = 0;



        Configure (map);
        map.SetOnInvalidate ([&callbacks] () { callbacks++; });
        map.Paint (painter, text, theme);

        Assert::IsFalse (map.IsInvalidated(), L"painting clears the flag");

        map.SetValue (0, 0, 0.5f);

        Assert::IsTrue (map.IsInvalidated());
        Assert::AreEqual (1, callbacks);

        map.Paint (painter, text, theme);

        Assert::IsFalse (map.IsInvalidated());
        Assert::AreEqual (1, callbacks, L"painting doesn't invalidate");
    }


    TEST_METHOD (Paint_DrawsTheFrameAndOneFillForEachCell)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        Configure (map);
        map.SetValue (0, 0, 1.0f);
        map.SetValue (1, 3, 0.0f);
        map.Paint (painter, text, theme);

        Assert::AreEqual<size_t> (2 + 8, painter.Calls().size(), L"background, border, 8 cells");
        Assert::IsTrue (painter.Calls()[0].kind == RecordedPaintKind::FillRect);
        Assert::AreEqual (theme.Background(), painter.Calls()[0].argb);
        Assert::IsTrue (painter.Calls()[1].kind == RecordedPaintKind::OutlineRect);

        Assert::AreEqual (theme.Accent(),            painter.Calls()[2].argb, L"cell (0, 0) has 1");
        Assert::AreEqual (theme.Background(),        painter.Calls()[3].argb, L"cell (0, 1) has no value");
        Assert::AreEqual (theme.ControlBackground(), painter.Calls()[9].argb, L"cell (1, 3) has 0");
    }


    TEST_METHOD (Paint_InsetsEachCellByHalfTheGap)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        Configure (map);
        map.Paint (painter, text, theme);

        Assert::AreEqual (2.5f,  painter.Calls()[2].x,      kTolerance);
        Assert::AreEqual (2.5f,  painter.Calls()[2].y,      kTolerance);
        Assert::AreEqual (48.0f, painter.Calls()[2].width,  kTolerance, L"a 49 pixel cell less the 1 pixel gap");
        Assert::AreEqual (47.0f, painter.Calls()[2].height, kTolerance);
    }


    TEST_METHOD (Paint_SelectedCellHasAThinOutlineWithoutFocusAndTheFocusRingWith)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        Configure (map);
        map.SetSelectedCell (1, 1);
        map.Paint (painter, text, theme);

        Assert::AreEqual<size_t> (2 + 8 + 1, painter.Calls().size());
        Assert::IsTrue (painter.Calls().back().kind == RecordedPaintKind::OutlineRect);
        Assert::AreEqual (theme.Foreground(), painter.Calls().back().argb);
        Assert::AreEqual (1.0f, painter.Calls().back().thickness, kTolerance);
        Assert::AreEqual (51.0f, painter.Calls().back().x, kTolerance);
        Assert::AreEqual (50.0f, painter.Calls().back().y, kTolerance);

        painter.Reset();
        map.OnFocusChanged (true);
        map.Paint (painter, text, theme);

        Assert::AreEqual (theme.FocusRing(), painter.Calls().back().argb);
        Assert::AreEqual (2.0f, painter.Calls().back().thickness, kTolerance);
    }


    TEST_METHOD (Paint_FocusWithTheCueHiddenDrawsTheThinOutline)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        Configure (map);
        map.OnFocusChanged (true);
        map.SetFocusCueVisible (false);
        map.Paint (painter, text, theme);

        Assert::AreEqual (theme.Foreground(), painter.Calls().back().argb);
    }


    TEST_METHOD (Paint_NoSelectionDrawsNoOutline)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        Configure (map);
        map.Paint (painter, text, theme);

        Assert::AreEqual<size_t> (2 + 8, painter.Calls().size());
    }


    TEST_METHOD (Paint_ForTheScan_DrawsAllOneHundredFortyCells)
    {
        DxuiHeatMap           map;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiDpiScaler         scaler;



        scaler.SetDpi (96);
        map.SetGrid (35, 4);
        map.Layout (RECT { 0, 0, 400, 700 }, scaler);
        map.Paint (painter, text, theme);

        Assert::AreEqual<size_t> (2 + 140, painter.Calls().size());
    }
};
