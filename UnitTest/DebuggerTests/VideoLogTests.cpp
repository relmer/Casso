#include "Pch.h"

#include "DebuggerTests/OperandTipWindow.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"
#include "Ui/Debugger/Panes/IoLogPane.h"
#include "Ui/Debugger/Panes/LogOverview.h"
#include "Ui/Debugger/Panes/VideoFrameView.h"
#include "Ui/Debugger/Panes/VideoGraphPart.h"
#include "Ui/Debugger/Panes/VideoLogRuns.h"
#include "Ui/Debugger/Panes/VideoLogText.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace OperandResultTipTests;





namespace VideoLogTests
{
    static constexpr uint32_t  kFrame = VideoTiming::kCyclesPerFrame;
    static constexpr uint32_t  kLine  = VideoTiming::kCyclesPerScanline;


    static IoLogRow  MakeRow (uint32_t frame, uint32_t cycleInFrame, Word instruction, uint16_t before, uint16_t after)
    {
        IoLogRow  row;



        row.cycle              = (uint64_t) frame * kFrame + cycleInFrame;
        row.position           = row.cycle;
        row.event.cycle        = row.cycle;
        row.event.cycleInFrame = cycleInFrame;
        row.event.scanline     = cycleInFrame / kLine;
        row.event.cycleInLine  = cycleInFrame % kLine;
        row.event.kind         = IoEventKind::VideoMode;
        row.event.address      = 0xC050;
        row.event.block        = instruction;
        row.event.turnedOn     = (uint16_t) (after & ~before);
        row.event.turnedOff    = (uint16_t) (before & ~after);
        row.event.length       = after;
        row.event.control      = 1;

        return row;
    }


    static IoLogRow  MakeRead (uint32_t frame, uint32_t cycleInFrame, IoEventKind kind, Byte value)
    {
        IoLogRow  row = MakeRow (frame, cycleInFrame, 0x0900, IoEventLog::kText, IoEventLog::kText);



        row.event.kind    = kind;
        row.event.address = (kind == IoEventKind::VblRead) ? IoEventLog::kVblSwitch : IoEventLog::kDisplayFirst;
        row.event.value   = value;
        row.event.control = 0;

        return row;
    }


    //  Hi-res from scanline 0 and text from scanline 160, in each frame.
    static std::vector<IoLogRow>  MakeSplit (uint32_t frames)
    {
        std::vector<IoLogRow>  rows;



        for (uint32_t frame = 1; frame <= frames; frame++)
        {
            rows.push_back (MakeRow (frame, 10 + frame % 5, 0x0800, IoEventLog::kText,  IoEventLog::kHires));
            rows.back().event.code = { 0x8D, 0x57, 0xC0 };
            rows.push_back (MakeRow (frame, 160 * kLine,    0x0810, IoEventLog::kHires, IoEventLog::kText));
        }

        return rows;
    }


