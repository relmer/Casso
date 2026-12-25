#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Events/TraceEventProbe.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/TraceInterruptMarks.h"
#include "Debugger/TraceRowText.h"
#include "HandlerTestRig.h"
#include "HResultAssert.h"
#include "Ui/Debugger/Panes/TracePane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceInterruptMarksTests
//
//  The marks on a trace row for an interrupt: on the handler's first
//  instruction, by kind, and on BRK and RTI, in the text line, the pane's
//  cells, a find and the channel's JSON.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (TraceInterruptMarksTests)
    {
    public:

        using Rig = MachineHandlerRig<TraceHandlers>;

        static constexpr Word  kStart = 0x0300;
        static constexpr Byte  kInx   = 0xE8;
        static constexpr Byte  kBrk   = 0x00;
        static constexpr Byte  kRti   = 0x40;

        static TraceRecord  MakeRecord (Byte opcode, TraceInterrupt interrupt)
        {
            TraceRecord  record;



            record.pc        = kStart;
            record.opcode    = opcode;
            record.interrupt = interrupt;
            return record;
        }

        //  CLI, then INX until something else happens.
        static void  LoadProgram (Rig & rig)
        {
            rig.Load (kStart, { 0x58, kInx, kInx, kInx, kInx, kInx, kInx, kInx }, kStart);
        }

        static void  RaiseNmi (Rig & rig)
        {
            rig.machine.GetCpu()->SetInterruptLine (CpuInterruptKind::kNonMaskable, true);
            rig.machine.GetCpu()->SetInterruptLine (CpuInterruptKind::kNonMaskable, false);
        }



        TEST_METHOD (EachKindHasAMark)
        {
            Assert::AreEqual (std::string(),              TraceInterruptMarks::GetText (MakeRecord (kInx, TraceInterrupt::None)));
            Assert::AreEqual (std::string ("[IRQ]"),      TraceInterruptMarks::GetText (MakeRecord (kInx, TraceInterrupt::Irq)));
            Assert::AreEqual (std::string ("[NMI]"),      TraceInterruptMarks::GetText (MakeRecord (kInx, TraceInterrupt::Nmi)));
            Assert::AreEqual (std::string ("[BRK]"),      TraceInterruptMarks::GetText (MakeRecord (kBrk, TraceInterrupt::None)));
            Assert::AreEqual (std::string ("[RTI]"),      TraceInterruptMarks::GetText (MakeRecord (kRti, TraceInterrupt::None)));
            Assert::AreEqual (std::string ("[NMI] [RTI]"), TraceInterruptMarks::GetText (MakeRecord (kRti, TraceInterrupt::Nmi)), L"a handler that is only an RTI");
        }



        TEST_METHOD (AnEntryNotAvailableHasNoMark)
        {
            TraceRecord  record = MakeRecord (kBrk, TraceInterrupt::Irq);



            record.isAvailable = false;

            Assert::AreEqual (std::string(), TraceInterruptMarks::GetText (record));
        }



        TEST_METHOD (TheTextLineEndsWithTheMark)
        {
            Assert::IsTrue (AppleWinFormatter::FormatTraceLine (MakeRecord (kInx, TraceInterrupt::Nmi)).ends_with ("........  [NMI]"));
            Assert::IsTrue (AppleWinFormatter::FormatTraceLine (MakeRecord (kRti, TraceInterrupt::None)).ends_with ("........  [RTI]"));
        }



        //  A find for IRQ matches the handler's first instruction, and no
        //  other row.
        TEST_METHOD (AFindForTheKindMatchesInEitherLayout)
        {
            for (TraceLayout layout : { TraceLayout::Casso, TraceLayout::GSSquared })
            {
                TraceRowText    text  (nullptr, std::make_shared<const SymbolTable>());
                TraceFindQuery  query;



                query.needle = L"irq";
                query.layout = layout;
                text.SetQuery (query);

                Assert::IsTrue  (text.Matches (MakeRecord (kInx, TraceInterrupt::Irq)));
                Assert::IsFalse (text.Matches (MakeRecord (kInx, TraceInterrupt::Nmi)));
                Assert::IsFalse (text.Matches (MakeRecord (kInx, TraceInterrupt::None)));
            }
        }



        TEST_METHOD (ThePaneColorsTheMark)
        {
            DxuiListView                        list;
            TracePane                           pane   (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState    trace;
            DebuggerTextColors::Set             colors;
            std::vector<DxuiListView::Cell>     row;
            const DxuiListView::Cell          * access = nullptr;



            colors.annotation = 0xFF57A64A;
            pane.Configure();
            pane.SetColors (colors);

            trace.total   = 2;
            trace.entries = { MakeRecord (kInx, TraceInterrupt::None), MakeRecord (kInx, TraceInterrupt::Irq) };
            pane.Apply (trace);

            pane.ProvideRow (0, row);
            Assert::IsTrue (row[TraceRowText::kCassoAccessColumn].colorRanges.empty(), L"no mark, no color");

            pane.ProvideRow (1, row);
            access = &row[TraceRowText::kCassoAccessColumn];

            Assert::AreEqual (std::wstring (L"[IRQ]"), access->text);
            Assert::AreEqual ((size_t) 1, access->colorRanges.size());
            Assert::AreEqual (0,                 std::get<0> (access->colorRanges[0]));
            Assert::AreEqual (5,                 std::get<1> (access->colorRanges[0]));
            Assert::AreEqual (colors.annotation, std::get<2> (access->colorRanges[0]));
        }



        TEST_METHOD (TheMarkIsVisibleAndFoundWithTheAccessColumnHidden)
        {
            DxuiListView                      list;
            TracePane                         pane    (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState  trace;
            TraceRowText                      text    (nullptr, std::make_shared<SymbolTable>());
            TraceColumns                      columns;
            TraceFindQuery                    query;
            std::vector<DxuiListView::Cell>   row;



            Assert::IsTrue (TraceColumns::TryParseShown ("PC,INSTR", columns));
            pane.Configure();
            pane.SetTraceColumns (columns);

            trace.total   = 1;
            trace.entries = { MakeRecord (kInx, TraceInterrupt::Irq) };
            pane.Apply (trace);
            pane.ProvideRow (0, row);
            Assert::IsTrue (row[TraceRowText::kCassoInstructionColumn].text.ends_with (L"[IRQ]"));

            query.needle = L"[IRQ]";

            for (size_t c = 0; c < TraceColumns::kCount; c++)
            {
                query.columns.push_back (columns.IsShown ((TraceColumn) c));
            }

            text.SetQuery (query);
            Assert::IsTrue (text.Matches (trace.entries[0]));
        }



        TEST_METHOD (TheChannelHasTheKind)
        {
            TraceData    data;
            Reply        reply;
            std::string  json;



            data.entries = { MakeRecord (kInx, TraceInterrupt::Irq), MakeRecord (kInx, TraceInterrupt::Nmi), MakeRecord (kInx, TraceInterrupt::None) };
            reply.data   = std::move (data);
            json         = ReplyJson::WriteReply (reply, std::nullopt);

            Assert::IsTrue (json.find ("\"interrupt\":\"irq\"") != std::string::npos);
            Assert::IsTrue (json.find ("\"interrupt\":\"nmi\"") != std::string::npos);
            Assert::IsTrue (json.find ("\"interrupt\":null")    != std::string::npos);
        }



        //  On a real machine, the tag is on the first instruction after the
        //  vector is taken and on no other. The ROM's NMI vector is $03FB, where
        //  the INX is.
        TEST_METHOD (ARealInterruptIsMarkedByKind)
        {
            Rig                       rig;
            std::vector<TraceRecord>  entries;
            std::string               found;



            rig.Load (0x03FB, { kInx, kInx, kInx, kInx }, kStart);
            LoadProgram (rig);
            rig.RunOk ("HISTORY ON");
            rig.RunOk ("T 2");

            rig.machine.GetCpu()->SetInterruptLine (CpuInterruptKind::kMaskable, true);
            rig.RunOk ("T 3");
            rig.machine.GetCpu()->SetInterruptLine (CpuInterruptKind::kMaskable, false);

            RaiseNmi (rig);
            rig.RunOk ("T 3");

            rig.target.GetTraceWindow (0, rig.target.GetTraceSize(), entries);

            Assert::IsTrue   (entries.size() > 4, std::format (L"{} entries", entries.size()).c_str());
            Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (entries, TraceInterrupt::Irq, &TraceRecord::interrupt));
            Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (entries, TraceInterrupt::Nmi, &TraceRecord::interrupt));
            Assert::IsTrue   (entries[2].interrupt == TraceInterrupt::Irq, L"right after the two instructions before it");

            found = rig.RunOk ("HISTORY FIND [NMI]").text.at (0);
            Assert::IsTrue   (found.ends_with ("[NMI]"), TextEncoding::NarrowToWide (found).c_str());
        }



        //  A rebuild from history uses the same probe, so its entries have the
        //  tag.
        TEST_METHOD (ARebuiltEntryHasTheTag)
        {
            Rig                                            rig;
            TraceEventProbe                                probe;
            std::vector<DebugEventEntry<CpuTrace::Entry>>  entries;
            HRESULT                                        hr      = S_OK;



            LoadProgram (rig);

            hr = probe.Attach (rig.machine, entries);
            AssertSucceeded (hr, L"Attach");

            RaiseNmi (rig);
            rig.machine.GetRunner().RunCycles (20);
            probe.Detach (rig.machine);

            Assert::IsFalse  (entries.empty());
            Assert::AreEqual ((int) CpuTrace::kIntrNmi, (int) entries[0].event.intr);
        }
    };
}
