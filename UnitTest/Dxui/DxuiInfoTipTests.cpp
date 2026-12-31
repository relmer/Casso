#include "Pch.h"

#include "MockDxuiControl.h"
#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoTipTests
//
//  The info tip tracks the pointer without capturing it: a move over the
//  glyph shows its tooltip, a move off it or a leave hides it, and no event
//  is consumed, so the control beside it still receives every one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiInfoTipTests)
{
public:

    static DxuiMouseEvent Move (int x, int y, DxuiMouseEventKind kind = DxuiMouseEventKind::Move)
    {
        DxuiMouseEvent  ev;

        ev.kind        = kind;
        ev.positionDip = { x, y };

        return ev;
    }


    TEST_METHOD (HoverAsksForTheTipAndNeverConsumes)
    {
        DxuiInfoTip  tip;



        tip.SetText (L"Some tools read only 8-bit WAV files.");
        tip.SetRect (RECT { 100, 10, 120, 30 });
        tip.SetVisible (true);

        Assert::IsFalse (tip.OnMouse (Move (50, 20)));
        Assert::IsFalse (tip.GetTooltip().WantsTick(), L"nothing asked for away from the glyph");

        Assert::IsFalse (tip.OnMouse (Move (110, 20)), L"a hover is never consumed");
        Assert::IsTrue  (tip.GetTooltip().IsVisible(), L"over the glyph the tip shows at once");

        Assert::IsFalse (tip.OnMouse (Move (112, 22)));
        tip.Tick (std::numeric_limits<int64_t>::max() / 2);
        Assert::IsTrue  (tip.GetTooltip().IsVisible(), L"and stays up while the pointer is over the glyph, however long");

        Assert::IsFalse (tip.OnMouse (Move (0, 0, DxuiMouseEventKind::Leave)));
    }


    TEST_METHOD (IsATabStopThatEnterSpaceAndAClickOpen)
    {
        DxuiInfoTip   tip;
        DxuiKeyEvent  enter;
        DxuiKeyEvent  space;



        tip.SetText (L"Some tools read only 8-bit WAV files.");
        tip.SetRect (RECT { 100, 10, 120, 30 });
        tip.SetVisible (true);
        enter.vk = VK_RETURN;
        space.vk = VK_SPACE;

        Assert::IsTrue (tip.IsFocusable());

        Assert::IsTrue  (tip.OnKey (enter));
        Assert::IsTrue  (tip.GetTooltip().IsVisible(), L"Enter opens it at once");
        Assert::IsTrue  (tip.OnKey (space));
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"a second press closes it");

        Assert::IsTrue (tip.OnMouse (Move (110, 20, DxuiMouseEventKind::Down)), L"a click is taken");
        Assert::IsTrue (tip.GetTooltip().IsVisible());

        tip.OnFocusChanged (false);
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"losing focus closes it");
    }


    //  A click pins the tip with no time limit; it is up until a second click
    //  on the "i", a press elsewhere, or Escape.
    TEST_METHOD (AClickPinsIt_UntilAClickAnywhereElseOrEscape)
    {
        DxuiInfoTip   tip;
        DxuiKeyEvent  escape;



        tip.SetText (L"Some tools read only 8-bit WAV files.");
        tip.SetRect (RECT { 100, 10, 120, 30 });
        tip.SetVisible (true);
        escape.vk = VK_ESCAPE;

        tip.OnMouse (Move (110, 20, DxuiMouseEventKind::Down));
        Assert::IsTrue  (tip.GetTooltip().IsVisible());
        Assert::IsFalse (tip.GetTooltip().WantsTick(), L"no lifetime to run out");

        tip.OnMouse (Move (300, 300));
        Assert::IsTrue (tip.GetTooltip().IsVisible(), L"a pinned tip is up after the pointer moves off");

        DxuiInfoTip::CloseOpenOutside (POINT { 110, 20 });
        Assert::IsTrue (tip.GetTooltip().IsVisible(), L"a press on its own \"i\" is the tip's to handle");

        tip.OnMouse (Move (110, 20, DxuiMouseEventKind::Down));
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"a second click closes it");

        tip.OnMouse (Move (110, 20, DxuiMouseEventKind::Down));
        DxuiInfoTip::CloseOpenOutside (POINT { 300, 300 });
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"a press elsewhere closes it");

        tip.OnMouse (Move (110, 20, DxuiMouseEventKind::Down));
        Assert::IsTrue  (DxuiInfoTip::CloseOpen(), L"Escape at the window closes it");
        Assert::IsFalse (tip.GetTooltip().IsVisible());
        Assert::IsFalse (DxuiInfoTip::CloseOpen(), L"and then nothing is open, so Escape cancels");

        tip.OnMouse (Move (110, 20, DxuiMouseEventKind::Down));
        Assert::IsTrue  (tip.OnKey (escape), L"Escape on the focused tip is consumed");
        Assert::IsFalse (tip.GetTooltip().IsVisible());
        Assert::IsFalse (tip.OnKey (escape), L"and passes on when it is closed");
    }


    //  The hover tip is gone the moment the pointer leaves the glyph, with no
    //  dwell or fade.
    TEST_METHOD (LeavingTheGlyphHidesTheTipAtOnce)
    {
        DxuiInfoTip  tip;



        tip.SetText (L"Some tools read only 8-bit WAV files.");
        tip.SetRect (RECT { 100, 10, 120, 30 });
        tip.SetVisible (true);

        tip.OnMouse (Move (110, 20));
        Assert::IsTrue (tip.GetTooltip().IsVisible());

        tip.OnMouse (Move (300, 300));
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"moving off the glyph hides it at once");

        tip.OnMouse (Move (110, 20));
        tip.OnMouse (Move (0, 0, DxuiMouseEventKind::Leave));
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"leaving the window hides it at once");
    }


    //  A pinned tip closes on any focus change, a click on another control or
    //  Tab included, even when the tip never had the focus itself.
    TEST_METHOD (AnyFocusChangeClosesAPinnedTip)
    {
        DxuiPanel          panel;
        DxuiInfoTip &      tip    = panel.Add<DxuiInfoTip>();
        MockDxuiControl &  other  = panel.Add<MockDxuiControl>();
        MockDxuiControl &  next   = panel.Add<MockDxuiControl>();
        DxuiFocusManager   focus;



        tip.SetText (L"Some tools read only 8-bit WAV files.");
        tip.SetRect (RECT { 100, 200, 120, 220 });
        other.SetBounds (RECT { 0, 10, 50, 30 });
        next.SetBounds  (RECT { 60, 10, 110, 30 });
        focus.Attach (&panel);

        focus.SetFocused (&other);
        tip.OnMouse (Move (110, 210, DxuiMouseEventKind::Down));
        Assert::IsTrue (tip.GetTooltip().IsVisible(), L"pinned while another control has the focus");

        focus.HandleKey (DxuiFocusKey::Tab);
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"Tab closes it");

        tip.OnMouse (Move (110, 210, DxuiMouseEventKind::Down));
        focus.SetFocused (&other);
        Assert::IsFalse (tip.GetTooltip().IsVisible(), L"a click on another control closes it");

        tip.OnMouse (Move (110, 210, DxuiMouseEventKind::Down));
        focus.SetFocused (&tip);
        Assert::IsTrue (tip.GetTooltip().IsVisible(), L"focusing the tip itself leaves it open");

        DxuiInfoTip::CloseOpen();
    }


    TEST_METHOD (NoTextNoTip)
    {
        DxuiInfoTip  tip;



        tip.SetRect (RECT { 100, 10, 120, 30 });
        tip.SetVisible (true);

        Assert::IsFalse (tip.OnMouse (Move (110, 20)));
        Assert::IsFalse (tip.GetTooltip().WantsTick());
    }

    //  An info tip's bounds are as tall as its row, and a label ends a few
    //  DIP before the glyph. The focus ring is around the glyph, so that it
    //  doesn't overlap the label.
    TEST_METHOD (TheFocusRingIsAroundTheGlyphClearOfTheLabel)
    {
        constexpr float  kLabelGapDip = 4.0f;
        constexpr RECT   kBounds      = { 100, 10, 160, 70 };



        for (UINT dpi : { 96u, 192u })
        {
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            DxuiInfoTip           tip;
            RecordedPaintCall     ring;
            int                   rings  = 0;
            float                 center = 0.0f;
            float                 glyph  = 0.0f;

            scaler.SetDpi (dpi);
            tip.SetVisible (true);
            tip.Layout (kBounds, scaler);
            tip.OnFocusChanged (true);
            tip.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.kind == RecordedPaintKind::OutlineRoundedRect)
                {
                    ring = call;
                    rings++;
                }
            }

            center = (float) (kBounds.left + kBounds.right) * 0.5f;
            glyph  = scaler.ToPxf (DxuiInfoTip::kGlyphDip);

            Assert::AreEqual (1, rings);
            Assert::IsTrue   (ring.x > center - glyph * 0.5f - scaler.ToPxf (kLabelGapDip), L"clear of the label before the glyph");
            Assert::IsTrue   (ring.x < center - glyph * 0.5f, L"outside the glyph");
            Assert::AreEqual (center, ring.x + ring.width * 0.5f, 0.01f, L"centered on the glyph");
            Assert::AreEqual ((float) (kBounds.top + kBounds.bottom) * 0.5f, ring.y + ring.height * 0.5f, 0.01f);
            Assert::AreEqual (ring.width, ring.height, 0.01f, L"square");
        }
    }
};
