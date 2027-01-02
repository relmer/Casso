#include "Pch.h"

#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/TraceFindProgress.h"
#include "Debugger/TraceFinder.h"
#include "Debugger/TraceRowText.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"
#include "Ui/Debugger/Panes/TraceFindView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindTests
//
//  The trace pane's find over all of history: the row text a search
//  matches, the search the finder runs on the mock target, and the find box
//  that starts it and reports how far it is.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceRowTextTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceRowTextTests)
    {
    public:

        TestCpu  cpu;

        //  LDA $C000 at $0300, labeled START, that read $41 from KBD.
        TraceRecord  MakeRecord()
        {
            TraceRecord  record;



            cpu.InitForTest();

            record.cycles        = 1234;
            record.pc            = 0x0300;
            record.opcode        = 0xAD;
            record.op1           = 0x00;
            record.op2           = 0xC0;
            record.a             = 0x41;
            record.hasAccess     = true;
            record.accessAddress = 0xC000;
            record.accessData    = 0x41;
            return record;
        }

        TraceRowText  MakeText()
        {
            auto  symbols = std::make_shared<SymbolTable>();



            symbols->Add (SymbolTableId::User, "START", 0x0300);
            symbols->Add (SymbolTableId::User, "KBD",   0xC000);
            symbols->SetEnabled (SymbolTableId::User, true);

            return TraceRowText (cpu.GetInstructionSet(), symbols);
        }

        static TraceFindQuery  MakeQuery (const wchar_t * needle)
        {
            TraceFindQuery  query;



            query.needle = needle;
            return query;
        }



        TEST_METHOD (TheCellsAreThePanesColumns)
        {
            TraceRecord          record = MakeRecord();
            TraceRowText         text   = MakeText();
            TraceRowText::Cells  cells;



            text.Describe (record);
            TraceRowText::GetCells (record, TraceLayout::Casso, cells, TraceRowText::GetMarkColumn (TraceLayout::Casso));

            Assert::AreEqual (std::wstring (L"0300"),  cells[1]);
            Assert::AreEqual (std::wstring (L"START"), cells[3]);
            Assert::IsTrue   (cells[4].find (L"LDA") == 0,              L"the instruction");
            Assert::IsTrue   (cells[4].find (L"KBD") != std::wstring::npos, L"its operand's symbol");
            Assert::IsTrue   (cells[5].find (L"A=41") == 0,             L"the registers");
            Assert::IsTrue   (cells[6].find (L"R C000=41 KBD") == 0,    L"the access");
        }


        TEST_METHOD (TheLabelsAreTheRecordsBanksNotTheMappedOnes)
        {
            auto          symbols = std::make_shared<SymbolTable>();
            TraceRecord   record  = MakeRecord();
            TraceRowText  text (cpu.GetInstructionSet(), symbols);



            symbols->SetEnabled (SymbolTableId::User, true);
            symbols->Add (SymbolTableId::User, "ONE",   DebugAddress::MakeBank (1, 0x3000));
            symbols->Add (SymbolTableId::User, "TWO",   DebugAddress::MakeBank (2, 0x3000));
            symbols->Add (SymbolTableId::User, "DATA1", DebugAddress::MakeBank (1, 0x4000));
            symbols->Add (SymbolTableId::User, "DATA2", DebugAddress::MakeBank (2, 0x4000));

            record.pc            = 0x3000;
            record.op1           = 0x00;
            record.op2           = 0x40;
            record.accessAddress = 0x4000;

            for (Byte bank : { (Byte) 1, (Byte) 2, (Byte) 1 })
            {
                std::string  label = (bank == 1) ? "ONE"   : "TWO";
                std::string  data  = (bank == 1) ? "DATA1" : "DATA2";



                record.pcSpace     = DebugAddress::MakeBank (bank, 0x3000);
                record.accessSpace = DebugAddress::MakeBank (bank, 0x4000);
                text.Describe (record);

                Assert::AreEqual (label, record.symbol);
                Assert::AreEqual (data,  record.accessSymbol);
                Assert::AreEqual (data,  record.operandSymbol);
            }
        }


        TEST_METHOD (GSSquaredCellsAreItsTraceWindowsColumns)
        {
            TraceRecord          record = MakeRecord();
            TraceRowText         text   = MakeText();
            TraceRowText::Cells  cells;



            record.cycles = 1234567;
            record.p      = 0xA5;

            text.Describe (record);
            TraceRowText::GetCells (record, TraceLayout::GSSquared, cells, TraceRowText::GetMarkColumn (TraceLayout::GSSquared));

            Assert::AreEqual (std::wstring (L"1234567"),   cells[0], L"the cycle count in decimal, with no commas");
            Assert::AreEqual (std::wstring (L"41"),        cells[1], L"A");
            Assert::AreEqual (std::wstring (L"A5"),        cells[5], L"P as a byte");
            Assert::AreEqual (std::wstring (L"0300"),      cells[6], L"the PC");
            Assert::AreEqual (std::wstring (L"LDA $C000"), cells[8], L"the operand in hex");
            Assert::AreEqual (std::wstring (L"C000> 41"),  cells[9], L"the access, > for a read");
            Assert::AreEqual (std::wstring (L"KBD"),       cells[10], L"the access's name first");
        }


        TEST_METHOD (GSSquaredLabelFallsBackToThePcThenTheOperand)
        {
            TraceRecord          record = MakeRecord();
            TraceRowText         text   = MakeText();
            TraceRowText::Cells  cells;



            record.hasAccess = false;

            text.Describe (record);
            TraceRowText::GetCells (record, TraceLayout::GSSquared, cells, TraceRowText::GetMarkColumn (TraceLayout::GSSquared));

            Assert::IsTrue   (cells[9].empty(),                                L"no access, no address or value");
            Assert::AreEqual (std::wstring (L"START"), cells[10],               L"the PC's name");

            record        = MakeRecord();
            record.pc     = 0x0310;
            record.opcode = 0x20;           // JSR $C000
            record.hasAccess = false;

            text.Describe (record);
            TraceRowText::GetCells (record, TraceLayout::GSSquared, cells, TraceRowText::GetMarkColumn (TraceLayout::GSSquared));

            Assert::AreEqual (std::wstring (L"KBD"), cells[10], L"the operand's name");
        }


        TEST_METHOD (GSSquaredFindSearchesItsColumns)
        {
            TraceRowText    text  = MakeText();
            TraceFindQuery  query = MakeQuery (L"C000> 41");



            query.layout = TraceLayout::GSSquared;
            query.columns.assign (TraceRowText::GetColumnCount (TraceLayout::GSSquared), true);

            text.SetQuery (query);
            Assert::IsTrue (text.Matches (MakeRecord()), L"the access column");

            query.columns[9] = false;
            text.SetQuery (query);
            Assert::IsFalse (text.Matches (MakeRecord()), L"the access column is hidden");
        }



        TEST_METHOD (AFindMatchesTheTextTheRowShows)
        {
            TraceRowText    text  = MakeText();
            TraceFindQuery  query = MakeQuery (L"start");



            text.SetQuery (query);
            Assert::IsTrue  (text.Matches (MakeRecord()), L"the label, in any case");

            query.matchCase = true;
            text.SetQuery (query);
            Assert::IsFalse (text.Matches (MakeRecord()), L"case matters");

            text.SetQuery (MakeQuery (L"JMP"));
            Assert::IsFalse (text.Matches (MakeRecord()), L"text the row doesn't have");
        }



        TEST_METHOD (WholeWordAndRegularExpressionApply)
        {
            TraceRowText    text  = MakeText();
            TraceFindQuery  query = MakeQuery (L"STAR");



            query.wholeWord = true;
            text.SetQuery (query);
            Assert::IsFalse (text.Matches (MakeRecord()), L"part of a word");

            query           = MakeQuery (L"LDA\\s+KBD");
            query.isRegex   = true;
            text.SetQuery (query);
            Assert::IsTrue  (text.Matches (MakeRecord()), L"a regular expression");

            query.needle = L"([";
            text.SetQuery (query);
            Assert::IsFalse (text.Matches (MakeRecord()), L"one that doesn't compile matches nothing");
        }



        TEST_METHOD (TheRegistersHaveSeparateColumnsToo)
        {
            TraceRecord          record;
            TraceRowText::Cells  cells;



            record.a  = 0x41;
            record.x  = 0x02;
            record.y  = 0x03;
            record.sp = 0xFD;
            record.p  = 0x81;
            TraceRowText::GetCells (record, TraceLayout::Casso, cells, TraceRowText::GetMarkColumn (TraceLayout::Casso));

            Assert::AreEqual (std::wstring (L"A=41 X=02 Y=03 SP=FD N......C"), cells[(size_t) TraceColumn::Registers]);
            Assert::AreEqual (std::wstring (L"41"),                            cells[(size_t) TraceColumn::A]);
            Assert::AreEqual (std::wstring (L"02"),                            cells[(size_t) TraceColumn::X]);
            Assert::AreEqual (std::wstring (L"03"),                            cells[(size_t) TraceColumn::Y]);
            Assert::AreEqual (std::wstring (L"FD"),                            cells[(size_t) TraceColumn::Sp]);
            Assert::AreEqual (std::wstring (L"N......C"),                      cells[(size_t) TraceColumn::Flags]);
        }



        TEST_METHOD (AHiddenColumnIsNotSearched)
        {
            TraceRowText    text  = MakeText();
            TraceFindQuery  query = MakeQuery (L"START");



            query.columns.assign (TraceRowText::GetColumnCount (TraceLayout::Casso), true);
            query.columns[3] = false;

            text.SetQuery (query);
            Assert::IsFalse (text.Matches (MakeRecord()), L"the label column is hidden");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceFinderTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceFinderTests)
    {
    public:

        using Rig = HandlerRig<TraceHandlers>;

        TestCpu  cpu;

        //  NOPs at $0300 on, a JSR at each index in jsrs, each three
        //  cycles after the last.
        void Fill (Rig & rig, size_t count, std::vector<size_t> jsrs)
        {
            TraceRecord  record;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            for (size_t i = 0; i < count; i++)
            {
                record        = TraceRecord();
                record.cycles = i * 3;
                record.pc     = (Word) (0x0300 + i);
                record.opcode = (std::ranges::find (jsrs, i) != jsrs.end()) ? 0x20 : 0xEA;
                rig.target.trace.push_back (record);
            }
        }

        static TraceFindRequest  MakeRequest (size_t first, bool isForward)
        {
            TraceFindRequest  request;



            request.id           = 7;
            request.query.needle = L"JSR";
            request.first        = first;
            request.isForward    = isForward;
            return request;
        }



        TEST_METHOD (HistoryFindListsMatchesUpToTheNewest)
        {
            Rig                         rig;
            std::vector<std::string>    lines;



            Fill (rig, 20, { 3, 12, 16 });

            lines = rig.RunOk ("HISTORY FIND MAX 5 jsr").text;

            Assert::AreEqual ((size_t) 4, lines.size());
            Assert::IsTrue   (lines[0].find ("JSR") != std::string::npos, L"the row as HISTORY lists it");
            Assert::AreEqual (std::string ("No more matches up to the newest instruction."), lines[3]);
        }



        TEST_METHOD (HistoryFindBackFromACycleFindsTheOneBefore)
        {
            Rig                         rig;
            std::vector<std::string>    lines;



            Fill (rig, 20, { 3, 12, 16 });

            lines = rig.RunOk ("HISTORY FIND BACK FROM 45 JSR").text;

            Assert::AreEqual ((size_t) 1, lines.size(), L"one match by default");
            Assert::IsTrue   (lines[0].find ("030C") != std::string::npos, L"the JSR at cycle 36");
            Assert::AreEqual (std::string ("No matches"), rig.RunOk ("HISTORY FIND CASE jsr").text.at (0).substr (0, 10));
        }



        TEST_METHOD (HistoryFindStopsAtItsLimitAndSaysHowToGoOn)
        {
            Rig                         rig;
            std::vector<std::string>    lines;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.traceSearchHeld = true;

            lines = rig.RunOk ("HISTORY FIND LIMIT 0 JSR").text;

            Assert::AreEqual (std::string ("Stopped after 0 seconds, 50% searched, at cycle 30. To go on, use HISTORY FIND FROM 30 LIMIT 0 JSR."), lines.back());
            Assert::AreEqual (1, rig.target.traceSearchCancels);
        }



        //  Cycle 0 is no place to go on from: a search back from there finds
        //  nothing.
        TEST_METHOD (HistoryFindWithNothingSearchedSuggestsMoreTime)
        {
            Rig  rig;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.traceSearchHeld = true;
            rig.target.traceSearchIdle = true;

            Assert::AreEqual (std::string ("Nothing was searched in 0 seconds. To allow more time, use HISTORY FIND BACK LIMIT 30 JSR."),
                              rig.RunOk ("HISTORY FIND BACK LIMIT 0 JSR").text.back());
            Assert::AreEqual (std::string ("Nothing was searched in 0 seconds. To allow more time, use HISTORY FIND FROM 9 LIMIT 30 JSR."),
                              rig.RunOk ("HISTORY FIND FROM 9 LIMIT 0 JSR").text.back());
        }



        TEST_METHOD (HistoryFindCanceledWithNothingSearchedHasNoCycle)
        {
            Rig                rig;
            TraceFindProgress  progress;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.traceSearchHeld   = true;
            rig.target.traceSearchIdle   = true;
            rig.target.onTraceSearchPoll = [&] { (void) progress.TryRequestCancel(); };
            rig.session.SetFindProgress (&progress);

            Assert::AreEqual (std::string ("Search canceled before anything was searched."), rig.RunOk ("HISTORY FIND JSR").text.back());
        }



        TEST_METHOD (HistoryFindFromTheConsoleReportsProgressAndCancels)
        {
            Rig                         rig;
            TraceFindProgress           progress;
            std::vector<std::string>    lines;
            bool                        wasRunning = false;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.traceSearchHeld   = true;
            rig.target.onTraceSearchPoll = [&]
            {
                wasRunning = progress.IsRunning();
                (void) progress.TryRequestCancel();
            };
            rig.session.SetFindProgress (&progress);

            lines = rig.RunOk ("HISTORY FIND JSR").text;

            Assert::IsTrue   (wasRunning, L"under way while the search runs");
            Assert::AreEqual ((uint64_t) 10, progress.GetSearched(), L"half of the trace");
            Assert::AreEqual ((uint64_t) 20, progress.GetTotal());
            Assert::IsFalse  (progress.IsRunning(), L"over once the reply is built");
            Assert::AreEqual (std::string ("Search canceled at cycle 30, 0 matches found. To go on, use HISTORY FIND FROM 30 JSR."), lines.back());
            Assert::AreEqual (1, rig.target.traceSearchCancels);
        }



        TEST_METHOD (HistoryFindFromTheConsoleEndsWhenTheStopTestFires)
        {
            Rig                         rig;
            TraceFindProgress           progress;
            std::vector<std::string>    lines;
            bool                        isStopped = false;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.traceSearchHeld   = true;
            rig.target.onTraceSearchPoll = [&] { isStopped = true; };
            progress.SetStopTest ([&] { return isStopped; });
            rig.session.SetFindProgress (&progress);

            lines = rig.RunOk ("HISTORY FIND JSR").text;

            Assert::IsTrue   (lines.back().find ("Search canceled at cycle") == 0, L"no limit, yet the search ends");
            Assert::AreEqual (1, rig.target.traceSearchCancels);
        }



        TEST_METHOD (HistoryFindCanceledKeepsTheMatchesFound)
        {
            Rig                         rig;
            TraceFindProgress           progress;
            std::vector<std::string>    lines;
            int                         polls = 0;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.onTraceSearchPoll = [&]
            {
                //  The first search finds the JSR at 3; the second runs until
                //  the cancel.
                if (++polls == 2)
                {
                    rig.target.traceSearchHeld = true;
                    rig.target.StartTraceSearch (4, true, [] (const TraceRecord &) { return false; });
                    (void) progress.TryRequestCancel();
                }
            };
            rig.session.SetFindProgress (&progress);

            lines = rig.RunOk ("HISTORY FIND MAX 5 JSR").text;

            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::IsTrue   (lines[0].find ("JSR") != std::string::npos, L"the match before the cancel");
            Assert::IsTrue   (lines[1].find ("Search canceled at cycle") == 0, L"and that it was canceled");
            Assert::IsTrue   (lines[1].find ("1 match found") != std::string::npos);
        }



        TEST_METHOD (HistoryFindWithoutProgressIgnoresACancel)
        {
            Rig                         rig;
            TraceFindProgress           progress;



            Fill (rig, 20, { 3, 12, 16 });
            rig.target.traceSearchHeld = true;
            progress.Begin();
            (void) progress.TryRequestCancel();

            Assert::IsTrue (rig.RunOk ("HISTORY FIND LIMIT 0 JSR").text.back().find ("Stopped after 0 seconds") == 0, L"an MCP caller stops at its limit");
        }



        TEST_METHOD (TheProgressTextCountsTheSearchAndTheMatches)
        {
            TraceFindProgress  progress;
            std::string        text;



            Assert::IsFalse  (progress.TryGetStatusText (text), L"nothing while no search runs");
            Assert::IsFalse  (progress.TryRequestCancel(),      L"nothing to cancel");

            progress.Begin();
            progress.Update (420, 1000, 1);

            Assert::IsTrue   (progress.TryGetStatusText (text));
            Assert::AreEqual (std::string ("Searching history: 42% (420 of 1000 instructions), 1 match. Press Esc to cancel."), text);
            Assert::AreEqual (0, TraceFindProgress::GetPercent (5, 0), L"an empty total");

            Assert::IsTrue   (progress.TryRequestCancel());
            Assert::IsTrue   (progress.IsCancelRequested());

            progress.End();

            Assert::IsFalse  (progress.IsCancelRequested(), L"cleared for the next search");
            Assert::IsFalse  (progress.TryGetStatusText (text));
        }


        TEST_METHOD (NextFindsTheNearestNewerMatch)
        {
            Rig          rig;
            TraceFinder  finder;



            Fill (rig, 20, { 3, 12, 16 });

            finder.Start (rig.session, MakeRequest (5, true));

            Assert::IsTrue   (finder.GetState().outcome == TraceSearchOutcome::Found);
            Assert::AreEqual ((size_t) 12,   finder.GetState().index);
            Assert::AreEqual ((uint64_t) 36, finder.GetState().cycle);
            Assert::AreEqual ((uint64_t) 7,  finder.GetState().id);
        }



        TEST_METHOD (PreviousFindsTheNearestOlderMatch)
        {
            Rig          rig;
            TraceFinder  finder;



            Fill (rig, 20, { 3, 12, 16 });

            finder.Start (rig.session, MakeRequest (12, false));

            Assert::IsTrue   (finder.GetState().outcome == TraceSearchOutcome::Found);
            Assert::AreEqual ((size_t) 3, finder.GetState().index, L"the row the search starts from is not searched");
            Assert::IsFalse  (finder.GetState().isForward);
        }



        TEST_METHOD (AnEndWithNoMatchIsReported)
        {
            Rig          rig;
            TraceFinder  finder;



            Fill (rig, 20, { 3 });

            finder.Start (rig.session, MakeRequest (4, true));

            Assert::IsTrue   (finder.GetState().outcome == TraceSearchOutcome::NotFound);
            Assert::AreEqual (finder.GetState().total, finder.GetState().searched, L"every row after it searched");
        }



        TEST_METHOD (ARunningSearchReportsProgressAndCanBeCanceled)
        {
            Rig          rig;
            TraceFinder  finder;



            Fill (rig, 20, {});
            rig.target.traceSearchHeld = true;

            finder.Start (rig.session, MakeRequest (0, true));

            Assert::IsTrue   (finder.GetState().outcome == TraceSearchOutcome::Running);
            Assert::AreEqual ((uint64_t) 10, finder.GetState().searched);
            Assert::IsFalse  (finder.Pump (rig.target), L"no change, so nothing to send");

            finder.Cancel (rig.target);

            Assert::IsTrue   (finder.GetState().outcome == TraceSearchOutcome::Canceled);
            Assert::AreEqual (1, rig.target.traceSearchCancels);
            Assert::IsFalse  (finder.Pump (rig.target), L"a canceled search is over");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceFindViewTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceFindViewTests)
    {
    public:

        struct Rig
        {
            DxuiListView                    list;
            std::vector<TraceFindRequest>   requests;
            int                             cancels  = 0;
            std::vector<std::wstring>       statuses;
            TraceFindView                   find;

            Rig() :
                find (list,
                      [this] (const TraceFindRequest & request) { requests.push_back (request); },
                      [this] { cancels++; })
            {
                list.SetColumns ({ { L"Cycles", 0 }, { L"PC", 0 }, { L"Bytes", 0 }, { L"Label", 0 },
                                   { L"Instruction", 0 }, { L"Registers", 0 }, { L"Access", 0 } });
                list.SetVirtualRowCount (100);
                find.SetFindStatusSink ([this] (const std::wstring & text) { statuses.push_back (text); });
            }

            void  Next (bool forward)
            {
                int  index = 0;
                int  count = 0;

                (void) find.SelectMatch (L"JSR", true, false, false, forward, index, count);
            }
        };



        TEST_METHOD (NextAndPreviousSearchFromTheSelectedRow)
        {
            Rig  rig;



            rig.list.SetSelectedRow (40);

            rig.Next (true);
            rig.Next (false);

            Assert::AreEqual ((size_t) 2,  rig.requests.size());
            Assert::AreEqual ((size_t) 41, rig.requests[0].first, L"Next starts after the selected row");
            Assert::IsTrue   (rig.requests[0].isForward);
            Assert::AreEqual ((size_t) 40, rig.requests[1].first, L"Previous, before it");
            Assert::IsFalse  (rig.requests[1].isForward);
            Assert::IsTrue   (rig.requests[0].query.matchCase && rig.requests[0].query.needle == L"JSR");
            Assert::AreEqual (TraceRowText::GetColumnCount (TraceLayout::Casso), rig.requests[0].query.columns.size(), L"the visible columns");
        }



        TEST_METHOD (TheBoxShowsProgressThenSelectsTheMatch)
        {
            Rig             rig;
            TraceFindState  state;
            std::wstring    status;



            rig.Next (true);

            Assert::IsTrue   (rig.find.TryGetFindStatus (status));
            Assert::AreEqual (std::wstring (L"Searching..."), status);

            state.id        = rig.requests[0].id;
            state.outcome   = TraceSearchOutcome::Running;
            state.searched  = 40;
            state.total     = 100;
            rig.find.Apply (state);
            Assert::AreEqual (std::wstring (L"Searching... 40%"), rig.statuses.back());

            state.outcome = TraceSearchOutcome::Found;
            state.index   = 77;
            state.cycle   = 99;
            rig.find.Apply (state);

            Assert::AreEqual (77, rig.list.GetSelectedRow(), L"the match is selected");
            Assert::IsTrue   (rig.statuses.back().find (L"Match at cycle ") == 0);
        }



        TEST_METHOD (AnotherFindsStateIsIgnored)
        {
            Rig             rig;
            TraceFindState  state;



            rig.Next (true);

            state.id      = rig.requests[0].id + 1;
            state.outcome = TraceSearchOutcome::Found;
            state.index   = 5;
            rig.find.Apply (state);

            Assert::IsTrue (rig.statuses.empty());
            Assert::AreNotEqual (5, rig.list.GetSelectedRow());
        }



        TEST_METHOD (EscapeStopsARunningSearchOnly)
        {
            Rig  rig;



            Assert::IsFalse  (rig.find.TryCancelFind(), L"nothing running");

            rig.Next (true);

            Assert::IsTrue   (rig.find.TryCancelFind());
            Assert::AreEqual (1, rig.cancels);
            Assert::AreEqual (std::wstring (L"Search canceled"), rig.statuses.back());
            Assert::IsFalse  (rig.find.TryCancelFind(), L"already stopped");
        }



        TEST_METHOD (TheEndsOfHistoryAreReported)
        {
            TraceFindState  state;



            state.outcome   = TraceSearchOutcome::NotFound;
            state.isForward = false;
            Assert::AreEqual (std::wstring (L"No more matches back to the start of history"), TraceFindView::GetStatusText (state));

            state.isForward = true;
            Assert::AreEqual (std::wstring (L"No more matches up to the newest instruction"), TraceFindView::GetStatusText (state));

            state.isInRows = true;
            Assert::AreEqual (std::wstring (L"No more matches up to the newest row"), TraceFindView::GetStatusText (state));

            state.isForward = false;
            Assert::AreEqual (std::wstring (L"No more matches back to the oldest row"), TraceFindView::GetStatusText (state));

            state.outcome = TraceSearchOutcome::Failed;
            Assert::AreEqual (std::wstring (L"Search failed"), TraceFindView::GetStatusText (state));
        }
    };
}
