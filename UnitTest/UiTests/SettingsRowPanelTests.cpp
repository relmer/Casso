#include "Pch.h"

#include "Ui/Settings/SettingsDetailGroup.h"
#include "Ui/Settings/SettingsRowPanel.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanelTests
//
//  The row list shared by the Slots and Ports pages: where its rows are,
//  which row a press selects, and the outline around the panel and the
//  selected row.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsRowPanelTests)
{
public:

    static constexpr int  kRows        = 3;
    static constexpr int  kLabelPx     = 60;
    static constexpr int  kListWidthPx = 200;


    static void Place (SettingsRowPanel & rows, int top)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (DxuiDpiScaler::kBaseDpi);
        rows.SetRowCount  (kRows);
        rows.SetColumnsPx (kLabelPx, kListWidthPx);
        rows.SetPlace     (RECT { 0, top, 800, 600 }, scaler);
    }


    static DxuiMouseEvent MakePress (const RECT & rect)
    {
        DxuiMouseEvent  ev = {};



        ev.kind        = DxuiMouseEventKind::Down;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 };

        return ev;
    }


    //  The rows touch, start a pad inside the page, and are as wide as the
    //  list. The options start past the list and the gap.
    TEST_METHOD (Rows_StackFromThePagePad)
    {
        SettingsRowPanel  rows;
        RECT              first;
        RECT              second;



        Place (rows, 0);
        first  = rows.GetRowRect (0);
        second = rows.GetRowRect (1);

        Assert::AreEqual ((LONG) SettingsRowPanel::kPagePadDp, first.left);
        Assert::AreEqual ((LONG) SettingsRowPanel::kPagePadDp, first.top);
        Assert::AreEqual ((LONG) kListWidthPx, first.right - first.left);
        Assert::AreEqual (first.bottom, second.top, L"the rows touch");
        Assert::AreEqual ((LONG) SettingsRowPanel::kRowPitchDp, second.top - first.top);
        Assert::AreEqual ((int) rows.GetRowRect (kRows - 1).bottom, rows.GetListBottomPx());
        Assert::AreEqual (SettingsRowPanel::kPagePadDp + kListWidthPx + SettingsRowPanel::kPanelGapDp, rows.GetDetailLeftPx());
    }


    //  A row's label is at its left end, and its control is past the label,
    //  inside the row.
    TEST_METHOD (Rows_LabelThenControl)
    {
        SettingsRowPanel  rows;
        RECT              row;
        RECT              label;
        RECT              value;



        Place (rows, 0);
        row   = rows.GetRowRect (1);
        label = rows.GetRowLabelRect (1);
        value = rows.GetRowValueRect (1);

        Assert::AreEqual ((LONG) kLabelPx, label.right - label.left);
        Assert::IsTrue (label.left >= row.left);
        Assert::IsTrue (value.right > label.right && value.right <= row.right, L"the control ends inside the row");
        Assert::AreEqual ((LONG) SettingsRowPanel::kRowHeightDp, value.bottom - value.top);
        Assert::IsTrue (value.top >= row.top && value.bottom <= row.bottom);
    }


    //  A page with an infobar above the list places the list below it.
    TEST_METHOD (Rows_StartBelowThePlaceTop)
    {
        constexpr int     kOffset = 70;
        SettingsRowPanel  plain;
        SettingsRowPanel  lowered;



        Place (plain,   0);
        Place (lowered, kOffset);

        Assert::AreEqual (plain.GetRowRect (2).top + kOffset, lowered.GetRowRect (2).top);
        Assert::AreEqual (plain.GetRowRect (2).left, lowered.GetRowRect (2).left);
    }


    //  A press on another row selects it. A press on the selected row's
    //  control goes to the control, and one on its label focuses the row.
    TEST_METHOD (Press_SelectsAnotherRow)
    {
        SettingsRowPanel  rows;



        Place (rows, 0);

        Assert::AreEqual (2,  rows.GetPressedRow (MakePress (rows.GetRowValueRect (2)), 0));
        Assert::AreEqual (-1, rows.GetPressedRow (MakePress (rows.GetRowValueRect (0)), 0), L"the selected row's control takes its press");
        Assert::AreEqual (0,  rows.GetPressedRow (MakePress (rows.GetRowLabelRect (0)), 0));
        Assert::AreEqual (-1, rows.GetPressedRow (MakePress (RECT { 500, 300, 520, 320 }), 0), L"a press outside the list");
    }


    //  A dialog focuses the control under a press before the page gets the
    //  press, which selects the row. That press is one on another row until
    //  the pointer moves.
    TEST_METHOD (Press_OnARowFocusedByTheSamePress)
    {
        SettingsRowPanel  rows;
        DxuiMouseEvent    move = {};



        Place (rows, 0);
        move.kind = DxuiMouseEventKind::Move;

        rows.SetNewlyFocusedRow (1);
        Assert::AreEqual (1, rows.GetPressedRow (MakePress (rows.GetRowValueRect (1)), 1));

        Assert::AreEqual (-1, rows.GetPressedRow (move, 1));
        Assert::AreEqual (-1, rows.GetPressedRow (MakePress (rows.GetRowValueRect (1)), 1), L"after the pointer moves, the control takes the press");
    }


    //  The outline goes around the panel and out around the selected row.
    TEST_METHOD (Outline_EnclosesThePanelAndTheRow)
    {
        SettingsRowPanel  rows;
        MockDxuiPainter   painter;
        MockDxuiTheme     theme;
        RECT              panel  = { 240, 8, 780, 400 };
        RECT              row;
        float             left   = 10000.0f;
        float             right  = 0.0f;
        float             bottom = 0.0f;



        Place (rows, 0);
        row = rows.GetRowRect (1);
        rows.PaintOutline (painter, theme, 1, panel);

        Assert::IsFalse (painter.Calls().empty(), L"the outline is drawn");

        for (const RecordedPaintCall & call : painter.Calls())
        {
            Assert::IsTrue (call.kind == RecordedPaintKind::DrawLine);

            left   = std::min (left,   call.x);
            right  = std::max (right,  call.x + call.width);
            bottom = std::max (bottom, call.y + call.height);
        }

        Assert::AreEqual ((float) row.left,     left,   0.5f, L"the outline steps out to the row's left edge");
        Assert::AreEqual ((float) panel.right,  right,  0.5f);
        Assert::AreEqual ((float) panel.bottom, bottom, 0.5f);

        painter.Reset();
        rows.PaintOutline (painter, theme, 1, RECT {});

        Assert::IsTrue (painter.Calls().empty(), L"no panel, no outline");
    }


    //  The selected row's options are one Tab group, at the place the page
    //  sets.
    TEST_METHOD (DetailGroup_IsATabGroupAtItsPlace)
    {
        SettingsDetailGroup  group;
        RECT                 place = { 300, 48, 700, 76 };



        group.SetPlace (place);

        Assert::IsTrue (group.IsTabGroup());
        Assert::AreEqual (place.top,  group.GetTabGroupPlace().top);
        Assert::AreEqual (place.left, group.GetTabGroupPlace().left);
    }
};
