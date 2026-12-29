#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListViewBlendedColumnTests
//
//  A blended column's cell fill fades into the fills above and below it,
//  to the midpoint color at each edge. At an edge next to a row without a
//  fill, or the end of the list, it fades out to clear. A column that isn't
//  blended fills each cell flat.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiListViewBlendedColumnTests)
{
public:

    static constexpr uint32_t  kRed  = 0xFFC00000u;
    static constexpr uint32_t  kBlue = 0xFF0000C0u;

    static std::vector<RecordedPaintCall> PaintList (bool isBlended)
    {
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiListView          list;
        DxuiDpiScaler         scaler;
        DxuiListView::Column  column { L"Heat", 40 };
        DxuiListView::Cell    red;
        DxuiListView::Cell    blue;



        scaler.SetDpi (96);

        red.background   = kRed;
        blue.background  = kBlue;
        column.isBlended = isBlended;

        list.SetColumns ({ column });
        list.SetRows    ({ { red }, { blue }, { DxuiListView::Cell() } });
        list.Layout     (RECT { 0, 0, 200, 200 }, scaler);
        list.Paint      (painter, text, theme);

        return painter.Calls();
    }

    //  Two selected rows next to each other are one block, with no gap at the
    //  edge between them.
    TEST_METHOD (SelectedRowsNextToEachOtherHaveNoGap)
    {
        MockDxuiPainter                 painter;
        MockDxuiTextRenderer            text;
        MockDxuiTheme                   theme;
        DxuiListView                    list;
        DxuiDpiScaler                   scaler;
        std::vector<RecordedPaintCall>  fills;
        DxuiListView::Column            column { L"Symbol", 40 };



        scaler.SetDpi (96);

        list.SetColumns       ({ column });
        list.SetRows          ({ { { L"A" } }, { { L"B" } }, { { L"C" } } });
        list.SetMultiSelect   (true);
        list.SetListFocused   (true);
        list.SetSelectedRows  ({ 0, 1 }, 0);
        list.Layout           (RECT { 0, 0, 200, 200 }, scaler);
        list.Paint            (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::FillRect && call.argb == theme.ContentSelection() && call.height > 4.0f)
            {
                fills.push_back (call);
            }
        }

        Assert::AreEqual ((size_t) 2, fills.size());
        Assert::AreEqual (fills[0].y + fills[0].height, fills[1].y, 0.01f);
    }

    static std::vector<RecordedPaintCall> GetGradients (const std::vector<RecordedPaintCall> & calls)
    {
        std::vector<RecordedPaintCall>  gradients;



        for (const RecordedPaintCall & call : calls)
        {
            if (call.kind == RecordedPaintKind::FillGradientRect && (call.argb == kRed || call.argb == kBlue || call.argbSecond == kRed || call.argbSecond == kBlue))
            {
                gradients.push_back (call);
            }
        }

        return gradients;
    }



    TEST_METHOD (AdjacentFillsMeetAtTheirMidpoint)
    {
        std::vector<RecordedPaintCall>  gradients = GetGradients (PaintList (true));
        uint32_t                        middle    = DxuiColor::Mix (kRed, kBlue, 0.5f);



        Assert::AreEqual ((size_t) 4, gradients.size(), L"a top and a bottom half for each filled cell");

        Assert::AreEqual (kRed & 0x00FFFFFFu, gradients[0].argb, L"the first row's top fades out, with nothing above");
        Assert::AreEqual (kRed,   gradients[0].argbSecond);
        Assert::AreEqual (kRed,   gradients[1].argb);
        Assert::AreEqual (middle, gradients[1].argbSecond, L"the first row's bottom");

        Assert::AreEqual (middle, gradients[2].argb,       L"the second row's top");
        Assert::AreEqual (kBlue,  gradients[2].argbSecond);
        Assert::AreEqual (kBlue,  gradients[3].argb);
        Assert::AreEqual (kBlue & 0x00FFFFFFu, gradients[3].argbSecond, L"fades out next to the row without a fill");

        Assert::AreEqual (gradients[1].y + gradients[1].height, gradients[2].y, 0.01f, L"the halves touch at the row line");
    }



    TEST_METHOD (AColumnThatIsNotBlendedFillsFlat)
    {
        std::vector<RecordedPaintCall>  calls = PaintList (false);



        Assert::IsTrue (GetGradients (calls).empty());
        Assert::IsTrue (std::ranges::any_of (calls, [] (const RecordedPaintCall & call) { return call.kind == RecordedPaintKind::FillRect && call.argb == kBlue; }));
    }
};