    static std::vector<std::wstring>  GetColumn (const IoLogPane & pane, size_t column)
    {
        std::vector<std::wstring>        texts;
        std::vector<DxuiListView::Cell>  cells;



        for (size_t i = 0; i < pane.GetView().size(); i++)
        {
            pane.ProvideRow ((int) i, cells);
            texts.push_back (cells[column].text);
        }

        return texts;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  VideoLogTests
    //
    //  The video log's columns, its rows that repeat in every frame, its
    //  graph and its picture of a frame.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (VideoLogTests)
    {
    public:

        TEST_METHOD (TheModeIsInTheScreensWords)
        {
            using L = IoEventLog;



            Assert::AreEqual (std::wstring (L"Text"),                              VideoLogText::GetMode (L::kText | L::kHires | L::kMixed));
            Assert::AreEqual (std::wstring (L"Text, 80 columns, page 2"),          VideoLogText::GetMode (L::kText | L::k80Col | L::kPage2));
            Assert::AreEqual (std::wstring (L"Lo-res"),                            VideoLogText::GetMode (0));
            Assert::AreEqual (std::wstring (L"Hi-res with text"),                  VideoLogText::GetMode (L::kHires | L::kMixed));
            Assert::AreEqual (std::wstring (L"Hi-res"),                            VideoLogText::GetMode (L::kHires | L::kDhires), L"double hi-res needs 80COL");
            Assert::AreEqual (std::wstring (L"Double hi-res"),                     VideoLogText::GetMode (L::kHires | L::kDhires | L::k80Col));
            Assert::AreEqual (std::wstring (L"Double lo-res with text, 80 columns"), VideoLogText::GetMode (L::kDhires | L::k80Col | L::kMixed));
        }


        TEST_METHOD (TheBeamIsInThePictureOrTheBlanking)
        {
            Assert::AreEqual (std::wstring (L"Horizontal blanking"), std::wstring (VideoLogText::GetBeam (0,   24)));
            Assert::AreEqual (std::wstring (L"In the picture"),      std::wstring (VideoLogText::GetBeam (191, 25)));
            Assert::AreEqual (std::wstring (L"Vertical blanking"),   std::wstring (VideoLogText::GetBeam (192, 25)));
        }


        TEST_METHOD (AChangeInEveryFrameIsOneRun)
        {
            std::vector<IoLogRow>  rows = MakeSplit (10);
            VideoLogRuns           runs;



            Assert::IsFalse  (runs.Build (rows, UINT64_MAX, true), L"every row is new");
            Assert::AreEqual ((size_t) 10, runs.GetCount (0));
            Assert::AreEqual ((size_t) 10, runs.GetCount (1), L"the second change is a separate run");
            Assert::AreEqual ((size_t) 0,  runs.GetFirst (18));
            Assert::AreEqual ((size_t) 1,  runs.GetFirst (19));

            rows.push_back (MakeRow (11, 12, 0x0800, IoEventLog::kText, IoEventLog::kHires));

            Assert::IsTrue   (runs.Build (rows, UINT64_MAX, false), L"the count of a row already in the list changed");
            Assert::AreEqual ((size_t) 11, runs.GetCount (0));
        }


        TEST_METHOD (AFrameWithoutTheChangeEndsItsRun)
        {
            std::vector<IoLogRow>  rows = MakeSplit (3);
            VideoLogRuns           runs;



            rows.push_back (MakeRow (5, 12, 0x0800, IoEventLog::kText, IoEventLog::kHires));
            rows.push_back (MakeRow (6, 12, 0x0820, IoEventLog::kText, IoEventLog::kHires));
            rows.push_back (MakeRow (7, 12 + 5 * kLine, 0x0820, IoEventLog::kText, IoEventLog::kHires));

            (void) runs.Build (rows, UINT64_MAX, true);

            Assert::IsTrue (runs.IsFirst (6), L"a frame between");
            Assert::IsTrue (runs.IsFirst (7), L"another instruction");
            Assert::IsTrue (runs.IsFirst (8), L"another place on the screen");
        }


        //  One instruction in a loop can make the same change twice on one
        //  scanline, and each is in its run in the next frame.
        TEST_METHOD (TwoOfTheSameChangeOnAScanlineAreTwoRuns)
        {
            std::vector<IoLogRow>  rows;
            VideoLogRuns           runs;



            for (uint32_t frame = 1; frame <= 4; frame++)
            {
                rows.push_back (MakeRow (frame, 100 * kLine + 5,  0x0800, IoEventLog::kText, IoEventLog::kHires));
                rows.push_back (MakeRow (frame, 100 * kLine + 25, 0x0800, IoEventLog::kText, IoEventLog::kHires));
            }

            (void) runs.Build (rows, UINT64_MAX, true);

            Assert::AreEqual ((size_t) 4, runs.GetCount (0));
            Assert::AreEqual ((size_t) 4, runs.GetCount (1));
        }


        //  The first read of the VBL switch after a keyframe has no row, and
        //  its frame is in the run's count.
        TEST_METHOD (AFrameWithNoRowForItsReadIsCounted)
        {
            std::vector<IoLogRow>  rows;
            VideoLogRuns           runs;



            for (uint32_t frame : { 1, 2, 4, 5 })
            {
                rows.push_back (MakeRead (frame, 192 * kLine + frame, IoEventKind::VblRead, 0));
            }

            (void) runs.Build (rows, UINT64_MAX, true);
            Assert::AreEqual ((size_t) 0, runs.GetFirst (3));
            Assert::AreEqual ((size_t) 5, runs.GetCount (0));
        }


        TEST_METHOD (RowsAfterTheMachinesPositionAreNotCounted)
        {
            std::vector<IoLogRow>  rows = MakeSplit (10);
            VideoLogRuns           runs;



            (void) runs.Build (rows, 5 * (uint64_t) kFrame, true);
            Assert::AreEqual ((size_t) 4, runs.GetCount (0));
        }


        TEST_METHOD (AFramesModesCoverItWithNoGap)
        {
            using Span = VideoFrameModes::Span;

            std::vector<IoLogRow>  rows   = MakeSplit (3);
            std::vector<Span>      spans  = VideoFrameModes::Build (rows, 3, UINT64_MAX);
            std::vector<Span>      wanted = { { 0, 12, IoEventLog::kText, 1 }, { 12, 160 * kLine, IoEventLog::kHires, 2 }, { 160 * kLine, kFrame, IoEventLog::kText, 3 } };



            Assert::IsTrue   (spans == wanted, L"text until the first change, from either of the frame's rows");
            Assert::AreEqual ((int) IoEventLog::kHires, (int) VideoFrameModes::Find (spans, 100 * kLine)->modeBits);
            Assert::IsTrue   (VideoFrameModes::Build (rows, 3, rows[2].position).empty(), L"the row is after the machine's position");
        }


        //  Each part of the picture has a tip: a mode's band and what turned it
        //  on, a thin band beside the pointer, the blanking, and the mark.
        TEST_METHOD (EachPartOfThePictureHasATip)
        {
            VideoFrameView         view;
            VideoFrameView::Frame  frame;
            DxuiDpiScaler          scaler;
            std::wstring           tip;
            RECT                   bounds = { 0, 0, 650, 262 + VideoFrameView::kCaptionDip };



            frame.spans   = { { 0, 100 * kLine, IoEventLog::kText }, { 100 * kLine, 101 * kLine, 0 }, { 101 * kLine, kFrame, IoEventLog::kHires } };
            frame.changes = { L"", L"", L"Turned on by STA $C057 at $0800" };
            frame.mark    = 20 * kLine + 40;
            frame.time    = L"12:00:00.000";
            scaler.SetDpi (96);
            view.Layout   (bounds, scaler);
            view.SetFrame (frame);

            Assert::IsTrue  (view.TryGetTipAt ({ 500, 150 }, tip));
            Assert::IsTrue  (tip.starts_with (L"Hi-res\nScanline 101, cycle 0 to scanline 261, cycle 64: "), tip.c_str());
            Assert::IsTrue  (tip.contains (L"Turned on by STA $C057 at $0800"), tip.c_str());
            Assert::IsTrue  (tip.contains (L"Pointer: scanline 150, cycle 50"), tip.c_str());
            Assert::IsFalse (tip.contains (L"Also here"), tip.c_str());

            Assert::IsTrue  (view.TryGetTipAt ({ 500, 103 }, tip));
            Assert::IsTrue  (tip.contains (L"Also here, too thin to point to: Lo-res"), tip.c_str());

            Assert::IsTrue  (view.TryGetTipAt ({ 100, 150 }, tip));
            Assert::IsTrue  (tip.starts_with (L"Horizontal blanking"), tip.c_str());
            Assert::IsTrue  (view.TryGetTipAt ({ 100, 230 }, tip));
            Assert::IsTrue  (tip.starts_with (L"Vertical blanking"), tip.c_str());
            Assert::IsTrue  (view.TryGetTipAt ({ 500, 20 }, tip));
            Assert::IsTrue  (tip.starts_with (L"The beam at the selected row\nScanline 20, cycle 40: in the picture"), tip.c_str());
        }


        //  A switch's line is the same wherever the row the graph is read from
        //  is, and a reset ends it.
        TEST_METHOD (AResetDoesntCutTheLanesShort)
        {
            constexpr size_t       kText = 0;
            std::vector<IoLogRow>  rows  = MakeSplit (3);
            std::vector<CommLane>  lanes;
            IoLogRow               reset;
            uint64_t               first = (uint64_t) kFrame;
            uint64_t               last  = 5 * (uint64_t) kFrame;



            reset.kind        = DebugLogRowKind::Reset;
            reset.position    = 2 * (uint64_t) kFrame - 5;
            reset.cycle       = reset.position;
            reset.event.cycle = reset.position;
            rows.insert (rows.begin() + 2, reset);

            VideoGraphPart::BuildLanes (rows, UINT64_MAX, first, last, lanes);

            Assert::IsNotNull (CommGraph::FindSegment (lanes[kText], first + 170 * kLine),     L"before the reset");
            Assert::IsNotNull (CommGraph::FindSegment (lanes[kText], 3 * first + 170 * kLine), L"after it");
            Assert::IsNotNull (CommGraph::FindSegment (lanes[kText], last - 1),                L"up to the end");
        }


        TEST_METHOD (EachSwitchHasALane)
        {
            constexpr size_t       kText  = 0;
            constexpr size_t       kHires = 3;
            std::vector<IoLogRow>  rows   = MakeSplit (3);
            std::vector<CommLane>  lanes;
            uint64_t               first  = 2 * (uint64_t) kFrame;
            uint64_t               last   = 3 * (uint64_t) kFrame;



            VideoGraphPart::BuildLanes (rows, UINT64_MAX, first, last, lanes);

            Assert::AreEqual ((size_t) 8, lanes.size());
            Assert::AreEqual (std::wstring (L"TEXT"),  lanes[kText].name);
            Assert::AreEqual (std::wstring (L"HIRES"), lanes[kHires].name);

            Assert::IsNotNull (CommGraph::FindSegment (lanes[kText],  first + 5),            L"on from the frame before");
            Assert::IsNull    (CommGraph::FindSegment (lanes[kText],  first + 100 * kLine));
            Assert::IsNotNull (CommGraph::FindSegment (lanes[kHires], first + 100 * kLine));
            Assert::IsNotNull (CommGraph::FindSegment (lanes[kText],  first + 200 * kLine));
        }


        //  A frame with no change in it has the mode after the last one, and
        //  one before the log's first change has the mode before it.
        TEST_METHOD (AnyCycleHasItsFramesModes)
        {
            std::vector<IoLogRow>               rows  = MakeSplit (3);
            uint64_t                            start = 0;
            std::vector<VideoFrameModes::Span>  spans = VideoFrameModes::BuildAt (rows, 2 * kFrame + 100, UINT64_MAX, start);



            Assert::AreEqual ((size_t) 3,     spans.size());
            Assert::AreEqual (2 * (uint64_t) kFrame, start);

            spans = VideoFrameModes::BuildAt (rows, 2 * kFrame + 1, UINT64_MAX, start);
            Assert::AreEqual ((size_t) 3,     spans.size(), L"before the frame's first change");

            spans = VideoFrameModes::BuildAt (rows, 9 * kFrame + 100, UINT64_MAX, start);
            Assert::AreEqual ((size_t) 1,     spans.size());
            Assert::AreEqual (IoEventLog::kText, spans[0].modeBits);
            Assert::AreEqual (9 * (uint64_t) kFrame, start);

            spans = VideoFrameModes::BuildAt (rows, 100, UINT64_MAX, start);
            Assert::AreEqual ((size_t) 1,     spans.size());
            Assert::AreEqual (IoEventLog::kText, spans[0].modeBits);
            Assert::AreEqual ((uint64_t) 0,   start);

            Assert::IsTrue (VideoFrameModes::BuildAt ({}, 100, UINT64_MAX, start).empty());
        }


        TEST_METHOD (TheListHasEachRepeatWhenItsRowIsOpened)
        {
            DxuiListView                     list;
            IoLogPane                        pane (&list, [] (const DebugLogRequest &) {}, true);
            IoLogDelta                       delta;
            std::vector<DxuiListView::Cell>  cells;



            pane.Configure();
            pane.SetSymbolFn ([] (Word address) { return (address == 0x0800) ? std::wstring (L"SPLIT") : std::wstring(); });

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = MakeSplit (5);

            pane.Apply (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the start row and the two changes");
            Assert::AreEqual (std::wstring (L"5 frames"),            GetColumn (pane, IoLogPane::kRepeats)[1]);
            Assert::AreEqual (std::wstring (L"Hi-res"),              GetColumn (pane, IoLogPane::kMode)[1]);
            Assert::AreEqual (std::wstring (L"$0800 SPLIT"),         GetColumn (pane, IoLogPane::kPc)[1]);
            Assert::AreEqual (std::wstring (L"STA $C057"),           GetColumn (pane, IoLogPane::kInstruction)[1]);
            Assert::AreEqual (std::wstring (L"$0810"),               GetColumn (pane, IoLogPane::kPc)[2]);
            Assert::AreEqual (std::wstring(),                        GetColumn (pane, IoLogPane::kInstruction)[2], L"no bytes in the entry");
            Assert::AreEqual (std::wstring (L"Horizontal blanking"), GetColumn (pane, IoLogPane::kBeam)[1]);

            pane.ProvideRow (1, cells);
            Assert::IsTrue (cells[IoLogPane::kRepeats].twisty == DxuiListView::Cell::Twisty::Collapsed);

            pane.OpenRepeats (1, true);
            pane.Refresh();
            Assert::AreEqual ((size_t) 8, pane.GetView().size(), L"and the first one's five");

            pane.ProvideRow (1, cells);
            Assert::IsTrue (cells[IoLogPane::kRepeats].twisty == DxuiListView::Cell::Twisty::Expanded);

            pane.ProvideRow (2, cells);
            Assert::IsTrue   (cells[IoLogPane::kRepeats].twisty == DxuiListView::Cell::Twisty::None);
            Assert::AreEqual (std::wstring(), cells[IoLogPane::kRepeats].text, L"the first of the five is one frame");

            pane.OpenRepeats (3, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"closed from one of the repeats");

            pane.SetRepeatsShown (true);
            pane.Refresh();
            Assert::AreEqual ((size_t) 11, pane.GetView().size());

            pane.ProvideRow (1, cells);
            Assert::IsTrue (cells[IoLogPane::kRepeats].twisty == DxuiListView::Cell::Twisty::None, L"nothing left to open");
        }


        //  As the machine runs: a new frame's rows add to the counts and add no rows.
        TEST_METHOD (NewFramesAddToTheCounts)
        {
            DxuiListView           list;
            IoLogPane              pane (&list, [] (const DebugLogRequest &) {}, true);
            IoLogDelta             delta;
            IoLogDelta             next;
            std::vector<IoLogRow>  rows = MakeSplit (6);



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer.assign (rows.begin(), rows.begin() + 10);
            next.newer.assign  (rows.begin() + 10, rows.end());

            pane.Apply (delta);
            pane.Refresh();
            Assert::IsFalse (pane.TakeCountChange());

            pane.Apply (next);
            pane.Refresh();
            Assert::IsTrue   (pane.TakeCountChange(), L"the list is painted again");
            Assert::IsFalse  (pane.TakeCountChange());
            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"6 frames"), GetColumn (pane, IoLogPane::kRepeats)[1]);
        }


        TEST_METHOD (TimingReadsAreRowsWhenTurnedOn)
        {
            DxuiListView               list;
            IoLogPane                  pane (&list, [] (const DebugLogRequest &) {}, true);
            IoLogDelta                 delta;
            std::vector<std::wstring>  events;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeRow (1, 10, 0x0800, IoEventLog::kText, IoEventLog::kHires), MakeRead (1, 192 * kLine + 2, IoEventKind::VblRead, 0x00),
                                MakeRead (2, 10, IoEventKind::BusRead, 0xA0) };

            pane.Apply (delta);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size());

