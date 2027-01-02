#include "Pch.h"

#include "Ui/Debugger/Panes/CallStackPane.h"
#include "Ui/Debugger/DensePaneList.h"

#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackCFrameTests
//
//  The Call stack pane's C frames: a row each, inlined frames marked, ahead
//  of the machine's frames, and what activating one does.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CallStackCFrameTests)
    {
    public:

        static std::vector<CFrame> MakeFrames()
        {
            return { { .pc = 0x1024, .function = 2, .inlineDepth = 1, .isInlined = true, .file = 0, .line = 41, .name = "put",  .path = "C:/src/demo.c" },
                     { .pc = 0x1024, .function = 0, .inlineDepth = 0,                    .file = 0, .line = 12, .name = "main", .path = "C:/src/demo.c" },
                     { .pc = 0x3000 } };
        }


        TEST_METHOD (ACFrameRowHasItsLineFunctionAndWhetherItIsInlined)
        {
            std::vector<CallStackPane::Row>  rows = CallStackPane::GetCRows (MakeFrames());

            Assert::AreEqual ((size_t) 3, rows.size());

            Assert::AreEqual (std::wstring (L"demo.c, line 41"), rows[0].site);
            Assert::AreEqual (std::wstring (L"put"),             rows[0].routine);
            Assert::AreEqual (std::wstring (L"C, inlined"),      rows[0].foundBy);

            Assert::AreEqual (std::wstring (L"demo.c, line 12"), rows[1].site);
            Assert::AreEqual (std::wstring (L"main"),            rows[1].routine);
            Assert::AreEqual (std::wstring (L"C"),               rows[1].foundBy);

            Assert::AreEqual (std::wstring (L"$3000"),           rows[2].site, L"code with no line has its address");
            Assert::AreEqual (std::wstring (L"no C function"),   rows[2].routine);

            for (size_t i = 0; i < rows.size(); i++)
            {
                Assert::IsTrue (rows[i].cFrame == i);
            }
        }


        //  Activating a C frame selects it for Watches and opens its line;
        //  one with no line opens its address in the disassembly.
        TEST_METHOD (ActivatingACFrameSelectsItAndShowsItsLine)
        {
            DxuiListView           list;
            DxuiButton             button;
            std::optional<Word>    shownCode;
            std::optional<size_t>  selected;
            std::pair<int, int>    shownLine = { -1, 0 };
            CallStackPane          pane (&list, &button, [] (const DebuggerActionBuilder &) {}, [&shownCode] (const DebugAddress & at, DebugProcessor) { shownCode = at.GetAddress(); }, [] (Word) {});

            pane.SetCFrameActions ([&selected] (size_t frame) { selected = frame; },
                                   [&shownLine] (int file, int line) { shownLine = { file, line }; });
            pane.Configure();
            pane.Apply ({}, {}, MakeFrames());

            Assert::AreEqual ((size_t) 3, pane.GetShownRows().size(), L"the C frames come first");

            pane.ActivateRow (1);
            Assert::IsTrue   (selected == (size_t) 1, L"main is selected");
            Assert::AreEqual (0,  shownLine.first);
            Assert::AreEqual (12, shownLine.second, L"main's line opens");
            Assert::IsFalse  (shownCode.has_value());

            pane.ActivateRow (2);
            Assert::IsTrue (selected == (size_t) 2);
            Assert::IsTrue (shownCode == (Word) 0x3000, L"no line, so the address opens in the disassembly");
        }


        //  The columns fit the rows again only while the machine is paused,
        //  and only when the rows changed since the last fit.
        TEST_METHOD (TheColumnsFitTheRowsOnlyWhilePausedAndWhenTheyChange)
        {
            DxuiListView   list;
            DxuiButton     button;
            CallStackPane  pane (&list, &button, [] (const DebuggerActionBuilder &) {}, [] (const DebugAddress &, DebugProcessor) {}, [] (Word) {});
            std::wstring   fitted;
            std::wstring   first;



            pane.Configure();
            pane.Apply ({}, {}, MakeFrames(), false);

            DensePaneList::FitColumnsWhilePaused (&list, false, fitted);
            Assert::IsTrue (fitted.empty(), L"a running machine fits nothing");

            DensePaneList::FitColumnsWhilePaused (&list, true, fitted);
            Assert::IsFalse (fitted.empty());
            first = fitted;

            pane.Apply ({}, {}, { MakeFrames()[0] }, false);
            DensePaneList::FitColumnsWhilePaused (&list, true, fitted);
            Assert::IsTrue (fitted != first, L"new rows are fitted again");
        }


        //  The last column stretches to the room left, which fits nothing,
        //  so its text was cut short; it fits the rows as the others do.
        TEST_METHOD (TheStretchColumnFitsTheRowsWhilePaused)
        {
            DxuiListView                                  list;
            std::vector<std::vector<DxuiListView::Cell>>  rows;
            DxuiDpiScaler                                 scaler;
            MockDxuiPainter                               painter;
            MockDxuiTextRenderer                          text;
            MockDxuiTheme                                 theme;
            std::wstring                                  fitted;



            rows.push_back ({ DxuiListView::Cell { L"gGrid" }, DxuiListView::Cell { L"int[4][4]" } });
            text.SetCannedMetrics (L"int[4][4]", SIZE { 200, 16 });

            scaler.SetDpi (96);
            list.SetColumns    ({ DxuiListView::Column { L"Name", 0, false }, DxuiListView::Column { L"Type", 0, true } });
            list.SetShowHeader (false);
            list.SetRows       (std::move (rows));
            list.Layout        (RECT { 0, 0, 150, 300 }, scaler);

            DensePaneList::FitColumnsWhilePaused (&list, true, fitted);
            list.Paint (painter, text, theme);

            Assert::IsTrue (list.GetColumnEffectiveWidthPx (1) >= 200, L"Type is as wide as its text, not the room left");
        }
    };
}
