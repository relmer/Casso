#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthroughTests
//
//  Opening, stepping and closing, and the closed handler; keys and mouse
//  events taken while open; the window dimmed around the step's area with
//  an outline, or dimmed whole with no area; the step count, the Done label
//  and Back disabled on the first step; and the card placed beside the area.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiWalkthroughTests)
{
public:

    TEST_METHOD (AnEmptyListDoesNotOpen)
    {
        DxuiWalkthrough  walkthrough;



        walkthrough.Open ({});

        Assert::IsFalse (walkthrough.IsOpen());
    }



    TEST_METHOD (BackAndNextStepThroughAndTheLastNextCloses)
    {
        DxuiWalkthrough  walkthrough;
        int              closedCount = 0;
        bool             atLastStep  = false;
        int              i           = 0;



        walkthrough.SetOnClosed ([&] (bool atLast) { closedCount++; atLastStep = atLast; });
        walkthrough.Open (MakeSteps (kStepCount));

        Assert::IsTrue (walkthrough.IsOpen());
        Assert::AreEqual (kStepCount, walkthrough.GetCount());

        walkthrough.Back();
        Assert::AreEqual (0, walkthrough.GetStep(), L"Back on the first step stays there");

        for (i = 1; i < kStepCount; i++)
        {
            walkthrough.Next();
            Assert::AreEqual (i, walkthrough.GetStep());
        }

        Assert::IsTrue (walkthrough.IsLastStep());

        walkthrough.Back();
        Assert::AreEqual (kStepCount - 2, walkthrough.GetStep());

        walkthrough.Next();
        walkthrough.Next();
        Assert::IsFalse (walkthrough.IsOpen(), L"Next on the last step closes it");
        Assert::AreEqual (1, closedCount);
        Assert::IsTrue (atLastStep);

        walkthrough.Open (MakeSteps (kStepCount));
        Assert::AreEqual (0, walkthrough.GetStep(), L"it opens again on the first step");
    }



    TEST_METHOD (CloseCallsTheHandlerOnceBeforeTheLastStep)
    {
        DxuiWalkthrough  walkthrough;
        int              closedCount = 0;
        bool             atLastStep  = true;



        walkthrough.SetOnClosed ([&] (bool atLast) { closedCount++; atLastStep = atLast; });
        walkthrough.Open (MakeSteps (kStepCount));
        walkthrough.Next();
        walkthrough.Close();
        walkthrough.Close();

        Assert::IsFalse (walkthrough.IsOpen());
        Assert::AreEqual (1, closedCount, L"closing a closed walkthrough calls nothing");
        Assert::IsFalse (atLastStep);
    }



    TEST_METHOD (KeysStepAndCloseWhileOpen)
    {
        DxuiWalkthrough  walkthrough;
        bool             atLastStep  = true;



        walkthrough.SetOnClosed ([&] (bool atLast) { atLastStep = atLast; });

        Assert::IsFalse (walkthrough.OnKey (KeyDown (VK_RIGHT)), L"a closed walkthrough doesn't take keys");

        walkthrough.Open (MakeSteps (kStepCount));

        Assert::IsTrue (walkthrough.OnKey (KeyDown (VK_RIGHT)));
        Assert::AreEqual (1, walkthrough.GetStep());

        Assert::IsTrue (walkthrough.OnKey (KeyDown (VK_RETURN)));
        Assert::AreEqual (2, walkthrough.GetStep());

        Assert::IsTrue (walkthrough.OnKey (KeyDown (VK_LEFT)));
        Assert::AreEqual (1, walkthrough.GetStep());

        Assert::IsTrue (walkthrough.OnKey (KeyDown ('A')), L"an open walkthrough takes every key");
        Assert::AreEqual (1, walkthrough.GetStep());

        Assert::IsTrue (walkthrough.OnKey (KeyDown (VK_ESCAPE)));
        Assert::IsFalse (walkthrough.IsOpen());
        Assert::IsFalse (atLastStep);
    }



    TEST_METHOD (MouseEventsGoToTheCardWhileOpen)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme  = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        RECT                  next   = {};
        POINT                 center = {};



        Assert::IsFalse (walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Move, { 5, 5 })), L"a closed walkthrough doesn't take mouse events");

        walkthrough.SetAreaSource ([] (int) { return kLeftArea; });
        walkthrough.Open (MakeSteps (kStepCount));
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        Assert::IsTrue (walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Move, { 5, 5 })), L"an open walkthrough takes events off the card");

        next   = walkthrough.GetButtonRect (DxuiWalkthroughButton::Next);
        center = { (next.left + next.right) / 2, (next.top + next.bottom) / 2 };

        Assert::IsTrue (walkthrough.HitTest (center) == DxuiWalkthroughButton::Next);

        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Move, center));
        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Down, center));
        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Up,   center));

        Assert::AreEqual (1, walkthrough.GetStep(), L"a click on Next steps on");
    }



    TEST_METHOD (MouseBackAndForwardButtonsStep_AndForwardStopsAtTheLastStep)
    {
        DxuiWalkthrough  walkthrough;
        DxuiMouseEvent   back    = Mouse (DxuiMouseEventKind::Up, { 5, 5 });
        DxuiMouseEvent   forward = Mouse (DxuiMouseEventKind::Up, { 5, 5 });



        back.button    = DxuiMouseButton::Back;
        forward.button = DxuiMouseButton::Forward;

        Assert::IsFalse (walkthrough.OnMouse (forward), L"a closed walkthrough doesn't take mouse events");

        walkthrough.Open (MakeSteps (kStepCount));

        Assert::IsTrue   (walkthrough.OnMouse (back));
        Assert::AreEqual (0, walkthrough.GetStep(), L"the first step has no step before it");

        Assert::IsTrue   (walkthrough.OnMouse (forward));
        Assert::AreEqual (1, walkthrough.GetStep());

        Assert::IsTrue   (walkthrough.OnMouse (back));
        Assert::AreEqual (0, walkthrough.GetStep());

        for (int step = 0; step < kStepCount; step++)
        {
            Assert::IsTrue (walkthrough.OnMouse (forward));
        }

        Assert::IsTrue   (walkthrough.IsOpen(), L"the forward button doesn't close the walkthrough");
        Assert::AreEqual (kStepCount - 1, walkthrough.GetStep());
    }



    TEST_METHOD (Later_ClosesAndCallsTheLaterHandler_NotTheClosedHandler)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme       = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        int                   closedCount = 0;
        int                   laterCount  = 0;
        RECT                  later       = {};
        POINT                 center      = {};



        walkthrough.SetOnClosed ([&] (bool) { closedCount++; });
        walkthrough.Open (MakeSteps (kStepCount));
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        later = walkthrough.GetButtonRect (DxuiWalkthroughButton::Later);

        Assert::IsFalse (walkthrough.HasLater());
        Assert::IsTrue  (IsRectEmpty (&later) != FALSE, L"no later handler, no button");

        walkthrough.Later();
        Assert::IsTrue (walkthrough.IsOpen(), L"Later does nothing without a later handler");

        walkthrough.SetOnLater ([&] () { laterCount++; });
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        later  = walkthrough.GetButtonRect (DxuiWalkthroughButton::Later);
        center = { (later.left + later.right) / 2, (later.top + later.bottom) / 2 };

        Assert::IsTrue (walkthrough.HitTest (center) == DxuiWalkthroughButton::Later);

        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Move, center));
        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Down, center));
        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Up,   center));

        Assert::IsFalse  (walkthrough.IsOpen());
        Assert::AreEqual (1, laterCount);
        Assert::AreEqual (0, closedCount);
    }



    TEST_METHOD (AClosedWalkthroughDrawsNothing)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme  = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;



        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        Assert::IsTrue (text.Calls().empty());
        Assert::IsTrue (painter.Calls().empty());
    }



    TEST_METHOD (TheWindowIsDimmedAroundTheAreaWithAnOutline)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme     = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        int                   areaAsked = DxuiWalkthroughStep::kNoArea;
        size_t                i         = 0;



        walkthrough.SetAreaSource ([&] (int area) { areaAsked = area; return kLeftArea; });
        walkthrough.Open (MakeSteps (kStepCount));
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        Assert::AreEqual (kFirstArea, areaAsked, L"the area comes from the host");
        Assert::IsTrue (text.Calls().size() > 8);

        //  Above, below, left of and right of the area.
        AssertFill (text.Calls()[0],    0,    0, 1600,  100, kDimArgb);
        AssertFill (text.Calls()[1],    0,  900, 1600,  100, kDimArgb);
        AssertFill (text.Calls()[2],    0,  100,    0,  800, kDimArgb);
        AssertFill (text.Calls()[3],  800,  100,  800,  800, kDimArgb);

        for (i = 4; i < 8; i++)
        {
            Assert::AreEqual (theme.Accent(), text.Calls()[i].argb, L"the area is outlined in the accent color");
        }
    }



    TEST_METHOD (AStepWithNoAreaDimsTheWholeWindow)
    {
        DxuiWalkthrough                   walkthrough;
        MockDxuiPainter                   painter;
        MockDxuiTextRenderer              text;
        DxuiTheme                         theme  = DxuiTheme::Dark();
        DxuiDpiScaler                     scaler;
        std::vector<DxuiWalkthroughStep>  steps  = MakeSteps (kStepCount);



        steps[0].area = DxuiWalkthroughStep::kNoArea;

        walkthrough.SetAreaSource ([] (int) { return kLeftArea; });
        walkthrough.Open (std::move (steps));
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        AssertFill (text.Calls()[0], 0, 0, 1600, 1000, kDimArgb);
        Assert::IsTrue (text.Calls()[1].argb != kDimArgb, L"one fill dims the window");
    }



    TEST_METHOD (TheCardShowsTheStepCountAndDoneOnTheLastStep)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme  = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        int                   i      = 0;



        walkthrough.Open (MakeSteps (kStepCount));
        walkthrough.Next();
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        Assert::IsTrue (HasString (text, L"2 of 5"));
        Assert::IsTrue (HasString (text, L"Step 2"));
        Assert::IsTrue (HasString (text, L"Next"));
        Assert::IsFalse (HasString (text, L"Done"));

        for (i = 2; i < kStepCount; i++)
        {
            walkthrough.Next();
        }

        text.Reset();
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        Assert::IsTrue (HasString (text, L"5 of 5"));
        Assert::IsTrue (HasString (text, L"Done"));
    }



    TEST_METHOD (BackIsDisabledOnTheFirstStep)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme  = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        RECT                  back   = {};
        POINT                 center = {};



        walkthrough.Open (MakeSteps (kStepCount));
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        back   = walkthrough.GetButtonRect (DxuiWalkthroughButton::Back);
        center = { (back.left + back.right) / 2, (back.top + back.bottom) / 2 };

        Assert::IsTrue (walkthrough.HitTest (center) == DxuiWalkthroughButton::None);

        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Move, center));
        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Down, center));
        walkthrough.OnMouse (Mouse (DxuiMouseEventKind::Up,   center));
        Assert::AreEqual (0, walkthrough.GetStep());

        walkthrough.Next();
        walkthrough.Paint (painter, text, theme, scaler, kWindow);

        Assert::IsTrue (walkthrough.HitTest (center) == DxuiWalkthroughButton::Back);
    }



    TEST_METHOD (TheCardGoesBesideTheAreaWhereItFits)
    {
        static constexpr int  kW   = 400;
        static constexpr int  kH   = 300;
        static constexpr int  kGap = 10;

        RECT  card = {};



        card = DxuiWalkthrough::PlaceCard (kWindow, { 0, 100, 800, 900 }, kW, kH, kGap);
        Assert::AreEqual (810L, card.left, L"right of an area on the left");

        card = DxuiWalkthrough::PlaceCard (kWindow, { 900, 100, 1600, 900 }, kW, kH, kGap);
        Assert::AreEqual (890L, card.right, L"left of an area on the right");

        card = DxuiWalkthrough::PlaceCard (kWindow, { 0, 0, 1600, 100 }, kW, kH, kGap);
        Assert::AreEqual (110L, card.top, L"below an area as wide as the window");

        card = DxuiWalkthrough::PlaceCard (kWindow, { 0, 600, 1600, 1000 }, kW, kH, kGap);
        Assert::AreEqual (590L, card.bottom, L"above an area along the bottom");

        card = DxuiWalkthrough::PlaceCard (kWindow, { 100, 100, 1500, 900 }, kW, kH, kGap);
        Assert::AreEqual (600L, card.left, L"centered when no side fits");
        Assert::AreEqual (350L, card.top);

        card = DxuiWalkthrough::PlaceCard (kWindow, {}, kW, kH, kGap);
        Assert::AreEqual (600L, card.left, L"centered with no area");
        Assert::AreEqual (350L, card.top);
    }



