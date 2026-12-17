#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Ui/DiskInspector/Views/NibblesView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesViewTests
//
//  A track analyzed again can be at the address of the one before it. The
//  view lays its rows out again for the new track's nibbles, so it never
//  reads past them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NibblesViewTests)
{
public:

    TEST_METHOD (AShorterTrackAtTheSameAddress_IsLaidOutAgain)
    {
        static constexpr size_t  kShortNibbles = 40;
        static constexpr int     kSide         = 1000;

        vector<Byte>          sectors (NibbleFormat::kImageByteSize, 0);
        DiskImage             image;
        DiskAnalysis          analysis;
        InspectorViewModel    model;
        InspectorViewContext  context;
        DxuiTheme             theme    = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        MockDxuiPainter       before;
        MockDxuiPainter       after;
        MockDxuiTextRenderer  text;
        TrackAnalysis       * track    = nullptr;
        std::wstring          tip;
        RECT                  anchor   = {};
        bool                  hasTip   = false;



        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, image));
        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (image, 1, "test", 0, false), DecodeSettings::MakeStandard(), analysis);

        model.SetDisk (1);
        model.SetAnalysis (&analysis);
        context.analysis = &analysis;
        context.model    = &model;
        context.hasDisk  = true;

        NibblesView  view (context);

        view.Layout ({ 0, 0, kSide, kSide }, scaler);
        view.Paint (before, text, theme);

        //  The analysis is changed where it is, as a new one allocated at the
        //  freed one's address would be.
        track = const_cast<TrackAnalysis *> (model.GetTrack());
        Assert::IsNotNull (track);
        Assert::IsTrue (track->framed.nibbles.size() > kShortNibbles);

        track->framed.nibbles.resize (kShortNibbles);
        track->nibbleKinds.resize (kShortNibbles);

        view.Paint (after, text, theme);

        for (int y = 0; y < kSide; y += NibblesView::kRowDip)
        {
            for (int x = 0; x < kSide; x += NibblesView::kCellDip)
            {
                hasTip = view.GetTooltip ({ x, y }, tip, anchor);
                IGNORE_RETURN_VALUE (hasTip, false);
            }
        }
    }


    //  A WOZ track starts anywhere on the disk, so a field can begin near
    //  its last nibble and continue at its first.
    TEST_METHOD (AFieldThatWrapsPastTheTracksEnd_IsDrawn)
    {
        static constexpr int  kBeforeEnd = 5;
        static constexpr int  kSide      = 1000;

        vector<Byte>          sectors (NibbleFormat::kImageByteSize, 0);
        DiskImage             image;
        DiskAnalysis          analysis;
        InspectorViewModel    model;
        InspectorViewContext  context;
        DxuiTheme             theme    = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        TrackAnalysis       * track    = nullptr;
        std::wstring          tip;
        RECT                  anchor   = {};
        bool                  hasTip   = false;
        int                   total    = 0;



        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, image));
        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (image, 1, "test", 0, false), DecodeSettings::MakeStandard(), analysis);

        model.SetDisk (1);
        model.SetAnalysis (&analysis);
        context.analysis = &analysis;
        context.model    = &model;
        context.hasDisk  = true;

        track = const_cast<TrackAnalysis *> (model.GetTrack());
        Assert::IsNotNull (track);
        Assert::IsFalse (track->fields.empty());

        total = static_cast<int> (track->framed.nibbles.size());

        track->fields.back().firstNibble = total - kBeforeEnd;
        Assert::IsTrue (track->fields.back().nibbleCount > kBeforeEnd);

        NibblesView  view (context);

        view.Layout ({ 0, 0, kSide, kSide }, scaler);
        view.ScrollTo (total - 1);
        view.Paint (painter, text, theme);

        for (int y = 0; y < kSide; y += NibblesView::kRowDip)
        {
            for (int x = 0; x < kSide; x += NibblesView::kCellDip)
            {
                hasTip = view.GetTooltip ({ x, y }, tip, anchor);
                IGNORE_RETURN_VALUE (hasTip, false);
            }
        }
    }
};
