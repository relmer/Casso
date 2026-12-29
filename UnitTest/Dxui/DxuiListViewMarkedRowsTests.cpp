#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListViewMarkedRowsTests
//
//  Ranges of rows marked apart from the selection: a tint and a bar on each
//  row, a line at each end of a range, and a strip along the scrollbar.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiListViewMarkedRowsTests)
{
public:

    static constexpr uint32_t  kMark = 0xFF12AB34u;

    static void  ConfigureList (DxuiListView & list, int rows)
    {
        std::vector<std::vector<DxuiListView::Cell>>  cells;
        DxuiDpiScaler                                 scaler;



        for (int row = 0; row < rows; row++)
        {
            cells.push_back ({ { std::format (L"Row {}", row) } });
        }

        scaler.SetDpi (96);

        list.SetColumns ({ DxuiListView::Column { L"Event", 400 } });
        list.SetRows    (std::move (cells));
        list.Layout     (RECT { 0, 0, 600, 300 }, scaler);
    }


    static std::vector<RecordedPaintCall>  PaintMarks (DxuiListView & list)
    {
        std::vector<RecordedPaintCall>  marks;
        MockDxuiPainter                 painter;
        MockDxuiTextRenderer            text;
        MockDxuiTheme                   theme;



        list.Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.argb == kMark)
            {
                marks.push_back (call);
            }
        }

        return marks;
    }


    TEST_METHOD (ARangeHasABarBesideEachRowAndALineAtEachEnd)
    {
        DxuiListView                    list;
        std::vector<RecordedPaintCall>  marks;
        ptrdiff_t                       lines = 0;



        ConfigureList (list, 6);
        Assert::IsTrue (PaintMarks (list).empty());

        list.SetMarkedRows ({ { 1, 4 } }, kMark);
        marks = PaintMarks (list);
        lines = std::ranges::count_if (marks, [] (const RecordedPaintCall & call) { return call.width > 100.0f; });

        Assert::AreEqual ((ptrdiff_t) 2, lines);
        Assert::AreEqual ((size_t) 5, marks.size(), L"a bar for each of three rows, and the lines");

        list.SetMarkedRows ({}, 0);
        Assert::IsTrue (PaintMarks (list).empty());
    }


    //  A range between two rows is a line and a short bar there.
    TEST_METHOD (ARangeWithNoRowsIsALineWhereItIs)
    {
        for (int row : { 0, 3, 6 })
        {
            DxuiListView                    list;
            std::vector<RecordedPaintCall>  marks;



            ConfigureList (list, 6);
            list.SetMarkedRows ({ { row, row } }, kMark);
            marks = PaintMarks (list);

            Assert::AreEqual ((size_t) 2, marks.size());
            Assert::IsTrue   (marks[0].width > 100.0f, L"the line");
            Assert::IsFalse  (list.IsRowMarked (row), L"no row is in it");
        }
    }


    TEST_METHOD (SelectingARowDoesNotChangeTheMarks)
    {
        DxuiListView  list;



        ConfigureList (list, 6);
        list.SetMarkedRows  ({ { 1, 4 } }, kMark);
        list.SetSelectedRow (2);

        Assert::IsTrue   (list.GetMarkedRows() == DxuiListView::RowRanges { { 1, 4 } });
        Assert::AreEqual ((size_t) 5, PaintMarks (list).size());
    }


    TEST_METHOD (ARowIsMarkedOnlyInsideARange)
    {
        DxuiListView  list;



        ConfigureList (list, 10);
        list.SetMarkedRows ({ { 1, 3 }, { 6, 7 } }, kMark);

        Assert::IsFalse (list.IsRowMarked (0));
        Assert::IsTrue  (list.IsRowMarked (1));
        Assert::IsTrue  (list.IsRowMarked (2));
        Assert::IsFalse (list.IsRowMarked (3));
        Assert::IsTrue  (list.IsRowMarked (6));
        Assert::IsFalse (list.IsRowMarked (7));
        Assert::IsFalse (list.IsRowMarked (-1));
    }


    //  A strip a few rows long in a long list is thick enough to see, and is
    //  inside the bar at its end.
    TEST_METHOD (TheScrollbarHasAStripWhereTheRowsAre)
    {
        constexpr float                 kStripPx = 3.0f;
        DxuiListView                    list;
        std::vector<RecordedPaintCall>  marks;



        ConfigureList (list, 10'000);
        list.SetMarkedRows ({ { 9'998, 10'000 } }, kMark);
        marks = PaintMarks (list);

        Assert::AreEqual ((size_t) 1, marks.size(), L"no marked row is in view");
        Assert::AreEqual (kStripPx, marks.front().width);
        Assert::IsTrue   (marks.front().height >= 4.0f && marks.front().y + marks.front().height <= 300.0f);
        Assert::IsTrue   (marks.front().y > 200.0f, L"near the bottom");
    }
};
