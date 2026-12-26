#include "Pch.h"

#include "Ui/Chrome/Apple2cSwitchBar.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSwitchBarTests
//
//  Pure-logic coverage for the //c case-switch strip: part layout order and
//  hit-testing, latching-state accessors, visibility (Hide) gating, per-part
//  tooltips, and the paint contract — the strip fills its band and a
//  pushed-in latching switch paints a visibly different key than an out one
//  (the "clicked down and staying" clue the feature requires).
//
////////////////////////////////////////////////////////////////////////////////

static RECT s_kBand = { 0, 500, 900, 540 };   // a full-width, 40px-tall band


static Apple2cSwitchBar MakeLaidOutBar (MockDxuiTextRenderer & text)
{
    Apple2cSwitchBar  bar;
    DxuiDpiScaler     scaler;



    scaler.SetDpi (96);
    bar.SetTextRenderer (&text);
    bar.Layout (s_kBand, scaler);
    return bar;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSwitchBarTests
//
//  The //c switch strip: which part a point hits, and the latched state of each
//  key.
//
//  The keys are LATCHING, not momentary -- they model physical switches that
//  stay in when pressed, so pressing one twice must return it to out rather
//  than pressing it harder.
//
//  Per-part hit testing is asserted because the strip packs several small
//  targets side by side, and a boundary one pixel out sends a reset to the
//  80/40 switch.
//
//  A COLLAPSED strip must report a miss everywhere: it is sized to nothing on
//  every machine that is not a //c, and the hit test is what stops those
//  machines routing clicks into a control that does not exist.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cSwitchBarTests)
{
public:

    TEST_METHOD (Layout_FillsBandRect)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar = MakeLaidOutBar (text);

        RECT  b = bar.GetBounds();

        Assert::AreEqual (s_kBand.left,   b.left,   L"bar spans the band left");
        Assert::AreEqual (s_kBand.right,  b.right,  L"bar spans the band right");
        Assert::AreEqual (s_kBand.top,    b.top,    L"bar spans the band top");
        Assert::AreEqual (s_kBand.bottom, b.bottom, L"bar spans the band bottom");
    }

    TEST_METHOD (PartAt_OrdersResetThenSwitches_WithAGap)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar = MakeLaidOutBar (text);

        int   midY        = (s_kBand.top + s_kBand.bottom) / 2;
        int   firstReset  = -1;
        int   firstEighty = -1;
        int   firstKbd    = -1;
        bool  sawGap      = false;

        for (int x = s_kBand.left; x < s_kBand.right; ++x)
        {
            switch (bar.GetPartAt (x, midY))
            {
                case Apple2cSwitchBar::Part::Reset:
                    if (firstReset < 0) { firstReset = x; }
                    break;
                case Apple2cSwitchBar::Part::EightyForty:
                    if (firstEighty < 0) { firstEighty = x; }
                    break;
                case Apple2cSwitchBar::Part::Keyboard:
                    if (firstKbd < 0) { firstKbd = x; }
                    break;
                default:
                    sawGap = true;
                    break;
            }
        }

        Assert::IsTrue (firstReset >= 0,  L"reset button is hit-testable");
        Assert::IsTrue (firstEighty >= 0, L"80/40 switch is hit-testable");
        Assert::IsTrue (firstKbd >= 0,    L"keyboard switch is hit-testable");
        Assert::IsTrue (firstReset < firstEighty && firstEighty < firstKbd,
            L"left group order: reset, then 80/40, then keyboard");
        Assert::IsTrue (sawGap,
            L"a neutral gap separates the switches from the right-edge indicators");
    }

    //  The Apple /// Plus's band has the interlace switch and no //c part, and
    //  laid out again for a //c it has no interlace switch.
    TEST_METHOD (InterlaceLayout_HasOnlyTheInterlaceSwitch)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar     = MakeLaidOutBar (text);
        DxuiDpiScaler         scaler;
        int                   midY    = (s_kBand.top + s_kBand.bottom) / 2;
        bool                  sawPart = false;

        scaler.SetDpi (96);
        bar.SetHasInterlaceSwitch (true);
        bar.Layout (s_kBand, scaler);

        for (int x = s_kBand.left; x < s_kBand.right; ++x)
        {
            Apple2cSwitchBar::Part  part = bar.GetPartAt (x, midY);

            Assert::IsTrue (part == Apple2cSwitchBar::Part::None || part == Apple2cSwitchBar::Part::Interlace, L"no //c part");

            if (part == Apple2cSwitchBar::Part::Interlace)
            {
                Assert::IsNotNull (bar.GetTooltipTextAt (x, midY));
                sawPart = true;
            }
        }

        Assert::IsTrue (sawPart, L"the interlace switch can be clicked");

        bar.SetHasInterlaceSwitch (false);
        bar.Layout (s_kBand, scaler);

        for (int x = s_kBand.left; x < s_kBand.right; ++x)
        {
            Assert::IsTrue (bar.GetPartAt (x, midY) != Apple2cSwitchBar::Part::Interlace, L"no interlace switch on a //c");
        }
    }

    //  Pressed in, the interlace key is painted sunk.
    TEST_METHOD (InterlaceKey_PaintsInAndOutDifferently)
    {
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        Apple2cSwitchBar      bar    = MakeLaidOutBar (text);
        DxuiDpiScaler         scaler;
        MockDxuiPainter       out;
        MockDxuiPainter       in;
        bool                  isSame = true;

        scaler.SetDpi (96);
        bar.SetHasInterlaceSwitch (true);
        bar.Layout (s_kBand, scaler);

        bar.Paint (out, text, theme);
        bar.SetInterlaceIn (true);
        bar.Paint (in, text, theme);

        for (size_t i = 0; i < out.Calls().size() && i < in.Calls().size(); ++i)
        {
            isSame = isSame && out.Calls()[i].argb == in.Calls()[i].argb && out.Calls()[i].y == in.Calls()[i].y;
        }

        Assert::IsTrue  (bar.IsInterlaceIn());
        Assert::IsFalse (isSame, L"the key pressed in differs from the key out");
    }

    TEST_METHOD (Hide_ClearsBoundsAndHitRegions)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar  = MakeLaidOutBar (text);
        int                   midY = 0;

        bar.Hide();

        Assert::IsTrue (bar.GetBounds().right <= bar.GetBounds().left, L"hidden bar has empty bounds");

        midY = (s_kBand.top + s_kBand.bottom) / 2;
        for (int x = s_kBand.left; x < s_kBand.right; ++x)
        {
            Assert::IsTrue (bar.GetPartAt (x, midY) == Apple2cSwitchBar::Part::None,
                L"a hidden bar hit-tests to nothing");
        }
    }

    TEST_METHOD (LatchingAccessors_MirrorSetters)
    {
        Apple2cSwitchBar  bar;

        Assert::IsFalse (bar.IsEightyFortyIn(), L"80/40 defaults out");
        Assert::IsFalse (bar.IsKeyboardIn(),    L"keyboard defaults out");

        bar.SetEightyFortyIn (true);
        bar.SetKeyboardIn    (true);

        Assert::IsTrue (bar.IsEightyFortyIn(), L"80/40 in reflected");
        Assert::IsTrue (bar.IsKeyboardIn(),    L"keyboard in reflected");
    }

    //  The shell presents a frame only when something asks for one, and over a
    //  static screen a switch press is the only thing that does. Each setter
    //  therefore reports whether the strip now looks different, and reports it
    //  once: a repeat of the same state is not a reason to present again.
    TEST_METHOD (Setters_ReportAVisualChangeOnce)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar = MakeLaidOutBar (text);

        Assert::IsTrue  (bar.SetPressedPart (Apple2cSwitchBar::Part::EightyForty), L"a key went down");
        Assert::IsFalse (bar.SetPressedPart (Apple2cSwitchBar::Part::EightyForty), L"and is still down");
        Assert::IsTrue  (bar.SetPressedPart (Apple2cSwitchBar::Part::None),        L"and came up");

        Assert::IsTrue  (bar.SetHovered (true),  L"the pointer arrived");
        Assert::IsFalse (bar.SetHovered (true),  L"and stayed");
        Assert::IsFalse (bar.SetHoverPoint (-1, -1), L"over no part, which it already was");
        Assert::IsTrue  (bar.SetHovered (false), L"and left");
        Assert::IsFalse (bar.SetHovered (false), L"and is still gone");
    }


    TEST_METHOD (Tooltips_PerPart_NullInGaps)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar = MakeLaidOutBar (text);

        int   midY     = (s_kBand.top + s_kBand.bottom) / 2;
        bool  sawTip   = false;
        bool  sawNoTip = false;

        for (int x = s_kBand.left; x < s_kBand.right; ++x)
        {
            const wchar_t * tip = bar.GetTooltipTextAt (x, midY);
            bool            hit = bar.GetPartAt (x, midY) != Apple2cSwitchBar::Part::None;

            if (hit) { Assert::IsNotNull (tip, L"a clickable part has a tooltip"); sawTip = true; }
            else     { Assert::IsNull (tip,   L"a gap has no tooltip");            sawNoTip = true; }
        }

        Assert::IsTrue (sawTip && sawNoTip, L"both tooltip and no-tooltip regions exist");
    }

    //  The strip is under the pointer over all of its band, so in a window's
    //  hit test it covers what lies behind it, and a part's tip is the
    //  strip's tip, anchored on the strip. Hidden, it covers nothing.
    TEST_METHOD (TheStripsTipIsItsPartsAndItCoversItsBand)
    {
        MockDxuiTextRenderer  text;
        Apple2cSwitchBar      bar    = MakeLaidOutBar (text);
        int                   midY   = (s_kBand.top + s_kBand.bottom) / 2;
        DxuiTip               tip;
        bool                  sawTip = false;

        for (int x = s_kBand.left; x < s_kBand.right; ++x)
        {
            POINT  at = { x, midY };

            Assert::IsTrue (bar.IsHitAt (at), L"a point of the band isn't under the pointer");

            if (bar.TryGetTip (at, tip))
            {
                Assert::AreEqual (std::wstring (bar.GetTooltipTextAt (x, midY)), tip.text);
                Assert::IsTrue   (EqualRect (&tip.anchor, &s_kBand) != FALSE, L"anchored on the strip");
                sawTip = true;
            }
        }

        Assert::IsTrue (sawTip, L"no part had a tip");

        bar.Hide();
        Assert::IsFalse (bar.IsHitAt (POINT { s_kBand.left + 5, midY }), L"a hidden strip covers its band");
    }

    TEST_METHOD (Paint_FillsCaseBody)
    {
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        MockDxuiPainter       painter;
        Apple2cSwitchBar      bar = MakeLaidOutBar (text);

        bar.Paint (painter, text, theme);

        // The first primitive is the platinum case body: a gradient rect
        // spanning the full band width.
        Assert::IsTrue (!painter.Calls().empty(), L"Paint emits primitives");

        const RecordedPaintCall & first = painter.Calls().front();
        Assert::IsTrue (first.kind == RecordedPaintKind::FillGradientRect,
            L"case body is a gradient fill");
        Assert::AreEqual ((float) (s_kBand.right - s_kBand.left), first.width,
            L"case body spans the band width");
    }

    TEST_METHOD (PushedInKey_PaintsDifferentlyThanOut)
    {
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        Apple2cSwitchBar      barOut    = MakeLaidOutBar (text);
        Apple2cSwitchBar      barIn     = MakeLaidOutBar (text);
        MockDxuiPainter       pOut;
        MockDxuiPainter       pIn;
        bool                  identical = false;

        barOut.SetEightyFortyIn (false);
        barIn.SetEightyFortyIn  (true);

        barOut.Paint (pOut, text, theme);
        barIn.Paint  (pIn,  text, theme);

        // The pushed-in key draws a distinct primitive stream (flat sunk cap +
        // top shadow) vs the raised out key (highlit cap + exposed slot), so
        // the two paints must not be byte-identical — the visual "in vs out"
        // clue is real.
        identical = pOut.Calls().size() == pIn.Calls().size();
        if (identical)
        {
            for (size_t i = 0; i < pOut.Calls().size(); ++i)
            {
                const RecordedPaintCall & a = pOut.Calls()[i];
                const RecordedPaintCall & b = pIn.Calls()[i];
                if (a.kind != b.kind || a.y != b.y || a.height != b.height ||
                    a.argb != b.argb)
                {
                    identical = false;
                    break;
                }
            }
        }

        Assert::IsFalse (identical,
            L"a pushed-in latching switch must paint differently than an out one");
    }
};
