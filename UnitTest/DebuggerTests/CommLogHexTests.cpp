#include "Pch.h"

#include "DebuggerTests/OperandTipWindow.h"
#include "Devices/Acia6551.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/CommDataSplit.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommGraphSplit.h"
#include "Ui/Debugger/Panes/CommHexContent.h"
#include "Ui/Debugger/Panes/CommLogController.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace OperandResultTipTests;





namespace CommLogHexTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RepaintCountWindow
    //
    //  The debugger window, counting the times it is to be drawn again.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class RepaintCountWindow : public TipWindow
    {
    public:
        using TipWindow::TipWindow;

        void  Repaint() override { repaints++; }

        int  repaints = 0;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SerialLogWindow
    //
    //  A debugger window with the serial log open and laid out. The log's
    //  bytes are added a line at a time, kLineCycles apart.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class SerialLogWindow
    {
    public:
        static constexpr uint64_t  kLineCycles = 1'000'000;
        static constexpr uint64_t  kByteCycles = 1'000;
        static constexpr int       kCellWidth  = 8;
        static constexpr int       kCellHeight = 16;
        static constexpr int       kFirstRow   = 1;             // the first row with bytes, under the one about history
        static constexpr RECT      kWindow     = { 0, 0, 1400, 1000 };

        SerialLogWindow() : theme (CassoTheme::MakeSkeuomorphic()), window (theme, host)
        {
            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout   (kWindow, scaler);
            window.ShowPane (DebuggerLayout::kSerialLog);
            window.Layout   (kWindow, scaler);

            serial = dynamic_cast<CommLogController *> (window.FindPaneForTest (DebuggerLayout::kSerialLog));
            list   = serial->GetLists().front();

            //  Nothing has been drawn to measure a character.
            serial->GetHexView().SetCellSizeDip (kCellWidth, kCellHeight);
            window.Layout (kWindow, scaler);
        }

        void  Add (IoEventKind kind, std::string_view bytes)
        {
            DebugLogDeltas  deltas;
            IoLogDelta      delta;



            line++;

            for (size_t i = 0; i < bytes.size(); i++)
            {
                IoLogRow  row;

                row.cycle       = line * kLineCycles + i * kByteCycles;
                row.position    = row.cycle;
                row.event.kind  = kind;
                row.event.cycle = row.cycle;
                row.event.value = (Byte) bytes[i];
                row.event.chip  = 2;
                delta.newer.push_back (row);
            }

            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            Apply (deltas);
        }

        void  Apply (const DebugLogDeltas & deltas = {}) { serial->ApplyLogDeltas (deltas, true); }

        //  The bytes in the hex view.
        std::string  GetHexText() const
        {
            const CommHexSource   & source = serial->GetHexContent().GetSource();
            std::vector<uint8_t>    bytes ((size_t) source.GetByteCount());



            source.ReadBytes (0, bytes);
            return std::string (bytes.begin(), bytes.end());
        }

        void  ZoomIn (int steps)
        {
            for (int i = 0; i < steps; i++)
            {
                serial->Zoom (true);
            }
        }

        POINT  GetGraphPoint (float part) const
        {
            RECT  bounds = serial->GetGraph().GetBounds();
            int   left   = bounds.left + CommSignalGraph::kLabelDip;



            return POINT { left + (int) ((float) (bounds.right - left) * part), bounds.top + 5 };
        }

        bool  Send (DxuiMouseEventKind kind, POINT at, DxuiMouseButton button = DxuiMouseButton::None, float notches = 0.0f, bool shift = false)
        {
            DxuiMouseEvent  ev;



            ev.kind        = kind;
            ev.button      = button;
            ev.positionDip = at;
            ev.wheelDelta  = notches;
            ev.shift       = shift;
            return window.OnMouse (ev);
        }

        void  Drag (float from, float to)
        {
            (void) Send (DxuiMouseEventKind::Down, GetGraphPoint (from), DxuiMouseButton::Left);
            (void) Send (DxuiMouseEventKind::Move, GetGraphPoint (to),   DxuiMouseButton::Left);
            (void) Send (DxuiMouseEventKind::Up,   GetGraphPoint (to),   DxuiMouseButton::Left);
        }

        void  Click (int id)
        {
            DxuiToolbar  * bar  = dynamic_cast<DxuiToolbar *> (serial->GetControls().back());
            RECT           rect = {};



            Assert::IsTrue (bar != nullptr && bar->TryGetEntryRect (id, rect));
            (void) Send    (DxuiMouseEventKind::Down, POINT { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 }, DxuiMouseButton::Left);
            (void) Send    (DxuiMouseEventKind::Up,   POINT { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 }, DxuiMouseButton::Left);
        }

        CassoTheme               theme;
        NullDebuggerWindowHost   host;
        RepaintCountWindow       window;
        DxuiDpiScaler            scaler;
        CommLogController      * serial = nullptr;
        DxuiListView           * list   = nullptr;
        uint64_t                 line   = 0;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CommLogHexTests
    //
    //  The serial log's hex view under its list, and the mouse and keyboard
    //  zoom of its graph.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (CommLogHexTests)
    {
    public:

        //  With no row selected the hex view has the newest row's bytes; with
        //  rows selected, theirs, in the list's order.
        TEST_METHOD (TheHexViewHasTheSelectedRowsBytes)
        {
            SerialLogWindow  log;



            log.Add (IoEventKind::SerialSent,     "ATDT\r");
            log.Add (IoEventKind::SerialReceived, "CONNECT\r\n");
            Assert::AreEqual (std::string ("CONNECT\r\n"), log.GetHexText());

            log.list->SetSelectedRow (SerialLogWindow::kFirstRow);
            log.Apply();
            Assert::AreEqual (std::string ("ATDT\r"), log.GetHexText());

            log.list->SelectAllRows();
            log.Apply();
            Assert::AreEqual (std::string ("ATDT\rCONNECT\r\n"), log.GetHexText());
        }


        //  The hex view and the graph follow the list's row after the frame with
        //  the row's highlight is drawn, so the window is drawn again for them, and
        //  then not until something changes.
        TEST_METHOD (AnotherRowDrawsTheHexViewAgain)
        {
            SerialLogWindow  log;



            log.Add (IoEventKind::SerialSent,     "ATDT\r");
            log.Add (IoEventKind::SerialReceived, "CONNECT\r\n");
            log.Apply();

            log.window.repaints = 0;
            log.Apply();
            Assert::AreEqual (0, log.window.repaints, L"nothing changed");

            log.list->SetSelectedRow (SerialLogWindow::kFirstRow);
            log.Apply();
            Assert::AreNotEqual (0, log.window.repaints);

            log.window.repaints = 0;
            log.Apply();
            Assert::AreEqual (0, log.window.repaints);
        }


        //  Everything the port sent, received, and lost, extended as more
        //  arrive.
        TEST_METHOD (AllBytesHasTheWholeStream)
        {
            SerialLogWindow  log;



            log.Add (IoEventKind::SerialSent,     "ATDT\r");
            log.Add (IoEventKind::SerialOverrun,  "xyz");
            log.Add (IoEventKind::SerialReceived, "OK\r\n");
            log.serial->ShowWhole (true);
            Assert::AreEqual (std::string ("ATDT\rxyzOK\r\n"), log.GetHexText());

            log.Add (IoEventKind::SerialReceived, "HI");
            Assert::AreEqual (std::string ("ATDT\rxyzOK\r\nHI"), log.GetHexText());

            log.serial->ShowWhole (false);
            Assert::AreEqual (std::string ("HI"), log.GetHexText());
        }


        //  A byte clicked in the hex view selects its row in the list, and its
        //  cycle is marked on the graph.
        TEST_METHOD (AClickedByteSelectsItsRowAndMarksItsCycle)
        {
            SerialLogWindow  log;
            RECT             cell = {};



            log.Add (IoEventKind::SerialSent,     "ATDT\r");
            log.Add (IoEventKind::SerialReceived, "CONNECT\r\n");
            log.serial->ShowWhole (true);

            cell = log.serial->GetHexView().GetByteRect (2, DxuiHexView::Column::Hex);
            Assert::IsTrue   (log.serial->GetHexView().HitTestPoint (POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 }).hit, L"the byte is in view");
            Assert::IsTrue   (log.Send (DxuiMouseEventKind::Down, POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 }, DxuiMouseButton::Left));
            (void) log.Send  (DxuiMouseEventKind::Up, POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 }, DxuiMouseButton::Left);

            Assert::AreEqual (SerialLogWindow::kFirstRow, log.list->GetSelectedRow());
            Assert::IsTrue   (log.serial->GetGraph().GetMarker() == std::optional<uint64_t> (SerialLogWindow::kLineCycles + 2 * SerialLogWindow::kByteCycles));
            Assert::IsTrue   (log.serial->GetGraph().GetFirst() <= *log.serial->GetGraph().GetMarker() && *log.serial->GetGraph().GetMarker() < log.serial->GetGraph().GetLast(), L"on the graph");

            log.Apply();
            Assert::AreEqual ((uint64_t) 2, log.serial->GetHexView().GetCaret(), L"the caret is on the byte clicked");
        }


        //  The wheel over the graph zooms around the cycle at the pointer, the
        //  mouse's back button returns to the zoom before, and its forward
        //  button to the one after.
        TEST_METHOD (TheWheelZoomsTheGraphAroundThePointer)
        {
            SerialLogWindow  log;
            POINT            at     = {};
            uint64_t         before = 0;
            uint64_t         after  = 0;
            uint64_t         zoomed = 0;
            uint64_t         whole  = 0;



            log.Add (IoEventKind::SerialSent, "ATDT\r");

            whole  = log.serial->GetSpan();
            at     = log.GetGraphPoint (0.25f);
            before = log.serial->GetGraph().GetCycleAtX (at.x);

            Assert::IsTrue (log.Send (DxuiMouseEventKind::Wheel, at, DxuiMouseButton::None, 3.0f));

            after  = log.serial->GetGraph().GetCycleAtX (at.x);
            zoomed = log.serial->GetSpan();
            Assert::IsTrue (zoomed < whole, L"zoomed in");
            Assert::IsTrue (std::max (before, after) - std::min (before, after) <= whole / 100, L"and the cycle at the pointer is where it was");

            Assert::IsTrue   (log.Send (DxuiMouseEventKind::Up, at, DxuiMouseButton::Back));
            Assert::AreEqual (whole, log.serial->GetSpan());

            Assert::IsTrue   (log.Send (DxuiMouseEventKind::Up, at, DxuiMouseButton::Forward));
            Assert::AreEqual (zoomed, log.serial->GetSpan());
        }


        //  Shift+wheel pans without a zoom.
        TEST_METHOD (ShiftWheelPansTheGraph)
        {
            SerialLogWindow  log;
            uint64_t         first = 0;
            uint64_t         span  = 0;



            log.Add (IoEventKind::SerialSent, "ATDT\r");
            log.serial->Zoom (true);
            first = log.serial->GetGraph().GetFirst();
            span  = log.serial->GetSpan();

            Assert::IsTrue   (log.Send (DxuiMouseEventKind::Wheel, log.GetGraphPoint (0.5f), DxuiMouseButton::None, 1.0f, true));
            Assert::AreEqual (first - span / 10, log.serial->GetGraph().GetFirst());
            Assert::AreEqual (span, log.serial->GetSpan());
        }


        //  A drag over the graph selects the cycles it crosses, without a zoom.
        //  The bar's buttons, which are on only with a region, zoom to it and
        //  clear it.
        TEST_METHOD (ADragSelectsTheCyclesItCrosses)
        {
            SerialLogWindow  log;
            POINT            from  = {};
            POINT            to    = {};
            uint64_t         first = 0;
            uint64_t         last  = 0;
            uint64_t         whole = 0;



            log.Add (IoEventKind::SerialSent, "ATDT\r");
            whole = log.serial->GetSpan();
            from  = log.GetGraphPoint (0.25f);
            to    = log.GetGraphPoint (0.75f);
            first = log.serial->GetGraph().GetCycleAtX (from.x);
            last  = log.serial->GetGraph().GetCycleAtX (to.x);

            log.Click        (CommLogController::kZoomToRegion);
            Assert::AreEqual (whole, log.serial->GetSpan(), L"no region yet");

            log.Drag (0.75f, 0.25f);
            Assert::IsTrue   (log.serial->GetRegion() == ILogCycles::Range (first, last));
            Assert::AreEqual (whole, log.serial->GetSpan());

            log.Click        (CommLogController::kZoomToRegion);
            Assert::AreEqual (first, log.serial->GetGraph().GetFirst());
            Assert::AreEqual (last,  log.serial->GetGraph().GetLast());

            log.Click        (CommLogController::kClearRegion);
            Assert::IsFalse  (log.serial->GetRegion().has_value());
            Assert::AreEqual (first, log.serial->GetGraph().GetFirst(), L"at the same zoom");
        }


        //  A drag with the middle button moves the cycles with the pointer,
        //  and one step back returns to where it started.
        TEST_METHOD (AMiddleDragPansTheGraph)
        {
            SerialLogWindow  log;
            POINT            from   = {};
            POINT            middle = {};
            POINT            to     = {};
            uint64_t         first  = 0;
            uint64_t         moved  = 0;
            uint64_t         span   = 0;



            log.Add (IoEventKind::SerialSent, "ATDT\r");
            log.ZoomIn (2);
            span   = log.serial->GetSpan();
            from   = log.GetGraphPoint (0.25f);
            middle = log.GetGraphPoint (0.50f);
            to     = log.GetGraphPoint (0.75f);
            first  = log.serial->GetGraph().GetFirst();
            moved  = log.serial->GetGraph().GetCycleAtX (to.x) - log.serial->GetGraph().GetCycleAtX (from.x);

            (void) log.Send (DxuiMouseEventKind::Down, from,   DxuiMouseButton::Middle);
            (void) log.Send (DxuiMouseEventKind::Move, middle, DxuiMouseButton::Middle);
            (void) log.Send (DxuiMouseEventKind::Move, to,     DxuiMouseButton::Middle);
            (void) log.Send (DxuiMouseEventKind::Up,   to,     DxuiMouseButton::Middle);

            Assert::AreEqual ((double) (first - moved), (double) log.serial->GetGraph().GetFirst(), 2.0);
            Assert::AreEqual (span, log.serial->GetSpan());

            (void) log.Send (DxuiMouseEventKind::Up, to, DxuiMouseButton::Back);
            Assert::AreEqual (first, log.serial->GetGraph().GetFirst());
        }


        //  The splitter under the graph makes its lanes taller, from the
        //  keyboard too, and the height is in the options.
        TEST_METHOD (TheGraphsSplitterSizesItsLanes)
        {
            SerialLogWindow              log;
            std::vector<IDxuiControl *>  controls = log.serial->GetControls();
            DxuiSplitter               * splitter = dynamic_cast<DxuiSplitter *> (controls[3]);
            int                          before   = 0;
            std::string                  saved;
            DxuiKeyEvent                 down;
            auto                         height   = [&] { RECT bounds = log.serial->GetGraph().GetBounds(); return (int) (bounds.bottom - bounds.top); };



            log.Add (IoEventKind::SerialSent, "ATDT\r");
            log.window.Layout (SerialLogWindow::kWindow, log.scaler);
            before = height();

            Assert::IsNotNull (splitter);
            down.kind = DxuiKeyEventKind::Down;
            down.vk   = VK_DOWN;
            Assert::IsTrue   (splitter->OnKey (down));
            Assert::AreEqual (before + DxuiSplitter::kKeyStepDip, height());

            saved = log.serial->GetOptionsText();
            down.vk = VK_UP;
            (void) splitter->OnKey (down);
            Assert::AreEqual (before, height());

            log.serial->SetOptionsText (saved);
            log.window.Layout (SerialLogWindow::kWindow, log.scaler);
            Assert::AreEqual (before + DxuiSplitter::kKeyStepDip, height(), L"from the options");
        }


        //  A region between two rows has a mark in the list where the region is,
        //  and no row in it.
        TEST_METHOD (ARegionBetweenTwoRowsIsMarkedThere)
        {
            constexpr uint64_t               kRowCycle = 6 * SerialLogWindow::kLineCycles;
            SerialLogWindow                  log;
            const DxuiListView::RowRanges  * marked    = &log.list->GetMarkedRows();
            const CommSignalGraph          & graph     = log.serial->GetGraph();
            int                              target    = SerialLogWindow::kFirstRow + 5;
            float                            row       = 0.0f;



            for (int i = 0; i < 20; i++)
            {
                log.Add (IoEventKind::SerialSent, "HELLO\r");
            }

            log.ZoomIn (5);
            log.list->SetSelectedRow (target);
            log.Apply();
            Assert::IsTrue (graph.GetFirst() < kRowCycle && graph.GetLast() > kRowCycle, L"the row and the gap before it are in the graph");

            row = (float) (kRowCycle - graph.GetFirst()) / (float) (graph.GetLast() - graph.GetFirst());
            log.Drag (row / 4.0f, row / 2.0f);

            Assert::AreEqual ((size_t) 1, marked->size());
            Assert::AreEqual (marked->front().first, marked->front().second, L"no rows");
            Assert::AreEqual (target, marked->front().first, L"above the row after the gap");

            log.Drag (row / 4.0f, 0.9f);
            Assert::AreEqual (target,     marked->front().first);
            Assert::AreEqual (target + 1, marked->front().second);
        }


        //  A modem's commands and replies have separate directions, and
        //  the bar's toggle takes them out of the list.
        TEST_METHOD (AModemsCommandsAreMarkedAndCanBeHidden)
        {
            SerialLogWindow  log;
            std::wstring     text;



            log.Add (IoEventKind::SerialSent,     "ATE0\r");
            log.Add (IoEventKind::SerialReceived, "\r\nOK\r\n");
            log.Add (IoEventKind::SerialSent,     "HELLO\r");

            text = log.serial->GetModel().GetText (false);
            Assert::IsTrue (text.find (L"To modem")   != std::wstring::npos);
            Assert::IsTrue (text.find (L"From modem") != std::wstring::npos);
            Assert::IsTrue (text.find (L"Sent")       != std::wstring::npos);

            log.serial->ShowModemLines (false);
            text = log.serial->GetModel().GetText (false);
            Assert::IsTrue (text.find (L"ATE0")  == std::wstring::npos);
            Assert::IsTrue (text.find (L"HELLO") != std::wstring::npos);
            Assert::IsTrue (log.serial->GetOptionsText().find ("modemCommands=0") != std::string::npos);
        }


        //  A region's rows are marked and its first one is at the top of the
        //  list. Zooming and panning don't scroll the list or change the marks,
        //  and neither does selecting rows. Escape clears the region.
        TEST_METHOD (TheListFollowsTheRegionAndNotTheZoom)
        {
            SerialLogWindow  log;
            DxuiKeyEvent     key;
            int              target   = SerialLogWindow::kFirstRow + 49;
            auto             isMarked = [&] (int row) { return log.list->GetMarkedRows() == DxuiListView::RowRanges { { row, row + 1 } }; };



            for (int i = 0; i < 200; i++)
            {
                log.Add (IoEventKind::SerialSent, "HELLO\r");
            }

            log.ZoomIn (9);
            log.list->SetSelectedRow (target);
            log.Apply();
            log.list->SetTopRow (0);
            (void) log.Send (DxuiMouseEventKind::Wheel, log.GetGraphPoint (0.5f), DxuiMouseButton::None, 1.0f);
            Assert::IsTrue   (log.list->GetMarkedRows().empty(), L"a zoom marks nothing");
            Assert::AreEqual (0, log.list->GetTopRow());

            log.Drag (0.1f, 0.9f);
            Assert::IsTrue   (isMarked (target));
            Assert::AreEqual (target, log.list->GetTopRow());

            log.list->SetTopRow (10);
            (void) log.Send (DxuiMouseEventKind::Wheel, log.GetGraphPoint (0.5f), DxuiMouseButton::None, -3.0f);
            (void) log.Send (DxuiMouseEventKind::Wheel, log.GetGraphPoint (0.5f), DxuiMouseButton::None,  1.0f, true);
            log.Apply();
            Assert::AreEqual (10, log.list->GetTopRow());
            Assert::IsTrue   (isMarked (target));

            log.list->SetSelectedRow (target + 5);
            log.Apply();
            Assert::IsTrue   (isMarked (target));

            Assert::IsTrue   (log.serial->ResetContentZoom());
            Assert::IsTrue   (isMarked (target), L"Ctrl+0 is for the zoom alone");

            key.kind = DxuiKeyEventKind::Down;
            key.vk   = VK_ESCAPE;
            Assert::IsFalse  (log.serial->RouteEditKey (key, nullptr), L"with the focus elsewhere");
            Assert::IsTrue   (log.serial->RouteEditKey (key, log.list));
            Assert::IsTrue   (log.list->GetMarkedRows().empty());
        }


        //  A block's bytes are in its fields, each with a labeled box, and
        //  text's in none.
        TEST_METHOD (ABlocksBytesHaveItsParts)
        {
            SerialLogWindow  log;
            std::string            block ("\x01\x01\xFE", 3);
            std::wstring           tip;
            std::wstring           label;
            std::vector<uint16_t>  regions (132);
            uint32_t               argb   = 0;
            const CommHexSource  & source = log.serial->GetHexContent().GetSource();



            block += std::string (128, 'A');
            block += (char) 0x80;

            log.Add (IoEventKind::SerialReceived, block);
            Assert::IsTrue (log.serial->GetHexContent().GetPart (0)   == ITransferFrame::Part::Soh);
            Assert::IsTrue (log.serial->GetHexContent().GetPart (1)   == ITransferFrame::Part::Number);
            Assert::IsTrue (log.serial->GetHexContent().GetPart (2)   == ITransferFrame::Part::Complement);
            Assert::IsTrue (log.serial->GetHexContent().GetPart (3)   == ITransferFrame::Part::Data);
            Assert::IsTrue (log.serial->GetHexContent().GetPart (131) == ITransferFrame::Part::Checksum);

            Assert::IsTrue (log.serial->GetHexContent().GetSource().TryGetByteTip (0, tip));
            Assert::IsTrue (tip.ends_with (L"\nStart of the block"), tip.c_str());

            source.ReadRegions (0, regions);
            Assert::IsTrue   (regions[0] != regions[1] && regions[1] != regions[2] && regions[2] != regions[3], L"a box for each field");
            Assert::AreEqual (regions[3], regions[130]);
            Assert::IsTrue   (source.TryGetRegionStyle (regions[131], argb, label));
            Assert::AreEqual (std::wstring (L"Sum"), label);

            log.Add (IoEventKind::SerialReceived, "HELLO\r");
            Assert::IsTrue (log.serial->GetHexContent().GetPart (0) == ITransferFrame::Part::None);

            source.ReadRegions (0, std::span<uint16_t> (regions).first (1));
            Assert::IsFalse (source.TryGetRegionStyle (regions[0], argb, label));
        }


        //  Alt+Left and Alt+Right step through the zooms from any control of
        //  the pane.
        TEST_METHOD (AltArrowsStepThroughTheZooms)
        {
            SerialLogWindow  log;
            DxuiKeyEvent     key;
            uint64_t         zoomed = 0;
            uint64_t         whole  = 0;



            log.Add (IoEventKind::SerialSent, "ATDT\r");
            whole = log.serial->GetSpan();
            log.serial->ZoomContent (1.0f, std::nullopt);
            zoomed = log.serial->GetSpan();

            key.kind = DxuiKeyEventKind::Down;
            key.alt  = true;
            key.vk   = VK_LEFT;
            Assert::IsFalse  (log.serial->RouteEditKey (key, nullptr), L"with the focus elsewhere");
            Assert::IsTrue   (log.serial->RouteEditKey (key, log.list));
            Assert::AreEqual (whole, log.serial->GetSpan());

            key.vk = VK_RIGHT;
            Assert::IsTrue   (log.serial->RouteEditKey (key, log.list));
            Assert::AreEqual (zoomed, log.serial->GetSpan());
        }


        //  A new row moves the graph to it, whatever row is selected, while the
        //  list is at its newest row, and not from a zoom at earlier cycles.
        TEST_METHOD (NewRowsMoveTheGraphUnlessItIsAtEarlierCycles)
        {
            SerialLogWindow  log;
            uint64_t         first = 0;
            auto             isNewestOnGraph = [&]
            {
                uint64_t  newest = log.line * SerialLogWindow::kLineCycles;

                return log.serial->GetGraph().GetFirst() <= newest && newest < log.serial->GetGraph().GetLast();
            };



            log.Add (IoEventKind::SerialSent,     "ATDT\r");
            log.Add (IoEventKind::SerialReceived, "OK\r\n");
            Assert::IsTrue  (log.serial->GetGraph().GetFirst() < SerialLogWindow::kLineCycles && isNewestOnGraph(), L"the whole timeline at first");

            log.ZoomIn (3);
            log.list->SetSelectedRow (SerialLogWindow::kFirstRow);
            log.Apply();
            Assert::IsFalse (isNewestOnGraph(), L"at the selected row");

            Assert::IsTrue  (log.list->IsAtBottom());
            log.Add (IoEventKind::SerialReceived, "HI\r\n");
            Assert::IsTrue  (isNewestOnGraph(), L"a new row");

            for (int i = 0; i < 30; i++)
            {
                (void) log.Send (DxuiMouseEventKind::Wheel, log.GetGraphPoint (0.5f), DxuiMouseButton::None, 1.0f, true);
            }

            first = log.serial->GetGraph().GetFirst();
            Assert::IsFalse  (isNewestOnGraph(), L"panned to earlier cycles");

            log.Add (IoEventKind::SerialReceived, "BYE\r\n");
            Assert::AreEqual (first, log.serial->GetGraph().GetFirst(), L"which it stays at");
        }


        //  The hex view's toggle, its bytes and its height are in the options,
        //  and a text from before there was a hex view turns it on.
        TEST_METHOD (TheHexViewsOptionsAreSavedAndRestored)
        {
            SerialLogWindow  log;
            std::string      saved;



            log.serial->ShowHex   (false);
            log.serial->ShowWhole (true);
            saved = log.serial->GetOptionsText();
            Assert::IsFalse  (log.serial->GetHexView().IsVisible());

            log.serial->SetOptionsText ("lanes=11111111");
            Assert::IsTrue   (log.serial->GetHexView().IsVisible());
            Assert::IsFalse  (log.serial->GetHexContent().IsWhole());

            log.serial->SetOptionsText (saved);
            Assert::IsFalse  (log.serial->GetHexView().IsVisible());
            Assert::IsTrue   (log.serial->GetHexContent().IsWhole());
            Assert::AreEqual (saved, log.serial->GetOptionsText());
        }


        //  The splitter's drag moves its edge, a taller window gives the room
        //  to the list, and each side stays at its least height or more.
        TEST_METHOD (TheSplitterSizesTheHexViewAndTheListTakesTheRest)
        {
            DxuiListView   list;
            DxuiSplitter   splitter;
            DxuiHexView    hex;
            CommDataSplit  split (&list, &splitter, &hex, 150);
            DxuiDpiScaler  scaler;
            auto           height = [] (const IDxuiControl & control) { return (int) (control.GetBounds().bottom - control.GetBounds().top); };



            scaler.SetDpi (96);
            split.Layout (RECT { 0, 0, 400, 500 }, scaler);
            Assert::AreEqual (CommDataSplit::kDefaultHexDip, height (hex));

            split.OnSplitterMoved (300);
            Assert::AreEqual (500 - 300 - DxuiSplitter::kSashDip, height (hex));
            Assert::AreEqual (300, height (list));

            split.Layout (RECT { 0, 0, 400, 700 }, scaler);
            Assert::AreEqual (500 - 300 - DxuiSplitter::kSashDip, height (hex), L"the list takes the new room");
            Assert::AreEqual (500, height (list));

            split.OnSplitterMoved (690);
            Assert::AreEqual (CommDataSplit::kMinHexDip, height (hex));

            split.SetHexShown (false);
            split.Layout (RECT { 0, 0, 400, 500 }, scaler);
            Assert::AreEqual (500, height (list));
            Assert::IsFalse  (splitter.IsVisible());
        }


        //  A long row's text is cut, with an ellipsis for the rest.
        TEST_METHOD (ALongRowsTextEndsInAnEllipsis)
        {
            std::vector<Byte>  bytes (CommLogPane::kPreviewBytes, 'A');



            Assert::AreEqual (std::wstring (CommLogPane::kPreviewBytes, L'A'), CommLogPane::FormatText (bytes));

            bytes.push_back ('B');
            Assert::AreEqual (std::wstring (CommLogPane::kPreviewBytes, L'A') + s_kchEllipsis, CommLogPane::FormatText (bytes));
        }
    };
}
