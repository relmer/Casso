#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphNavigator.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/LogLanes.h"
#include "Ui/Debugger/Panes/LogOverview.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverviewTests
//
//  The strip over a log's graph with the whole timeline: its window follows the
//  graph's zoom, and the mouse and the keyboard on it move and zoom the graph.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (LogOverviewTests)
    {
    public:
        static constexpr int       kWidth  = 1000;
        static constexpr uint64_t  kFirst  = 50'000;
        static constexpr uint64_t  kPerPx  = 100;
        static constexpr uint64_t  kLast   = kFirst + kWidth * kPerPx;
        static constexpr int       kY      = 5;


        //  The strip, a graph, and the navigator between them, with the graph
        //  at the zoom's cycles as a log's pane has it.
        struct Fixture
        {
            Fixture() : navigator ([this] { Show(); }, [] {})
            {
                scaler.SetDpi   (96);
                overview.Layout (RECT { 0, 0, kWidth, LogOverview::kHeightDip }, scaler);
                graph.Layout    (RECT { 0, LogOverview::kHeightDip, CommSignalGraph::kLabelDip + kWidth, 100 }, scaler);

                navigator.SetGraph    (&graph);
                navigator.SetOverview (&overview);
                navigator.SetExtent   (kExtent);
                Show();
            }

            void  Show()
            {
                CommGraphZoom::Range  range = CommGraphZoom::GetRange (navigator.GetZoom().GetState(), kExtent, kLast, true);



                graph.SetLanes       ({}, {}, range.first, range.second, false);
                overview.SetTimeline ({ kExtent.first, kExtent.last }, range, {});
            }

            bool  Send (DxuiMouseEventKind kind, int x, DxuiMouseButton button = DxuiMouseButton::Left)
            {
                DxuiMouseEvent  ev;



                ev.kind        = kind;
                ev.button      = button;
                ev.positionDip = { x, kY };

                return overview.OnMouse (ev);
            }

            void  Drag (int from, int to)
            {
                (void) Send (DxuiMouseEventKind::Down, from);
                (void) Send (DxuiMouseEventKind::Move, (from + to) / 2);
                (void) Send (DxuiMouseEventKind::Move, to);
                (void) Send (DxuiMouseEventKind::Up,   to);
            }

            bool  Press (WPARAM vk)
            {
                DxuiKeyEvent  key;



                key.kind = DxuiKeyEventKind::Down;
                key.vk   = (decltype (key.vk)) vk;

                return overview.OnKey (key);
            }

            //  Whether the graph is from one x of the strip to another.
            bool  Has (int from, int to) const
            {
                return graph.GetFirst() == kFirst + (uint64_t) from * kPerPx && graph.GetLast() == kFirst + (uint64_t) to * kPerPx;
            }

            static constexpr CommGraphZoom::Extent  kExtent = { kFirst, kLast };

            LogOverview         overview;
            CommSignalGraph     graph;
            DxuiDpiScaler       scaler;
            CommGraphNavigator  navigator;
        };


        TEST_METHOD (TheWholeTimelineIsOnTheGraphAtFirst)
        {
            Fixture  f;



            Assert::IsTrue (f.Has (0, kWidth));
            Assert::IsTrue (f.overview.IsWhole());

            f.Drag (400, 600);
            Assert::IsTrue (f.Has (0, kWidth), L"with nowhere to move");
        }


        TEST_METHOD (ADragOfAnEndZoomsAndOneOfTheWindowPans)
        {
            Fixture  f;



            f.Drag (1, 401);
            Assert::IsTrue (f.Has (400, 1000));

            f.Drag (999, 699);
            Assert::IsTrue (f.Has (400, 700));

            f.Drag (500, 300);
            Assert::IsTrue (f.Has (200, 500));

            f.Drag (300, 0);
            Assert::IsTrue (f.Has (0, 300), L"no farther than the start");

            Assert::IsTrue (f.navigator.GoBack());
            Assert::IsTrue (f.Has (200, 500), L"a drag is one step back");
        }


        TEST_METHOD (APressOffTheWindowMovesItThere)
        {
            Fixture  f;



            f.Drag (999, 199);
            Assert::IsTrue (f.Has (0, 200));

            (void) f.Send (DxuiMouseEventKind::Down, 700);
            (void) f.Send (DxuiMouseEventKind::Up,   700);
            Assert::IsTrue (f.Has (600, 800));
        }


        TEST_METHOD (ADoubleClickShowsEverything)
        {
            Fixture  f;



            f.navigator.ShowRange ({ kFirst + 40'000, kFirst + 60'000 }, true);
            Assert::IsTrue (f.Has (400, 600));

            for (int i = 0; i < 2; i++)
            {
                (void) f.Send (DxuiMouseEventKind::Down, 500);
                (void) f.Send (DxuiMouseEventKind::Up,   500);
            }

            Assert::IsTrue (f.Has (0, kWidth));
        }


        TEST_METHOD (TheKeyboardMovesAndZooms)
        {
            Fixture  f;



            f.navigator.ShowRange ({ kFirst + 40'000, kFirst + 60'000 }, true);

            Assert::IsTrue (f.Press (VK_LEFT));
            Assert::IsTrue (f.Has (380, 580));

            Assert::IsTrue (f.Press (VK_RIGHT));
            Assert::IsTrue (f.Press (VK_UP));
            Assert::IsTrue (f.Has (450, 550));

            Assert::IsTrue (f.Press (VK_DOWN));
            Assert::IsTrue (f.Has (400, 600));

            Assert::IsTrue (f.Press (VK_HOME));
            Assert::IsTrue (f.Has (0, 200));

            Assert::IsTrue (f.Press (VK_END));
            Assert::IsTrue (f.Has (800, 1000));

            Assert::IsTrue (f.Press (VK_RETURN));
            Assert::IsTrue (f.overview.IsWhole());
        }


        //  A zoom out stops at the whole timeline, which then grows with the
        //  log.
        TEST_METHOD (AZoomOutEndsAtTheWholeTimeline)
        {
            Fixture                f;
            CommGraphZoom::Extent  longer = { kFirst, 2 * kLast };



            f.navigator.ShowRange ({ kFirst + 40'000, kFirst + 60'000 }, true);

            for (int i = 0; i < 4; i++)
            {
                f.navigator.ZoomStep (false);
            }

            Assert::IsTrue (f.navigator.GetZoom().GetState().IsWhole());
            Assert::IsTrue (CommGraphZoom::GetRange (f.navigator.GetZoom().GetState(), longer, kLast, true) == CommGraphZoom::Range (longer.first, longer.last));
        }


        //  The rows in each part, and the time of an entry after a power
        //  cycle, whose cycle in the tip is the CPU's.
        TEST_METHOD (TheTimelineCountsRowsAndTimesThem)
        {
            constexpr uint64_t     kWallTime = 133'500'000'000'000'000;
            constexpr uint64_t     kBase     = 5'000;
            std::vector<IoLogRow>  rows;
            std::vector<size_t>    parts;
            CommTimeScale          scale;
            IoLogRow               row;



            for (uint64_t cycle : { 1'000, 1'100, 3'000, 5'000, 9'000 })
            {
                row.kind        = (cycle == kBase) ? DebugLogRowKind::PowerCycle : DebugLogRowKind::Event;
                row.position    = cycle;
                row.cycle       = cycle - ((cycle >= kBase) ? kBase : 0);
                row.wallTime    = kWallTime + cycle;
                row.event.cycle = cycle;
                row.event.kind  = IoEventKind::Speaker;
                rows.push_back (row);
            }

            parts = LogLanes::CountParts (rows, IoLogKind::Sound, UINT64_MAX, 0, 10'000, 5);
            Assert::IsTrue (parts == std::vector<size_t> { 2, 2, 0, 0, 1 }, L"the power cycle is with the entry before it");

            scale = LogLanes::GetTimes (rows, IoLogKind::Sound, UINT64_MAX, 0, 10'000);
            Assert::IsTrue   (scale.powerCycles == std::vector<uint64_t> { kBase });
            Assert::AreEqual (kBase, scale.times.back().base);
            Assert::IsTrue   (CommGraph::GetTip ({}, {}, 9'000, scale).ends_with (L"ycle 4,000"));
            Assert::IsTrue   (CommGraph::GetTip ({}, {}, 3'000, scale).ends_with (L"ycle 3,000"));
        }
    };
}
