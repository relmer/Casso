#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChartTests
//
//  The value-to-y and time-to-x mapping, trimming to the time window,
//  invalidation when a value is added, and what Paint draws.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiStripChartTests)
{
public:
    static constexpr int    kWidthPx   = 200;
    static constexpr int    kHeightPx  = 100;
    static constexpr float  kInsetPx   = 2.0f;
    static constexpr float  kTolerance = 0.001f;

    static void  LayOut (DxuiStripChart & chart)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        chart.Layout (RECT { 0, 0, kWidthPx, kHeightPx }, scaler);
    }


    static void  Configure (DxuiStripChart & chart)
    {
        chart.SetValueRange (290.0, 310.0);
        chart.SetWindowMs   (60000);
    }


    TEST_METHOD (GetValueY_MapsTheRangeToThePlotHeight)
    {
        DxuiStripChart  chart;



        Configure (chart);

        Assert::AreEqual (110.0f, chart.GetValueY (290.0, 10.0f, 100.0f), kTolerance, L"the lowest value is the bottom");
        Assert::AreEqual (10.0f,  chart.GetValueY (310.0, 10.0f, 100.0f), kTolerance, L"the highest value is the top");
        Assert::AreEqual (60.0f,  chart.GetValueY (300.0, 10.0f, 100.0f), kTolerance, L"the middle is half way");
        Assert::AreEqual (35.0f,  chart.GetValueY (305.0, 10.0f, 100.0f), kTolerance);
    }


    TEST_METHOD (GetValueY_ClampsAValueOutsideTheRange)
    {
        DxuiStripChart  chart;



        Configure (chart);

        Assert::AreEqual (110.0f, chart.GetValueY (0.0,    10.0f, 100.0f), kTolerance);
        Assert::AreEqual (10.0f,  chart.GetValueY (1000.0, 10.0f, 100.0f), kTolerance);
    }


    TEST_METHOD (SetValueRange_IgnoresAnEmptyOrReversedRange)
    {
        DxuiStripChart  chart;



        Configure (chart);
        chart.SetValueRange (300.0, 300.0);
        chart.SetValueRange (310.0, 290.0);

        Assert::AreEqual (10.0f, chart.GetValueY (310.0, 10.0f, 100.0f), kTolerance, L"the range is 290 to 310");
    }


    TEST_METHOD (GetTimeX_PlacesTheNewestAtTheRightAndTheWindowEdgeAtTheLeft)
    {
        DxuiStripChart  chart;



        Configure (chart);

        Assert::AreEqual (210.0f, chart.GetTimeX (100000, 100000, 10.0f, 200.0f), kTolerance);
        Assert::AreEqual (10.0f,  chart.GetTimeX (40000,  100000, 10.0f, 200.0f), kTolerance);
        Assert::AreEqual (110.0f, chart.GetTimeX (70000,  100000, 10.0f, 200.0f), kTolerance);
        Assert::AreEqual (10.0f,  chart.GetTimeX (0,      100000, 10.0f, 200.0f), kTolerance, L"older than the window clamps to the left");
    }


    TEST_METHOD (Add_DropsSamplesOlderThanTheWindow)
    {
        DxuiStripChart  chart;



        Configure (chart);
        chart.Add (0,     300.0);
        chart.Add (30000, 300.0);
        chart.Add (60000, 300.0);

        Assert::AreEqual<size_t> (3, chart.GetSamples().size(), L"a sample 60 seconds old is in the window");

        chart.Add (60001, 300.0);

        Assert::AreEqual<size_t> (3, chart.GetSamples().size());
        Assert::AreEqual<int64_t> (30000, chart.GetSamples().front().timeMs);
    }


    TEST_METHOD (SetWindowMs_TrimsTheSamplesAlreadyAdded)
    {
        DxuiStripChart  chart;



        Configure (chart);
        chart.Add (0,     300.0);
        chart.Add (30000, 300.0);
        chart.Add (60000, 300.0);
        chart.SetWindowMs (10000);

        Assert::AreEqual<size_t> (1, chart.GetSamples().size());
        Assert::AreEqual<int64_t> (10000, chart.GetWindowMs());
    }


    TEST_METHOD (Add_InvalidatesAndPaintClears)
    {
        DxuiStripChart        chart;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   callbacks = 0;



        Configure (chart);
        LayOut (chart);
        chart.SetOnInvalidate ([&callbacks] () { callbacks++; });
        chart.Paint (painter, text, theme);

        Assert::IsFalse (chart.IsInvalidated(), L"painting clears the flag");

        chart.Add (1000, 300.0);

        Assert::IsTrue (chart.IsInvalidated());
        Assert::AreEqual (1, callbacks);

        chart.Paint (painter, text, theme);

        Assert::IsFalse (chart.IsInvalidated());
        Assert::AreEqual (1, callbacks, L"painting doesn't invalidate");
    }


    TEST_METHOD (Paint_WithNoSamples_DrawsTheFrameAndTheBandOnly)
    {
        DxuiStripChart        chart;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        size_t                lines = 0;



        Configure (chart);
        LayOut (chart);
        chart.SetTargetBand (299.0, 301.0);
        chart.Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            lines += (call.kind == RecordedPaintKind::DrawLine) ? 1 : 0;
        }

        Assert::AreEqual<size_t> (0, lines);
        Assert::AreEqual<size_t> (3, painter.Calls().size(), L"background, border, band");
    }


    TEST_METHOD (Paint_TargetBand_SpansTheBandValuesAcrossThePlot)
    {
        DxuiStripChart        chart;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        float                 plotH = (float) kHeightPx - 2.0f * kInsetPx;
        float                 top   = kInsetPx + plotH * 0.45f;



        Configure (chart);
        LayOut (chart);
        chart.SetTargetBand (301.0, 299.0);
        chart.Paint (painter, text, theme);

        Assert::AreEqual<size_t> (3, painter.Calls().size());
        Assert::AreEqual (top,                painter.Calls()[2].y,      kTolerance, L"301 is 55% of the way up");
        Assert::AreEqual (plotH * 0.1f,       painter.Calls()[2].height, kTolerance, L"299 to 301 of a 20 range");
        Assert::AreEqual ((float) kWidthPx - 2.0f * kInsetPx, painter.Calls()[2].width, kTolerance);
    }


    TEST_METHOD (Paint_DrawsASegmentBetweenEachPairOfSamples)
    {
        DxuiStripChart        chart;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        size_t                lines = 0;



        Configure (chart);
        LayOut (chart);
        chart.Add (0,     300.0);
        chart.Add (10000, 301.0);
        chart.Add (20000, 299.0);
        chart.Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::DrawLine)
            {
                lines++;
                Assert::AreEqual (theme.Accent(), call.argb);
            }
        }

        Assert::AreEqual<size_t> (2, lines);
    }


    TEST_METHOD (Paint_ClearedChartDrawsNoLine)
    {
        DxuiStripChart        chart;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        Configure (chart);
        LayOut (chart);
        chart.Add (0, 300.0);
        chart.Add (1, 300.0);
        chart.Clear();
        chart.Paint (painter, text, theme);

        Assert::AreEqual<size_t> (2, painter.Calls().size(), L"background and border");
    }


    TEST_METHOD (TakesNoFocus)
    {
        DxuiStripChart  chart;



        Assert::IsFalse (chart.IsFocusable());
    }
};
