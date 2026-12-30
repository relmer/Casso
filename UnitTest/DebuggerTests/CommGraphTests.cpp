#include "Pch.h"

#include "Devices/Network/W5100Registers.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/EventLogText.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphTests
//
//  The serial log's lanes, TxD and RxD at bit level and the control lines
//  from each row's line levels, and the network log's lane for each socket,
//  with the tips each gives at a cycle.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CommGraphTests)
    {
    public:
        static constexpr Byte      kControl  = 0x1E;     // 9600 baud, 8 bits, 1 stop bit
        static constexpr Byte      kCommand  = 0x0B;     // no parity, DTR on
        static constexpr uint64_t  kStart    = 10'000;
        static constexpr uint64_t  kEnd      = 100'000;


        static IoLogRow MakeSerial (IoEventKind kind, uint64_t cycle, Byte value, Byte lines)
        {
            IoLogRow  row;



            row.cycle         = cycle;
            row.event.kind    = kind;
            row.event.cycle   = cycle;
            row.event.value   = value;
            row.event.control = kControl;
            row.event.command = kCommand;
            row.event.lines   = lines;

            return row;
        }


        static double PerBit()
        {
            return CommGraph::kCpuClockHz / 9600.0;
        }


        static std::wstring LaneTip (const std::vector<CommLane> & lanes, size_t lane, uint64_t cycle)
        {
            std::vector<bool>  shown (lanes.size(), false);



            shown[lane] = true;

            return CommGraph::GetTip (lanes, shown, cycle);
        }


        //  An 8530's events have a rate, which no 6551 control value can
        //  select at 230,400.
        TEST_METHOD (AnEventWithARate_HasBitsOfThatLength)
        {
            constexpr double       kBaud  = 230'400.0;
            constexpr uint64_t     kSent  = 20'000;
            constexpr uint64_t     kNear  = 100;     // a graph of a longer time has a byte at this rate in one piece
            std::vector<IoLogRow>  rows   = { MakeSerial (IoEventKind::SerialSent, kSent, 0x01, 0) };
            std::vector<CommLane>  lanes;
            double                 perBit = CommGraph::kCpuClockHz / kBaud;



            rows[0].event.baud = (uint32_t) kBaud;
            CommGraph::BuildSerial (rows, 0, kSent - kNear, kSent + kNear, lanes);

            Assert::AreNotEqual (std::wstring::npos, LaneTip (lanes, CommGraph::kTxd, kSent + (uint64_t) (0.5 * perBit)).find (L"start bit"), L"the start bit");
            Assert::AreNotEqual (std::wstring::npos, LaneTip (lanes, CommGraph::kTxd, kSent + (uint64_t) (1.7 * perBit)).find (L"data bit 0"), L"the first data bit");
            Assert::AreNotEqual (std::wstring::npos, LaneTip (lanes, CommGraph::kTxd, kSent + (uint64_t) (9.6 * perBit)).find (L"stop bit"), L"the stop bit");
        }


        TEST_METHOD (AByteSentIsItsBitsOnTxdFromItsCycle)
        {
            std::vector<CommLane>  lanes;
            uint64_t               start = 20'000;



            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialSent, start, 'A', 0) }, 0, kStart, kEnd, lanes);

            Assert::AreEqual ((size_t) 10, lanes[CommGraph::kTxd].segments.size(), L"start, eight data bits, stop");
            Assert::AreEqual (start, lanes[CommGraph::kTxd].segments[0].first);
            Assert::AreEqual (0, lanes[CommGraph::kTxd].segments[0].level, L"the start bit is space");
            Assert::IsTrue   (LaneTip (lanes, CommGraph::kTxd, start + (uint64_t) (PerBit() / 2)).ends_with (L"TxD: space, start bit of $41"));
            Assert::IsTrue   (LaneTip (lanes, CommGraph::kTxd, start + (uint64_t) (1.5 * PerBit())).ends_with (L"TxD: mark, data bit 0 of $41"));
            Assert::IsTrue   (LaneTip (lanes, CommGraph::kTxd, start - 10).ends_with (L"TxD: mark"), L"the line rests at mark");
        }


        TEST_METHOD (AByteReceivedEndsAtItsCycle)
        {
            std::vector<CommLane>  lanes;
            uint64_t               end   = 50'000;



            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialReceived, end, 'A', 0) }, 0, kStart, kEnd, lanes);

            Assert::AreEqual ((size_t) 10, lanes[CommGraph::kRxd].segments.size());
            Assert::IsTrue   ((int64_t) lanes[CommGraph::kRxd].segments.back().last - (int64_t) end <= 1, L"the stop bit ends at the row's cycle");
        }


        TEST_METHOD (TheControlLinesFollowTheLineLevels)
        {
            std::vector<CommLane>  lanes;
            Byte                   on    = IoEventLog::kLineDtr | IoEventLog::kLineRts;



            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialLines, 20'000, 0, on),
                                      MakeSerial (IoEventKind::SerialLines, 40'000, 0, 0) }, 0, kStart, kEnd, lanes);

            Assert::IsTrue (LaneTip (lanes, CommGraph::kDtr, 30'000).ends_with (L"DTR: on"));
            Assert::IsTrue (LaneTip (lanes, CommGraph::kDtr, 50'000).ends_with (L"DTR: off"));
            Assert::IsTrue (LaneTip (lanes, CommGraph::kCts, 30'000).ends_with (L"CTS: off"));
        }


        TEST_METHOD (AnotherPortsRowsAreLeftOut)
        {
            std::vector<CommLane>  lanes;
            IoLogRow               row   = MakeSerial (IoEventKind::SerialSent, 20'000, 'A', 0);



            row.event.chip = 1;
            CommGraph::BuildSerial ({ row }, 0, kStart, kEnd, lanes);

            Assert::IsTrue (lanes[CommGraph::kTxd].segments.empty());
        }


        //  Drawn at 96 DPI across 1,000 pixels of plot: $55 sent over the
        //  span's ten bit times has an edge at each bit that changes the
        //  level, and the tip halfway across the start bit lists it.
        TEST_METHOD (TheGraphDrawsEachEdgeAndTipsTheBitUnderThePointer)
        {
            constexpr float        kPlot   = 1000.0f;
            CassoTheme             theme   = CassoTheme::MakeSkeuomorphic();
            CommSignalGraph        graph;
            MockDxuiPainter        painter;
            MockDxuiTextRenderer   text;
            DxuiDpiScaler          scaler;
            std::vector<CommLane>  lanes;
            std::wstring           tip;
            uint64_t               start   = 20'000;
            uint64_t               end     = start + (uint64_t) std::llround (10.0 * PerBit());
            uint32_t               txd     = CommSignalGraph::GetLaneColor (CommGraph::kTxd);
            size_t                 edges   = 0;



            scaler.SetDpi (96);
            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialSent, start, 0x55, 0) }, 0, start, end, lanes);

            graph.SetLanes (lanes, std::vector<bool> (CommGraph::kSerialLaneCount, true), start, end, false);
            graph.Layout (RECT { 0, 0, CommSignalGraph::kLabelDip + (LONG) kPlot, graph.GetHeightDip() }, scaler);
            graph.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                edges += (call.kind == RecordedPaintKind::DrawLine && call.argb == txd && call.width < 0.5f && call.height > 0.0f) ? 1 : 0;
            }

            Assert::AreEqual ((size_t) 10, edges, L"start, the eight alternating data bits, and back to mark for the stop bit");

            Assert::IsTrue (graph.TryGetTipAt (POINT { CommSignalGraph::kLabelDip + (LONG) (kPlot / 20.0f), 2 }, tip));
            Assert::IsTrue (tip.find (L"TxD: space, start bit of $55") != std::wstring::npos, tip.c_str());
            Assert::IsFalse (graph.TryGetTipAt (POINT { 2, 2 }, tip), L"none over the lane names");
        }


        //  Sent is warmer than received: more red than blue, and the other
        //  way round.
        TEST_METHOD (SentIsWarmAndReceivedIsCool)
        {
            auto  getWarmth = [] (uint32_t argb) { return (int) ((argb >> 16) & 0xFF) - (int) (argb & 0xFF); };



            Assert::IsTrue (getWarmth (CommSignalGraph::GetSentColor())     > 0);
            Assert::IsTrue (getWarmth (CommSignalGraph::GetReceivedColor()) < 0);
        }


        //  A cycle's time is worked out from the row nearest the span's start,
        //  and a span is a time, with its bit times at a known baud rate.
        TEST_METHOD (TheGraphsUnitsAreTimes)
        {
            constexpr uint64_t     kWallTime = 133'500'000'000'000'000;
            constexpr uint64_t     kSecond   = 10'000'000;
            IoLogRow               near_     = MakeSerial (IoEventKind::SerialSent, kStart, 'A', 0);
            IoLogRow               far_      = MakeSerial (IoEventKind::SerialSent, kStart + 50 * CommGraph::kCpuClockHz, 'A', 0);
            CommTimeScale          scale;
            std::vector<CommLane>  lanes;



            near_.wallTime = kWallTime;
            far_.wallTime  = kWallTime + 500 * kSecond;
            scale          = CommGraph::FindTimeScale ({ near_, far_ }, false, 0, kStart, kEnd);

            Assert::AreEqual (EventLogText::FormatTime (kWallTime + kSecond), CommGraph::FormatTime (kStart + CommGraph::kCpuClockHz, scale));
            Assert::AreEqual (Acia6551::GetBaudRate (near_.event.control & Acia6551::kControlBaudMask), scale.baud);
            Assert::IsTrue   (CommGraph::FormatTime (kStart, CommTimeScale()).empty(), L"no row with a time");

            Assert::AreEqual (std::wstring (L"2.00 s"),                        CommGraph::FormatSpan (2 * CommGraph::kCpuClockHz, CommTimeScale()));
            Assert::AreEqual (std::wstring (L"19.6 ms"),                       CommGraph::FormatSpan (20'000, CommTimeScale()));
            Assert::AreEqual (std::wstring (L"100.0 ms, 960 bits at 9600 baud"), CommGraph::FormatSpan (CommGraph::kCpuClockHz / 10, { {}, 9600.0 }));

            Assert::AreEqual (std::wstring (L"2 min 5 s"), CommGraph::FormatSpan (125 * (uint64_t) CommGraph::kCpuClockHz, CommTimeScale()));
            Assert::AreEqual (std::wstring (L"1 h 1 min"), CommGraph::FormatSpan (3661 * (uint64_t) CommGraph::kCpuClockHz, { {}, 9600.0 }), L"with no bit times for so long");

            CommGraph::BuildSerial ({ near_ }, 0, kStart, kEnd, lanes);
            Assert::IsTrue (CommGraph::GetTip (lanes, {}, kStart, scale).starts_with (EventLogText::FormatTime (kWallTime) + L", cycle "));
        }


        //  The pointer's line crosses every lane, and is gone once the pointer
        //  is. In the tip, a line that is on is in its color in the graph, and
        //  one that is off or at rest is dimmed.
        TEST_METHOD (ThePointersLineCrossesTheLanesAndTheTipColorsWhatIsOn)
        {
            CassoTheme             theme   = CassoTheme::MakeSkeuomorphic();
            CommSignalGraph        graph;
            DxuiDpiScaler          scaler;
            std::vector<CommLane>  lanes;
            std::vector<uint32_t>  colors;
            int                    x       = CommSignalGraph::kLabelDip + 500;
            auto                   count   = [&]
            {
                MockDxuiPainter        painter;
                MockDxuiTextRenderer   text;



                graph.Paint (painter, text, theme);

                return std::ranges::count_if (painter.Calls(), [&] (const RecordedPaintCall & call)
                {
                    return call.kind == RecordedPaintKind::FillRect && call.argb == theme.PlayheadHoverLine() && call.x == (float) x &&
                           call.y == 0.0f && call.height == (float) (CommGraph::kSerialLaneCount * CommSignalGraph::kLaneDip);
                });
            };



            scaler.SetDpi (96);
            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialLines, kStart - 5'000, 0, IoEventLog::kLineDtr) }, 0, kStart, kEnd, lanes);

            graph.SetLanes (lanes, std::vector<bool> (CommGraph::kSerialLaneCount, true), kStart, kEnd, false);
            graph.Layout (RECT { 0, 0, CommSignalGraph::kLabelDip + 1000, graph.GetHeightDip() }, scaler);

            Assert::AreEqual ((ptrdiff_t) 0, count());
            Assert::IsTrue   (graph.SetPointer (x));
            Assert::IsFalse  (graph.SetPointer (x), L"no move, no repaint");
            Assert::AreEqual ((ptrdiff_t) 1, count());
            Assert::IsTrue   (graph.SetPointer (std::nullopt));
            Assert::AreEqual ((ptrdiff_t) 0, count());

            colors = graph.GetTipColors (POINT { x, 2 }, theme);

            Assert::AreEqual ((size_t) CommGraph::kSerialLaneCount + 1, colors.size(), L"the cycle, then each lane");
            Assert::AreEqual (0u, colors[0]);
            Assert::AreEqual (CommSignalGraph::GetDimmedTipColor (theme), colors[1 + CommGraph::kTxd], L"no byte is being sent");
            Assert::AreEqual (CommSignalGraph::GetDimmedTipColor (theme), colors[1 + CommGraph::kRts], L"RTS is off");
            Assert::AreNotEqual (CommSignalGraph::GetDimmedTipColor (theme), colors[1 + CommGraph::kDtr], L"DTR is on");
        }


        //  In each theme, the colors of the lines that are on can be read on
        //  the tip. A dimmed line can too, at well under the contrast of the
        //  tip's text.
        TEST_METHOD (TheTipsColorsCanBeReadInEveryTheme)
        {
            for (const CassoTheme & theme : { CassoTheme::MakeSkeuomorphic(), CassoTheme::MakeDarkModern(), CassoTheme::MakeRetroTerminal(), CassoTheme::MakePhosphor() })
            {
                CommSignalGraph        graph;
                DxuiDpiScaler          scaler;
                std::vector<CommLane>  lanes;
                std::vector<uint32_t>  colors;
                float                  off     = DxuiColor::ComputeContrastRatio (CommSignalGraph::GetDimmedTipColor (theme), theme.TooltipBackground());



                scaler.SetDpi (96);
                CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialLines, kStart - 5'000, 0, 0xFF) }, 0, kStart, kEnd, lanes);

                graph.SetLanes (lanes, std::vector<bool> (CommGraph::kSerialLaneCount, true), kStart, kEnd, false);
                graph.Layout (RECT { 0, 0, CommSignalGraph::kLabelDip + 1000, graph.GetHeightDip() }, scaler);

                colors = graph.GetTipColors (POINT { CommSignalGraph::kLabelDip + 500, 2 }, theme);

                for (size_t lane = CommGraph::kRts; lane < CommGraph::kSerialLaneCount; lane++)
                {
                    Assert::IsTrue (DxuiColor::ComputeContrastRatio (colors[1 + lane], theme.TooltipBackground()) >= 4.5f, L"a line that is on");
                }

                Assert::IsTrue (off >= 3.0f, L"a dimmed line can be read");
                Assert::IsTrue (off < 0.6f * DxuiColor::ComputeContrastRatio (theme.TooltipForeground(), theme.TooltipBackground()), L"and is dimmer than the tip's text");
            }
        }


        //  $00 sent is nine space bits in a row and a mark stop bit: one edge
        //  down at the start bit and one up at the stop bit, with no return
        //  to mark between the space bits.
        TEST_METHOD (BitsOfOneLevelInARowDrawNoEdgesBetweenThem)
        {
            CassoTheme             theme   = CassoTheme::MakeSkeuomorphic();
            CommSignalGraph        graph;
            MockDxuiPainter        painter;
            MockDxuiTextRenderer   text;
            DxuiDpiScaler          scaler;
            std::vector<CommLane>  lanes;
            uint64_t               start   = 20'000;
            uint64_t               end     = start + (uint64_t) std::llround (12.0 * PerBit());
            uint32_t               txd     = CommSignalGraph::GetLaneColor (CommGraph::kTxd);
            size_t                 edges   = 0;



            scaler.SetDpi (96);
            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialSent, start + (uint64_t) PerBit(), 0x00, 0) }, 0, start, end, lanes);

            graph.SetLanes (lanes, std::vector<bool> (CommGraph::kSerialLaneCount, true), start, end, false);
            graph.Layout (RECT { 0, 0, CommSignalGraph::kLabelDip + 1000, graph.GetHeightDip() }, scaler);
            graph.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                edges += (call.kind == RecordedPaintKind::DrawLine && call.argb == txd && call.width < 0.5f && call.height > 0.0f) ? 1 : 0;
            }

            Assert::AreEqual ((size_t) 2, edges, L"down at the start bit, up at the stop bit");
        }


        //  DTR turned on before the span and left on draws one level line
        //  across the plot, with no edge at either end of it.
        TEST_METHOD (ALineOnAcrossTheSpanHasNoEdgeAtItsEnds)
        {
            CassoTheme             theme   = CassoTheme::MakeSkeuomorphic();
            CommSignalGraph        graph;
            MockDxuiPainter        painter;
            MockDxuiTextRenderer   text;
            DxuiDpiScaler          scaler;
            std::vector<CommLane>  lanes;
            uint32_t               dtr     = CommSignalGraph::GetLaneColor (CommGraph::kDtr);
            size_t                 edges   = 0;
            size_t                 levels  = 0;



            scaler.SetDpi (96);
            CommGraph::BuildSerial ({ MakeSerial (IoEventKind::SerialLines, kStart - 5'000, 0, IoEventLog::kLineDtr) }, 0, kStart, kEnd, lanes);

            graph.SetLanes (lanes, std::vector<bool> (CommGraph::kSerialLaneCount, true), kStart, kEnd, false);
            graph.Layout (RECT { 0, 0, CommSignalGraph::kLabelDip + 1000, graph.GetHeightDip() }, scaler);
            graph.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.kind == RecordedPaintKind::DrawLine && call.argb == dtr)
                {
                    edges  += (call.width  < 0.5f && call.height > 0.0f) ? 1 : 0;
                    levels += (call.height < 0.5f && call.width  > 0.0f) ? 1 : 0;
                }
            }

            Assert::AreEqual ((size_t) 0, edges,  L"the line was on before the span and stays on");
            Assert::AreEqual ((size_t) 1, levels, L"one level line across the plot");
        }


        TEST_METHOD (ASocketsLaneHasItsStatesAndTotals)
        {
            std::vector<CommLane>  lanes;
            IoLogRow               open;
            IoLogRow               connected;
            IoLogRow               sent;



            open.event      = { .cycle = 20'000, .kind = IoEventKind::SocketState, .chip = 0, .reg = W5100Registers::kSockClosed, .value = W5100Registers::kSockInit };
            connected.event = { .cycle = 30'000, .kind = IoEventKind::SocketState, .chip = 0, .reg = W5100Registers::kSockInit,   .value = W5100Registers::kSockEstablished };
            sent.event      = { .cycle = 40'000, .kind = IoEventKind::SocketSent,  .chip = 0, .length = 5 };

            CommGraph::BuildNetwork ({ open, connected, sent }, kStart, kEnd, lanes);

            Assert::AreEqual ((size_t) CommGraph::kSocketCount, lanes.size());
            Assert::IsTrue   (LaneTip (lanes, 0, 15'000).ends_with (L"Socket 0: closed"));
            Assert::IsTrue   (LaneTip (lanes, 0, 25'000).ends_with (L"Socket 0: TCP, open"));
            Assert::IsTrue   (LaneTip (lanes, 0, 45'000).ends_with (L"Socket 0: TCP, connected; 5 bytes sent, 0 received"));
            Assert::AreEqual ((size_t) 1, lanes[0].marks.size());
        }


        //  A connection to an address from a DNS answer has the name the program
        //  looked up, and one to another address has the address.
        TEST_METHOD (ASocketsLaneHasTheHostAndPort)
        {
            using R = W5100Registers;

            static constexpr Byte  kAnswer[] = { 10, 0, 2, 3, 0, 53, 0, 47,
                                                 0, 1, 0x81, 0x80, 0, 1, 0, 1, 0, 0, 0, 0,
                                                 3, 'b', 'b', 's', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1,
                                                 0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 93, 184, 215, 14 };
            std::vector<CommLane>  lanes;
            std::vector<IoLogRow>  rows (7);



            rows[0].event = { .cycle = 11'000, .kind = IoEventKind::SocketReceived, .chip = 3, .length = (uint16_t) std::size (kAnswer) };
            rows[0].data  = std::make_shared<std::vector<Byte>> (std::begin (kAnswer), std::end (kAnswer));
            rows[1].event = { .cycle = 20'000, .kind = IoEventKind::NetworkCommand, .chip = 0, .reg = R::kProtocolTcp, .value = R::kCmdConnect, .length = 80, .block = 0x5DB8D70E };
            rows[2].event = { .cycle = 20'000, .kind = IoEventKind::SocketState,    .chip = 0, .reg = R::kSockInit,    .value = R::kSockEstablished };
            rows[3].event = { .cycle = 21'000, .kind = IoEventKind::NetworkCommand, .chip = 1, .reg = R::kProtocolTcp, .value = R::kCmdConnect, .length = 23, .block = 0x0A000202 };
            rows[4].event = { .cycle = 21'000, .kind = IoEventKind::SocketState,    .chip = 1, .reg = R::kSockInit,    .value = R::kSockSynSent };
            rows[5].event = { .cycle = 22'000, .kind = IoEventKind::NetworkCommand, .chip = 2, .reg = R::kProtocolUdp, .value = R::kCmdOpen, .length = 68 };
            rows[6].event = { .cycle = 22'000, .kind = IoEventKind::SocketState,    .chip = 2, .reg = R::kSockClosed,  .value = R::kSockUdp };

            CommGraph::BuildNetwork (rows, kStart, kEnd, lanes);

            Assert::AreEqual (std::wstring (L"Socket 0: bbs.example.com:80"), lanes[0].label);
            Assert::AreEqual (std::wstring (L"Socket 1: 10.0.2.2:23"),        lanes[1].label);
            Assert::AreEqual (std::wstring (L"Socket 2: port 68"),            lanes[2].label);
            Assert::AreEqual (std::wstring(),                                 lanes[3].label);

            Assert::IsTrue (LaneTip (lanes, 0, 15'000).ends_with (L"Socket 0: TCP, open"), L"before the connection");
            Assert::IsTrue (LaneTip (lanes, 0, 25'000).ends_with (L"Socket 0: TCP, connected, bbs.example.com:80"));
            Assert::IsTrue (LaneTip (lanes, 1, 25'000).ends_with (L"Socket 1: TCP, connecting, 10.0.2.2:23"));
        }
    };
}
