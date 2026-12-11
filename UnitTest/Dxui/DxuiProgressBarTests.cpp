#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBarTests
//
//  The value's clamping, what each state paints through a recording
//  painter, and that the bar takes no focus.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiProgressBarTests)
{
public:
    static constexpr int      kWidthPx  = 200;
    static constexpr int      kHeightPx = 8;
    static constexpr int64_t  kStartMs  = 1000;

    static void  LayOut (DxuiProgressBar & bar)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        bar.Layout (RECT { 0, 0, kWidthPx, kHeightPx }, scaler);
    }


    TEST_METHOD (Progress_ClampsToZeroToOne)
    {
        DxuiProgressBar  bar;

        bar.SetProgress (-0.5f);
        Assert::AreEqual (0.0f, bar.GetProgress());

        bar.SetProgress (0.25f);
        Assert::AreEqual (0.25f, bar.GetProgress());

        bar.SetProgress (3.0f);
        Assert::AreEqual (1.0f, bar.GetProgress());

        bar.SetProgress (std::numeric_limits<float>::quiet_NaN());
        Assert::AreEqual (0.0f, bar.GetProgress(), L"NaN reads as 0");
    }


    TEST_METHOD (TakesNoFocus)
    {
        DxuiProgressBar  bar;

        Assert::IsFalse (bar.IsFocusable());
    }


    TEST_METHOD (Idle_PaintsNothing)
    {
        DxuiProgressBar       bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        LayOut (bar);
        bar.SetProgress (0.5f);
        bar.Paint (painter, text, theme);

        Assert::AreEqual ((size_t) 0, painter.Calls().size());
    }


    TEST_METHOD (Running_FillsToTheValueInTheAccent)
    {
        DxuiProgressBar       bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        LayOut (bar);
        bar.SetState    (DxuiProgressBar::State::Running);
        bar.SetProgress (0.5f);
        bar.Paint (painter, text, theme);

        Assert::AreEqual ((size_t) 2, painter.Calls().size());
        Assert::AreEqual ((float) kWidthPx,     painter.Calls()[0].width, L"the track spans the bar");
        Assert::AreEqual (theme.Divider(),      painter.Calls()[0].argb);
        Assert::AreEqual ((float) kWidthPx / 2, painter.Calls()[1].width, L"the fill is half the bar");
        Assert::AreEqual (theme.Accent(),       painter.Calls()[1].argb);
    }


    TEST_METHOD (Done_FillsInTheAccent)
    {
        DxuiProgressBar       bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        LayOut (bar);
        bar.SetState    (DxuiProgressBar::State::Done);
        bar.SetProgress (1.0f);
        bar.Paint (painter, text, theme);

        Assert::AreEqual ((size_t) 2, painter.Calls().size());
        Assert::AreEqual ((float) kWidthPx, painter.Calls()[1].width);
        Assert::AreEqual (theme.Accent(),   painter.Calls()[1].argb);
    }


    TEST_METHOD (Failed_FillsInTheErrorColor)
    {
        DxuiProgressBar       bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        LayOut (bar);
        bar.SetState    (DxuiProgressBar::State::Failed);
        bar.SetProgress (0.75f);
        bar.Paint (painter, text, theme);

        Assert::AreEqual ((size_t) 2, painter.Calls().size());
        Assert::AreEqual (theme.ErrorForeground(), painter.Calls()[1].argb);
    }


    TEST_METHOD (Indeterminate_BlockMovesAcrossTheTrackAsItTicks)
    {
        DxuiProgressBar       bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        float                 firstX = 0.0f;

        LayOut (bar);
        bar.SetState (DxuiProgressBar::State::Indeterminate);
        bar.Tick     (kStartMs);
        bar.Tick     (kStartMs + DxuiProgressBar::kSweepMs / 4);
        bar.Paint (painter, text, theme);

        Assert::AreEqual ((size_t) 2, painter.Calls().size(), L"the track and the block");
        Assert::AreEqual (theme.Accent(), painter.Calls()[1].argb);
        Assert::IsTrue   (painter.Calls()[1].width > 0.0f);
        firstX = painter.Calls()[1].x;

        painter.Reset();
        bar.Tick  (kStartMs + DxuiProgressBar::kSweepMs / 2);
        bar.Paint (painter, text, theme);

        Assert::IsTrue (painter.Calls()[1].x > firstX, L"the block moved right");
    }


    TEST_METHOD (BlockSpan_StaysInsideTheTrack)
    {
        float    left  = 0.0f;
        float    width = 0.0f;
        int64_t  ms    = 0;

        for (ms = 0; ms < DxuiProgressBar::kSweepMs; ms += DxuiProgressBar::kSweepMs / 10)
        {
            DxuiProgressBar::GetBlockSpan (10.0f, 100.0f, ms, left, width);

            Assert::IsTrue (left >= 10.0f);
            Assert::IsTrue (left + width <= 110.0f);
            Assert::IsTrue (width <= 100.0f * DxuiProgressBar::kBlockFraction);
        }
    }
};
