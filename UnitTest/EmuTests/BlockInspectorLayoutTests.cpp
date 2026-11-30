#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorLayout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayoutTests
//
//  Where block mode's parts go, at 96 and 144 DPI and in a window too small
//  for them: every part inside the bounds, none of negative size, and none
//  over another.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockInspectorLayoutTests)
{
public:

    static constexpr UINT  kDpi96  = 96;
    static constexpr UINT  kDpi144 = 144;

    static BlockInspectorLayout::Inputs MakeInputs (const RECT & bounds, bool isFull)
    {
        BlockInspectorLayout::Inputs  in;



        in.bounds      = bounds;
        in.toolbarPx   = 40;
        in.headerPx    = 80;
        in.isComparing = isFull;
        in.isCard      = isFull;
        in.stripPx     = isFull ? 40 : 0;
        in.noticePx    = isFull ? 30 : 0;

        return in;
    }


    //  The parts that are drawn, each a leaf of the plan.
    static vector<std::pair<LPCWSTR, RECT>> GetParts (const BlockInspectorLayout::Frames & f)
    {
        return { { L"toolbar", f.toolbar }, { L"image tabs", f.imageTabs }, { L"partition bar", f.partitionBar }, { L"map", f.map }, { L"column splitter", f.columnSplitter },
                 { L"notice", f.notice }, { L"tabs", f.tabs }, { L"search", f.search }, { L"tab content", f.tabContent },
                 { L"tabs splitter", f.tabsSplitter }, { L"strip", f.strip }, { L"header", f.header }, { L"hex", f.hex },
                 { L"hex splitter", f.hexSplitter }, { L"fields", f.fields } };
    }


    static void AssertSound (const RECT & bounds, const BlockInspectorLayout::Frames & frames)
    {
        vector<std::pair<LPCWSTR, RECT>>  parts = GetParts (frames);
        RECT                              both  = {};



        for (size_t i = 0; i < parts.size(); i++)
        {
            const RECT  & r = parts[i].second;

            Assert::IsTrue (r.right >= r.left && r.bottom >= r.top, parts[i].first);
            Assert::IsTrue (r.left >= bounds.left && r.right <= bounds.right && r.top >= bounds.top && r.bottom <= bounds.bottom, parts[i].first);

            for (size_t j = i + 1; j < parts.size(); j++)
            {
                Assert::IsFalse (IntersectRect (&both, &r, &parts[j].second) != FALSE, (std::wstring (parts[i].first) + L" and " + parts[j].first).c_str());
            }
        }
    }


    static void AssertAllShown (const BlockInspectorLayout::Frames & f)
    {
        for (const auto & [name, r] : GetParts (f))
        {
            Assert::IsTrue (r.right > r.left && r.bottom > r.top, name);
        }
    }


    TEST_METHOD (Plan_At96Dpi_PlacesEveryPartApart)
    {
        DxuiDpiScaler                 scaler;
        RECT                          bounds = { 0, 0, 1400, 900 };
        BlockInspectorLayout::Frames  f;



        scaler.SetDpi (kDpi96);
        f = BlockInspectorLayout::Plan (MakeInputs (bounds, true), scaler);

        AssertSound    (bounds, f);
        AssertAllShown (f);

        Assert::IsTrue (f.map.right <= f.columnSplitter.left && f.columnSplitter.right <= f.tabs.left, L"the map is the left column");
        Assert::IsTrue (f.tabs.bottom <= f.tabContent.top && f.tabContent.bottom <= f.header.top, L"the tabs are over the block");
        Assert::IsTrue (f.search.left >= f.tabs.right && f.search.top == f.tabs.top, L"the search box is in the tab row");
        Assert::IsTrue (f.hex.right <= f.fields.left && f.hex.top == f.fields.top, L"the hex view is beside the fields");
        Assert::IsTrue (f.toolbar.left <= f.map.left && f.toolbar.right >= f.fields.right && f.toolbar.bottom <= f.imageTabs.top, L"the toolbar is across both columns, over them");
    }


    TEST_METHOD (Plan_At144Dpi_ScalesTheRowsAndPlacesEveryPartApart)
    {
        DxuiDpiScaler                 at96;
        DxuiDpiScaler                 at144;
        RECT                          bounds = { 0, 0, 2100, 1350 };
        BlockInspectorLayout::Frames  f96;
        BlockInspectorLayout::Frames  f144;



        at96.SetDpi  (kDpi96);
        at144.SetDpi (kDpi144);

        f96  = BlockInspectorLayout::Plan (MakeInputs (bounds, true), at96);
        f144 = BlockInspectorLayout::Plan (MakeInputs (bounds, true), at144);

        AssertSound    (bounds, f144);
        AssertAllShown (f144);

        Assert::IsTrue (f144.tabs.bottom - f144.tabs.top > f96.tabs.bottom - f96.tabs.top, L"the tab row is taller at 144 DPI");
        Assert::IsTrue (f144.imageTabs.bottom - f144.imageTabs.top > f96.imageTabs.bottom - f96.imageTabs.top);
    }


    TEST_METHOD (Plan_WithNoImageTabsOrPartitionBar_GivesTheMapTheColumn)
    {
        DxuiDpiScaler                 scaler;
        RECT                          bounds = { 0, 0, 1400, 900 };
        BlockInspectorLayout::Frames  f;



        f = BlockInspectorLayout::Plan (MakeInputs (bounds, false), scaler);

        AssertSound (bounds, f);

        Assert::AreEqual (f.mapColumn.top, f.map.top);
        Assert::IsTrue   (IsRectEmpty (&f.imageTabs) && IsRectEmpty (&f.partitionBar) && IsRectEmpty (&f.strip) && IsRectEmpty (&f.notice));
    }


    TEST_METHOD (Plan_HexMax_LimitsTheHexViewAndWidensTheFields)
    {
        DxuiDpiScaler                 scaler;
        RECT                          bounds = { 0, 0, 1400, 900 };
        BlockInspectorLayout::Inputs  in     = MakeInputs (bounds, false);
        BlockInspectorLayout::Frames  f;



        in.hexMaxPx = 200;
        f           = BlockInspectorLayout::Plan (in, scaler);

        Assert::AreEqual (200, (int) (f.hex.right - f.hex.left));
        Assert::AreEqual (f.hexSplitter.right, f.fields.left);
    }


    TEST_METHOD (Plan_InANarrowWindow_KeepsEveryPartInside)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (kDpi144);

        for (const RECT & bounds : { RECT { 0, 0, 120, 90 }, RECT { 10, 20, 40, 400 }, RECT { 0, 0, 600, 60 }, RECT { 5, 5, 5, 5 } })
        {
            AssertSound (bounds, BlockInspectorLayout::Plan (MakeInputs (bounds, true), scaler));
            AssertSound (bounds, BlockInspectorLayout::Plan (MakeInputs (bounds, false), scaler));
        }
    }


    TEST_METHOD (Plan_AShortWindow_KeepsTheHeaderLine)
    {
        DxuiDpiScaler                 scaler;
        RECT                          bounds = { 0, 0, 1000, 260 };
        BlockInspectorLayout::Inputs  in     = MakeInputs (bounds, false);
        BlockInspectorLayout::Frames  f;



        in.tabsShare = 1.0f;
        f            = BlockInspectorLayout::Plan (in, scaler);

        Assert::AreEqual (in.headerPx, (int) (f.header.bottom - f.header.top), L"the tab content is made shorter first");
    }
};
