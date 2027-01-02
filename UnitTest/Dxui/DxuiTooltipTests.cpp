#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TooltipTests
//
//  Tooltip dwell timing and placement: when a balloon appears, when it hides,
//  and where it lands.
//
//  Time is passed IN rather than read, which is what makes dwell behavior
//  testable at all -- the tests advance a synthetic clock instead of sleeping,
//  so the whole open-and-close cycle runs instantly and deterministically.
//
//  Show and hide are REQUESTS, and that is the behavior being pinned: sweeping
//  the pointer across several widgets must request several tooltips and produce
//  none, because the dwell never elapses. A widget that showed on hover would
//  flash a tooltip per widget crossed.
//
//  Placement is clamped to the viewport, so the cases near each edge are
//  covered -- that clamping is the in-window path's whole limitation, and the
//  reason the popup-hosted version exists.
//
////////////////////////////////////////////////////////////////////////////////



TEST_CLASS (TooltipTests)
{
public:

    RECT MakeRect (int l, int t, int r, int b)
    {
        RECT  rc = { l, t, r, b };
        return rc;
    }

    //  A tooltip in a popup has its host's DPI after a layout at a zoomed
    //  scale, so a balloon that is up draws its text at the size it was
    //  measured at. One drawn in its window follows the layout.
    TEST_METHOD (ATooltipInAPopup_KeepsItsDpiThroughAZoomedLayout)
    {
        DxuiHwndSource  host;
        DxuiTooltip     popupTip;
        DxuiTooltip     windowTip;
        DxuiDpiScaler   zoomed;
        DxuiDpiScaler   hostScaler;



        zoomed.SetDpi      (204);
        hostScaler.SetDpi  (144);

        popupTip.Layout       (RECT { 0, 0, 100, 20 }, hostScaler);
        popupTip.SetPopupHost (&host);
        popupTip.Layout       (RECT { 0, 0, 100, 20 }, zoomed);

        windowTip.Layout (RECT { 0, 0, 100, 20 }, zoomed);

        Assert::AreEqual (144u, popupTip.GetDpi());
        Assert::AreEqual (204u, windowTip.GetDpi());
    }

    TEST_METHOD (ChooseWrapWidth_ATipThatFits_KeepsTheMaximum)
    {
        Assert::AreEqual (340.0f, DxuiTooltip::ChooseWrapWidth ({ 120.0f, 300.0f }, 340.0f));
    }





    TEST_METHOD (ChooseWrapWidth_ALineALittleTooLong_IsNotWrapped)
    {
        float  width = DxuiTooltip::ChooseWrapWidth ({ 390.0f, 280.0f }, 340.0f);

        Assert::IsTrue (width > 390.0f && width < 395.0f);
    }





    TEST_METHOD (ChooseWrapWidth_ALongLine_IsWrappedIntoEvenLines)
    {
        //  Three lines of about 233 each, and not 340, 340, and 20.
        float  width = DxuiTooltip::ChooseWrapWidth ({ 700.0f }, 340.0f);

        Assert::AreEqual (700.0f / 3.0f * DxuiTooltip::kBalanceSlack, width, 0.01f);
    }





    TEST_METHOD (ChooseWrapWidth_AShortLineBesideALongOne_IsNotWrapped)
    {
        Assert::AreEqual (330.0f, DxuiTooltip::ChooseWrapWidth ({ 720.0f, 330.0f }, 340.0f));
    }





    TEST_METHOD (Request_HiddenUntilDwellElapses)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (500);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"locked", 0);
        Assert::IsFalse (t.IsVisible());

        t.Tick (499);
        Assert::IsFalse (t.IsVisible());

        t.Tick (500);
        Assert::IsTrue (t.IsVisible());
        Assert::AreEqual (std::wstring (L"locked"), t.GetText());
    }

    TEST_METHOD (Request_HideAfterCloseDwell)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs  (100);
        t.SetDwellCloseMs (50);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (100);
        Assert::IsTrue (t.IsVisible());

        t.RequestHide (200);
        Assert::IsTrue (t.IsVisible(),
            L"DxuiTooltip must remain visible until the close-dwell elapses.");

        t.Tick (250);
        Assert::IsFalse (t.IsVisible());
    }

    TEST_METHOD (HoverTip_StaysUntilThePointerLeaves)
    {
        static constexpr int64_t  kLongAfter = 1000000;

        DxuiTooltip  t;

        t.SetDwellOpenMs  (0);
        t.SetDwellCloseMs (0);
        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (0);

        t.Tick (kLongAfter);
        Assert::IsTrue (t.IsVisible(), L"no time limit");

        t.RequestHide (kLongAfter);
        t.Tick (kLongAfter);
        Assert::IsFalse (t.IsVisible());
    }

    //  A tip with a link stays up long enough for the pointer to cross the
    //  gap from its anchor to the link.
    TEST_METHOD (LinkTip_StaysUpWhileThePointerMovesToTheLink)
    {
        DxuiTooltip  t;
        bool         clicked = false;

        t.SetDwellOpenMs  (0);
        t.SetDwellCloseMs (0);
        t.SetLink (L"Learn more", [&clicked]() { clicked = true; });
        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (0);
        Assert::IsTrue (t.HasLink());

        t.RequestHide (1000);
        t.Tick (1399);
        Assert::IsTrue (t.IsVisible());

        t.Tick (1400);
        Assert::IsFalse (t.IsVisible());
        Assert::IsFalse (clicked);
    }

    TEST_METHOD (LinkTip_ClearingTheLinkHidesAtOnce)
    {
        DxuiTooltip  t;

        t.SetDwellOpenMs  (0);
        t.SetDwellCloseMs (0);
        t.SetLink (L"Learn more", []() {});
        t.SetLink (L"", nullptr);
        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (0);
        Assert::IsFalse (t.HasLink());

        t.RequestHide (1000);
        t.Tick (1000);
        Assert::IsFalse (t.IsVisible());
    }

    static bool  IsActiveForTest()   { return s_isActive; }

    static inline bool  s_isActive = true;

    TEST_METHOD (TimedNotice_IgnoresTheForeground)
    {
        DxuiTooltip  t;

        s_isActive = false;
        t.SetActiveTest (IsActiveForTest);
        t.ShowTimed (MakeRect (0, 0, 50, 20), L"a notice", 0, 1000);
        t.Tick (1);
        Assert::IsTrue (t.IsVisible());

        t.Tick (1000);
        Assert::IsFalse (t.IsVisible());
    }

    //  A tip placed against its anchor, as the keyboard's is, opens wherever
    //  the pointer is.
    TEST_METHOD (AnAnchorTipOpens_WithThePointerOffTheApp)
    {
        DxuiTooltip  t;



        s_isActive = false;
        t.SetActiveTest  (IsActiveForTest);
        t.SetDwellOpenMs (500);
        t.RequestShow    (MakeRect (0, 0, 50, 20), L"x", 0, false);
        t.Tick (100);
        t.Tick (500);
        Assert::IsTrue (t.IsVisible());

        t.HideImmediate();
        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 1000);
        t.Tick (1500);
        Assert::IsFalse (t.IsVisible(), L"a hover tip doesn't");
    }

    //  As the focus moves between two controls with the same tip, the hide
    //  for the first is taken back by the request for the second.
    TEST_METHOD (ARequestTakesBackAHide_ForTheSameText)
    {
        DxuiTooltip  t;



        t.SetDwellOpenMs  (0);
        t.SetDwellCloseMs (100);
        t.RequestShow     (MakeRect (0, 0, 50, 20), L"x", 0, false);
        t.Tick (0);
        t.RequestHide     (1000);
        t.RequestShow     (MakeRect (60, 0, 110, 20), L"x", 1000, false);
        t.Tick (2000);

        Assert::IsTrue   (t.IsVisible());
        Assert::AreEqual ((LONG) 60, t.GetAnchor().left);
    }

    TEST_METHOD (Request_HideBeforeShow_CancelsPending)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (500);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.RequestHide (10);
        t.Tick (1000);

        Assert::IsFalse (t.IsVisible(),
            L"Hide before the show dwell fires must abort the pending show.");
    }

    TEST_METHOD (Request_MovesOverTheSameControlKeepTheDwell)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (500);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.RequestShow (MakeRect (2, 0, 52, 20), L"x", 300);
        t.RequestShow (MakeRect (4, 0, 54, 20), L"x", 450);
        t.Tick (500);

        Assert::IsTrue (t.IsVisible(),
            L"The dwell runs from the first request, not the last move, as Windows' tips do.");
        Assert::AreEqual ((LONG) 4, t.GetAnchor().left, L"and the tip shows at the latest anchor");
    }

    TEST_METHOD (FollowPointer_MoveToAnotherControlWaitsTheFullDelay)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs   (500);
        t.SetFollowPointer (true);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"Cut", 0);
        t.Tick (500);
        Assert::IsTrue (t.IsVisible());

        t.RequestShow (MakeRect (60, 0, 110, 20), L"Copy", 1000);
        t.Tick (1400);
        Assert::IsFalse (t.IsVisible(), L"The next control's tip waits the whole delay again, as File Explorer's do");

        t.Tick (1500);
        Assert::IsTrue   (t.IsVisible());
        Assert::AreEqual (std::wstring (L"Copy"), t.GetText());
    }

    TEST_METHOD (ShowFollowing_WaitsTheDelayAndThenFollows)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (500);

        t.RequestShowFollowing (MakeRect (0, 0, 1, 1), L"$0300", 0);
        t.RequestShowFollowing (MakeRect (5, 0, 6, 1), L"$0301", 300);
        Assert::IsFalse (t.IsVisible(), L"The open delay first, as other tips have");

        t.Tick (500);
        Assert::IsTrue   (t.IsVisible(), L"The delay runs from the first request");
        Assert::AreEqual (std::wstring (L"$0301"), t.GetText(), L"at the latest byte");

        t.RequestShowFollowing (MakeRect (9, 0, 10, 1), L"$0302", 600);
        Assert::IsTrue   (t.IsVisible(), L"Once up, the tip follows at once");
        Assert::AreEqual ((LONG) 9, t.GetAnchor().left);
        Assert::AreEqual (std::wstring (L"$0302"), t.GetText());
    }

    TEST_METHOD (Request_SwapAnchorWhileVisible)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (100);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"a", 0);
        t.Tick (100);
        Assert::IsTrue (t.IsVisible());

        t.RequestShow (MakeRect (60, 0, 110, 20), L"b", 200);
        Assert::IsTrue (t.IsVisible());
        Assert::AreEqual (std::wstring (L"b"), t.GetText());
        Assert::AreEqual ((LONG) 60, t.GetAnchor().left);
    }

    //
    //  A hover tip has no lifetime: a consumer that requests it on every frame
    //  closed it at the deadline and raised it again a dwell later, with the
    //  pointer at rest.
    //
    TEST_METHOD (Visible_HoverTipStaysUpWhileThePointerRests)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (100);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (100);

        for (int64_t now = 110; now < 100 + DxuiTooltip::kMaxReadMs * 2; now += 1000)
        {
            t.RequestShow (MakeRect (0, 0, 50, 20), L"x", now);
            t.Tick (now);
            Assert::IsTrue (t.IsVisible(), L"A hover tip must stay up while the pointer rests on its area.");
        }
    }

    //
    //  A hover tip is hidden once the pointer is over another app's window,
    //  since no pointer message dismisses it then. It is shown while the
    //  pointer is over this app's, whichever app is in front.
    //
    TEST_METHOD (Visible_HoverTipHidesWhenThePointerIsOverAnotherApp)
    {
        static bool  s_isOverApp = true;
        DxuiTooltip  t;
        t.SetDwellOpenMs (100);
        t.SetActiveTest ([] () { return s_isOverApp; });

        s_isOverApp = true;
        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (100);
        Assert::IsTrue (t.IsVisible());

        s_isOverApp = false;
        t.Tick (200);
        Assert::IsFalse (t.IsVisible(), L"A hover tip must hide when the pointer is over another app's window.");
    }

    //
    //  A tip with a lifetime dismisses itself.
    //
    TEST_METHOD (Visible_DismissesAfterMaxLifetime)
    {
        DxuiTooltip  t;
        t.SetHasLifetime (true);
        t.SetDwellOpenMs (100);
        t.SetHasLifetime (true);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (100);
        Assert::IsTrue (t.IsVisible());

        t.Tick (100 + DxuiTooltip::kMaxVisibleMs - 1);
        Assert::IsTrue (t.IsVisible(),
            L"DxuiTooltip must stay up for its full lifetime.");

        t.Tick (100 + DxuiTooltip::kMaxVisibleMs);
        Assert::IsFalse (t.IsVisible(),
            L"DxuiTooltip must dismiss itself once its lifetime elapses.");
    }

    //
    //  ...and re-requesting the SAME tip does not renew it. Consumers reissue
    //  RequestShow on every mouse-move, so a deadline that reset on each one
    //  could never be reached: the lifetime existed and never once fired.
    //
    TEST_METHOD (Visible_RepeatedRequestDoesNotRenewLifetime)
    {
        DxuiTooltip  t;
        t.SetHasLifetime (true);
        t.SetDwellOpenMs (100);
        t.SetHasLifetime (true);

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (100);

        for (int64_t now = 110; now < 100 + DxuiTooltip::kMaxVisibleMs; now += 10)
        {
            t.RequestShow (MakeRect (0, 0, 50, 20), L"x", now);
            t.Tick (now);
        }

        t.Tick (100 + DxuiTooltip::kMaxVisibleMs);
        Assert::IsFalse (t.IsVisible(),
            L"A resting pointer must not keep renewing the tooltip deadline.");
    }

    //  An instant tip shows on the request itself, with no dwell, and follows
    //  the pointer from one anchor to the next at once; the tooltip's dwell
    //  for an ordinary request is unchanged.
    TEST_METHOD (RequestShowNow_ShowsAtOnceAndLeavesTheDwellAlone)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (500);

        t.RequestShowNow (MakeRect (0, 0, 10, 10), L"$0400", 0);
        Assert::IsTrue   (t.IsVisible(), L"no dwell, and no Tick needed");
        Assert::AreEqual (std::wstring (L"$0400"), t.GetText());

        t.RequestShowNow (MakeRect (10, 0, 20, 10), L"$0401", 1);
        Assert::AreEqual (std::wstring (L"$0401"), t.GetText(), L"the next byte's tip, at once");
        Assert::AreEqual (10L, t.GetAnchor().left);

        t.HideImmediate();
        t.RequestShow (MakeRect (0, 0, 50, 20), L"ordinary", 100);
        Assert::IsFalse (t.IsVisible(), L"an ordinary request still waits");

        t.Tick (599);
        Assert::IsFalse (t.IsVisible());

        t.Tick (600);
        Assert::IsTrue  (t.IsVisible());
    }

    //  A control's tip reached from an instant tip waits its own dwell: the
    //  heat map's tip is up the moment the pointer is over the map, and the
    //  toggle above it showed its tip at once on leaving it (FR-209).
    TEST_METHOD (RequestShow_FromAnInstantTipWaitsItsDwell)
    {
        DxuiTooltip  t;
        t.SetDwellOpenMs (500);

        t.RequestShowNow (MakeRect (0, 50, 10, 60), L"$0400", 0);
        Assert::IsTrue (t.IsVisible(), L"the map's tip, at once");

        t.RequestShow (MakeRect (0, 0, 50, 20), L"Skip unchanged writes", 100);
        Assert::IsFalse (t.IsVisible(), L"the map's tip goes, and the control's waits");

        t.Tick (599);
        Assert::IsFalse (t.IsVisible(), L"still within the dwell");

        t.Tick (600);
        Assert::IsTrue   (t.IsVisible(), L"shown after the dwell");
        Assert::AreEqual (std::wstring (L"Skip unchanged writes"), t.GetText());
    }

    //  A pointer twenty pixels tall below its hot spot, and two above it.
    static DxuiTooltip::PointerExtent  GetTallPointer() { return DxuiTooltip::PointerExtent { 2, 20 }; }

    //  No pointer to be found, and a pointer resting at (150, 400).
    static bool  FindNoPointer      (HWND, POINT &)       { return false; }
    static bool  FindRestingPointer (HWND, POINT & out)  { out = { 150, 400 }; return true; }

    //  A tip is placed clear of the pointer's whole image plus a gap, below
    //  it, or above it where below would run off the work area. With no
    //  pointer to be found it is placed against its anchor.
    TEST_METHOD (RequestShowNow_PlacesTheTipClearOfThePointer)
    {
        constexpr int  kGapPx   = 4;
        DxuiTooltip    t;
        RECT           cell     = MakeRect (100, 200, 120, 216);
        RECT           anchor   = {};
        RECT           work     = MakeRect (0, 0, 1000, 800);
        RECT           placed   = {};
        SIZE           tipPx    = { 60, 22 };



        t.SetPointerMeasurer (GetTallPointer);
        t.SetPointerLocator  (FindNoPointer);
        t.RequestShowNow (cell, L"$0400", 0);

        anchor = t.GetPlacementAnchor();

        Assert::AreEqual (cell.left,                 anchor.left,   L"along the byte, as before");
        Assert::AreEqual (cell.bottom + 20 + kGapPx, anchor.bottom, L"below the lowest the pointer's image reaches from anywhere in the byte, and a gap");
        Assert::AreEqual (cell.top - 2 - kGapPx,     anchor.top,    L"above the highest it reaches, and a gap");

        placed = DxuiPopupHost::ComputePlacementForTest (anchor, work, DxuiPopupPlacement::Below, tipPx, true);
        Assert::IsTrue (placed.top >= cell.bottom + 20, L"below the pointer, not over it");

        work.bottom = cell.bottom + 20;
        placed      = DxuiPopupHost::ComputePlacementForTest (anchor, work, DxuiPopupPlacement::Below, tipPx, true);
        Assert::IsTrue (placed.bottom <= cell.top - 2, L"above the pointer where below would leave the work area");

        t.HideImmediate();
        t.SetDwellOpenMs (0);
        t.RequestShow (cell, L"a control's tip", 0);
        t.Tick (0);
        anchor = t.GetPlacementAnchor();

        Assert::AreEqual (cell.bottom + 20 + kGapPx, anchor.bottom, L"a dwelled tip clears the pointer too");
    }

    //  A tip that follows the pointer keeps the one balloon it raised and
    //  moves it: hiding it and raising another at every step made it flicker
    //  from place to place. New text is put in place and starts its own
    //  lifetime; the same text moved along keeps the deadline it had.
    //  A tip fades in over several ticks, so WantsTick is true until the
    //  fade ends. Without that, a hover tip with no lifetime stopped at the
    //  first frame of its fade and was invisible until the pointer moved off.
    TEST_METHOD (AFadingInTipWantsTicksUntilTheFadeEnds)
    {
        DxuiHwndSource  host;
        DxuiTooltip     t;



        t.SetPopupHost       (&host);
        t.SetPointerMeasurer (GetTallPointer);
        t.SetPointerLocator  (FindNoPointer);
        t.SetDwellOpenMs     (100);

        t.RequestShow (MakeRect (100, 200, 140, 220), L"Run", 0);
        t.Tick (100);

        Assert::IsTrue    (t.IsVisible(), L"up after its dwell");
        Assert::IsNotNull (t.GetActivePopup());
        Assert::IsFalse   (t.WantsTick(), L"a hover tip with no fade has no close time to wait for");

        t.GetActivePopup()->SetRevealingForTest (true);
        Assert::IsTrue (t.WantsTick(), L"fading in, so more ticks are wanted");

        t.Tick (200);
        Assert::IsFalse (t.WantsTick(), L"the fade is over");

        t.HideImmediate();
    }


    TEST_METHOD (RequestShowNow_MovesTheBalloonItHasUp)
    {
        DxuiHwndSource     host;
        DxuiTooltip        t;
        DxuiPopupHost    * popup  = nullptr;
        RECT               placed = {};



        t.SetPopupHost       (&host);
        t.SetPointerMeasurer (GetTallPointer);
        t.SetPointerLocator  (FindNoPointer);

        t.RequestShowNow (MakeRect (100, 200, 101, 201), L"$0400", 0);

        popup = t.GetActivePopup();
        Assert::IsNotNull (popup);
        Assert::AreEqual  (1, t.GetShowCount());

        placed = popup->GetPlacedRectScreenPx();

        t.RequestShowNow (MakeRect (130, 200, 131, 201), L"$0400", 10);
        Assert::AreEqual (1, t.GetShowCount(), L"moved along, not raised again");
        Assert::IsTrue   (t.GetActivePopup() == popup, L"the same balloon");
        Assert::AreEqual (placed.left + 30, popup->GetPlacedRectScreenPx().left, L"with the pointer");

        t.RequestShowNow (MakeRect (160, 200, 161, 201), L"$0401", 20);
        Assert::AreEqual (1, t.GetShowCount(), L"new text is put in place");
        Assert::AreEqual (std::wstring (L"$0401"), t.GetText());
        Assert::AreEqual (placed.left + 60, popup->GetPlacedRectScreenPx().left);

        t.HideImmediate();
    }


    //  A tip destroyed with its balloon up closes the balloon. Left open, the
    //  balloon's close callback read the freed tip when the window hosting it
    //  was destroyed later.
    TEST_METHOD (ATipDestroyedWithItsBalloonUpClosesIt)
    {
        DxuiHwndSource                 host;
        std::unique_ptr<DxuiTooltip>   tip   = std::make_unique<DxuiTooltip>();
        DxuiPopupHost                * popup = nullptr;



        tip->SetPopupHost       (&host);
        tip->SetPointerMeasurer (GetTallPointer);
        tip->SetPointerLocator  (FindNoPointer);

        tip->RequestShowNow (MakeRect (100, 200, 101, 201), L"$0400", 0);

        popup = tip->GetActivePopup();
        Assert::IsNotNull (popup);
        Assert::IsTrue    (popup->IsOpen());

        tip.reset();

        Assert::IsFalse (popup->IsOpen(), L"the balloon closes with its tip");
    }

    //  A tip's tab-separated parts start at the same columns on every line,
    //  each column as wide as its widest part and a gap after it; a line with
    //  no tab spans the columns and widens only the whole table.
    //  A table line with a color of its own is drawn in it, every part of
    //  it; the other lines are in the tip's text color.
    TEST_METHOD (ATableLineTakesItsOwnColor)
    {
        constexpr uint32_t    kRed = 0xFFE05050;
        DxuiTooltip           t;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;



        t.SetPointerLocator (FindNoPointer);
        t.SetLineColors     ({ 0, kRed });
        t.RequestShowNow    (MakeRect (0, 0, 10, 10), L"N\tNegative\t0\nZ\tZero\t1", 0);
        t.Paint             (painter, text);

        for (const RecordedTextCall & call : text.Calls())
        {
            bool  isZeroLine = call.text == L"Z" || call.text == L"Zero" || call.text == L"1";

            Assert::AreEqual (DxuiColor::ComputeInkForContrast (isZeroLine ? kRed : t.GetTextArgb(), t.GetBackgroundArgb(), 4.5f), call.argb, call.text.c_str());
            Assert::IsTrue   (DxuiColor::ComputeContrastRatio (call.argb | 0xFF000000u, t.GetBackgroundArgb()) >= 4.5f, L"each line reads on the tip");
        }

        Assert::AreEqual ((size_t) 6, text.Calls().size(), L"three parts on each of two lines");
    }

    //  Line colors take effect in a tip with no table too, as a sector's
    //  checksum error line is drawn in the failed sector's color.
    TEST_METHOD (APlainLineTakesItsOwnColor)
    {
        constexpr uint32_t    kRed    = 0xFFE05050;
        DxuiTooltip           t;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        bool                  isDrawn = false;



        t.SetPointerLocator (FindNoPointer);
        t.SetLineColors     ({ 0, kRed });
        t.RequestShowNow    (MakeRect (0, 0, 10, 10), L"Sector 3\nChecksum error", 0);
        t.Paint             (painter, text);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.text == L"Checksum error")
            {
                isDrawn = true;
                Assert::AreEqual (DxuiColor::ComputeInkForContrast (kRed, t.GetBackgroundArgb(), 4.5f), call.argb);
            }
        }

        Assert::IsTrue (isDrawn, L"the colored line is drawn as its own line");
    }

    //  A line with a swatch has a square of its color before it, inside
    //  the line; every line's text moves right by the same indent, so the
    //  lines without one stay lined up with the rest.
    TEST_METHOD (ASwatchIsDrawnBeforeItsLine)
    {
        constexpr uint32_t    kBlue   = 0xFF5B9BD5;
        DxuiTooltip           t;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        float                 swatchX = -1.0f;
        float                 headX   = -1.0f;
        float                 lineX   = -1.0f;



        t.SetPointerLocator (FindNoPointer);
        t.SetLineSwatches   ({ 0, kBlue });
        t.RequestShowNow    (MakeRect (0, 0, 10, 10), L"Frame 9\nPLOT", 0);
        t.Paint             (painter, text);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            swatchX = (call.kind == RecordedPaintKind::FillRect && call.argb == kBlue) ? call.x : swatchX;
        }

        for (const RecordedTextCall & call : text.Calls())
        {
            headX = (call.text == L"Frame 9") ? call.x : headX;
            lineX = (call.text == L"PLOT")    ? call.x : lineX;
        }

        Assert::IsTrue   (swatchX >= 0.0f, L"the blue line's swatch is drawn");
        Assert::IsTrue   (lineX > swatchX, L"after its swatch");
        Assert::AreEqual (headX, lineX, L"the line without one indented the same");
    }

    TEST_METHOD (LayOutTable_LinesUpTheColumnsOfEveryLine)
    {
        DxuiTooltip::TableLayout  table;
        HRESULT                   hr      = S_OK;
        auto                      measure = [] (const std::wstring & part, float & w, float & h)
        {
            w = 10.0f * (float) part.size();
            h = 16.0f;
            return S_OK;
        };



        hr = DxuiTooltip::LayOutTable (L"N\tNegative\t1\nZ\tZero\t0\nA line that spans the two columns", 12.0f, measure, table);

        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual ((size_t) 3, table.lines.size());
        Assert::AreEqual ((size_t) 3, table.columnX.size());
        Assert::AreEqual (0.0f,                 table.columnX[0]);
        Assert::AreEqual (10.0f + 12.0f,        table.columnX[1], L"after the widest letter and the gap");
        Assert::AreEqual (22.0f + 80.0f + 12.0f, table.columnX[2], L"after Negative, the wider name");
        Assert::AreEqual (330.0f,               table.width,      L"the spanning line is the widest");
        Assert::AreEqual (16.0f,                table.lineHeight);
        Assert::IsFalse  (DxuiTooltip::IsTable (L"no tabs here"));
    }

    //  A hover tip sits by the pointer, wherever on its control the pointer
    //  rests, as the system's own tips do; a request again for the same tip
    //  while it is up does not raise it again. A tip stacked under another
    //  and a timed notice are placed against their anchor.
    TEST_METHOD (AHoverTipSitsByThePointer)
    {
        constexpr int   kGapPx  = 4;
        DxuiHwndSource  host;
        DxuiTooltip     t;
        RECT            control = MakeRect (100, 200, 300, 260);
        RECT            anchor  = {};
        int             raised  = 0;



        t.SetPopupHost       (&host);
        t.SetPointerMeasurer (GetTallPointer);
        t.SetPointerLocator  (FindRestingPointer);
        t.SetDwellOpenMs (0);
        t.RequestShow (control, L"a control's tip", 0);
        t.Tick (0);

        anchor = t.GetPlacementAnchor();
        Assert::AreEqual (150L,               anchor.left,   L"at the pointer, not the control's edge");
        Assert::AreEqual (401L + 20 + kGapPx, anchor.bottom, L"below the pointer's image");

        raised = t.GetShowCount();
        t.RequestShow (control, L"a control's tip", 10);
        Assert::AreEqual (raised, t.GetShowCount(), L"a move within the control does not raise it again");

        t.RequestShow (control, L"stacked", 20, false);
        anchor = t.GetPlacementAnchor();
        Assert::IsTrue (EqualRect (&anchor, &control) != FALSE, L"a stacked tip is placed against its anchor");

        t.ShowTimed (control, L"a notice", 30, 1000);
        anchor = t.GetPlacementAnchor();
        Assert::IsTrue (EqualRect (&anchor, &control) != FALSE, L"a timed notice is placed against its anchor");

        t.HideImmediate();
    }
};
