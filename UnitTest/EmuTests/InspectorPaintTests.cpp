#include "Pch.h"

#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "FileMapTestImages.h"
#include "Ui/DiskInspector/PlatterView.h"
#include "Ui/DiskInspector/TrackStripView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPaintTests
//
//  The painter calls a frame of the disk inspector takes. A frame's time
//  grows with its calls, so the calls have a limit at each zoom.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorPaintTests)
{
public:

    //  At fit, at the maximum zoom, and panned across the zoomed disk and the
    //  track, the platter's overlays and the strip together take a limited
    //  number of calls.
    TEST_METHOD (ThePlatterAndStrip_TakeLimitedCallsAtEveryZoom)
    {
        static constexpr size_t  kMinCalls = 500;
        static constexpr size_t  kMaxCalls = 1500;

        DiskAnalysis          analysis;
        InspectorViewModel    model;
        InspectorViewContext  context;
        DxuiTheme             theme    = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        MockDxuiPainter       fit;
        MockDxuiPainter       zoomed;
        MockDxuiPainter       panned;



        FileMapTestImages::Analyze (FileMapTestImages::MakeDos33(), false, analysis);

        model.SetDisk (1);
        model.SetAnalysis (&analysis);
        model.SelectSector (17 * 4, 3);

        context.analysis = &analysis;
        context.model    = &model;
        context.hasDisk  = true;

        PlatterView     platter (context);
        TrackStripView  strip   (context);

        platter.Layout ({ 0, 0, 1000, 1000 }, scaler);
        strip.Layout   ({ 0, 1000, 1900, 1100 }, scaler);
        platter.SetAlignmentShown (true);

        platter.Paint (fit, text, theme);
        strip.Paint   (fit, text, theme);

        platter.ZoomAboutCenter (InspectorViewModel::kMaxZoom);
        strip.ZoomAboutCenter   (InspectorViewModel::kMaxZoom);
        platter.Paint (zoomed, text, theme);
        strip.Paint   (zoomed, text, theme);

        model.PanBy ({ 0.5, 0.2 });
        strip.PanBy (2.5);
        platter.Paint (panned, text, theme);
        strip.Paint   (panned, text, theme);

        Logger::WriteMessage (std::format ("{} calls at fit, {} zoomed, {} panned\n", fit.Calls().size(), zoomed.Calls().size(), panned.Calls().size()).c_str());

        Assert::IsTrue (fit.Calls().size()    > kMinCalls, L"the views drew their overlays");
        Assert::IsTrue (fit.Calls().size()    < kMaxCalls, L"at fit");
        Assert::IsTrue (zoomed.Calls().size() < kMaxCalls, L"at the maximum zoom");
        Assert::IsTrue (panned.Calls().size() < kMaxCalls, L"panned at the maximum zoom");
    }
};
