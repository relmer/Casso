#include "Pch.h"

#include "Ui/PrinterFocusOrder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFocusOrderTests
//
//  The keyboard focus order of the printer window's chrome, over a list of
//  stops with a flag each for whether it can take focus. In the window the
//  last stop is the zoom control.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrinterFocusOrderTests)
{
public:

    static int  Next (const std::vector<bool> & stops, int current, bool isForward, bool doesWrap)
    {
        return PrinterFocusOrder::GetNext (stops, (int) stops.size(), current, isForward, doesWrap);
    }


    TEST_METHOD (Forward_MovesToTheNextStop)
    {
        std::vector<bool>  stops = { true, true, true };

        Assert::AreEqual (1, Next (stops, 0, true, true));
        Assert::AreEqual (2, Next (stops, 1, true, true));
    }


    TEST_METHOD (Backward_MovesToThePreviousStop)
    {
        std::vector<bool>  stops = { true, true, true };

        Assert::AreEqual (1, Next (stops, 2, false, true));
        Assert::AreEqual (0, Next (stops, 1, false, true));
    }


    TEST_METHOD (Forward_WrapsFromTheLastStopToTheFirst)
    {
        std::vector<bool>  stops = { true, true, true };

        Assert::AreEqual (0, Next (stops, 2, true, true));
    }


    TEST_METHOD (Backward_WrapsFromTheFirstStopToTheLast)
    {
        std::vector<bool>  stops = { true, true, true };

        Assert::AreEqual (2, Next (stops, 0, false, true));
    }


    TEST_METHOD (WithoutWrap_AnEndStaysWhereItIs)
    {
        std::vector<bool>  stops = { true, true, true };

        Assert::AreEqual (2, Next (stops, 2, true,  false));
        Assert::AreEqual (0, Next (stops, 0, false, false));
    }


    TEST_METHOD (DisabledStops_AreSkipped)
    {
        std::vector<bool>  stops = { true, false, false, true, true };

        Assert::AreEqual (3, Next (stops, 0, true,  true));
        Assert::AreEqual (0, Next (stops, 3, false, true));
    }


    TEST_METHOD (WithoutWrap_ADisabledTailLeavesTheLastEnabledStopInPlace)
    {
        std::vector<bool>  stops = { true, true, false };

        Assert::AreEqual (1, Next (stops, 1, true, false));
    }


    TEST_METHOD (FromNone_ForwardIsTheFirstEnabledStop)
    {
        std::vector<bool>  stops = { false, true, true };

        Assert::AreEqual (1, Next (stops, PrinterFocusOrder::kNone, true, true));
    }


    TEST_METHOD (FromNone_BackwardIsTheLastEnabledStop)
    {
        std::vector<bool>  stops = { true, true, false };

        Assert::AreEqual (1, Next (stops, PrinterFocusOrder::kNone, false, true));
    }


    TEST_METHOD (AloneEnabledStop_WrapsBackToItself)
    {
        std::vector<bool>  stops = { false, true, false };

        Assert::AreEqual (1, Next (stops, 1, true,  true));
        Assert::AreEqual (1, Next (stops, 1, false, true));
    }


    TEST_METHOD (NoEnabledStop_ReturnsNone)
    {
        std::vector<bool>  stops = { false, false };

        Assert::AreEqual (PrinterFocusOrder::kNone, Next (stops, PrinterFocusOrder::kNone, true, true));
    }


    TEST_METHOD (Count_LimitsTheStopsConsidered)
    {
        std::vector<bool>  stops = { true, true, true };

        // Only the first two are in range, so the third (the zoom control in
        // the window) is outside the walk from the toolbar's last entry.
        Assert::AreEqual (1, PrinterFocusOrder::GetNext (stops, 2, 1, true, false));
        Assert::AreEqual (0, PrinterFocusOrder::GetNext (stops, 2, 1, true, true));
    }


    TEST_METHOD (MakeStops_PutsTheZoomControlThenTheCompassAfterTheEntries)
    {
        std::vector<bool>  stops = PrinterFocusOrder::MakeStops ({ true, false, true }, true);

        Assert::AreEqual ((size_t) 5, stops.size());
        Assert::IsTrue   (stops[(size_t) PrinterFocusOrder::GetZoomStop (3)]);
        Assert::IsTrue   (stops[(size_t) PrinterFocusOrder::GetCompassStop (3)]);
        Assert::IsFalse  (stops[1]);
    }


    TEST_METHOD (WithTheCompass_TabGoesFromZoomToCompassAndWraps)
    {
        std::vector<bool>  stops   = PrinterFocusOrder::MakeStops ({ true, true }, true);
        int                zoom    = PrinterFocusOrder::GetZoomStop (2);
        int                compass = PrinterFocusOrder::GetCompassStop (2);

        Assert::AreEqual (compass, Next (stops, zoom,    true,  true));
        Assert::AreEqual (0,       Next (stops, compass, true,  true));
        Assert::AreEqual (compass, Next (stops, 0,       false, true));
    }


    TEST_METHOD (WithoutTheCompass_TabSkipsIt)
    {
        std::vector<bool>  stops = PrinterFocusOrder::MakeStops ({ true, true }, false);
        int                zoom  = PrinterFocusOrder::GetZoomStop (2);

        Assert::AreEqual (0,    Next (stops, zoom, true,  true));
        Assert::AreEqual (zoom, Next (stops, 0,    false, true));
    }
};
