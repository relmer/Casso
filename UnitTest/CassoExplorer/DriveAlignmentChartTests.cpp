#include "Pch.h"

#include "../CassoLink/Diagnostics/AlignmentFixtures.h"
#include "CassoExplorer/Window/DriveAlignmentChart.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChartTests
//
//  The alignment chart's axis labels, the errors it plots, and its tooltips.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveAlignmentChartTests)
{
public:
    static constexpr int  kTrack16Row = 3;


    TEST_METHOD (AxisLabels_HaveASign_ExceptAtTheCenter)
    {
        Assert::AreEqual (std::wstring (L"-2"), DriveAlignmentChart::GetAxisLabel (-2));
        Assert::AreEqual (std::wstring (L"0"),  DriveAlignmentChart::GetAxisLabel (0));
        Assert::AreEqual (std::wstring (L"+1"), DriveAlignmentChart::GetAxisLabel (1));
    }


    TEST_METHOD (Tooltip_HasTheErrorOfEachDirection_InQuarterTracks)
    {
        DriveAlignmentChart  chart;



        chart.SetRun (AlignmentFixtures::MakeRun (1.0, 0.0));

        Assert::AreEqual (std::wstring (L"Track 16\nAfter moving inward: about +1.0 quarter tracks\nAfter moving outward: centered"), chart.GetTipText (0, kTrack16Row));
    }


    TEST_METHOD (TrackWithoutReads_HasNoError_AndATooltipThatItWasNotRead)
    {
        DriveAlignmentChart  chart;
        double               quarters = 1.0;



        chart.SetRun (AlignmentFixtures::MakeUnusableRun());

        Assert::IsFalse (chart.TryGetError (kTrack16Row, true, quarters), L"no error");
        Assert::AreEqual (0.0, quarters);
        Assert::AreEqual (std::wstring (L"Track 16\nAfter moving inward: not read\nAfter moving outward: not read"), chart.GetTipText (0, kTrack16Row));
    }


    TEST_METHOD (LitBand_IsTheOneTheAverageErrorIsIn)
    {
        struct Case { double quarters; int band; };

        constexpr Case       kCases[] = { { -1.5, 0 }, { -0.7, 1 }, { 0.0, 2 }, { 0.7, 3 }, { 1.5, 4 } };
        DriveAlignmentChart  chart;

        for (const Case & each : kCases)
        {
            chart.SetRun (AlignmentFixtures::MakeRun (each.quarters, each.quarters));

            Assert::AreEqual (each.band, chart.GetLitBand(), std::format (L"{}", each.quarters).c_str());
        }

        chart.SetRun (AlignmentFixtures::MakeUnusableRun());

        Assert::AreEqual (DriveAlignmentChart::kNoBand, chart.GetLitBand());
    }





    TEST_METHOD (EachTestTrack_HasATooltipInsideTheChart)
    {
        DriveAlignmentChart  chart;
        DxuiDpiScaler        scaler;
        RECT                 bounds = { 10, 20, 610, 20 + (LONG) std::ceil (DriveAlignmentChart::GetHeightDip()) };
        RECT                 cell   = {};



        chart.Layout (bounds, scaler);

        for (int row = 0; row < chart.GetTipRows(); row++)
        {
            cell = chart.GetTipRect (0, row);

            Assert::IsTrue (cell.left >= bounds.left && cell.right <= bounds.right, L"across");
            Assert::IsTrue (cell.top >= bounds.top && cell.bottom <= bounds.bottom && cell.bottom > cell.top, L"down");
        }
    }
};
