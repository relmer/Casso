#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockIssuesView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesViewTests
//
//  The Issues tab's findings from a volume's map, and a finding selected
//  in the panel.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockIssuesViewTests)
{
public:

    static constexpr size_t    kBlockBytes = 512;
    static constexpr size_t    kBlocks     = 1600;
    static constexpr uint32_t  kLoose      = 1000;
    static constexpr int64_t   kTime       = 1'700'000'000;

    //  A ProDOS volume; damaged, block kLoose is marked in use with no file.
    static void OpenModel (FakeDiskFileIo & io, BlockInspectorModel & model, bool isDamaged)
    {
        vector<Byte>                     bytes (kBlocks * kBlockBytes, 0);
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        AssertSucceeded (ProDosSkeleton::Write (bytes, "ISSUES"));

        if (isDamaged)
        {
            bytes[ProDosSkeleton::GetBitmapByteOffset (bytes, kLoose)] &= (Byte) ~(0x80 >> (kLoose & 7));
        }

        io.files["vol.po"]  = bytes;
        io.stamps["vol.po"] = { bytes.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "vol.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));
    }


    TEST_METHOD (BuildIssues_ASoundVolumeHasNone)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;



        OpenModel (io, model, false);

        Assert::AreEqual ((size_t) 0, BlockIssuesView::BuildIssues (model).size());
    }


    TEST_METHOD (BuildIssues_ABlockInUseWithNoFileIsAFinding)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        vector<BlockIssue>   issues;



        OpenModel (io, model, true);
        issues = BlockIssuesView::BuildIssues (model);

        Assert::AreEqual ((size_t) 1, issues.size());
        Assert::AreEqual (0, issues[0].volume);
        Assert::IsTrue   (issues[0].blocks == vector<uint32_t> { kLoose });
        Assert::IsFalse  (issues[0].text.empty());
    }


    TEST_METHOD (Panel_SelectingAFindingHighlightsItsBlocksAndMakesTheFirstCurrent)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;



        OpenModel (io, model, true);

        panel.Init    (&model, nullptr, &theme, nullptr, &text);
        panel.Layout  (RECT { 0, 0, 1400, 800 }, scaler);
        panel.ShowTab (BlockInspectorPanel::Tab::Issues);

        Assert::IsTrue   (panel.GetIssues().IsVisible());
        Assert::AreEqual ((size_t) 1, panel.GetIssues().GetRows().size());

        panel.GetSelector().SelectBlocks (panel.GetIssues().GetIssues()[0].blocks);

        Assert::AreEqual (kLoose, model.GetBlock());
        Assert::IsTrue   (model.IsHighlighted (kLoose));
        Assert::IsFalse  (model.IsHighlighted (2), L"only the finding's blocks");
    }


    TEST_METHOD (Panel_ScrollingToAnotherBlockKeepsTheHighlightedBlocks)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;



        OpenModel (io, model, true);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);

        panel.GetSelector().SelectBlocks ({ 4, 5, 6, 7 });
        panel.GetSelector().FollowBlock  (6);

        Assert::AreEqual ((uint32_t) 6, model.GetBlock(), L"the block scrolled to is current");

        for (uint32_t block : { 4u, 5u, 6u, 7u })
        {
            Assert::IsTrue (model.IsHighlighted (block), L"the selected blocks stay highlighted");
        }

        panel.GetSelector().FollowBlock (4);

        Assert::IsTrue (model.IsHighlighted (7), L"scrolling back changes nothing");
    }
};