            pane.SetReadsShown (true);
            pane.Refresh();
            events = GetColumn (pane, IoLogPane::kEvent);

            Assert::AreEqual ((size_t) 4, events.size());
            Assert::AreEqual (std::wstring (L"VBL switch read, bit 7 off"),             events[2]);
            Assert::AreEqual (std::wstring (L"Floating bus read in a loop, first value $A0"), events[3]);
            Assert::AreEqual (std::wstring (L"Text"), GetColumn (pane, IoLogPane::kMode)[2], L"the mode at the read");
        }


        TEST_METHOD (TheVideoLogsChoicesAreSaved)
        {
            DxuiListView  list;
            DxuiListView  otherList;
            IoLogPane     pane  (&list,      [] (const DebugLogRequest &) {}, true);
            IoLogPane     other (&otherList, [] (const DebugLogRequest &) {}, true);



            pane.Configure();
            other.Configure();

            Assert::IsFalse (pane.IsRepeatsShown());
            Assert::IsFalse (pane.IsReadsShown());

            pane.SetRepeatsShown (true);
            pane.SetReadsShown   (true);
            other.SetOptionsText (pane.GetOptionsText());

            Assert::IsTrue (other.IsRepeatsShown());
            Assert::IsTrue (other.IsReadsShown());
        }


        //  The pane in a window: the graph and the picture are over the list, the
        //  picture is of the selected row's frame with its change marked, and
        //  turning the graph off lets the list fill the pane.
        TEST_METHOD (TheGraphAndThePictureFollowTheSelectedRow)
        {
            constexpr RECT           kWindow = { 0, 0, 2800, 1400 };
            CassoTheme               theme   = CassoTheme::MakeSkeuomorphic();
            NullDebuggerWindowHost   host;
            TipWindow                window (theme, host);
            DxuiDpiScaler            scaler;
            IoLogController        * log     = nullptr;
            DxuiListView           * list    = nullptr;
            const CommLane         * lanes   = nullptr;
            DebugLogDeltas           deltas;
            IoLogDelta               delta;
            RECT                     graph   = {};
            RECT                     picture = {};
            RECT                     rows    = {};
            POINT                    middle  = {};
            std::wstring             tip;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout   (kWindow, scaler);
            window.ShowPane (DebuggerLayout::kVideoLog);
            window.Layout   (kWindow, scaler);

            log  = dynamic_cast<IoLogController *> (window.FindPaneForTest (DebuggerLayout::kVideoLog));
            list = log->GetLists().front();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = MakeSplit (200);
            deltas.GetIo (DebugLogKind::Video).push_back (delta);
            log->ApplyLogDeltas (deltas, true);

            graph   = log->GetGraphPart()->GetGraph().GetBounds();
            picture = log->GetGraphPart()->GetFrameView().GetBounds();
            rows    = list->GetBounds();

            Assert::IsTrue   (graph.right < picture.left && graph.top == picture.top + LogOverview::kHeightDip && graph.bottom == picture.bottom, L"beside each other");
            Assert::IsTrue   (rows.top >= graph.bottom && rows.left == graph.left && rows.right == picture.right, L"with the list under both");
            Assert::AreEqual ((size_t) 3, log->GetGraphPart()->GetFrameView().GetSpans().size(), L"the last whole frame with no row selected");
            Assert::IsFalse  (log->GetGraphPart()->GetFrameView().GetMark().has_value());

            //  With another row selected and the same time on the graph, the
            //  lanes aren't built again.
            lanes = log->GetGraphPart()->GetGraph().GetLanes().data();
            list->SetSelectedRow (2);
            log->ApplyLogDeltas (DebugLogDeltas(), true);
            Assert::IsTrue (lanes == log->GetGraphPart()->GetGraph().GetLanes().data());

            Assert::AreEqual (160 * kLine, log->GetGraphPart()->GetFrameView().GetMark().value_or (0));
            Assert::IsTrue   (log->GetGraphPart()->GetGraph().GetMarker() == std::optional<uint64_t> (kFrame + 160 * kLine));

            //  The frame at the pointer while it is on the graph, whose rows
            //  have no more in them than the frame's.
            (void) log->RouteContentMouse ({ .kind = DxuiMouseEventKind::Move, .positionDip = { (graph.left + graph.right) / 2, (graph.top + graph.bottom) / 2 } });
            Assert::AreEqual ((uint32_t) (log->GetGraphPart()->GetGraph().GetCycleAtX ((graph.left + graph.right) / 2) % kFrame), log->GetGraphPart()->GetFrameView().GetMark().value_or (0), L"the pointer's place in its frame");
            (void) log->RouteContentMouse ({ .kind = DxuiMouseEventKind::Leave });
            Assert::AreEqual (160 * kLine, log->GetGraphPart()->GetFrameView().GetMark().value_or (0), L"the selected row's again");

            middle = { (picture.left + picture.right) / 2, (picture.top + picture.bottom) / 2 };
            Assert::IsTrue (log->GetGraphPart()->GetFrameView().TryGetTipAt (middle, tip));
            Assert::IsTrue (tip.starts_with (L"Hi-res\nScanline 0, cycle 11 to scanline 159, cycle 64"), tip.c_str());

            list->SetSelectedRow (1);
            Assert::IsTrue   (list->AsControl().OnKey ({ DxuiKeyEventKind::Down, VK_RIGHT }));
            Assert::IsTrue   (list->GetRowCount() > 3);
            Assert::AreEqual (0, list->GetTopRow(), L"the opened row stays where it was");

            log->GetGraphPart()->Show (false);
            window.Layout (kWindow, scaler);

            Assert::IsFalse (log->GetGraphPart()->GetGraph().IsVisible());
            Assert::IsTrue  (list->GetBounds().top <= graph.top, L"the list has the graph's place");
        }
    };
}
