#include "Pch.h"

#include "Devices/Acia6551.h"
#include "Debugger/Events/Apple3IoLabels.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"
#include "Ui/Debugger/Panes/InputLogPane.h"
#include "Ui/Debugger/Panes/IoLogPane.h"
#include "Core/TextEncoding.h"
#include "Debugger/IoEventLog.h"
#include "Devices/Acia6551.h"
#include "Ui/Debugger/DebuggerStatusText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace EventLogPaneTests
{
    //  A Disk II row at a position: its cycle is ten times the position.
    static DiskLogRow  MakeDiskRow (uint64_t position, Disk2EventType type, int track = -1, int sector = -1, int qt = 0)
    {
        DiskLogRow  row;



        row.position    = position;
        row.cycle       = position * 10;
        row.event.type  = type;
        row.event.drive = 0;
        row.event.slot  = 6;

        switch (type)
        {
            case Disk2EventType::AddrMark:
                row.event.payload.addrMark = { track, sector, 254 };
                break;

            case Disk2EventType::DataRead:
            case Disk2EventType::DataWrite:
            case Disk2EventType::DataChecksumError:
                row.event.payload.dataMark = { track, sector, 254, 256 };
                break;

            case Disk2EventType::HeadStep:
                row.event.payload.step = { qt - 2, qt };
                break;

            default:
                break;
        }

        return row;
    }


    static InputLogRow  MakeInputRow (uint64_t position, InputEventType type, Word address, Byte value, bool isHost = false)
    {
        InputLogRow  row;



        row.position                 = position;
        row.cycle                    = position * 10;
        row.event.category           = isHost ? InputEventCategory::Host : InputEventCategory::Guest;
        row.event.type               = type;
        row.event.payload.io.address = address;
        row.event.payload.io.value   = value;

        return row;
    }


    //  The cell text of every row in the list, in one column.
    template <typename T>
    static std::vector<std::wstring>  GetColumn (const EventLogPane<T> & pane, size_t column)
    {
        std::vector<std::wstring>       texts;
        std::vector<DxuiListView::Cell> cells;
        size_t                          i     = 0;



        for (i = 0; i < pane.GetView().size(); i++)
        {
            pane.ProvideRow ((int) i, cells);
            texts.push_back (cells[column].text);
        }

        return texts;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  EventLogPaneTests
    //
    //  The disk log and input log panes over rows sent as deltas:
    //  the order, the row above the oldest and its request for older rows,
    //  older rows going in front with the same rows selected, cuts, the rows
    //  hidden behind live, the filters, sorting, copying and the options
    //  text.
    //
    ////////////////////////////////////////////////////////////////////////////////

    //  A pane's request as a line, for the tests to compare.
    static std::string GetRequestText (const DebugLogRequest & request)
    {
        switch (request.kind)
        {
        case DebugLogRequest::Kind::Open:    return "open";
        case DebugLogRequest::Kind::Close:   return "close";
        case DebugLogRequest::Kind::Earlier: return "earlier";
        default:                             return std::format ("from {}", request.from);
        }
    }



    TEST_CLASS (EventLogPaneTests)
    {
    public:

        TEST_METHOD (RowsComeInPositionOrderUnderTheStartRow)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeDiskRow (10, Disk2EventType::MotorCommandOn),
                                MakeDiskRow (20, Disk2EventType::AddrMark, 17, 5),
                                MakeDiskRow (30, Disk2EventType::DataRead, 17, 5) };

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 4, pane.GetView().size());
            Assert::AreEqual (std::wstring (EventLogText::GetStartText()), GetColumn (pane, DiskLogPane::kDetail)[0]);
            Assert::AreEqual (std::wstring (L"Motor command on"),          GetColumn (pane, DiskLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"256 bytes"),                 GetColumn (pane, DiskLogPane::kDetail)[3], L"the place is in the Location, Sector and Volume columns");
            Assert::AreEqual (std::wstring (L"300"),                       GetColumn (pane, DiskLogPane::kCycle)[3]);
            Assert::AreEqual (4, list.GetRowCount());
        }


        //  Each column fits its text, rather than having a set width, and
        //  Detail takes the room left.
        TEST_METHOD (TheColumnsFitTheirTextAndDetailStretches)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});



            pane.Configure();

            for (size_t column = 0; column < DiskLogPane::kDetail; column++)
            {
                Assert::AreEqual (0, list.GetColumnAt (column).widthDip);
                Assert::IsFalse  (list.GetColumnAt (column).stretch);
            }

            Assert::IsTrue (list.GetColumnAt (DiskLogPane::kDetail).stretch);
        }


        //  An error row and a warning row have their severity and the fill of
        //  it on every cell; an info row has neither fill. The severity
        //  filter hides a severity's rows.
        TEST_METHOD (SeverityRowsHaveTheirFillAndFilter)
        {
            constexpr uint32_t  kWarning = 0xFF806000u;
            constexpr uint32_t  kError   = 0xFF800000u;
            DxuiListView        list;
            DiskLogPane         pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta                     delta;
            std::vector<DxuiListView::Cell>  cells;



            pane.Configure();
            pane.SetSeverityFills (kWarning, kError);

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeDiskRow (10, Disk2EventType::DataRead,          17, 5),
                                MakeDiskRow (20, Disk2EventType::DataChecksumError, 17, 6),
                                MakeDiskRow (30, Disk2EventType::ReadStall) };

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (L"Info"),          GetColumn (pane, DiskLogPane::kSeverity)[1]);
            Assert::AreEqual (std::wstring (L"Error"),         GetColumn (pane, DiskLogPane::kSeverity)[2]);
            Assert::AreEqual (std::wstring (L"Warning"),       GetColumn (pane, DiskLogPane::kSeverity)[3]);
            Assert::AreEqual (std::wstring (L"Data checksum"), GetColumn (pane, DiskLogPane::kEvent)[2]);
            Assert::AreEqual (std::wstring (L"Sector read"),   GetColumn (pane, DiskLogPane::kEvent)[1]);

            pane.ProvideRow (1, cells);
            Assert::AreEqual (0u, cells[DiskLogPane::kEvent].background, L"no fill on an info row");

            pane.ProvideRow (2, cells);
            Assert::AreEqual (kError, cells[DiskLogPane::kCycle].background);
            Assert::AreEqual (kError, cells[DiskLogPane::kDetail].background);

            pane.ProvideRow (3, cells);
            Assert::AreEqual (kWarning, cells[DiskLogPane::kEvent].background);

            pane.SetSeverityShown (DiskLogPane::kInfo, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the start row, the error and the warning");
        }


        //  The column filters: a column of values shows only the rows whose
        //  value is checked, with the values its events show listed, and a
        //  column of numbers only the rows its comparison lets through.
        TEST_METHOD (TheColumnFiltersShowOnlyTheRowsTheyLetThrough)
        {
            DxuiListView       list;
            DiskLogPane        pane (&list, [] (const DebugLogRequest &) {});
            IEventLogFilter  & filter  = pane;
            DiskLogDelta       delta;
            size_t             matched = 0;
            std::string        saved;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeDiskRow (10, Disk2EventType::DataRead,          17, 5),
                                MakeDiskRow (20, Disk2EventType::DataChecksumError, 17, 6),
                                MakeDiskRow (30, Disk2EventType::DataRead,          18, 0) };

            pane.Apply   (delta);
            pane.Refresh();
            Assert::AreEqual ((size_t) 4, pane.GetView().size(), L"the start row and three events");

            Assert::IsTrue (filter.GetFilterValues (DiskLogPane::kSeverity) == std::vector<std::wstring> { L"Error", L"Info" }, L"the values the events show");

            filter.ToggleValue (DiskLogPane::kSeverity, L"Error");
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the start row and the error");

            filter.ClearFilter (DiskLogPane::kSeverity);
            filter.SetComparison (DiskLogPane::kCycle, { IEventLogFilter::Op::Greater, 150, 0 });
            pane.Refresh();
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the events after cycle 150");

            filter.SetComparison (DiskLogPane::kCycle, { IEventLogFilter::Op::Between, 150, 250 });
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the event between cycles 150 and 250");

            //  Text in either case, or rows without it, and both saved.
            filter.ClearFilter  (DiskLogPane::kCycle);
            filter.SetTextMatch (DiskLogPane::kDetail, { L"CHECKSUM", false });
            pane.Refresh();
            matched = pane.GetView().size();
            saved   = filter.GetFilterText();

            filter.SetTextMatch (DiskLogPane::kDetail, { L"checksum", true });
            pane.Refresh();
            Assert::AreEqual ((size_t) 5, matched + pane.GetView().size(), L"the three events between them, each with the start row");
            Assert::IsTrue   (matched > 1 && matched < 4);

            filter.SetFilterText (saved);
            pane.Refresh();
            Assert::AreEqual (matched, pane.GetView().size());
        }

        //  Each value of a column over the event rows, made from the list's
        //  cells.
        template <typename T>
        static std::vector<std::wstring>  CollectValues (const EventLogPane<T> & pane, size_t column)
        {
            std::set<std::wstring>           values;
            std::vector<DxuiListView::Cell>  cells;



            for (size_t i = 0; i < pane.GetRows().GetRows().size(); i++)
            {
                pane.MakeRowCells ((int) i, cells);

                if (pane.GetRows().GetRows()[i].kind == DebugLogRowKind::Event && !cells[column].text.empty())
                {
                    values.insert (cells[column].text);
                }
            }

            return { values.begin(), values.end() };
        }

        template <typename T>
        static void  AssertFilterValues (const EventLogPane<T> & pane, const wchar_t * when)
        {
            const IEventLogFilter  & filter = pane;
            DxuiListView           * list   = pane.GetList();



            for (size_t column = 0; column < list->GetColumnCount(); column++)
            {
                if (filter.GetFilterKind (column) == IEventLogFilter::Kind::Values)
                {
                    Assert::IsTrue (filter.GetFilterValues (column) == CollectValues (pane, column), std::format (L"{}, column {}", when, column).c_str());
                    Assert::IsTrue (filter.GetFilterValues (column) == CollectValues (pane, column), std::format (L"{}, column {} again", when, column).c_str());
                }
            }
        }


        //  The menu's values are those of the rows in the log, after rows are
        //  added, put in front, cut from the end, dropped from the front and
        //  replaced.
        TEST_METHOD (TheFilterValuesFollowTheRows)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   first;
            DiskLogDelta   newer;
            DiskLogDelta   older;
            DiskLogDelta   cut;
            DiskLogDelta   many;
            DiskLogDelta   reset;



            pane.Configure();

            first.isReset  = true;
            first.newer    = { MakeDiskRow (100, Disk2EventType::DataRead, 17, 5), MakeDiskRow (110, Disk2EventType::AddrMark, 17, 6) };
            pane.Apply (first);
            AssertFilterValues (pane, L"at first");

            newer.newer    = { MakeDiskRow (120, Disk2EventType::DataChecksumError, 18, 7), MakeDiskRow (130, Disk2EventType::ReadStall) };
            pane.Apply (newer);
            AssertFilterValues (pane, L"after newer rows");

            older.older    = { MakeDiskRow (50, Disk2EventType::DataWrite, 3, 9), MakeDiskRow (60, Disk2EventType::HeadStep, -1, -1, 8) };
            pane.Apply (older);
            AssertFilterValues (pane, L"after rows in front");

            cut.cutFrom    = 120;
            cut.newer      = { MakeDiskRow (121, Disk2EventType::WriteProtected) };
            pane.Apply (cut);
            AssertFilterValues (pane, L"after a cut");

            for (size_t i = 0; i <= DiskLogPane::kMaxRows; i++)
            {
                many.newer.push_back (MakeDiskRow (1000 + i, Disk2EventType::MotorCommandOn));
            }

            pane.Apply (many);
            Assert::AreEqual (DiskLogPane::kRetainedRows, pane.GetRows().GetRows().size(), L"the oldest rows are dropped");
            Assert::IsTrue (static_cast<const IEventLogFilter &> (pane).GetFilterValues (DiskLogPane::kEvent) == std::vector<std::wstring> { L"Motor command on" });
            Assert::IsTrue (static_cast<const IEventLogFilter &> (pane).GetFilterValues (DiskLogPane::kFile).empty());

            reset.isReset  = true;
            reset.newer    = { MakeDiskRow (5, Disk2EventType::AddrMark, 1, 2) };
            pane.Apply (reset);
            AssertFilterValues (pane, L"after a reset");
        }


        TEST_METHOD (TheInputLogsFilterValuesFollowTheRows)
        {
            DxuiListView   list;
            InputLogPane   pane (&list, [] (const DebugLogRequest &) {});
            InputLogDelta  delta;
            InputLogDelta  more;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeInputRow (10, InputEventType::KbdDataRead, 0xC000, 0xC1), MakeInputRow (20, InputEventType::HostPaddle, 0x0001, 0x41, true) };
            pane.Apply   (delta);
            pane.Refresh();
            AssertFilterValues (pane, L"at first");

            more.newer    = { MakeInputRow (30, InputEventType::KbdDataRead, 0xC000, 0xC2), MakeInputRow (40, InputEventType::PaddleRead, 0xC065, 0x80),
                              MakeInputRow (50, InputEventType::KbdDataRead, 0xC000, 0xC1) };
            pane.Apply   (more);
            pane.Refresh();
            AssertFilterValues (pane, L"after newer rows");

            pane.SetPairJoystick (0, false);
            AssertFilterValues (pane, L"after the axes are labeled as paddles");
        }

        //  A column filter's rows stay right as rows arrive, as the machine
        //  moves behind live, and when the filter changes.
        TEST_METHOD (AColumnFilterFollowsNewRowsAndThePosition)
        {
            DxuiListView       list;
            DiskLogPane        pane (&list, [] (const DebugLogRequest &) {});
            IEventLogFilter  & filter = pane;
            DiskLogDelta       delta;
            DiskLogDelta       more;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeDiskRow (10, Disk2EventType::DataRead,          17, 5),
                                MakeDiskRow (20, Disk2EventType::DataChecksumError, 17, 6),
                                MakeDiskRow (30, Disk2EventType::DataRead,          18, 0) };

            pane.Apply (delta);
            filter.ToggleValue (DiskLogPane::kSeverity, L"Error");
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the start row and the error");

            more.newer = { MakeDiskRow (40, Disk2EventType::DataChecksumError, 18, 1), MakeDiskRow (50, Disk2EventType::DataRead, 18, 2) };
            pane.Apply (more);
            pane.Refresh();
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"and the new error");

            pane.SetShownBefore (40);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"behind live, the error before the position");

            pane.SetShownBefore (UINT64_MAX);
            filter.ToggleValue (DiskLogPane::kSeverity, L"Error");
            filter.ToggleValue (DiskLogPane::kSeverity, L"Info");
            pane.Refresh();
            Assert::AreEqual ((size_t) 4, pane.GetView().size(), L"the other value's rows after the filter changes");
        }

        //  A time estimated a little late moves the next row's up to it. One
        //  much earlier is a change to the host's clock, and is not moved.
        TEST_METHOD (ARowsTimeIsNotBeforeTheRowAheadOfIt)
        {
            static constexpr uint64_t  kStart  = 1'000'000'000'000;
            static constexpr uint64_t  kMs     = 10'000;
            static constexpr uint64_t  kMinute = 60'000 * kMs;
            EventLogRows<Disk2Event>   rows;
            DiskLogDelta               delta;
            DiskLogDelta               more;



            delta.newer             = { MakeDiskRow (10, Disk2EventType::DataRead, 17, 5) };
            delta.newer[0].wallTime = kStart + 380 * kMs;
            rows.Apply (delta);

            more.newer             = { MakeDiskRow (20, Disk2EventType::DataRead, 17, 6), MakeDiskRow (30, Disk2EventType::DataRead, 17, 7), MakeDiskRow (40, Disk2EventType::DataRead, 17, 8) };
            more.newer[0].wallTime = kStart + 374 * kMs;
            more.newer[1].wallTime = kStart + 391 * kMs;
            more.newer[2].wallTime = kStart - kMinute;
            rows.Apply (more);

            Assert::AreEqual (kStart + 380 * kMs, rows.GetRows()[1].wallTime);
            Assert::AreEqual (kStart + 391 * kMs, rows.GetRows()[2].wallTime);
            Assert::AreEqual (kStart - kMinute,   rows.GetRows()[3].wallTime);
        }

        //  The filters are saved with the options and read back the same, a
        //  value with the separators in it among them; options without them
        //  leave no filter.
        TEST_METHOD (TheColumnFiltersRoundTripThroughTheOptions)
        {
            DxuiListView       list;
            DiskLogPane        pane  (&list, [] (const DebugLogRequest &) {});
            DiskLogPane        other (&list, [] (const DebugLogRequest &) {});
            IEventLogFilter  & from  = pane;
            IEventLogFilter  & to    = other;



            from.ToggleValue   (DiskLogPane::kEvent, L"Odd, value|with:separators;=%");
            from.ToggleValue   (DiskLogPane::kEvent, L"Sector read");
            from.SetComparison (DiskLogPane::kCycle, { IEventLogFilter::Op::Between, 100, 2000 });

            to.SetFilterText ("kinds=111;" + from.GetFilterText() + ";open=1");

            Assert::IsTrue  (to.IsValueChecked (DiskLogPane::kEvent, L"Odd, value|with:separators;=%"));
            Assert::IsTrue  (to.IsValueChecked (DiskLogPane::kEvent, L"Sector read"));
            Assert::IsTrue  (to.IsFiltered     (DiskLogPane::kCycle));
            Assert::AreEqual (from.GetFilterText(), to.GetFilterText(), L"the same text again");

            to.SetFilterText ("kinds=111");
            Assert::IsFalse (to.IsFiltered (DiskLogPane::kEvent), L"no field, no filter");
        }

        //  Rows of two cards with the same drive have different slots, and the
        //  Slot column's filter lists one card's.
        TEST_METHOD (TheSlotColumnFiltersOneCardsRows)
        {
            DxuiListView       list;
            DiskLogPane        pane   (&list, [] (const DebugLogRequest &) {});
            IEventLogFilter  & filter = pane;
            DiskLogDelta       delta;
            DiskLogRow         second = MakeDiskRow (20, Disk2EventType::MotorEngaged);



            pane.Configure();

            second.event.slot = 5;

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorCommandOn), second };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (L"6"), GetColumn (pane, DiskLogPane::kSlot)[1]);
            Assert::AreEqual (std::wstring (L"5"), GetColumn (pane, DiskLogPane::kSlot)[2]);
            Assert::AreEqual (std::wstring (L"5.25-inch drive 1"), GetColumn (pane, DiskLogPane::kDrive)[2]);

            filter.ToggleValue (DiskLogPane::kSlot, L"5");
            pane.Refresh();

            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the start row and slot 5's");
            Assert::AreEqual (std::wstring (L"Motor engaged"), GetColumn (pane, DiskLogPane::kEvent)[1]);
        }

        //  Filters and a layout saved with other headings are for other columns.
        TEST_METHOD (OptionsSavedWithOtherHeadingsAreDropped)
        {
            DxuiListView       list;
            DiskLogPane        pane (&list, [] (const DebugLogRequest &) {});
            IEventLogFilter  & to   = pane;



            pane.Configure();

            to.SetFilterText    ("kinds=111;headings=6;filters=3:v:Sector read,5:v:2");
            pane.SetOptionsText ("headings=6;columnLayout=000000000 0,0,0,0,0,0,0,0,0");

            Assert::IsFalse (to.IsFiltered      (DiskLogPane::kEvent));
            Assert::IsFalse (to.IsFiltered      (DiskLogPane::kDrive));
            Assert::IsTrue  (pane.IsColumnShown (DiskLogPane::kTime));

            to.SetFilterText    ("headings=7;filters=5:v:SCSI ID 6");
            pane.SetOptionsText ("headings=7;columnLayout=111101111 0,0,0,0,0,0,0,0,0");

            Assert::IsTrue  (to.IsValueChecked  (DiskLogPane::kDrive, L"SCSI ID 6"));
            Assert::IsFalse (pane.IsColumnShown (DiskLogPane::kSlot));
        }

        //  A sector's row has its first bytes in the detail, the whole sector
        //  as a hex dump in the detail's tip, and the bytes for Copy.
        TEST_METHOD (ASectorRowHasItsBytes)
        {
            DxuiListView                      list;
            DiskLogPane                       pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta                      delta;
            DiskLogRow                        row  = MakeDiskRow (10, Disk2EventType::DataRead, 0, 0);
            std::vector<Byte>                 bytes (256);
            std::vector<DxuiListView::Cell>   cells;
            std::wstring                      dump;



            for (size_t i = 0; i < bytes.size(); i++)
            {
                bytes[i] = (Byte) i;
            }

            bytes[0x10] = 0xC1;
            row.data    = std::make_shared<const std::vector<Byte>> (bytes);

            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { row };

            pane.Apply   (delta);
            pane.Refresh();
            pane.ProvideRow (1, cells);

            dump = cells[DiskLogPane::kDetail].tip;
            dump = dump.substr (dump.rfind (L"\n\n") + 2);

            Assert::AreEqual (std::wstring (L"256 bytes 00 01 02 03 04 05 06 07 ..."), cells[DiskLogPane::kDetail].text);
            Assert::IsTrue   (dump.starts_with (L"00: 00 01 02 03"), dump.c_str());
            Assert::IsTrue   (dump.find (L"\n10: C1 11 ") != std::wstring::npos, L"the second line starts at $10");
            Assert::IsTrue   (dump.find (L" A") != std::wstring::npos, L"$C1 is A with its high bit dropped");
            Assert::AreEqual ((size_t) 16, (size_t) std::ranges::count (dump, L'\n') + 1, L"sixteen lines of sixteen");
            Assert::IsNotNull (pane.GetRowData (1).get());
            Assert::IsNull    (pane.GetRowData (0).get(), L"the start row has none");
        }


        //  Every cell of an event's row has the event in full, its cycle and
        //  the cycles since the event before it, its other columns, and what
        //  the log lacks.
        TEST_METHOD (EveryCellOfARowHasTheRowsTip)
        {
            DxuiListView                      list;
            DiskLogPane                       pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta                      delta;
            DiskLogRow                        first  = MakeDiskRow (10, Disk2EventType::DataRead, 0, 0);
            DiskLogRow                        second = MakeDiskRow (11, Disk2EventType::DataRead, 0, 0);
            std::vector<DxuiListView::Cell>   cells;
            std::wstring                      tip;



            second.cycle = first.cycle + 1500;

            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { first, second };

            pane.Apply   (delta);
            pane.Refresh();
            pane.ProvideRow (2, cells);

            tip = cells[DiskLogPane::kDrive].tip;

            Assert::IsTrue (tip.starts_with (cells[DiskLogPane::kEvent].text), tip.c_str());
            Assert::IsTrue (tip.find (L"1,500 cycles after the event before it") != std::wstring::npos, tip.c_str());
            Assert::IsTrue (tip.find (L"\nDrive: 5.25-inch drive 1") != std::wstring::npos, tip.c_str());
            Assert::IsTrue (tip.find (L"Not in the log: the PC") != std::wstring::npos, tip.c_str());
            Assert::AreEqual (tip, cells[DiskLogPane::kSeverity].tip);
        }


        //  Columns saved with another set of columns are left out rather
        //  than put on the wrong columns.
        TEST_METHOD (ColumnsSavedForOtherColumnsAreLeftOut)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});



            pane.Configure();
            pane.SetOptionsText ("severity=101;columnLayout=00000 0,0,0,0,0");

            Assert::IsTrue  (pane.IsColumnShown (DiskLogPane::kTime),   L"five columns saved, six now");
            Assert::IsFalse (pane.IsSeverityShown (DiskLogPane::kWarning));
            Assert::IsTrue  (pane.IsSeverityShown (DiskLogPane::kError));
        }


        //  With the row above the oldest in view, the pane requests the rows
        //  before it once, and again only after older rows came in.
        TEST_METHOD (TheStartRowRequestsEarlierRowsOncePerOldestRow)
        {
            DxuiListView               list;
            std::vector<std::string>   requests;
            DiskLogPane                pane (&list, [&requests] (const DebugLogRequest & request) { requests.push_back (GetRequestText (request)); });
            DiskLogDelta               delta;



            pane.Configure();
            pane.SetShown (true);
            list.SetVisible (true);
            list.SetRect    (RECT { 0, 0, 600, 400 });

            delta.isReset  = true;
            delta.heldFrom = 100;
            delta.newer    = { MakeDiskRow (100, Disk2EventType::MotorCommandOn) };

            pane.Apply   (delta);
            pane.Refresh();
            pane.FollowScroll();
            pane.FollowScroll();

            Assert::AreEqual ((size_t) 2, requests.size(), L"open, then one request");
            Assert::AreEqual (std::string ("open"),    requests[0]);
            Assert::AreEqual (std::string ("earlier"), requests[1]);
            Assert::AreEqual (std::wstring (EventLogText::GetEarlierText()), GetColumn (pane, DiskLogPane::kDetail)[0]);

            delta          = DiskLogDelta();
            delta.heldFrom = 40;
            delta.older    = { MakeDiskRow (50, Disk2EventType::HeadStep, -1, -1, 20) };

            pane.Apply   (delta);
            pane.Refresh();
            pane.FollowScroll();

            Assert::AreEqual ((size_t) 3, requests.size(), L"again from the new oldest row");
        }


        TEST_METHOD (OlderRowsGoInFrontAndTheSelectionStays)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset  = true;
            delta.heldFrom = 100;
            delta.newer    = { MakeDiskRow (100, Disk2EventType::MotorCommandOn), MakeDiskRow (110, Disk2EventType::MotorEngaged) };

            pane.Apply   (delta);
            pane.Refresh();

            list.SetSelectedRows ({ 2 }, 2);

            delta          = DiskLogDelta();
            delta.heldFrom = 10;
            delta.older    = { MakeDiskRow (10, Disk2EventType::DriveSelect), MakeDiskRow (20, Disk2EventType::DriveSelect) };

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 5, pane.GetView().size());
            Assert::AreEqual ((size_t) 1, list.GetSelectedRows().size());
            Assert::AreEqual (std::wstring (L"Motor engaged"), GetColumn (pane, DiskLogPane::kEvent)[(size_t) list.GetSelectedRows()[0]]);
        }


        //  A Shift+click range, with rows arriving at both ends, has the same
        //  anchor and keyboard row, so the next Shift+click extends the same
        //  range; filtering the rows twice in a row reads the selection
        //  through the view it was made in.
        TEST_METHOD (ARangeExtendsFromTheSameAnchorAsRowsArrive)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset  = true;
            delta.heldFrom = 100;
            delta.newer    = { MakeDiskRow (100, Disk2EventType::DriveSelect), MakeDiskRow (110, Disk2EventType::MotorCommandOn),
                               MakeDiskRow (120, Disk2EventType::MotorEngaged), MakeDiskRow (130, Disk2EventType::HeadBump) };
            pane.Apply   (delta);
            pane.Refresh();

            list.ClickRow (1, false, false);
            list.ClickRow (3, false, true);

            delta          = DiskLogDelta();
            delta.heldFrom = 10;
            delta.older    = { MakeDiskRow (10, Disk2EventType::DriveSelect) };
            delta.newer    = { MakeDiskRow (140, Disk2EventType::MotorCommandOff) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (2, list.GetAnchorRow(),   L"the first row clicked, one lower");
            Assert::AreEqual (4, list.GetSelectedRow(), L"the Shift+click's row, one lower");

            list.ClickRow (5, false, true);
            Assert::IsTrue (list.GetSelectedRows() == std::vector<int> { 2, 3, 4, 5 }, L"the same range, one row longer");

            pane.SetKindShown (DiskLogPane::kHeadStep, false);
            pane.MarkDirty();
            pane.Refresh();
            pane.MarkDirty();
            pane.Refresh();

            Assert::IsTrue (list.GetSelectedRows() == std::vector<int> { 2, 3, 4, 5 });
            Assert::AreEqual (2, list.GetAnchorRow());
            Assert::AreEqual (5, list.GetSelectedRow());
        }


        TEST_METHOD (ACutDropsTheRowsFromItsPosition)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorCommandOn), MakeDiskRow (20, Disk2EventType::MotorEngaged), MakeDiskRow (30, Disk2EventType::MotorCommandOff) };
            pane.Apply (delta);

            delta         = DiskLogDelta();
            delta.cutFrom = 20;
            delta.newer   = { MakeDiskRow (25, Disk2EventType::HeadBump) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 2, pane.GetRows().GetRows().size());
            Assert::AreEqual ((uint64_t) 25, pane.GetRows().GetRows()[1].position);
        }


        TEST_METHOD (RowsFromTheMachinesPositionAreHiddenBehindLive)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorCommandOn), MakeDiskRow (20, Disk2EventType::MotorEngaged), MakeDiskRow (30, Disk2EventType::MotorCommandOff) };
            pane.Apply (delta);

            pane.SetShownBefore (20);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the start row and the row at 10");

            pane.SetShownBefore (UINT64_MAX);
            pane.Refresh();
            Assert::AreEqual ((size_t) 4, pane.GetView().size());
        }


        //  A replay moves the position every frame. The list is built again
        //  only when the position passes a row.
        TEST_METHOD (AReplayBuildsTheListOnlyWhenItPassesARow)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;
            size_t         builds = 0;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorCommandOn), MakeDiskRow (20, Disk2EventType::MotorEngaged), MakeDiskRow (30, Disk2EventType::MotorCommandOff) };
            pane.Apply (delta);

            pane.SetShownBefore (11);
            pane.Refresh();
            builds = pane.GetBuildCount();

            for (uint64_t position = 12; position <= 20; position++)
            {
                pane.SetShownBefore (position);
                pane.Refresh();
            }

            Assert::AreEqual (builds, pane.GetBuildCount(), L"no row passed");

            pane.SetShownBefore (21);
            pane.Refresh();
            Assert::AreEqual (builds + 1, pane.GetBuildCount(), L"one row passed");
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the start row and two others");
        }


        //  A step matches the track list by quarter-track; a mark by track;
        //  a row with no known track passes.
        TEST_METHOD (TheTrackListMatchesMarksByTrackAndStepsByQuarterTrack)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta               delta;
            std::vector<std::wstring>  details;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::AddrMark, 17, 1),
                              MakeDiskRow (20, Disk2EventType::AddrMark, 18, 1),
                              MakeDiskRow (30, Disk2EventType::HeadStep, -1, -1, 69),
                              MakeDiskRow (40, Disk2EventType::HeadStep, -1, -1, 74),
                              MakeDiskRow (50, Disk2EventType::DataRead, -1, -1) };
            pane.Apply (delta);

            pane.SetTrackText (L"17");
            pane.Refresh();
            details = GetColumn (pane, DiskLogPane::kDetail);

            Assert::AreEqual ((size_t) 4, details.size(), L"the start row, track 17's mark, the step to 17.25 and the unknown read");
            Assert::AreEqual (std::wstring (L"Track 17, sector 1"),     GetColumn (pane, DiskLogPane::kLocation)[1]);
            Assert::AreEqual (std::wstring (L"from track 16.75"),       details[2]);

            pane.SetTrackText (L"18.5");
            pane.Refresh();
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the step to 18.5 and the unknown read");
        }


        TEST_METHOD (TheKindAndDriveFiltersHideRows)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;
            DiskLogRow     second = MakeDiskRow (20, Disk2EventType::MotorEngaged);



            pane.Configure();

            second.event.drive = 1;

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorCommandOn), second, MakeDiskRow (30, Disk2EventType::ReadStall) };
            pane.Apply (delta);

            pane.SetKindShown (DiskLogPane::kMotor, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the read stall has no kind to hide it");

            pane.SetKindShown (DiskLogPane::kMotor, true);
            pane.SetDrive     (2);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"drive 2's row");
        }


        TEST_METHOD (TheInvalidTextListsTheTokensNotTaken)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});



            pane.SetTrackText  (L"1, abc, 99");
            pane.SetSectorText (L"16");

            Assert::AreEqual (std::wstring (L"Invalid track: abc, 99    Invalid sector: 16"), pane.GetInvalidText());
        }


        //  A header press sorts by the column, the next the other way, and a
        //  third goes back to position order with the start row.
        TEST_METHOD (AHeaderSortsThenReversesThenRestoresPositionOrder)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorEngaged), MakeDiskRow (20, Disk2EventType::AddrMark, 3, 4), MakeDiskRow (30, Disk2EventType::DriveSelect) };
            pane.Apply (delta);

            pane.SortBy  (DiskLogPane::kEvent);
            pane.Refresh();
            Assert::IsTrue (GetColumn (pane, DiskLogPane::kEvent) == std::vector<std::wstring> { L"Address mark", L"Drive select", L"Motor engaged" });

            pane.SortBy  (DiskLogPane::kCycle);
            pane.SortBy  (DiskLogPane::kCycle);
            pane.Refresh();
            Assert::IsTrue (GetColumn (pane, DiskLogPane::kCycle) == std::vector<std::wstring> { L"300", L"200", L"100" }, L"by number, descending");

            pane.SortBy  (DiskLogPane::kCycle);
            pane.Refresh();
            Assert::AreEqual ((size_t) 4, pane.GetView().size(), L"the start row is back");
        }


        //  A log starts in the order of its times, with the arrow on Time.
        //  Another press there is newest first, where rows with one time are in
        //  the order of their cycles.
        TEST_METHOD (ALogIsSortedByTimeAtFirst)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorEngaged), MakeDiskRow (20, Disk2EventType::DriveSelect), MakeDiskRow (30, Disk2EventType::DriveSelect) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual ((int) DiskLogPane::kTimeColumn, pane.GetSortColumn());
            Assert::IsTrue   (pane.IsInPositionOrder());

            pane.SortBy  (pane.GetSortColumn());
            pane.Refresh();

            Assert::IsTrue (GetColumn (pane, DiskLogPane::kCycle) == std::vector<std::wstring> { L"300", L"200", L"100" });
        }


        //  Newer rows come into a sorted view in their places, with no full
        //  build, and the selected row stays selected.
        TEST_METHOD (NewerRowsGoInTheirPlacesInASortedView)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;
            size_t         builds = 0;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeDiskRow (100, Disk2EventType::MotorEngaged), MakeDiskRow (110, Disk2EventType::DriveSelect) };

            pane.Apply   (delta);
            pane.SortBy  (DiskLogPane::kEvent);
            pane.Refresh();

            list.SetSelectedRows ({ 1 }, 1);
            builds = pane.GetBuildCount();

            delta           = DiskLogDelta();
            delta.isAtStart = true;
            delta.newer     = { MakeDiskRow (120, Disk2EventType::MotorCommandOn), MakeDiskRow (130, Disk2EventType::DriveSelect) };

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (builds, pane.GetBuildCount(), L"no full build");
            Assert::IsTrue   (GetColumn (pane, DiskLogPane::kEvent) == std::vector<std::wstring> { L"Drive select", L"Drive select", L"Motor command on", L"Motor engaged" },
                              L"in their places");
            Assert::AreEqual (std::wstring (EventLogText::FormatCycle (1000)), GetColumn (pane, DiskLogPane::kCycle)[(size_t) list.GetSelectedRows().at (0)], L"the same row selected");
        }


        TEST_METHOD (CopyGivesTheShownColumnsOfEachRow)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (100, Disk2EventType::HeadBump) };
            pane.Apply   (delta);
            pane.Refresh();
            pane.SetColumnShown (DiskLogPane::kTime,  false);
            pane.SetColumnShown (DiskLogPane::kCycle, true);

            Assert::AreEqual (std::wstring (L"1,000\tInfo\tHead bump\t6\t5.25-inch drive 1\tTrack 0\t\t\r\n"), pane.GetText (false));

            pane.SetColumnShown (DiskLogPane::kDrive, false);
            pane.SetColumnShown (DiskLogPane::kFile,  false);
            Assert::AreEqual (std::wstring (L"1,000\tInfo\tHead bump\t6\tTrack 0\t\r\n"), pane.GetText (false));
        }


        //  The Location column has a step's quarter track, an address or data
        //  field's track and sector with "unknown" for one not read yet, a block, and
        //  nothing for an event without a place.
        TEST_METHOD (TheLocationColumnHasTheEventsPlace)
        {
            Disk2Event  event = {};



            event.type                     = Disk2EventType::AddrMark;
            event.payload.addrMark         = { 17, 5, 254 };
            Assert::AreEqual (std::wstring (L"Track 17, sector 5"), DiskLogText::GetLocation (event));
            Assert::AreEqual (std::wstring (L"volume 254"),         DiskLogText::GetDetail   (event));

            event.type                     = Disk2EventType::DataRead;
            event.payload.dataMark         = { -1, 3, -1, 256 };
            Assert::AreEqual (std::wstring (L"Sector 3, track unknown"), DiskLogText::GetLocation (event), L"a data field read before any address field");

            event.payload.dataMark.sector  = -1;
            Assert::AreEqual (std::wstring(), DiskLogText::GetLocation (event));

            event.type                     = Disk2EventType::HeadStep;
            event.payload.step.newQt       = 69;
            Assert::AreEqual (std::wstring (L"Track 17.25"), DiskLogText::GetLocation (event));

            event.type                     = Disk2EventType::BlockDrive;
            event.payload.block            = { 412, 8, 6, BlockDeviceKind::Scsi, BlockDeviceOp::Read, 0 };
            Assert::AreEqual (std::wstring (L"Blocks 412-419"), DiskLogText::GetLocation (event));
            Assert::AreEqual (std::wstring (L"SCSI ID 6"),      DiskLogText::GetDrive    (event));

            event.payload.block.op         = BlockDeviceOp::Status;
            Assert::AreEqual (std::wstring(), DiskLogText::GetLocation (event));

            event.type                     = Disk2EventType::Floppy35;
            event.drive                    = 1;
            event.payload.floppy35         = { Floppy35Op::DataWrite, 18, 1, 3 };
            Assert::AreEqual (std::wstring (L"Block 442"),                   DiskLogText::GetLocation (event));
            Assert::AreEqual (std::wstring (L"3.5-inch drive 2"),            DiskLogText::GetDrive    (event));
            Assert::AreEqual (std::wstring (L"track 18, side 1, sector 3"), DiskLogText::GetDetail   (event));
        }


        //  Track 9 is before track 17, and a block after both.
        TEST_METHOD (LocationsSortByTrackThenByBlock)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;
            DiskLogRow     block = MakeDiskRow (40, Disk2EventType::BlockDrive);



            block.event.payload.block = { 2, 1, 6, BlockDeviceKind::Scsi, BlockDeviceOp::Read, 0 };

            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::DataRead, 17, 2), MakeDiskRow (20, Disk2EventType::DataRead, 9, 11), MakeDiskRow (30, Disk2EventType::DataRead, 9, 5), block };
            pane.Apply   (delta);
            pane.SortBy  (DiskLogPane::kLocation);
            pane.Refresh();

            Assert::IsTrue (GetColumn (pane, DiskLogPane::kLocation) == std::vector<std::wstring> { L"Track 9, sector 5", L"Track 9, sector 11", L"Track 17, sector 2", L"Block 2" });
        }


        //  A device's error code makes its row an error.
        TEST_METHOD (ABlockThatFailedIsAnError)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;
            DiskLogRow     block = MakeDiskRow (40, Disk2EventType::BlockDrive);



            block.event.payload.block = { 2, 1, 6, BlockDeviceKind::Scsi, BlockDeviceOp::Write, 0x27 };

            pane.Configure();

            delta.isReset = true;
            delta.newer   = { block };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (L"Error"),       GetColumn (pane, DiskLogPane::kSeverity)[1]);
            Assert::AreEqual (std::wstring (L"Block write"), GetColumn (pane, DiskLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"error $27"),   GetColumn (pane, DiskLogPane::kDetail)[1]);
        }


        TEST_METHOD (TheOptionsTextRoundTrips)
        {
            DxuiListView   list;
            DxuiListView   other;
            DiskLogPane    pane  (&list,  [] (const DebugLogRequest &) {});
            DiskLogPane    again (&other, [] (const DebugLogRequest &) {});



            pane.Configure();
            again.Configure();

            pane.SetKindShown   (DiskLogPane::kHeadStep, false);
            pane.SetDrive       (1);
            pane.SetTrackText   (L"17-20");
            pane.SetSectorText  (L"0,5");
            pane.SetColumnShown (DiskLogPane::kCycle, true);

            again.SetOptionsText (pane.GetOptionsText());

            Assert::AreEqual (pane.GetOptionsText(), again.GetOptionsText());
            Assert::IsFalse  (again.IsKindShown (DiskLogPane::kHeadStep));
            Assert::AreEqual (std::wstring (L"17-20"), again.GetTrackText());
            Assert::IsTrue   (again.IsColumnShown (DiskLogPane::kCycle));
        }


        //  Cycle was hidden by default until these headings. Older options
        //  have it turned on, with the rest of their columns applied, and
        //  options saved since have it as it was saved.
        TEST_METHOD (TheDiskAndInputLogsHaveTheCycleColumn)
        {
            DxuiListView   list;
            DxuiListView   other;
            DiskLogPane    disk  (&list,  [] (const DebugLogRequest &) {});
            InputLogPane   input (&other, [] (const DebugLogRequest &) {});



            disk.Configure();
            input.Configure();

            Assert::IsTrue  (disk.IsColumnShown  (DiskLogPane::kCycle));
            Assert::IsTrue  (input.IsColumnShown (InputLogPane::kCycle));

            input.SetOptionsText ("lanes=11111;pairs=11;columnLayout=1010111 0,0,0,0,0,0,0");

            Assert::IsTrue  (disk.IsColumnShown  (DiskLogPane::kCycle));
            Assert::IsTrue  (input.IsColumnShown (InputLogPane::kCycle));
            Assert::IsFalse (input.IsColumnShown (InputLogPane::kAddress));
            Assert::IsTrue  (input.IsColumnShown (InputLogPane::kInstruction), L"a layout saved before the column has it added");
            Assert::IsTrue  (input.IsColumnShown (InputLogPane::kPc));

            disk.SetColumnShown  (DiskLogPane::kCycle,  false);
            input.SetColumnShown (InputLogPane::kCycle, false);
            disk.SetOptionsText  (disk.GetOptionsText());
            input.SetOptionsText (input.GetOptionsText());

            Assert::IsFalse (disk.IsColumnShown  (DiskLogPane::kCycle));
            Assert::IsFalse (input.IsColumnShown (InputLogPane::kCycle));
        }


        TEST_METHOD (TheInputLogsMeaningHasAControlKeysName)
        {
            DxuiListView              list;
            InputLogPane              pane (&list, [] (const DebugLogRequest &) {});
            InputLogPane::EventText   text;



            pane.FormatEvent (MakeInputRow (10, InputEventType::KbdDataRead, 0xC000, 0x8D).event, text);
            Assert::AreEqual (std::wstring (L"Read $C000 -> $8D  key=Return strobe=0"), text.meaning);

            pane.FormatEvent (MakeInputRow (11, InputEventType::KbdDataRead, 0xC000, 0xC1).event, text);
            Assert::AreEqual (std::wstring (L"Read $C000 -> $C1  key='A' strobe=0"), text.meaning);

            Assert::AreEqual (std::wstring (L"Return"), InputLogPane::FormatKey (0x0D));
            Assert::AreEqual (std::wstring (L"'A'"),    InputLogPane::FormatKey ('A'));
        }


        //  A pair viewed as a joystick has axes X and Y and is listed under
        //  the joystick filter; viewed as paddles, its axes are paddles.
        TEST_METHOD (APairsViewNamesItsAxesAndPicksItsFilter)
        {
            DxuiListView   list;
            InputLogPane   pane (&list, [] (const DebugLogRequest &) {});
            InputLogDelta  delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeInputRow (10, InputEventType::HostPaddle, 1, 200, true) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (L"JOY0 Y = 200"), GetColumn (pane, InputLogPane::kMeaning)[1]);

            pane.SetPairJoystick (0, false);
            pane.Refresh();
            Assert::AreEqual (std::wstring (L"PDL1 = 200"), GetColumn (pane, InputLogPane::kMeaning)[1]);

            pane.SetLaneShown (InputLogPane::kPaddle, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 1, pane.GetView().size(), L"hidden with the paddles");
        }


        TEST_METHOD (TheMouseButtonOnACIsPressedWhenBitSevenIsClear)
        {
            DxuiListView              list;
            InputLogPane              pane (&list, [] (const DebugLogRequest &) {});
            InputLogPane::EventText   text;
            InputEvent                event = MakeInputRow (10, InputEventType::ButtonRead, 0xC063, 0x00).event;



            pane.FormatEvent (event, text);
            Assert::AreEqual (std::wstring (L"Button read $C063 -> $00  pressed=0  Shift / button 2"), text.meaning);

            pane.SetMouseButtonAtC063 (true);
            pane.FormatEvent (event, text);
            Assert::AreEqual (std::wstring (L"Button read $C063 -> $00  pressed=1  mouse button"), text.meaning);
        }


        //  The Address column has only hex soft switches; the Input column has
        //  the key or line for host and guest rows alike, so Open Apple is the
        //  same value for the press and for the program's read of it.
        TEST_METHOD (TheInputColumnMatchesAHostPressToTheGuestsRead)
        {
            DxuiListView              list;
            InputLogPane              pane (&list, [] (const DebugLogRequest &) {});
            InputLogPane::EventText   press;
            InputLogPane::EventText   read;



            pane.FormatEvent (MakeInputRow (10, InputEventType::HostButton, (Word) InputLine::OpenApple, 1).event, press);
            pane.FormatEvent (MakeInputRow (11, InputEventType::ButtonRead, 0xC061, 0x80).event, read);

            Assert::AreEqual (std::wstring (L"Open Apple"), press.input);
            Assert::AreEqual (press.input, read.input,      L"the guest's read has the same input");
            Assert::IsTrue   (press.address.empty(),        L"the host's press has no address");
            Assert::AreEqual (std::wstring (L"$C061"), read.address);

            Assert::AreEqual (std::wstring (L"Return"), InputLogPane::GetKeyName (0x8D));
            Assert::AreEqual (std::wstring (L"A"),      InputLogPane::GetKeyName ('A'));
            Assert::AreEqual (std::wstring (L"Ctrl+C"), InputLogPane::GetKeyName (0x03));
        }


        TEST_METHOD (ThePaddleStrobeShowsUnderEitherGamePortFilter)
        {
            DxuiListView   list;
            InputLogPane   pane (&list, [] (const DebugLogRequest &) {});
            InputLogDelta  delta;



            pane.Configure();
            pane.SetPairJoystick (0, false);

            delta.isReset = true;
            delta.newer   = { MakeInputRow (10, InputEventType::PaddleTrigger, 0xC070, 0), MakeInputRow (20, InputEventType::PaddleRead, 0xC064, 0x80) };
            pane.Apply (delta);

            pane.SetLaneShown (InputLogPane::kJoystick, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the strobe and the paddle's read");

            pane.SetLaneShown (InputLogPane::kPaddle, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 1, pane.GetView().size());
        }


        //  A strobe is listed only when the next paddle row after it is a
        //  read: of a loop that strobes again before reading, or strobes and
        //  stops, only the strobe the read follows is listed.
        TEST_METHOD (OnlyAStrobeAReadFollowsShows)
        {
            DxuiListView               list;
            InputLogPane               pane (&list, [] (const DebugLogRequest &) {});
            InputLogDelta              delta;
            std::vector<std::wstring>  cycles;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeInputRow (10, InputEventType::PaddleTrigger, 0xC070, 0),
                              MakeInputRow (20, InputEventType::PaddleTrigger, 0xC070, 0),
                              MakeInputRow (30, InputEventType::PaddleRead,    0xC064, 0x80),
                              MakeInputRow (40, InputEventType::PaddleTrigger, 0xC070, 0) };
            pane.Apply   (delta);
            pane.Refresh();

            cycles = GetColumn (pane, InputLogPane::kCycle);

            Assert::IsTrue (cycles == std::vector<std::wstring> { L"", L"200", L"300" }, L"the second strobe and the read");
        }


        //  A strobe at the end of one delta is listed once the read in the
        //  next delta follows it, as a full build lists it.
        TEST_METHOD (AStrobeIsListedWhenTheNextDeltasReadFollowsIt)
        {
            DxuiListView               list;
            InputLogPane               pane (&list, [] (const DebugLogRequest &) {});
            InputLogDelta              delta;
            std::vector<std::wstring>  cycles;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeInputRow (10, InputEventType::PaddleRead,    0xC064, 0x80),
                              MakeInputRow (20, InputEventType::PaddleTrigger, 0xC070, 0) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::IsTrue (GetColumn (pane, InputLogPane::kCycle) == std::vector<std::wstring> { L"", L"100" }, L"no read follows the strobe yet");

            delta       = InputLogDelta();
            delta.newer = { MakeInputRow (30, InputEventType::PaddleRead, 0xC064, 0x80) };
            pane.Apply   (delta);
            pane.Refresh();

            cycles = GetColumn (pane, InputLogPane::kCycle);

            Assert::IsTrue (cycles == std::vector<std::wstring> { L"", L"100", L"200", L"300" }, L"the strobe, then the read after it");
            Assert::AreEqual (4, list.GetRowCount());
        }


        //  Newer rows extend the list with the selection on the same rows.
        TEST_METHOD (NewerRowsLeaveTheSelectionOnItsRows)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta   delta;



            pane.Configure();

            delta.isReset = true;
            delta.newer   = { MakeDiskRow (10, Disk2EventType::MotorCommandOn), MakeDiskRow (20, Disk2EventType::MotorEngaged) };
            pane.Apply   (delta);
            pane.Refresh();

            list.SetSelectedRows ({ 1 }, 1);

            delta       = DiskLogDelta();
            delta.newer = { MakeDiskRow (30, Disk2EventType::DriveSelect), MakeDiskRow (40, Disk2EventType::MotorCommandOff) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 5, pane.GetView().size());
            Assert::IsTrue   (list.GetSelectedRows() == std::vector<int> { 1 });
            Assert::AreEqual (std::wstring (L"Motor command on"), GetColumn (pane, DiskLogPane::kEvent)[1]);
        }


        //  Past the most rows a pane has, the oldest are dropped, the machine's
        //  thread is sent where the rows start now, and the selected row stays
        //  selected.
        TEST_METHOD (TheOldestRowsAreDroppedPastTheMost)
        {
            DxuiListView               list;
            std::vector<std::string>   requests;
            DiskLogPane                pane (&list, [&requests] (const DebugLogRequest & request) { requests.push_back (GetRequestText (request)); });
            DiskLogDelta               delta;
            size_t                     i        = 0;
            size_t                     past     = DiskLogPane::kMaxRows + 1;
            uint64_t                   oldest   = (past - DiskLogPane::kRetainedRows + 1) * 10;



            pane.Configure();
            list.SetRect (RECT { 0, 0, 600, 400 });

            delta.isReset = true;

            for (i = 1; i < past; i++)
            {
                delta.newer.push_back (MakeDiskRow (i * 10, Disk2EventType::DriveSelect));
            }

            pane.Apply   (delta);
            pane.Refresh();

            list.SetTopRow       ((int) past);
            list.SetSelectedRows ({ (int) past - 1 }, (int) past - 1);

            delta       = DiskLogDelta();
            delta.newer = { MakeDiskRow (past * 10, Disk2EventType::MotorCommandOn) };
            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (DiskLogPane::kRetainedRows, pane.GetRows().GetRows().size(), L"down to the rows retained");
            Assert::AreEqual (oldest, pane.GetRows().GetRows().front().position);
            Assert::IsFalse  (pane.GetRows().IsAtStart(), L"the start row offers to rebuild the rows dropped");
            Assert::IsTrue   (std::ranges::find (requests, std::format ("from {}", oldest)) != requests.end(), L"the machine's thread is sent the new oldest row");
            Assert::AreEqual ((size_t) 1, list.GetSelectedRows().size());
            Assert::AreEqual (std::wstring (EventLogText::FormatCycle ((past - 1) * 100)), GetColumn (pane, DiskLogPane::kCycle)[(size_t) list.GetSelectedRows()[0]], L"the same row selected");
        }


        //  Rows brought in by scrolling up are not dropped as they arrive,
        //  though they take the pane past kMaxRows, while the list is on
        //  older rows.
        TEST_METHOD (RowsScrollingUpBroughtInAreNotDropped)
        {
            constexpr size_t           kOlder   = 5000;
            DxuiListView               list;
            std::vector<std::string>   requests;
            DiskLogPane                pane (&list, [&requests] (const DebugLogRequest & request) { requests.push_back (GetRequestText (request)); });
            DiskLogDelta               delta;
            size_t                     i        = 0;
            uint64_t                   first    = kOlder * 10;



            pane.Configure();
            pane.SetShown (true);
            list.SetVisible (true);
            list.SetRect    (RECT { 0, 0, 600, 400 });

            delta.isReset  = true;
            delta.heldFrom = first;

            for (i = 0; i < DiskLogPane::kMaxRows - 1; i++)
            {
                delta.newer.push_back (MakeDiskRow (first + i * 10, Disk2EventType::DriveSelect));
            }

            pane.Apply   (delta);
            pane.Refresh();
            list.SetTopRow (0);
            pane.FollowScroll();
            Assert::AreEqual (std::string ("earlier"), requests.back(), L"the start row is in view");

            delta          = DiskLogDelta();
            delta.heldFrom = 0;

            for (i = 0; i < kOlder; i++)
            {
                delta.older.push_back (MakeDiskRow (i * 10, Disk2EventType::DriveSelect));
            }

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (DiskLogPane::kMaxRows - 1 + kOlder, pane.GetRows().GetRows().size(), L"nothing dropped");
            Assert::AreEqual ((uint64_t) 0, pane.GetRows().GetRows().front().position, L"the rows brought in are first");
        }


        //  While a request for older rows is outstanding nothing is dropped,
        //  even past kHardMaxRows, since the machine's thread sends the rows
        //  before where the rows started then.
        TEST_METHOD (NothingIsDroppedWhileEarlierRowsAreRequested)
        {
            DxuiListView               list;
            std::vector<std::string>   requests;
            DiskLogPane                pane (&list, [&requests] (const DebugLogRequest & request) { requests.push_back (GetRequestText (request)); });
            DiskLogDelta               delta;
            size_t                     i        = 0;
            uint64_t                   first    = 1000;



            pane.Configure();
            pane.SetShown (true);
            list.SetVisible (true);
            list.SetRect    (RECT { 0, 0, 600, 400 });

            delta.isReset  = true;
            delta.heldFrom = first;
            delta.newer    = { MakeDiskRow (first, Disk2EventType::DriveSelect) };

            pane.Apply   (delta);
            pane.Refresh();
            pane.FollowScroll();
            Assert::AreEqual (std::string ("earlier"), requests.back());

            delta          = DiskLogDelta();
            delta.heldFrom = first;

            for (i = 1; i <= DiskLogPane::kHardMaxRows; i++)
            {
                delta.newer.push_back (MakeDiskRow (first + i, Disk2EventType::DriveSelect));
            }

            pane.Apply (delta);

            Assert::AreEqual (DiskLogPane::kHardMaxRows + 1, pane.GetRows().GetRows().size(), L"nothing dropped");
            Assert::AreEqual (first, pane.GetRows().GetHeldFrom(), L"and no new start sent");
        }


        //  A frame can apply a delta of older rows and then one of newer rows
        //  before one refresh; the row at the top stays the one the user was
        //  reading.
        TEST_METHOD (TheTopRowStaysThroughTwoDeltasInAFrame)
        {
            constexpr size_t           kRows   = 100;
            constexpr size_t           kOlder  = 10;
            DxuiListView               list;
            DiskLogPane                pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta               delta;
            size_t                     i       = 0;
            uint64_t                   first   = 1000;



            pane.Configure();
            pane.SetShown (true);
            list.SetVisible (true);
            list.SetRect    (RECT { 0, 0, 600, 400 });

            delta.isReset  = true;
            delta.heldFrom = first;

            for (i = 0; i < kRows; i++)
            {
                delta.newer.push_back (MakeDiskRow (first + i, Disk2EventType::DriveSelect));
            }

            pane.Apply   (delta);
            pane.Refresh();
            list.SetTopRow (1);

            delta          = DiskLogDelta();
            delta.heldFrom = first - kOlder;

            for (i = 0; i < kOlder; i++)
            {
                delta.older.push_back (MakeDiskRow (first - kOlder + i, Disk2EventType::DriveSelect));
            }

            pane.Apply (delta);

            delta          = DiskLogDelta();
            delta.heldFrom = first - kOlder;
            delta.newer    = { MakeDiskRow (first + kRows, Disk2EventType::MotorCommandOn) };

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (EventLogText::FormatCycle (first * 10)), GetColumn (pane, DiskLogPane::kCycle)[(size_t) list.GetTopRow()], L"the row at the top before");
        }


        //  The time is in the locale's format, its clock, markers and
        //  separators, with the milliseconds after the seconds.
        TEST_METHOD (TheTimeFollowsTheLocaleWithMilliseconds)
        {
            SYSTEMTIME  time = {};



            time.wYear         = 2026;
            time.wMonth        = 10;
            time.wDay          = 14;
            time.wHour         = 22;
            time.wMinute       = 42;
            time.wSecond       = 7;
            time.wMilliseconds = 45;

            Assert::AreEqual (std::wstring (L"10:42:07.045 PM"), EventLogText::FormatClockTime (time, L"en-US"));
            Assert::AreEqual (std::wstring (L"22:42:07,045"),    EventLogText::FormatClockTime (time, L"de-DE"));
        }


        TEST_METHOD (MillisecondsGoAfterTheLastSecondsFieldOutsideQuotes)
        {
            Assert::AreEqual (std::wstring (L"h:mm:ss'.123' tt"),     EventLogText::AddMilliseconds (L"h:mm:ss tt",     L".", 123));
            Assert::AreEqual (std::wstring (L"HH:mm:s',007'"),   EventLogText::AddMilliseconds (L"HH:mm:s",        L",", 7));
            Assert::AreEqual (std::wstring (L"H'h's'.500' 'sec'"),    EventLogText::AddMilliseconds (L"H'h's 'sec'",    L".", 500));
            Assert::AreEqual (std::wstring (L"HH:mm"),                EventLogText::AddMilliseconds (L"HH:mm",          L".", 1), L"no seconds, nothing added");
        }
    };




    //  A video or sound row at a position; its cycle is given.
    static IoLogRow  MakeIoRow (uint64_t position, uint64_t cycle, IoEventKind kind, Word address = 0, Byte chip = 0)
    {
        IoLogRow  row;


        row.position      = position;
        row.cycle         = cycle;
        row.event.cycle   = cycle;
        row.event.kind    = kind;
        row.event.address = address;
        row.event.chip    = chip;

        return row;
    }


    static IoLogRow  MakeUnavailableRow (uint64_t position)
    {
        IoLogRow  row;


        row.kind     = DebugLogRowKind::Unavailable;
        row.position = position;

        return row;
    }




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  IoLogPaneTests
    //
    //  The video and sound log panes (FR-198): a video switch's frame, beam
    //  and modes, a sound row's cycles since the last of the same as SOUNDLOG
    //  gives them, the sound log's filter by source, and its options text.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (IoLogPaneTests)
    {
    public:

        //  A layout saved with older headings is for other columns, and one
        //  saved with these has every width applied.
        TEST_METHOD (ALayoutSavedForOlderHeadingsIsDropped)
        {
            DxuiListView  list;
            IoLogPane     pane (&list, [] (const DebugLogRequest &) {}, true);



            pane.Configure();
            pane.SetOptionsText ("lanes=1111;headings=2;columnLayout=110110101 -1,-1,-1,-1,72,-1,105,-1,866");

            Assert::AreEqual (-1, list.GetColumnOverrideWidthPx (IoLogPane::kHorizontal), L"the old widths");
            Assert::AreEqual (-1, list.GetColumnOverrideWidthPx (IoLogPane::kAddress));

            pane.SetOptionsText ("lanes=1111;headings=5;columnLayout=11011101101101 -1,-1,-1,-1,72,-1,-1,105,50,-1,-1,-1,-1,866");

            Assert::AreEqual (72, list.GetColumnOverrideWidthPx (IoLogPane::kHorizontal), L"a width set for Line cycle");
            Assert::AreEqual (50, list.GetColumnOverrideWidthPx (IoLogPane::kSlot));
            Assert::IsTrue   (pane.GetOptionsText().find ("headings=7;") != std::string::npos, L"saved with the version");
        }


        //  Rows of two Mockingboards have different slots, and the Slot
        //  column's filter lists one card's. The speaker's row has no slot.
        TEST_METHOD (TheSoundLogsSlotColumnFiltersOneCardsRows)
        {
            DxuiListView       list;
            IoLogPane          pane   (&list, [] (const DebugLogRequest &) {}, false);
            IEventLogFilter  & filter = pane;
            IoLogDelta         delta;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100, IoEventKind::ViaWrite, 0xC401),
                                MakeIoRow (2, 150, IoEventKind::AyWrite),
                                MakeIoRow (3, 200, IoEventKind::Speaker,  0xC030) };

            delta.newer[0].event.slot = 4;
            delta.newer[1].event.slot = 5;

            pane.Apply   (delta);
            pane.Refresh();

            Assert::IsTrue   (list.IsColumnVisible (IoLogPane::kSlot));
            Assert::AreEqual (std::wstring (L"4"), GetColumn (pane, IoLogPane::kSlot)[1]);
            Assert::AreEqual (std::wstring (L"5"), GetColumn (pane, IoLogPane::kSlot)[2]);
            Assert::AreEqual (std::wstring (L""),  GetColumn (pane, IoLogPane::kSlot)[3]);

            filter.ToggleValue (IoLogPane::kSlot, L"5");
            pane.Refresh();

            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the start row and slot 5's");
            Assert::AreEqual (std::wstring (L"5"), GetColumn (pane, IoLogPane::kSlot)[1]);
        }


        //  Filters saved with the headings before the Slot column move to the
        //  columns they were for.
        TEST_METHOD (SoundLogFiltersSavedBeforeTheSlotColumnMoveToTheirColumns)
        {
            DxuiListView       list;
            IoLogPane          pane (&list, [] (const DebugLogRequest &) {}, false);
            IEventLogFilter  & to   = pane;



            to.SetFilterText ("lanes=1111;headings=2;filters=7:v:SSI-263");
            Assert::IsFalse (to.IsFiltered     (IoLogPane::kSlot));

            to.SetFilterText ("headings=3;filters=7:v:5");
            Assert::IsTrue  (to.IsValueChecked (IoLogPane::kSlot, L"5"), L"saved with these headings");
        }


        //  The video log has no Source column, where the sound log's reset
        //  rows have their label.
        TEST_METHOD (AResetRowOfTheVideoLogIsLabeled)
        {
            DxuiListView  list;
            IoLogPane     pane  (&list, [] (const DebugLogRequest &) {}, true);
            IoLogDelta    delta;



            pane.Configure();

            delta.isReset       = true;
            delta.isAtStart     = true;
            delta.newer         = { MakeIoRow (1, 100, IoEventKind::VideoMode, 0xC050) };
            delta.newer[0].kind = DebugLogRowKind::Reset;

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (EventLogText::GetResetLabel()), GetColumn (pane, IoLogPane::kEvent)[1]);
        }


        TEST_METHOD (AVideoRowInAppleIIModeHasNoAppleIIILabel)
        {
            DxuiListView  list;
            IoLogPane     pane   (&list, [] (const DebugLogRequest &) {}, true);
            IoLogDelta    delta;
            std::wstring  plain;
            std::wstring  label  = L"  (" + TextEncoding::NarrowToWide (Apple3IoLabels::GetLabel (0xC050)) + L")";



            pane.SetIsApple3 (true);
            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100, IoEventKind::VideoMode, 0xC050),
                                MakeIoRow (2, 200, IoEventKind::VideoMode, 0xC050) };

            delta.newer[1].event.isApple2Mode = true;
            plain                             = TextEncoding::NarrowToWide (IoEventLog::FormatEvent (delta.newer[1].event));

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (plain + label, GetColumn (pane, IoLogPane::kEvent)[1]);
            Assert::AreEqual (plain,         GetColumn (pane, IoLogPane::kEvent)[2]);
        }


        //  "Mockingboard 1" was a source until the chips took its place, and no
        //  row has it now, so a filter on it is cleared.
        TEST_METHOD (ASourceFilterSavedBeforeTheChipsIsCleared)
        {
            DxuiListView       list;
            IoLogPane          pane (&list, [] (const DebugLogRequest &) {}, false);
            IEventLogFilter  & to   = pane;



            to.SetFilterText ("headings=3;filters=7:v:5,8:v:Mockingboard 1");
            Assert::IsFalse (to.IsFiltered     (IoLogPane::kSource));
            Assert::IsTrue  (to.IsValueChecked (IoLogPane::kSlot, L"5"));

            to.SetFilterText ("headings=4;filters=8:v:AY 2");
            Assert::IsTrue  (to.IsValueChecked (IoLogPane::kSource, L"AY 2"));
        }


        //  Each chip is a source, and the Event text doesn't repeat it.
        TEST_METHOD (ASoundRowsSourceIsItsChip)
        {
            DxuiListView                list;
            IoLogPane                   pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogDelta                  delta;
            std::vector<std::wstring>   source;
            std::vector<std::wstring>   event;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100, IoEventKind::Speaker,  0xC030),
                                MakeIoRow (2, 150, IoEventKind::ViaWrite, 0xC401),
                                MakeIoRow (3, 200, IoEventKind::AyWrite) };

            delta.newer[1].event.reg   = 1;
            delta.newer[1].event.value = 0x07;
            delta.newer[2].event.chip  = 1;
            delta.newer[2].event.reg   = 8;
            delta.newer[2].event.value = 0x0F;

            pane.Apply   (delta);
            pane.Refresh();

            source = GetColumn (pane, IoLogPane::kSource);
            event  = GetColumn (pane, IoLogPane::kEvent);

            Assert::AreEqual (std::wstring (L"Speaker"),   source[1]);
            Assert::AreEqual (std::wstring (L"Toggled"),   event[1]);
            Assert::AreEqual (std::wstring (L"6522 1"),    source[2]);
            Assert::AreEqual (std::wstring (L"ORA = $07"), event[2]);
            Assert::AreEqual (std::wstring (L"AY 2"),      source[3]);
            Assert::AreEqual (std::wstring (L"R08 = $0F"), event[3]);
            Assert::IsTrue   (pane.GetFilterValues (IoLogPane::kSource) == std::vector<std::wstring> { L"6522 1", L"AY 2", L"Speaker" });
        }


        TEST_METHOD (AVideoRowHasItsFrameBeamAndModes)
        {
            DxuiListView  list;
            IoLogPane     pane (&list, [] (const DebugLogRequest &) {}, true);
            IoLogDelta    delta;
            IoLogRow      row = MakeIoRow (10, 1000, IoEventKind::VideoMode, 0xC057);



            row.event.cycleInFrame = 400;
            row.event.scanline     = 100;
            row.event.cycleInLine  = 30;
            row.event.turnedOn     = IoEventLog::kHires;

            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { row };

            pane.Apply   (delta);
            pane.Refresh();

            Assert::AreEqual (std::wstring (L"600"),   GetColumn (pane, IoLogPane::kFrame)[1],      L"the frame's first cycle");
            Assert::AreEqual (std::wstring (L"100"),   GetColumn (pane, IoLogPane::kLine)[1]);
            Assert::AreEqual (std::wstring (L"30"),    GetColumn (pane, IoLogPane::kHorizontal)[1]);
            Assert::AreEqual (std::wstring (L"$C057"), GetColumn (pane, IoLogPane::kAddress)[1]);
            Assert::AreEqual (TextEncoding::NarrowToWide (IoEventLog::FormatEvent (row.event)), GetColumn (pane, IoLogPane::kEvent)[1], L"as VIDEOLOG writes it");
            Assert::IsTrue   (list.IsColumnVisible (IoLogPane::kLine) && !list.IsColumnVisible (IoLogPane::kSince), L"the beam shown, the gap between writes not");
        }


        //  As SOUNDLOG: the speaker's since its last toggle, a board's since
        //  the last write to any board, and a stretch that can't be
        //  rebuilt starts both again.
        TEST_METHOD (ASoundRowsSinceIsFromTheLastOfTheSame)
        {
            DxuiListView                list;
            IoLogPane                   pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogDelta                  delta;
            std::vector<std::wstring>   since;



            pane.Configure();
            pane.SetEveryRowShown (true);

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100, IoEventKind::Speaker,  0xC030),
                                MakeIoRow (2, 150, IoEventKind::ViaWrite, 0xC401),
                                MakeIoRow (3, 400, IoEventKind::Speaker,  0xC030),
                                MakeIoRow (4, 450, IoEventKind::AyWrite),
                                MakeUnavailableRow (5),
                                MakeIoRow (6, 900, IoEventKind::Speaker,  0xC030) };

            pane.Apply   (delta);
            pane.Refresh();

            since = GetColumn (pane, IoLogPane::kSince);

            Assert::AreEqual (std::wstring (L""),     since[1], L"the first toggle");
            Assert::AreEqual (std::wstring (L""),     since[2], L"the first board write");
            Assert::AreEqual (std::wstring (L"300"), since[3], L"from the speaker's last toggle, not the board's write");
            Assert::AreEqual (std::wstring (L"300"), since[4], L"from the board's last write");
            Assert::AreEqual (std::wstring (L""),     since[6], L"the count starts again");
            Assert::AreEqual (std::wstring (L"Speaker"),        GetColumn (pane, IoLogPane::kSource)[1]);
            Assert::AreEqual (std::wstring (L"6522 1"),         GetColumn (pane, IoLogPane::kSource)[2]);
            Assert::AreEqual (std::wstring (L""),               GetColumn (pane, IoLogPane::kAddress)[4], L"an AY write has no address of its own");
        }


        //  A sort on Since orders by number, not by text, where +1000 would
        //  come before +300; the frame and the gap have thousands separators.
        TEST_METHOD (SinceSortsByNumberAndCountsAreGrouped)
        {
            DxuiListView                list;
            IoLogPane                   pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogDelta                  delta;
            std::vector<std::wstring>   since;



            pane.Configure();
            pane.SetEveryRowShown (true);

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100,  IoEventKind::Speaker, 0xC030),
                                MakeIoRow (2, 1400, IoEventKind::Speaker, 0xC030),
                                MakeIoRow (3, 1700, IoEventKind::Speaker, 0xC030) };

            pane.Apply   (delta);
            pane.Refresh();

            since = GetColumn (pane, IoLogPane::kSince);
            Assert::AreEqual (DebuggerStatusText::FormatCount (1300), since[2], L"grouped as other counts are");

            pane.SortBy  (IoLogPane::kSince);
            pane.Refresh();
            since = GetColumn (pane, IoLogPane::kSince);

            Assert::IsTrue (std::ranges::find (since, std::wstring (L"300")) < std::ranges::find (since, DebuggerStatusText::FormatCount (1300)), L"300 before 1,300");
        }


        TEST_METHOD (TheSoundLogsFilterLeavesOutASource)
        {
            DxuiListView  list;
            IoLogPane     pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogDelta    delta;



            pane.Configure();
            pane.SetEveryRowShown (true);

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100, IoEventKind::Speaker,  0xC030),
                                MakeIoRow (2, 150, IoEventKind::ViaWrite, 0xC401),
                                MakeIoRow (3, 200, IoEventKind::AyWrite) };

            pane.SetLaneShown (IoLogPane::kSpeaker, false);
            pane.Apply        (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the start row and the two board rows");
            Assert::AreEqual (std::wstring (L"6522 1"), GetColumn (pane, IoLogPane::kSource)[1]);
        }


        TEST_METHOD (TheSoundLogFiltersAndLabelsTheSpeechChip)
        {
            DxuiListView  list;
            IoLogPane     pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogDelta    delta;



            pane.Configure();

            delta.isReset   = true;
            delta.isAtStart = true;
            delta.newer     = { MakeIoRow (1, 100, IoEventKind::ViaWrite,    0xC444),
                                MakeIoRow (2, 100, IoEventKind::SpeechWrite, 0xC444) };

            pane.Apply (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 3, pane.GetView().size(), L"the start row and both writes");
            Assert::AreEqual (std::wstring (L"SSI-263"), GetColumn (pane, IoLogPane::kSource)[2]);
            Assert::AreEqual (std::wstring (L"$C444"),   GetColumn (pane, IoLogPane::kAddress)[2]);

            pane.SetLaneShown (IoLogPane::kSpeech, false);
            pane.Refresh();

            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"the start row and the 6522's write");
            Assert::AreEqual (std::wstring (L"6522 1"), GetColumn (pane, IoLogPane::kSource)[1]);
        }


        //  Options saved before the speech chip had a source lack its flag.
        TEST_METHOD (SavedOptionsWithoutTheSpeechChipLeaveItShown)
        {
            DxuiListView  list;
            IoLogPane     pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogPane     read (&list, [] (const DebugLogRequest &) {}, false);
            std::string   text;
            size_t        at = 0;



            pane.Configure();
            pane.SetLaneShown (IoLogPane::kSpeech, false);
            text = pane.GetOptionsText();
            at   = text.find ("1110");
            Assert::IsTrue (at != std::string::npos, L"the flags in the saved text");
            text.erase (at + 3, 1);

            read.SetOptionsText (text);

            Assert::IsTrue (read.IsLaneShown (IoLogPane::kSpeech));
        }


        TEST_METHOD (TheSoundLogsOptionsRoundTrip)
        {
            DxuiListView  list;
            IoLogPane     pane (&list, [] (const DebugLogRequest &) {}, false);
            IoLogPane     read (&list, [] (const DebugLogRequest &) {}, false);



            pane.Configure();
            pane.SetLaneShown (IoLogPane::kAy, false);

            read.SetOptionsText (pane.GetOptionsText());

            Assert::IsTrue  (read.IsLaneShown (IoLogPane::kSpeaker));
            Assert::IsTrue  (read.IsLaneShown (IoLogPane::kVia));
            Assert::IsFalse (read.IsLaneShown (IoLogPane::kAy));
            Assert::IsTrue  (read.IsLaneShown (IoLogPane::kSpeech));
        }
    };
}
