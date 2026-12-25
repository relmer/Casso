#include "Pch.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayoutDockBackTests
//
//  A pane that was alone in its group, auto-hidden and then docked again,
//  returns to its own place beside the panes it was split from, at the size
//  it had, rather than tabbed into a neighbor's group.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiPaneLayoutDockBackTests
{
    static const RECT  s_kArea = { 0, 0, 1000, 600 };



    //  code | regs, with console below code.
    static DxuiPaneLayout MakeSample()
    {
        DxuiPaneLayout  layout = DxuiPaneLayout::MakeSingle (L"code");



        layout.Add        (L"regs",    L"");
        layout.Add        (L"console", L"");
        layout.DockToSide (L"console", L"code", DxuiDockSide::Bottom);
        return layout;
    }



    static RECT GetRectOf (const DxuiPaneLayout & layout, const std::wstring & pane)
    {
        RECT  found = {};



        for (const DxuiPaneLayout::GroupRect & group : layout.Arrange (s_kArea, nullptr, nullptr))
        {
            found = (group.active == pane) ? group.rect : found;
        }

        return found;
    }



    TEST_CLASS (DxuiPaneLayoutDockBackTests)
    {
    public:

        TEST_METHOD (LonePaneDocksBackToItsOwnPlace)
        {
            DxuiPaneLayout  layout = MakeSample();
            RECT            before = GetRectOf (layout, L"console");
            RECT            after  = {};



            Assert::IsTrue   (layout.AutoHide (L"console", DxuiDockSide::Bottom));
            Assert::IsTrue   (layout.DockBack (L"console"));

            after = GetRectOf (layout, L"console");

            Assert::AreEqual ((size_t) 1, layout.GetGroup (L"console").size(), L"alone again, not tabbed with code");
            Assert::AreEqual (before.left,   after.left);
            Assert::AreEqual (before.top,    after.top);
            Assert::AreEqual (before.right,  after.right);
            Assert::AreEqual (before.bottom, after.bottom);
        }


        TEST_METHOD (FirstSideAndRatioAreKept)
        {
            constexpr float  kRatio = 0.3f;
            DxuiPaneLayout   layout = MakeSample();
            RECT             before = {};
            RECT             after  = {};



            layout.DockToSide (L"regs", L"code", DxuiDockSide::Left);

            for (const DxuiPaneLayout::SplitRect & split : layout.ArrangeSplits (s_kArea, nullptr, nullptr))
            {
                Assert::IsTrue (layout.SetRatio (split.path, kRatio));
            }

            before = GetRectOf (layout, L"regs");

            Assert::IsTrue   (layout.AutoHide (L"regs", DxuiDockSide::Left));
            Assert::IsTrue   (layout.DockBack (L"regs"));

            after = GetRectOf (layout, L"regs");

            Assert::AreEqual ((size_t) 1, layout.GetGroup (L"regs").size());
            Assert::AreEqual (before.left,   after.left);
            Assert::AreEqual (before.top,    after.top);
            Assert::AreEqual (before.right,  after.right);
            Assert::AreEqual (before.bottom, after.bottom);
        }


        TEST_METHOD (TabbedPaneStillDocksBackIntoItsGroup)
        {
            DxuiPaneLayout  layout = MakeSample();



            layout.TabWith (L"regs", L"console");

            Assert::IsTrue   (layout.AutoHide (L"regs", DxuiDockSide::Right));
            Assert::IsTrue   (layout.DockBack (L"regs"));
            Assert::AreEqual ((size_t) 2, layout.GetGroup (L"console").size());
        }


        //  The first tab of three, auto-hidden and docked again, is the first
        //  tab again, and the active one.
        TEST_METHOD (TabbedPaneDocksBackToItsPlaceAmongTheTabs)
        {
            DxuiPaneLayout  layout = MakeSample();



            layout.TabWith   (L"code", L"console");
            layout.TabWith   (L"regs", L"console");
            layout.TabWithAt (L"code", L"console", 0);
            Assert::IsTrue   (layout.GetGroup (L"console") == std::vector<std::wstring> { L"code", L"console", L"regs" });

            Assert::IsTrue   (layout.AutoHide (L"code", DxuiDockSide::Left));
            Assert::IsTrue   (layout.DockBack (L"code"));

            Assert::IsTrue   (layout.GetGroup (L"console") == std::vector<std::wstring> { L"code", L"console", L"regs" }, L"first again, not last");
            Assert::AreEqual (0, layout.GetRoot()->active, L"and active");
        }


        //  When the group has fewer tabs than the saved index, the pane is
        //  inserted at the end.
        TEST_METHOD (APlacePastTheGroupsEndIsTheEnd)
        {
            DxuiPaneLayout  layout = MakeSample();



            layout.TabWith  (L"code", L"console");
            layout.TabWith  (L"regs", L"console");
            Assert::IsTrue  (layout.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"code", L"regs" });

            Assert::IsTrue  (layout.AutoHide (L"regs", DxuiDockSide::Right));
            Assert::IsTrue  (layout.Close    (L"code"));
            Assert::IsTrue  (layout.DockBack (L"regs"));

            Assert::IsTrue  (layout.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"regs" });
        }


        //  The index is saved with the layout and read back. A layout saved
        //  without it loads, and DockBack inserts the pane at the end.
        TEST_METHOD (ThePlaceSurvivesTheTextAndOlderTextStillLoads)
        {
            DxuiPaneLayout  layout   = MakeSample();
            DxuiPaneLayout  restored;
            DxuiPaneLayout  older;
            std::wstring    text;
            std::wstring    oldText;
            size_t          at       = 0;



            layout.TabWith   (L"code", L"console");
            layout.TabWith   (L"regs", L"console");
            layout.TabWithAt (L"code", L"console", 0);
            Assert::IsTrue   (layout.AutoHide (L"code", DxuiDockSide::Left));

            text = layout.ToText();
            at   = text.find (L" index 0");
            Assert::IsTrue   (at != std::wstring::npos, L"the hide line has the tab's index");

            Assert::IsTrue   (DxuiPaneLayout::TryParse (text, restored));
            Assert::AreEqual (0, restored.GetAutoHidden().front().homeIndex);
            Assert::IsTrue   (restored.DockBack (L"code"));
            Assert::IsTrue   (restored.GetGroup (L"console") == std::vector<std::wstring> { L"code", L"console", L"regs" });

            oldText = text;
            oldText.erase (at, wcslen (L" index 0"));

            Assert::IsTrue   (DxuiPaneLayout::TryParse (oldText, older), L"a layout saved without the index");
            Assert::AreEqual (-1, older.GetAutoHidden().front().homeIndex);
            Assert::IsTrue   (older.DockBack (L"code"));
            Assert::IsTrue   (older.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"regs", L"code" });
        }


        TEST_METHOD (ANegativePlaceIsRefused)
        {
            DxuiPaneLayout  layout = MakeSample();
            DxuiPaneLayout  parsed;
            std::wstring    text;



            layout.TabWith (L"regs", L"console");
            Assert::IsTrue (layout.AutoHide (L"regs", DxuiDockSide::Right));

            text = layout.ToText();
            text.replace (text.find (L" index 1"), wcslen (L" index 1"), L" index -1");

            Assert::IsFalse (DxuiPaneLayout::TryParse (text, parsed));
        }


        //  A pane floated from the middle of a group docks back between the
        //  same two tabs and is the active tab.
        TEST_METHOD (AFloatingPaneDocksBackAtItsTabIndex)
        {
            DxuiPaneLayout  layout = MakeSample();



            layout.TabWith   (L"code", L"console");
            layout.TabWith   (L"regs", L"console");
            layout.TabWithAt (L"code", L"console", 1);
            Assert::IsTrue   (layout.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"code", L"regs" });

            Assert::IsTrue   (layout.Float (L"code", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::AreEqual (1, layout.GetFloating().front().homeIndex);
            Assert::IsTrue   (layout.DockBack (L"code"));

            Assert::IsTrue   (layout.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"code", L"regs" }, L"not last");
            Assert::AreEqual (1, layout.GetRoot()->active, L"and active");
        }


        //  The index is clamped when the group shrank while the pane floated.
        TEST_METHOD (AFloatingPanesIndexIsClampedToAShrunkGroup)
        {
            DxuiPaneLayout  layout = MakeSample();



            layout.TabWith (L"code", L"console");
            layout.TabWith (L"regs", L"console");
            Assert::IsTrue (layout.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"code", L"regs" });

            Assert::IsTrue (layout.Float (L"regs", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::IsTrue (layout.Close (L"code"));
            Assert::IsTrue (layout.DockBack (L"regs"));

            Assert::IsTrue (layout.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"regs" });
        }


        //  A pane that floated after being auto-hidden docks back at the index
        //  it had before it was hidden.
        TEST_METHOD (AHiddenPanesIndexSurvivesFloating)
        {
            DxuiPaneLayout  layout = MakeSample();



            layout.TabWith   (L"code", L"console");
            layout.TabWith   (L"regs", L"console");
            layout.TabWithAt (L"code", L"console", 0);
            Assert::IsTrue   (layout.AutoHide (L"code", DxuiDockSide::Left));
            Assert::IsTrue   (layout.Float    (L"code", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::IsTrue   (layout.DockBack (L"code"));

            Assert::IsTrue   (layout.GetGroup (L"console") == std::vector<std::wstring> { L"code", L"console", L"regs" });
        }


        //  The index is saved with the layout and read back; a layout saved
        //  without it loads and docks the pane at the end.
        TEST_METHOD (AFloatingPanesIndexSurvivesTheText)
        {
            DxuiPaneLayout  layout   = MakeSample();
            DxuiPaneLayout  restored;
            DxuiPaneLayout  older;
            std::wstring    text;
            std::wstring    oldText;
            size_t          at       = 0;



            layout.TabWith   (L"code", L"console");
            layout.TabWith   (L"regs", L"console");
            layout.TabWithAt (L"code", L"console", 0);
            Assert::IsTrue   (layout.Float (L"code", L"mon1", RECT { 10, 20, 310, 220 }));

            text = layout.ToText();
            at   = text.find (L" index 0");
            Assert::IsTrue   (at != std::wstring::npos, L"the float line has the tab's index");

            Assert::IsTrue   (DxuiPaneLayout::TryParse (text, restored));
            Assert::AreEqual (0, restored.GetFloating().front().homeIndex);
            Assert::IsTrue   (restored.DockBack (L"code"));
            Assert::IsTrue   (restored.GetGroup (L"console") == std::vector<std::wstring> { L"code", L"console", L"regs" });

            oldText = text;
            oldText.erase (at, wcslen (L" index 0"));

            Assert::IsTrue   (DxuiPaneLayout::TryParse (oldText, older), L"a layout saved without the index");
            Assert::AreEqual (-1, older.GetFloating().front().homeIndex);
            Assert::IsTrue   (older.DockBack (L"code"));
            Assert::IsTrue   (older.GetGroup (L"console") == std::vector<std::wstring> { L"console", L"regs", L"code" });
        }


        static void AssertSameRect (const RECT & before, const RECT & after)
        {
            Assert::AreEqual (before.left,   after.left);
            Assert::AreEqual (before.top,    after.top);
            Assert::AreEqual (before.right,  after.right);
            Assert::AreEqual (before.bottom, after.bottom);
        }


        //  regs alone at the left, a third of the way across.
        static DxuiPaneLayout MakeLoneLeftPane()
        {
            constexpr float  kRatio = 0.3f;
            DxuiPaneLayout   layout = MakeSample();



            layout.DockToSide (L"regs", L"code", DxuiDockSide::Left);

            for (const DxuiPaneLayout::SplitRect & split : layout.ArrangeSplits (s_kArea, nullptr, nullptr))
            {
                Assert::IsTrue (layout.SetRatio (split.path, kRatio));
            }

            return layout;
        }


        TEST_METHOD (ALoneFloatingPaneDocksBackToItsSideAndRatio)
        {
            DxuiPaneLayout  layout = MakeLoneLeftPane();
            RECT            before = GetRectOf (layout, L"regs");



            Assert::IsTrue   (layout.Float    (L"regs", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::IsTrue   (layout.Float    (L"regs", L"mon1", RECT { 50, 60, 350, 260 }), L"moved while it floats");
            Assert::IsTrue   (layout.DockBack (L"regs"));

            Assert::AreEqual ((size_t) 1, layout.GetGroup (L"regs").size(), L"alone again, not a tab beside code");
            AssertSameRect   (before, GetRectOf (layout, L"regs"));
        }


        //  A drag of a pane's title floats its whole group, which for a pane
        //  alone is a group of one.
        TEST_METHOD (AGroupOfOneDocksBackToItsSideAndRatio)
        {
            DxuiPaneLayout  layout = MakeLoneLeftPane();
            RECT            before = GetRectOf (layout, L"regs");



            Assert::IsTrue   (layout.FloatGroup ({ L"regs" }, L"regs", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::IsTrue   (layout.DockBack   (L"regs"));

            Assert::AreEqual ((size_t) 1, layout.GetGroup (L"regs").size());
            AssertSameRect   (before, GetRectOf (layout, L"regs"));
        }


        TEST_METHOD (ALonePanesPlaceSurvivesHidingAndFloatingInEitherOrder)
        {
            DxuiPaneLayout  hiddenFirst  = MakeLoneLeftPane();
            DxuiPaneLayout  floatedFirst = MakeLoneLeftPane();
            RECT            before       = GetRectOf (hiddenFirst, L"regs");



            Assert::IsTrue (hiddenFirst.AutoHide  (L"regs", DxuiDockSide::Left));
            Assert::IsTrue (hiddenFirst.Float     (L"regs", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::IsTrue (hiddenFirst.DockBack  (L"regs"));
            AssertSameRect (before, GetRectOf (hiddenFirst, L"regs"));

            Assert::IsTrue (floatedFirst.Float    (L"regs", L"mon1", RECT { 10, 20, 310, 220 }));
            Assert::IsTrue (floatedFirst.AutoHide (L"regs", DxuiDockSide::Left));
            Assert::IsTrue (floatedFirst.DockBack (L"regs"));
            AssertSameRect (before, GetRectOf (floatedFirst, L"regs"));
        }


        //  The split is saved with the layout and read back. A layout saved
        //  without it loads, and DockBack tabs the pane with its neighbor.
        TEST_METHOD (ALoneFloatingPanesPlaceSurvivesTheText)
        {
            DxuiPaneLayout  layout   = MakeLoneLeftPane();
            DxuiPaneLayout  restored;
            DxuiPaneLayout  older;
            RECT            before   = GetRectOf (layout, L"regs");
            std::wstring    text;
            size_t          at       = 0;



            Assert::IsTrue   (layout.Float (L"regs", L"mon1", RECT { 10, 20, 310, 220 }));

            text = layout.ToText();
            at   = text.find (L" split left 0.3000 ");
            Assert::IsTrue   (at != std::wstring::npos, L"the float line has the split");

            Assert::IsTrue   (DxuiPaneLayout::TryParse (text, restored));
            Assert::IsTrue   (restored.DockBack (L"regs"));
            AssertSameRect   (before, GetRectOf (restored, L"regs"));

            text.erase (at, text.find (L'\n', at) - at);

            Assert::IsTrue   (DxuiPaneLayout::TryParse (text, older), L"a layout saved without the split");
            Assert::IsTrue   (older.DockBack (L"regs"));
            Assert::AreEqual ((size_t) 2, older.GetGroup (L"regs").size());
        }
    };
}
