#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphNavigator.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphNavigatorTests
//
//  The region of a log's graph, apart from its zoom, from the mouse and the
//  keyboard. The graph has a cycle to a pixel, so an x in these tests is a
//  cycle past the graph's first.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CommGraphNavigatorTests)
    {
    public:
        using Range = CommGraphNavigator::Range;

        static constexpr int       kWidth = 1000;
        static constexpr uint64_t  kFirst = 5000;
        static constexpr int       kY     = 5;


        //  A graph with a navigator, whose callbacks are counted.
        struct Fixture
        {
            Fixture() : navigator ([this] { changes++; Show(); }, [this] { regions++; graph.SetRegion (navigator.GetRegion()); })
            {
                scaler.SetDpi (96);
                graph.Layout  (RECT { 0, 0, CommSignalGraph::kLabelDip + kWidth, 100 }, scaler);
                graph.SetLanes ({}, {}, kFirst, kFirst + kWidth, false);

                navigator.SetGraph  (&graph);
                navigator.SetExtent ({ 0, 100 * kFirst });
                navigator.GetZoom().Replace ({ kWidth, std::nullopt });
            }

            //  The graph at the zoom's cycles, as a log's pane has it.
            void  Show()
            {
                CommGraphZoom::State  state = navigator.GetZoom().GetState();
                uint64_t              first = state.first.value_or (kFirst);



                graph.SetLanes ({}, {}, first, first + state.span, false);
            }

            bool  Send (DxuiMouseEventKind kind, int x, DxuiMouseButton button = DxuiMouseButton::Left)
            {
                DxuiMouseEvent  ev;



                ev.kind        = kind;
                ev.button      = button;
                ev.positionDip = { CommSignalGraph::kLabelDip + x, kY };
                return navigator.RouteDrag (ev);
            }

            void  Drag (int from, int to)
            {
                (void) Send (DxuiMouseEventKind::Down, from);
                (void) Send (DxuiMouseEventKind::Move, to);
                (void) Send (DxuiMouseEventKind::Up,   to);
            }

            bool  Press (WPARAM vk, bool isShift = false, bool isOnGraph = true, bool isOnList = false)
            {
                DxuiKeyEvent  key;



                key.kind  = DxuiKeyEventKind::Down;
                key.vk    = (decltype (key.vk)) vk;
                key.shift = isShift;
                return navigator.RouteKey (key, isOnGraph, isOnList);
            }

            bool  Has (int from, int to) const { return navigator.GetRegion() == Range (kFirst + (uint64_t) from, kFirst + (uint64_t) to); }

            CommSignalGraph     graph;
            DxuiDpiScaler       scaler;
            CommGraphNavigator  navigator;
            int                 changes = 0;
            int                 regions = 0;
        };


        TEST_METHOD (ADragSelectsARegionWithoutAZoom)
        {
            Fixture  f;



            (void) f.Send (DxuiMouseEventKind::Down, 200);
            (void) f.Send (DxuiMouseEventKind::Up,   200);
            Assert::IsFalse (f.navigator.GetRegion().has_value(), L"a click");

            f.Drag (600, 200);
            Assert::IsTrue   (f.Has (200, 600));
            Assert::AreEqual (kFirst, f.graph.GetFirst());
            Assert::AreEqual (kFirst + kWidth, f.graph.GetLast());

            f.Drag (700, 900);
            Assert::IsTrue (f.Has (700, 900), L"another in its place");
        }


        //  The end under the pointer moves by as much as the pointer does, past
        //  the other end too.
        TEST_METHOD (ADragOfAnEndMovesTheEnd)
        {
            Fixture  f;



            f.Drag (200, 600);
            Assert::IsTrue (f.graph.GetCursorForPoint ({ CommSignalGraph::kLabelDip + 598, kY }) == IDC_SIZEWE);
            Assert::IsTrue (f.graph.GetCursorForPoint ({ CommSignalGraph::kLabelDip + 400, kY }) == nullptr);

            f.Drag (598, 698);
            Assert::IsTrue (f.Has (200, 700));

            f.Drag (202, 102);
            Assert::IsTrue (f.Has (100, 700));

            f.Drag (100, 800);
            Assert::IsTrue (f.Has (700, 800));
        }


        TEST_METHOD (AClickOutsideTheRegionClearsIt)
        {
            Fixture  f;



            f.Drag (200, 600);
            (void) f.Send (DxuiMouseEventKind::Down, 400);
            (void) f.Send (DxuiMouseEventKind::Up,   400);
            Assert::IsTrue  (f.Has (200, 600), L"a click in it");

            (void) f.Send (DxuiMouseEventKind::Down, 602);
            (void) f.Send (DxuiMouseEventKind::Up,   602);
            Assert::IsTrue  (f.Has (200, 600), L"a click on its end");

            (void) f.Send (DxuiMouseEventKind::Down, 800);
            Assert::IsTrue  (f.Has (200, 600), L"until the button is up, a drag can start");
            (void) f.Send (DxuiMouseEventKind::Up,   800);
            Assert::IsFalse (f.navigator.GetRegion().has_value());
        }


        TEST_METHOD (ADoubleClickInTheRegionZoomsToIt)
        {
            Fixture  f;



            f.Drag (100, 900);
            (void) f.Send (DxuiMouseEventKind::Down, 500);
            (void) f.Send (DxuiMouseEventKind::Up,   500);
            Assert::AreEqual (kFirst, f.graph.GetFirst(), L"one click");

            (void) f.Send (DxuiMouseEventKind::Down, 500);
            (void) f.Send (DxuiMouseEventKind::Up,   500);
            Assert::AreEqual (kFirst + 100, f.graph.GetFirst());
            Assert::AreEqual (kFirst + 900, f.graph.GetLast());
            Assert::IsTrue   (f.Has (100, 900));

            Assert::IsTrue   (f.navigator.GoBack());
            Assert::AreEqual (kFirst, f.graph.GetFirst());
            Assert::IsTrue   (f.Has (100, 900), L"the region stays through the zooms");
        }


        TEST_METHOD (TheKeyboardSelectsAndClears)
        {
            constexpr int  kStep   = kWidth / 100;
            constexpr int  kMiddle = kWidth / 2;
            Fixture        f;



            Assert::IsFalse (f.Press (VK_RIGHT, false, false), L"with the focus elsewhere");
            Assert::IsTrue  (f.Press (VK_RIGHT));
            Assert::IsFalse (f.navigator.GetRegion().has_value());

            (void) f.Press (VK_RIGHT, true);
            (void) f.Press (VK_RIGHT, true);
            Assert::IsTrue (f.Has (kMiddle + kStep, kMiddle + 3 * kStep));

            (void) f.Press (VK_LEFT, true);
            Assert::IsTrue (f.Has (kMiddle + kStep, kMiddle + 2 * kStep), L"smaller again");

            Assert::IsFalse (f.Press (VK_ESCAPE, false, false), L"with the focus elsewhere");
            Assert::IsTrue  (f.Press (VK_ESCAPE, false, false, true), L"from the list");
            Assert::IsFalse (f.navigator.GetRegion().has_value());
            Assert::IsFalse (f.Press (VK_ESCAPE), L"nothing to clear");
            Assert::IsFalse (f.Press (VK_RETURN));
        }


        //  The graph moves with a cursor that goes off its end.
        TEST_METHOD (TheCursorPansTheGraph)
        {
            constexpr int  kStep = kWidth / 100;
            Fixture        f;



            f.graph.SetCursor (kFirst);
            Assert::IsTrue   (f.Press (VK_LEFT));
            Assert::AreEqual (kFirst - kStep, f.graph.GetFirst());
        }


        //  Selecting a row that isn't on a zoomed graph moves the graph. With a
        //  region selected, new rows and no selection don't move it.
        TEST_METHOD (TheGraphFollowsARowThatIsntOnIt)
        {
            Fixture  f;
            auto     getFirst = [&f] { return f.navigator.GetZoom().GetState().first; };



            f.Drag (200, 600);
            Assert::IsTrue  (getFirst() == kFirst, L"the graph stays where the region was selected");
            Assert::IsFalse (f.navigator.IsFollowingRows());

            f.navigator.FollowRow (kFirst + 700);
            Assert::IsTrue (getFirst() == kFirst);

            f.navigator.FollowRow (std::nullopt);
            Assert::IsTrue (getFirst() == kFirst);

            f.navigator.FollowRow (kFirst + kWidth);
            Assert::IsFalse (getFirst().has_value());
            Assert::IsTrue  (f.Has (200, 600));

            Assert::IsTrue  (f.navigator.ClearRegion());
            Assert::IsTrue  (f.navigator.IsFollowingRows());
        }
    };
}
