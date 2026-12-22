#include "Pch.h"

#include "Ui/PrinterFanfoldLayout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayoutTests
//
//  The fanfold paper's furniture by absolute row (page boundaries, sprocket
//  holes, tear-off perforations), the flat paper's place in a view, and the
//  canvas laid over a backdrop.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrinterFanfoldLayoutTests)
{
public:

    static constexpr float  kTolerance = 1e-3f;


    TEST_METHOD (PageBoundary_FallsEveryElevenInches)
    {
        Assert::IsTrue  (PrinterFanfoldLayout::IsPageBoundaryRow (0));
        Assert::IsTrue  (PrinterFanfoldLayout::IsPageBoundaryRow (PrinterGrid::kPageRows));
        Assert::IsTrue  (PrinterFanfoldLayout::IsPageBoundaryRow (-PrinterGrid::kPageRows));
        Assert::IsFalse (PrinterFanfoldLayout::IsPageBoundaryRow (1));
        Assert::IsFalse (PrinterFanfoldLayout::IsPageBoundaryRow (PrinterGrid::kPageRows - 1));
    }


    TEST_METHOD (HoleCenters_AreHalfAPitchOffThePageBoundary)
    {
        int  half = PrinterFanfoldLayout::kHolePitchPx / 2;



        Assert::IsTrue  (PrinterFanfoldLayout::IsHoleCenterRow (half));
        Assert::IsTrue  (PrinterFanfoldLayout::IsHoleCenterRow (half + PrinterFanfoldLayout::kHolePitchPx));
        Assert::IsTrue  (PrinterFanfoldLayout::IsHoleCenterRow (half - PrinterFanfoldLayout::kHolePitchPx));
        Assert::IsFalse (PrinterFanfoldLayout::IsHoleCenterRow (0));
        Assert::IsFalse (PrinterFanfoldLayout::IsHoleCenterRow (PrinterGrid::kPageRows));
    }


    TEST_METHOD (HoleCenters_AreInTheMiddleOfEachStrip)
    {
        int  w = PrinterFanfoldLayout::kStockWidthPx;



        Assert::AreEqual (PrinterFanfoldLayout::kStripWidthPx / 2,     PrinterFanfoldLayout::GetHoleCenterX (w, false));
        Assert::AreEqual (w - PrinterFanfoldLayout::kStripWidthPx / 2, PrinterFanfoldLayout::GetHoleCenterX (w, true));
    }


    TEST_METHOD (PerfDash_IsCutForHalfOfEachPeriodAboveTheStrip)
    {
        int  cut = 0;
        int  pos = 0;



        for (pos = -PrinterFanfoldLayout::kPerfPeriodPx; pos < PrinterFanfoldLayout::kPerfPeriodPx; pos++)
        {
            cut += PrinterFanfoldLayout::IsPerfDash (pos) ? 1 : 0;
        }

        Assert::AreEqual (2 * PrinterFanfoldLayout::kPerfDashPx, cut);
        Assert::IsTrue   (PrinterFanfoldLayout::IsPerfDash (0));
        Assert::IsFalse  (PrinterFanfoldLayout::IsPerfDash (PrinterFanfoldLayout::kPerfDashPx));
    }


    TEST_METHOD (PlaceFlat_AtFit_FillsTheWidthInsideTheMarginAndSitsOnTheBottom)
    {
        RECT  view  = { 100, 50, 520, 450 };
        auto  place = PrinterFanfoldLayout::PlaceFlat (view, 10.0f, 1000, 2000, 1.0f, 0.0f);



        Assert::AreEqual (110.0f, place.x,     kTolerance);
        Assert::AreEqual (400.0f, place.w,     kTolerance);
        Assert::AreEqual (0.4f,   place.scale, kTolerance);
        Assert::AreEqual (800.0f, place.h,     kTolerance);
        Assert::AreEqual (450.0f, place.y + place.h, kTolerance);
    }


    TEST_METHOD (PlaceFlat_Zoom_GrowsAboutTheCenter)
    {
        RECT  view  = { 0, 0, 400, 400 };
        auto  place = PrinterFanfoldLayout::PlaceFlat (view, 0.0f, 1000, 1000, 2.0f, 0.0f);



        Assert::AreEqual (800.0f,  place.w,               kTolerance);
        Assert::AreEqual (200.0f,  place.x + place.w / 2, kTolerance);
        Assert::AreEqual (400.0f,  place.y + place.h,     kTolerance);
    }


    TEST_METHOD (PlaceFlat_PanX_BringsThatPointOfThePaperToTheCenter)
    {
        RECT   view          = { 0, 0, 400, 400 };
        auto   place         = PrinterFanfoldLayout::PlaceFlat (view, 0.0f, 1000, 1000, 2.0f, 250.0f);
        float  centerCanvasX = (200.0f - place.x) / place.scale;



        Assert::AreEqual (750.0f, centerCanvasX, kTolerance);
    }


    TEST_METHOD (PlaceFlat_EmptyView_PlacesNothing)
    {
        RECT  view  = { 0, 0, 10, 400 };
        auto  place = PrinterFanfoldLayout::PlaceFlat (view, 12.0f, 1000, 1000, 1.0f, 0.0f);



        Assert::AreEqual (0.0f, place.w);
        Assert::AreEqual (0.0f, place.scale);
    }


    TEST_METHOD (FlattenOnto_ShowsTheBackdropThroughTheHoles)
    {
        std::vector<uint32_t>  canvas = { 0x00000000u, 0xFFFFFFFFu, 0x80400000u };
        std::vector<uint32_t>  out;



        PrinterFanfoldLayout::FlattenOnto (canvas, 0xFF102030u, out);

        Assert::AreEqual ((size_t) 3, out.size());
        Assert::AreEqual (0xFF102030u, out[0]);
        Assert::AreEqual (0xFFFFFFFFu, out[1]);
        Assert::AreEqual (0xFF000000u | ((0x40u + 0x10u * 127u / 255u) << 16) | ((0x20u * 127u / 255u) << 8) | (0x30u * 127u / 255u),
                          out[2]);
    }
};
