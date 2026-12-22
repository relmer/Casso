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
    //  The layout the debugger opens with when nothing was saved: the
    //  disassembly over the console, which carries the trace and the device
    //  panels as tabs, on the left; on the right the registers beside the
    //  stack, then watches, call stack, breakpoints and memory, top to bottom.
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


        TEST_METHOD (TheOtherMemoryWindowsAreTabsTogether)
        {
            DxuiPaneLayout  layout = DebuggerLayout::MakeDefault();



            Assert::AreEqual ((size_t) 1, layout.GetGroup (DebuggerLayout::GetMemoryPaneId (1)).size(), L"Memory 1 alone");
            Assert::AreEqual ((size_t) 3, layout.GetGroup (DebuggerLayout::GetMemoryPaneId (2)).size(), L"Memory 2 to 4 together");
            Assert::IsTrue   (IsInGroup (layout, DebuggerLayout::kHeatMap, DebuggerLayout::kHeatRanges), L"the heat map's ranges behind the heat map (FR-264)");
            Assert::IsFalse  (layout.IsFloating (DebuggerLayout::kHeatRanges), L"docked");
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
