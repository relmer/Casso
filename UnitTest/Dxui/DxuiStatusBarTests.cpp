#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBarTests
//
//  Field layout with and without a stretch field, text replacement, the band
//  height matching the menu bar strip, and one drawn string per non-empty
//  field.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiStatusBarTests)
{
public:

    static void  LayOut (DxuiStatusBar & bar, UINT dpi = 96)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (dpi);
        bar.Layout (RECT { 0, 0, 600, 24 }, scaler);
    }


    TEST_METHOD (StretchField_TakesTheRemainder)
    {
        DxuiStatusBar  bar;

        bar.SetFields ({ { L"12 items", 0, true }, { L"DOS 3.3", 100, false }, { L"140 KB", 80, false } });
        LayOut (bar);

        Assert::AreEqual (0L,   bar.GetFieldRect (0).left);
        Assert::AreEqual (420L, bar.GetFieldRect (0).right);
        Assert::AreEqual (520L, bar.GetFieldRect (1).right);
        Assert::AreEqual (600L, bar.GetFieldRect (2).right);
    }


    TEST_METHOD (NoStretchField_LeavesTheRestEmpty)
    {
        DxuiStatusBar  bar;

        bar.SetFields ({ { L"a", 100, false }, { L"b", 50, false } });
        LayOut (bar);

        Assert::AreEqual (150L, bar.GetFieldRect (1).right);
    }


    TEST_METHOD (HighDpi_ScalesFixedWidths)
    {
        DxuiStatusBar  bar;
        DxuiDpiScaler  scaler;

        scaler.SetDpi (192);
        bar.SetFields ({ { L"a", 0, true }, { L"b", 100, false } });
        bar.Layout (RECT { 0, 0, 1000, 48 }, scaler);

        Assert::AreEqual (800L, bar.GetFieldRect (0).right);
    }


    TEST_METHOD (SetText_ReplacesOneFieldAndIgnoresOutOfRange)
    {
        DxuiStatusBar  bar;

        bar.SetFields ({ { L"a", 0, true }, { L"b", 50, false } });
        bar.SetText (1, L"changed");
        bar.SetText (7, L"ignored");

        Assert::AreEqual (std::wstring (L"changed"), bar.GetField (1).text);
        Assert::AreEqual (std::wstring (L"a, changed"), bar.GetAccessibleName());
    }


    TEST_METHOD (BandHeight_MatchesMenuBarStrip)
    {
        Assert::AreEqual (DxuiMenuBar::GetStripHeightPx (96), DxuiStatusBar::GetBandDp());
    }


    TEST_METHOD (Paint_DrawsOneStringPerNonEmptyField)
    {
        DxuiStatusBar         bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   strings = 0;

        bar.SetFields ({ { L"12 items", 0, true }, { L"", 100, false }, { L"140 KB", 80, false } });
        LayOut (bar);

        bar.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString)
            {
                strings++;
            }
        }

        Assert::AreEqual (2, strings);
    }


    //  Spare width is taken from the fields that can narrow, from the left,
    //  and only as much as the stretch field's text needs.
    TEST_METHOD (Paint_ALongStretchText_TakesSpareWidthFromTheLeft)
    {
        DxuiStatusBar                      bar;
        MockDxuiPainter                    painter;
        MockDxuiTextRenderer               text;
        MockDxuiTheme                      theme;
        std::vector<DxuiStatusBar::Field>  fields = { { L"", 0, true }, { L"", 100, false }, { L"beam", 200, false }, { L"step", 200, false }, { L"zoom", 60, false } };



        text.SetCannedMetrics (L"a long note", SIZE { 284, 16 });
        text.SetCannedMetrics (L"beam",        SIZE { 40,  16 });

        fields[1].canNarrow = true;
        fields[2].canNarrow = true;
        fields[3].canNarrow = true;
        bar.SetFields (fields);
        LayOut (bar);

        bar.Paint (painter, text, theme);

        Assert::AreEqual (40L,  bar.GetFieldRect (1).left, L"a short text narrows nothing");

        bar.SetText (0, L"a long note");
        bar.Paint (painter, text, theme);

        Assert::IsFalse  (bar.IsElided (0));
        Assert::AreEqual (300L, bar.GetFieldRect (1).left,  L"as wide as the text and its padding");
        Assert::AreEqual (300L, bar.GetFieldRect (1).right, L"the empty field goes to no width");
        Assert::AreEqual (356L, bar.GetFieldRect (2).right, L"the next gets as narrow as its text");
        Assert::AreEqual (540L, bar.GetFieldRect (3).right, L"the last by the rest");
        Assert::AreEqual (600L, bar.GetFieldRect (4).right);
    }



    //  The flowing item count has a rectangle of no width, so the field after
    //  it starts where the count's text and its rule end, not on top of them.
    TEST_METHOD (Paint_AFieldAfterAFlowingOne_StartsPastItsText)
    {
        DxuiStatusBar         bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        float                 countEnd = 0.0f;
        float                 nextX    = -1.0f;

        bar.SetFields ({ { L"12 items", 0, false, -1, true }, { L"Activity", 0, true } });
        LayOut (bar);

        bar.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString && call.text == L"12 items")
            {
                countEnd = call.x + call.width;
            }

            if (call.kind == RecordedTextKind::DrawString && call.text == L"Activity")
            {
                nextX = call.x;
            }
        }

        Assert::IsTrue (countEnd > 0.0f);
        Assert::IsTrue (nextX >= countEnd, L"the field's text starts past the count's");
    }


    //  A count too long for the room before a fixed field further right runs
    //  past that field's left edge, so the field's text starts past the
    //  count's rather than on top of it.
    TEST_METHOD (Paint_ALongFlowingCount_PushesAFixedFieldRight)
    {
        DxuiStatusBar         bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        std::wstring          count    = L"3 items (7 more hidden because they don't match this drive), a long count";
        float                 countEnd = 0.0f;
        float                 freeX    = -1.0f;

        bar.SetFields ({ { count, 0, false, -1, true }, { L"", 0, true }, { L"7 KB free of 800 KB", 120, false } });
        LayOut (bar);

        bar.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString && call.text == count)
            {
                countEnd = call.x + call.width;
            }

            if (call.kind == RecordedTextKind::DrawString && call.text != count)
            {
                freeX = call.x;
            }
        }

        Assert::IsTrue (countEnd > 480.0f, L"the count runs past the free space field's left edge");
        Assert::IsTrue (freeX < 0.0f || freeX >= countEnd, L"the free space starts past the count, or has no room");
    }


    //  The zoom slider is drawn over the last field, so a long free space
    //  text is cut short with an ellipsis before it.
    TEST_METHOD (Paint_LongFlowingText_EndsBeforeAReservedField)
    {
        DxuiStatusBar         bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        std::wstring          space   = L"117 KB free of 140 KB. 20 directory entries aren't valid file entries. A long note follows them";
        std::wstring          shown;
        float                 textEnd = 0.0f;

        bar.SetFields ({ { L"4 items", 0, false, -1, true }, { space, 0, false, -1, true }, { L"", 0, true }, { L"", 120, false, -1, false, true } });
        LayOut (bar);

        bar.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString)
            {
                shown   = call.text;
                textEnd = call.x + call.width;
            }
        }

        Assert::IsTrue (shown != space && shown.starts_with (L"117 KB free"));
        Assert::AreEqual (L'\x2026', shown.back());
        Assert::IsTrue (textEnd <= (float) (600 - 120));
    }


    //  A flowing field listed after the stretch field is drawn with the
    //  flowing fields before it, so the stretch field's text starts past both.
    TEST_METHOD (Paint_AFlowingFieldAfterTheStretchField_DoesNotOverlapIt)
    {
        DxuiStatusBar         bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        float                 countEnd    = 0.0f;
        float                 freeX       = -1.0f;
        float                 freeEnd     = 0.0f;
        float                 activityX   = -1.0f;

        bar.SetFields ({ { L"9 items", 0, false, -1, true }, { L"Activity", 0, true }, { L"43.0 KB free of 140 KB", 0, false, -1, true }, { L"Detail", 100, false } });
        LayOut (bar);

        bar.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString && call.text == L"9 items")
            {
                countEnd = call.x + call.width;
            }

            if (call.kind == RecordedTextKind::DrawString && call.text == L"43.0 KB free of 140 KB")
            {
                freeX   = call.x;
                freeEnd = call.x + call.width;
            }

            if (call.kind == RecordedTextKind::DrawString && call.text == L"Activity")
            {
                activityX = call.x;
            }
        }

        Assert::IsTrue (freeX >= countEnd, L"the free space starts past the count");
        Assert::IsTrue (activityX >= freeEnd, L"the stretch field's text starts past the free space");
    }
};
