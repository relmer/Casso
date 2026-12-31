#include "Pch.h"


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

    TEST_METHOD (HoverTip_GoesWhenTheAppLosesTheForeground)
    {
        DxuiTooltip  t;

        s_isActive = true;
        t.SetActiveTest  (IsActiveForTest);
        t.SetDwellOpenMs (0);
        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 0);
        t.Tick (0);
        Assert::IsTrue (t.IsVisible());
        Assert::IsTrue (t.WantsTick(), L"a tick detects the change");

        s_isActive = false;
        t.Tick (1);
        Assert::IsFalse (t.IsVisible());

        t.RequestShow (MakeRect (0, 0, 50, 20), L"x", 2);
        t.Tick (2);
        Assert::IsFalse (t.IsVisible(), L"nor does one open while the app is in the background");
    }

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
    //  A tip with a lifetime dismisses itself.
    //
    TEST_METHOD (Visible_DismissesAfterMaxLifetime)
    {
        DxuiTooltip  t;
        t.SetHasLifetime (true);
        t.SetDwellOpenMs (100);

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

    //  A pointer twenty pixels tall below its hot spot, and two above it.
    static DxuiTooltip::PointerExtent  GetTallPointer() { return DxuiTooltip::PointerExtent { 2, 20 }; }

    //  No pointer to be found, and a pointer resting at (150, 400).
    static bool  FindNoPointer     (HWND, POINT &)       { return false; }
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



    //  A hover tip sits by the pointer, wherever on its control the pointer
    //  rests, as the system's own tips do; a timed notice keeps its anchor.
    TEST_METHOD (AHoverTipSitsByThePointer)
    {
        constexpr int  kGapPx  = 4;
        DxuiTooltip    t;
        RECT           control = MakeRect (100, 200, 300, 260);
        RECT           anchor  = {};



        t.SetPointerMeasurer (GetTallPointer);
        t.SetPointerLocator  (FindRestingPointer);
        t.SetDwellOpenMs (0);
        t.RequestShow (control, L"a control's tip", 0);
        t.Tick (0);

        anchor = t.GetPlacementAnchor();
        Assert::AreEqual (150L,                anchor.left,   L"at the pointer, not the control's edge");
        Assert::AreEqual (401L + 20 + kGapPx,  anchor.bottom, L"below the pointer's image");

        t.ShowTimed (control, L"a notice", 0, 1000);
        anchor = t.GetPlacementAnchor();
        Assert::IsTrue (EqualRect (&anchor, &control) != FALSE, L"a timed notice keeps its anchor");
    }
};