private:

    static constexpr int       kStepCount = 5;
    static constexpr int       kFirstArea = 7;
    static constexpr uint32_t  kDimArgb   = 0xA0000000u;
    static constexpr RECT      kWindow    = { 0, 0, 1600, 1000 };
    static constexpr RECT      kLeftArea  = { 0, 100, 800, 900 };



    static std::vector<DxuiWalkthroughStep> MakeSteps (int count)
    {
        std::vector<DxuiWalkthroughStep>  steps;
        int                               i     = 0;



        for (i = 0; i < count; i++)
        {
            steps.push_back ({ kFirstArea + i, std::format (L"Step {}", i + 1), std::format (L"Text of step {}", i + 1) });
        }

        return steps;
    }



    static DxuiKeyEvent KeyDown (WPARAM vk)
    {
        DxuiKeyEvent  ev;



        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = vk;

        return ev;
    }



    static DxuiMouseEvent Mouse (DxuiMouseEventKind kind, POINT point)
    {
        DxuiMouseEvent  ev;



        ev.kind        = kind;
        ev.button      = (kind == DxuiMouseEventKind::Move) ? DxuiMouseButton::None : DxuiMouseButton::Left;
        ev.positionDip = point;

        return ev;
    }



    static bool HasString (const MockDxuiTextRenderer & text, const wchar_t * string)
    {
        return std::ranges::any_of (text.Calls(), [string] (const RecordedTextCall & call)
        {
            return call.kind == RecordedTextKind::DrawString && call.text == string;
        });
    }



    static void AssertFill (const RecordedTextCall & call, float x, float y, float width, float height, uint32_t argb)
    {
        Assert::IsTrue (call.kind == RecordedTextKind::FillRect);
        Assert::AreEqual (x,      call.x);
        Assert::AreEqual (y,      call.y);
        Assert::AreEqual (width,  call.width);
        Assert::AreEqual (height, call.height);
        Assert::AreEqual (argb,   call.argb);
    }
};
