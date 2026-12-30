#include "Pch.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerViewState.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerDefaultLayoutTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerDefaultLayoutTests
    //
    //  The two layouts the debugger opens with when nothing was saved, one for
    //  a landscape window and one for a portrait one.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerDefaultLayoutTests)
    {
    public:

        static RECT  FindGroup (const std::vector<DxuiPaneLayout::GroupRect> & groups, const std::wstring & pane)
        {
            for (const DxuiPaneLayout::GroupRect & group : groups)
            {
                if (std::find (group.panes.begin(), group.panes.end(), pane) != group.panes.end())
                {
                    return group.rect;
                }
            }

            Assert::Fail ((L"no group holds " + pane).c_str());
            return RECT {};
        }


        static bool  IsInGroup (const DxuiPaneLayout & layout, const std::wstring & member, const std::wstring & pane)
        {
            std::vector<std::wstring>  group = layout.GetGroup (member);



            return std::find (group.begin(), group.end(), pane) != group.end();
        }


        TEST_METHOD (TheConsoleCarriesTheTraceAndTheDisassembly)
        {
            DxuiPaneLayout  layout = DebuggerLayout::MakeDefault();



            Assert::IsTrue (IsInGroup (layout, DebuggerLayout::kConsole, DebuggerLayout::kTrace));
            Assert::IsTrue (IsInGroup (layout, DebuggerLayout::kConsole, DebuggerLayout::kCode));
            Assert::IsTrue (IsInGroup (layout, DebuggerLayout::kConsole, DebuggerLayout::kSource));

            for (const DebuggerLayout::DiagnosticsPanel & panel : DebuggerLayout::GetDiagnosticsPanels())
            {
                Assert::IsTrue (layout.Contains (DebuggerLayout::GetDiagnosticsPaneId (panel.id)), L"every device panel has a place");
            }

            Assert::IsTrue (IsInGroup (layout, DebuggerLayout::kDiskLog, DebuggerLayout::kInputLog), L"the event logs share a group");
            Assert::IsTrue (IsInGroup (layout, DebuggerLayout::kBreakpoints, DebuggerLayout::kRegisters), L"the registers are a tab of the breakpoints");
        }


        //  On the right, Memory 1 over the heat map, each the whole width of
        //  the column; the heat map reaches the bottom.
        TEST_METHOD (MemoryOverTheHeatMapOnTheRight)
        {
            DxuiPaneLayout                          layout = DebuggerLayout::MakeDefault();
            std::vector<DxuiPaneLayout::GroupRect>  groups = layout.Arrange (RECT { 0, 0, 1900, 1760 }, nullptr, nullptr);
            RECT                                    cons   = FindGroup (groups, DebuggerLayout::kConsole);
            RECT                                    memory = FindGroup (groups, DebuggerLayout::GetMemoryPaneId (1));
            RECT                                    heat   = FindGroup (groups, DebuggerLayout::kHeatMap);



            Assert::IsTrue (memory.left >= cons.right,   L"memory right of the console");
            Assert::IsTrue (heat.top    >= memory.bottom, L"the heat map below Memory 1");
            Assert::IsTrue (heat.left   == memory.left && heat.right == memory.right, L"in the same column");
            Assert::IsTrue (heat.right  == 1900 && heat.bottom == 1760, L"at the bottom right");
        }


        //  Every pane is docked, and each group's panes are together, in both.
        TEST_METHOD (EachDefaultHasEveryPaneInItsGroup)
        {
            for (DebuggerLayout::Orientation orientation : { DebuggerLayout::Orientation::Landscape, DebuggerLayout::Orientation::Portrait })
            {
                DxuiPaneLayout             layout     = DebuggerLayout::MakeDefault (orientation);
                std::vector<std::wstring>  logs       = layout.GetGroup (DebuggerLayout::kDiskLog);
                bool                       isPortrait = orientation == DebuggerLayout::Orientation::Portrait;



                for (const std::wstring & pane : DebuggerLayout::GetPaneIds())
                {
                    Assert::IsTrue (layout.IsDocked (pane), pane.c_str());

                    if (DebuggerLayout::IsLog (pane) || DebuggerLayout::IsTallPanel (pane) || pane == DebuggerLayout::kProfiler)
                    {
                        Assert::IsTrue (IsInGroup (layout, DebuggerLayout::kDiskLog, pane), pane.c_str());
                    }
                    else if (pane.starts_with (L"diag-"))
                    {
                        Assert::IsTrue (IsInGroup (layout, L"diag-speaker", pane), pane.c_str());
                    }
                }

                Assert::AreEqual (isPortrait, IsInGroup (layout, DebuggerLayout::kDiskLog, L"diag-speaker"), L"the short panels apart from the logs in landscape only");
                Assert::IsFalse  (IsInGroup (layout, DebuggerLayout::kConsole, L"diag-speaker"), L"and from the console");
                Assert::AreEqual ((size_t) DebuggerViewState::kMaxMemoryWindows, layout.GetGroup (DebuggerLayout::GetMemoryPaneId (1)).size(), L"the memory windows together");
                Assert::IsTrue   (IsInGroup (layout, DebuggerLayout::kHeatMap, DebuggerLayout::kHeatRanges), L"the heat map's ranges behind the heat map");
                Assert::AreEqual (std::wstring (DebuggerLayout::kConsole), layout.GetActive (DebuggerLayout::kConsole), L"the console in front");

                Assert::IsTrue (logs.size() > 3 && logs[0] == DebuggerLayout::kMemoryLog && logs[1] == DebuggerLayout::kInterruptLog && logs[2] == DebuggerLayout::kDiskLog, L"in the View menu's order");
            }
        }


        //  In portrait the logs and every device panel are in a band across the
        //  bottom.
        TEST_METHOD (PortraitHasTheLogsAcrossTheBottom)
        {
            DxuiPaneLayout                          layout = DebuggerLayout::MakeDefault (DebuggerLayout::Orientation::Portrait);
            std::vector<DxuiPaneLayout::GroupRect>  groups = layout.Arrange (RECT { 0, 0, 1440, 2500 }, nullptr, nullptr);
            RECT                                    code   = FindGroup (groups, DebuggerLayout::kCode);
            RECT                                    state  = FindGroup (groups, DebuggerLayout::kBreakpoints);
            RECT                                    logs   = FindGroup (groups, DebuggerLayout::kDiskLog);



            Assert::IsTrue (logs.left == 0 && logs.right == 1440 && logs.bottom == 2500, L"the whole width, at the bottom");
            Assert::IsTrue (state.top >= code.bottom && logs.top >= state.bottom, L"below the breakpoints");
        }


        TEST_METHOD (LandscapeHasTheLogsBesideTheCode)
        {
            DxuiPaneLayout                          layout = DebuggerLayout::MakeDefault (DebuggerLayout::Orientation::Landscape);
            std::vector<DxuiPaneLayout::GroupRect>  groups = layout.Arrange (RECT { 0, 0, 3000, 1500 }, nullptr, nullptr);
            RECT                                    code   = FindGroup (groups, DebuggerLayout::kCode);
            RECT                                    logs   = FindGroup (groups, DebuggerLayout::kDiskLog);
            RECT                                    memory = FindGroup (groups, DebuggerLayout::GetMemoryPaneId (1));



            Assert::IsTrue (logs.left >= code.right && memory.left >= logs.right, L"between the code and the memory windows");
            Assert::IsTrue (logs.bottom == 1500, L"to the bottom");
        }


        TEST_METHOD (AWindowTallerThanWideOrOnAPortraitMonitorIsPortrait)
        {
            constexpr SIZE  kLandscape = { 3072, 1680 };
            constexpr SIZE  kPortrait  = { 1440, 2560 };
            constexpr SIZE  kOpening   = { 1100, 840 };



            Assert::IsTrue (DebuggerLayout::GetOrientation (kOpening,       kLandscape) == DebuggerLayout::Orientation::Landscape);
            Assert::IsTrue (DebuggerLayout::GetOrientation (kOpening,       kPortrait)  == DebuggerLayout::Orientation::Portrait);
            Assert::IsTrue (DebuggerLayout::GetOrientation ({ 1000, 1600 }, kLandscape) == DebuggerLayout::Orientation::Portrait);
        }


        //  A log or a device panel new to a saved layout goes with the others
        //  of its kind, behind the tab in front.
        TEST_METHOD (ANewLogOrDevicePanelJoinsItsKindInASavedLayout)
        {
            DxuiPaneLayout  saved = DebuggerLayout::MakeDefault();
            DxuiPaneLayout  restored;



            saved.DropUnknown ([] (const std::wstring & pane) { return pane != DebuggerLayout::kSoundLog && pane != L"diag-mouse" && pane != L"diag-printer"; });
            Assert::IsTrue (saved.Activate (DebuggerLayout::kVideoLog));

            restored = DebuggerLayout::Restore (saved.ToText());

            Assert::IsTrue   (IsInGroup (restored, DebuggerLayout::kVideoLog, DebuggerLayout::kSoundLog));
            Assert::IsTrue   (IsInGroup (restored, DebuggerLayout::kVideoLog, L"diag-mouse"));
            Assert::IsTrue   (IsInGroup (restored, L"diag-speaker", L"diag-printer"));
            Assert::AreEqual (std::wstring (DebuggerLayout::kVideoLog), restored.GetActive (DebuggerLayout::kVideoLog));
        }


        //  With no place saved, the history timeline shares the command bar's
        //  band at the top, after the bar, so both are one row.
        TEST_METHOD (TheTimelineSharesTheCommandBarsRow)
        {
            DxuiToolbarDock  bar      = DebuggerLayout::GetCommandBarDock (L"");
            DxuiToolbarDock  timeline = DebuggerLayout::GetTimelineDock   (L"");



            Assert::IsTrue  (bar.edge == DxuiToolbarDock::Edge::Top && timeline.edge == DxuiToolbarDock::Edge::Top);
            Assert::IsTrue  (bar.HasBand(), L"the bar has a band, so it does not get a separate row");
            Assert::AreEqual (bar.band, timeline.band);
            Assert::IsTrue  (timeline.offsetDip > bar.offsetDip, L"the timeline after the bar");
            Assert::IsFalse (bar.floating || timeline.floating);
        }


        //  A place saved is the place used.
        TEST_METHOD (ASavedBarPlaceWins)
        {
            Assert::IsTrue (DebuggerLayout::GetTimelineDock   (L"bottom 40 band 1") == DxuiToolbarDock::FromText (L"bottom 40 band 1"));
            Assert::IsTrue (DebuggerLayout::GetCommandBarDock (L"left 0 band 0")    == DxuiToolbarDock::FromText (L"left 0 band 0"));
        }
    };
}
