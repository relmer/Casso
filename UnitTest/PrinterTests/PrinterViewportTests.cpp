#include "Pch.h"

#include "Devices/Printer/PrinterViewport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

// Live-preview follow adapter (FR-033): tracks the print head and decides when
// the view rides the live row versus stays where the user parked it, and
// reports the scroll bounds DxuiPanZoom clamps panY to. The eased scroll
// position itself lives in DxuiPanZoom (see DxuiPanZoomTests); this class is
// pure follow/snap policy. Clock-injected so every transition is deterministic.
namespace PrinterViewportTests
{
    // Small viewport (100 rows), short snap (2000 ms), small top clearance (25
    // rows) keep the arithmetic readable; the production defaults only
    // change the constants.
    static PrinterViewport::Config GetCfg (int rows = 100, int64_t snapMs = 2000)
    {
        PrinterViewport::Config   c;
        c.viewportRows     = rows;
        c.snapDelayMs      = snapMs;
        c.topClearanceRows = 25;
        return c;
    }


    TEST_CLASS (PrinterViewportTests)
    {
    public:

        TEST_METHOD (FollowsLiveRowByDefault)
        {
            PrinterViewport   v (GetCfg());

            Assert::IsTrue (v.IsFollowingLive());

            v.Advance (500);

            Assert::AreEqual (500, v.GetLiveRow());
            Assert::IsTrue   (v.IsFollowingLive());
        }


        TEST_METHOD (AdvanceIsMonotonic)
        {
            PrinterViewport   v (GetCfg());

            v.Advance (500);
            v.Advance (200);   // stale lesser value must not regress the live row

            Assert::AreEqual (500, v.GetLiveRow());
        }


        TEST_METHOD (NotifyUserScrollLeavesFollowMode)
        {
            PrinterViewport   v (GetCfg());

            v.Advance (500);
            v.NotifyUserScroll (0);

            Assert::IsFalse (v.IsFollowingLive());
        }


        TEST_METHOD (BottomLocksToLiveRowTopExtendsToClearCurl)
        {
            PrinterViewport   v (GetCfg());   // 100-row viewport, 25 top clearance

            v.Advance (500);

            // Furthest back = a full viewport against the top of the strip plus
            // topClearanceRows so row 0 clears the curl (bottom 99 - 25 = 74).
            // Furthest forward = the live row itself: the bottom is LOCKED to
            // the last printed row, no blank feed scrolls in past it.
            Assert::AreEqual (74,  v.GetMinBottomRow());
            Assert::AreEqual (500, v.GetMaxBottomRow());
        }


        TEST_METHOD (ShortStripPinsBottomToLiveRow)
        {
            PrinterViewport   v (GetCfg());

            v.Advance (30);   // strip shorter than the viewport: nowhere to scroll back

            Assert::AreEqual (30, v.GetMinBottomRow());   // == live row
            Assert::AreEqual (30, v.GetMaxBottomRow());   // == live row (bottom locked)
        }


        TEST_METHOD (SnapsBackToLiveOnceIdleAndPrintingContinued)
        {
            PrinterViewport   v (GetCfg (100, 2000));

            v.Advance (500);
            v.NotifyUserScroll (1000);
            v.Advance (600);   // the print keeps going

            v.Tick (2999);   // 1999 ms idle: not yet
            Assert::IsFalse (v.IsFollowingLive());

            v.Tick (3000);   // 2000 ms idle: snap
            Assert::IsTrue  (v.IsFollowingLive());
        }


        TEST_METHOD (FinishedPrintStaysWhereTheUserScrolledIt)
        {
            // No new rows since the scroll: there is no "currently printing
            // row" to return to, so idling must NOT yank the view away.
            PrinterViewport   v (GetCfg (100, 2000));

            v.Advance (500);
            v.NotifyUserScroll (1000);

            v.Tick (1000000);
            Assert::IsFalse (v.IsFollowingLive());
        }


        TEST_METHOD (ContinuedScrollingDefersTheSnap)
        {
            PrinterViewport   v (GetCfg (100, 2000));

            v.Advance (500);
            v.NotifyUserScroll (1000);
            v.NotifyUserScroll (2500);   // keeps interacting
            v.Advance (900);             // print continues past the last scroll

            v.Tick (3500);               // only 1000 ms since the last scroll
            Assert::IsFalse (v.IsFollowingLive());

            v.Tick (4500);
            Assert::IsTrue  (v.IsFollowingLive());
        }


        TEST_METHOD (ResetReturnsToFollowingAtTop)
        {
            PrinterViewport   v (GetCfg());

            v.Advance (500);
            v.NotifyUserScroll (0);
            v.Reset   ();

            Assert::IsTrue   (v.IsFollowingLive());
            Assert::AreEqual (0, v.GetLiveRow());
            Assert::AreEqual (0, v.GetMinBottomRow());
        }


        TEST_METHOD (ResumeFollowingReturnsToTheLiveRowAndKeepsIt)
        {
            PrinterViewport   v (GetCfg());

            v.Advance (500);
            v.NotifyUserScroll (0);
            v.ResumeFollowing();

            Assert::IsTrue   (v.IsFollowingLive());
            Assert::AreEqual (500, v.GetLiveRow());
            Assert::AreEqual (500, v.GetMaxBottomRow());
            Assert::AreEqual (100 - 1 - 25, v.GetMinBottomRow());
        }
    };
}
