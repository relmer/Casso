#include "Pch.h"

#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/TraceSaveDialog.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceSaveDialogTests
    //
    //  The choices of File > "Save trace...": the HISTORY SAVE they make, and
    //  the reason for choices that make none (FR-440).
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceSaveDialogTests)
    {
    public:
        using Fields = TraceSaveDialog::Fields;
        using Range  = TraceSaveDialog::Range;
        using Cycles = TraceSaveDialog::Cycles;

        static bool MakeSave (const Fields & fields, DebuggerAction & action, std::wstring & error)
        {
            return TraceSaveDialog::TryMakeSave ("run.txt", fields, CommandMode::AppleWin, action, error);
        }



        TEST_METHOD (SinceTheLastStopIsChosenWhileStopped)
        {
            Assert::AreEqual ((int) Range::SinceStop, (int) TraceSaveDialog::GetInitialFields (true,  false, TraceColumns(), TraceSkip()).range);
            Assert::AreEqual ((int) Range::Newest,    (int) TraceSaveDialog::GetInitialFields (false, false, TraceColumns(), TraceSkip()).range);
        }



        TEST_METHOD (TheColumnsAndCallsStartAsThePanes)
        {
            using Calls = TraceSaveDialog::Calls;

            TraceColumns  columns;
            TraceSkip     none;
            TraceSkip     all;
            TraceSkip     routine;
            Fields        fields;



            Assert::IsTrue (columns.SetShown (TraceColumn::Cycles, false));
            Assert::IsTrue (columns.SetShown (TraceColumn::A,      true));
            all.areCallsSkipped = true;
            routine.routines.push_back ({ 0xFDED, 0xFDED });

            fields = TraceSaveDialog::GetInitialFields (true, false, columns, routine);

            Assert::IsTrue   (fields.columns == columns);
            Assert::IsTrue   (fields.skip == routine);
            Assert::AreEqual ((int) Cycles::Off,      (int) fields.cycles, L"the pane hides the cycles");
            Assert::AreEqual ((int) Cycles::Absolute, (int) TraceSaveDialog::GetInitialFields (true, false, TraceColumns(), none).cycles);

            Assert::AreEqual ((int) Calls::Save,   (int) TraceSaveDialog::GetCallsFor (none));
            Assert::AreEqual ((int) Calls::Skip,   (int) TraceSaveDialog::GetCallsFor (all));
            Assert::AreEqual ((int) Calls::AsPane, (int) TraceSaveDialog::GetCallsFor (routine));
        }



        TEST_METHOD (TheMarksAreChosenWhenBothAreSet)
        {
            Assert::AreEqual ((int) Range::Marks, (int) TraceSaveDialog::GetInitialFields (true,  true, TraceColumns(), TraceSkip()).range);
            Assert::AreEqual ((int) Range::Marks, (int) TraceSaveDialog::GetInitialFields (false, true, TraceColumns(), TraceSkip()).range);
        }



        TEST_METHOD (TheChoicesMakeTheMatchingSave)
        {
            Fields          fields;
            DebuggerAction  action;
            std::wstring    error;



            fields.range       = Range::Frames;
            fields.number      = L" 5 ";
            fields.cycles      = Cycles::FromFirstLine;
            fields.isCollapsed = true;
            fields.condition   = L"X == 0";

            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" FRAMES 5 CYCLES FROM0 COLLAPSE IF X == 0"), action.echo);
            Assert::AreEqual ((int) DebugVerb::SaveHistory,             (int) action.command.verb);
            Assert::AreEqual ((int) HistoryRange::Frames,               (int) action.command.historyRange);
            Assert::AreEqual ((uint64_t) 5,                             action.command.rangeArgument.value());
            Assert::AreEqual ((int) TraceCycleColumn::FromFirstLine,    (int) action.command.cycleColumn);
            Assert::IsTrue   (action.command.isCollapsed);
            Assert::IsFalse  (action.command.expression.IsEmpty());
        }



        TEST_METHOD (SkippedCallsAreInTheSave)
        {
            using Calls = TraceSaveDialog::Calls;

            Fields          fields;
            DebuggerAction  action;
            std::wstring    error;
            TraceSkip       pane;
            TraceSkip       all;



            pane.routines       = { { 0xFDED, 0xFDED }, { 0xF800, 0xFFFF } };
            all.areCallsSkipped = true;

            Assert::AreEqual ((size_t) 2, TraceSaveDialog::GetCallsItems (TraceSkip()).size());
            Assert::AreEqual ((size_t) 2, TraceSaveDialog::GetCallsItems (all).size(), L"the second choice already is the pane's");
            Assert::AreEqual ((size_t) 3, TraceSaveDialog::GetCallsItems (pane).size());

            Assert::IsTrue   (TraceSaveDialog::GetSkipFor (Calls::Save, pane).IsEmpty());

            fields.skip = TraceSaveDialog::GetSkipFor (Calls::Skip, pane);
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" SKIP CALLS"), action.echo);
            Assert::IsTrue   (action.command.traceSkip == all);

            fields.skip = TraceSaveDialog::GetSkipFor (Calls::AsPane, pane);
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" SKIP $FDED,$F800.$FFFF"), action.echo);
            Assert::IsTrue   (action.command.traceSkip == pane);

            fields.skip           = TraceSkip();
            fields.skip.processor = DebugProcessor::Z80;
            Assert::AreEqual ((size_t) 2, TraceSaveDialog::GetCallsItems (fields.skip).size(), L"no call is skipped");
            Assert::IsTrue   (TraceSaveDialog::GetCallsFor (fields.skip) == Calls::Save);
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" CPU Z80"), action.echo);
            Assert::IsTrue   (action.command.traceSkip == fields.skip);
        }



        TEST_METHOD (ChosenColumnsAreInTheSave)
        {
            Fields          fields;
            DebuggerAction  action;
            std::wstring    error;



            Assert::IsTrue   (TraceColumns::TryParseShown ("PC,INSTR,A,CYCLES", fields.columns));
            fields.cycles = Cycles::FromFirstLine;
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" CYCLES FROM0 COLUMNS PC,INSTR,A,CYCLES"), action.echo);
            Assert::IsTrue   (action.command.columns == fields.columns);

            fields.cycles = Cycles::Off;
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" COLUMNS PC,INSTR,A"), action.echo, L"the list lacks the cycles");
            Assert::IsFalse  (action.command.columns.IsShown (TraceColumn::Cycles));

            fields.columns = TraceColumns();
            (void) fields.columns.SetShown (TraceColumn::Cycles, false);
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" CYCLES OFF"), action.echo, L"the default ones without the cycles");

            Assert::IsTrue   (TraceColumns::TryParseShown ("CYCLES", fields.columns));
            Assert::IsFalse  (MakeSave (fields, action, error), L"no column left");
            Assert::AreEqual (std::wstring (L"Choose at least one column to save."), error);
        }



        TEST_METHOD (TheCyclesChoiceFollowsTheColumns)
        {
            TraceColumns  with;
            TraceColumns  without;



            (void) without.SetShown (TraceColumn::Cycles, false);

            Assert::AreEqual ((int) Cycles::Off,           (int) TraceSaveDialog::GetCyclesFor (without, Cycles::FromFirstLine));
            Assert::AreEqual ((int) Cycles::Absolute,      (int) TraceSaveDialog::GetCyclesFor (with,    Cycles::Off));
            Assert::AreEqual ((int) Cycles::FromFirstLine, (int) TraceSaveDialog::GetCyclesFor (with,    Cycles::FromFirstLine));
        }



        TEST_METHOD (EachSpanHasItsWords)
        {
            Fields          fields;
            DebuggerAction  action;
            std::wstring    error;



            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\""), action.echo, L"the newest entries, all of them");
            Assert::AreEqual ((int) HistoryRange::None, (int) action.command.historyRange);

            fields.number = L"500";
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" COUNT 500"), action.echo, L"the newest 500");

            fields.range = Range::SinceStop;
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" LAST"), action.echo, L"a number left over is not used");
            Assert::IsTrue   (action.command.isFromLastStop);

            fields.range  = Range::Hits;
            fields.number = L"";
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" HITS"), action.echo, L"the breakpoint that stopped");

            fields.number = L"0";
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" HITS 0"), action.echo, L"breakpoint 0");

            fields.range  = Range::Marks;
            fields.cycles = Cycles::Off;
            Assert::IsTrue   (MakeSave (fields, action, error));
            Assert::AreEqual (std::string ("HISTORY SAVE \"run.txt\" MARKS CYCLES OFF"), action.echo);
        }



        TEST_METHOD (FramesNeedANumber)
        {
            Fields          fields;
            DebuggerAction  action;
            std::wstring    error;



            fields.range = Range::Frames;
            Assert::IsFalse (MakeSave (fields, action, error));
            Assert::IsFalse (error.empty());

            fields.number = L"12a";
            Assert::IsFalse (MakeSave (fields, action, error), L"decimal digits only");

            fields.number = L"0";
            Assert::IsFalse (MakeSave (fields, action, error));

            fields.number = L"2";
            Assert::IsTrue  (MakeSave (fields, action, error));
        }



        TEST_METHOD (ANumberOutsideItsRangeHasTheRange)
        {
            std::wstring  expected = L"Enter a number from 1 to 100.";



            Assert::IsTrue   (TraceSaveDialog::GetNumberError (Range::Newest, L"",    100).empty(), L"blank is every entry");
            Assert::IsTrue   (TraceSaveDialog::GetNumberError (Range::Newest, L"100", 100).empty());
            Assert::AreEqual (expected, TraceSaveDialog::GetNumberError (Range::Newest, L"101", 100));
            Assert::AreEqual (expected, TraceSaveDialog::GetNumberError (Range::Newest, L"0",   100));
            Assert::AreEqual (expected, TraceSaveDialog::GetNumberError (Range::Frames, L"",    100));
        }



        TEST_METHOD (TheMarkedSpanNeedsBothMarksInOrder)
        {
            TraceSaveDialog::Marks  marks;



            marks.start = 100;
            Assert::IsFalse (TraceSaveDialog::HasMarkedSpan (marks), L"no end");

            marks.end = 50;
            Assert::IsFalse (TraceSaveDialog::HasMarkedSpan (marks), L"end before start");

            marks.end = 200;
            Assert::IsTrue  (TraceSaveDialog::HasMarkedSpan (marks));
        }



        TEST_METHOD (EachChoiceIsASentence)
        {
            Assert::AreEqual (std::wstring (L"The most recent"), TraceSaveDialog::GetRangeText (Range::Newest).first);
            Assert::AreEqual (std::wstring (L"entries"),         TraceSaveDialog::GetRangeText (Range::Newest).second);
            Assert::AreEqual (std::wstring (L"frames of video at 59.92 fps"), TraceSaveDialog::GetRangeText (Range::Frames).second);
            Assert::IsTrue   (TraceSaveDialog::GetRangeText (Range::Marks).second.empty());
        }



        TEST_METHOD (TheMarksShowTheirCyclesOrThatTheyAreNotSet)
        {
            TraceSaveDialog::Marks       marks;
            std::array<std::wstring, 3>  line;



            marks.start = 1023000;
            line        = TraceSaveDialog::GetMarkLine (marks, true, L"en-US");

            Assert::AreEqual (std::wstring (L"Start"),             line[0]);
            Assert::AreEqual (std::wstring (L"cycle 1,023,000"),   line[2]);

            line = TraceSaveDialog::GetMarkLine (marks, false, L"en-US");
            Assert::AreEqual (std::wstring (L"End"),     line[0]);
            Assert::AreEqual (std::wstring (L"not set"), line[1]);
            Assert::IsTrue   (line[2].empty());
        }



        TEST_METHOD (TheDefaultFileIsNamedForTheTime)
        {
            SYSTEMTIME  time = {};



            time.wYear   = 2026;
            time.wMonth  = 12;
            time.wDay    = 18;
            time.wHour   = 22;
            time.wMinute = 15;
            time.wSecond = 3;

            Assert::AreEqual (std::wstring (L"C:\\Traces\\trace 2026-12-18 221503.txt"), TraceSaveDialog::GetDefaultPath (L"C:\\Traces", time));
        }



        TEST_METHOD (AFilterThatCannotBeReadHasAReason)
        {
            Assert::IsTrue  (TraceSaveDialog::GetFilterError (L"").empty(),       L"no filter");
            Assert::IsTrue  (TraceSaveDialog::GetFilterError (L"X == 0").empty());
            Assert::IsFalse (TraceSaveDialog::GetFilterError (L"((").empty());
        }



        TEST_METHOD (AFilterNameTheCheckRefusesHasItsReason)
        {
            TraceSaveDialog::Marks  marks;
            std::wstring            error;



            marks.checkFilter = [] (const std::string & text) { return text.find ("zxcv") != std::string::npos ? std::string ("zxcv is not defined.") : std::string(); };

            Assert::IsTrue (TraceSaveDialog::GetFilterError (L"A < 10", &marks).empty());

            error = TraceSaveDialog::GetFilterError (L"zxcv < 10", &marks);
            Assert::IsTrue (error.find (L"zxcv is not defined.") != std::wstring::npos, error.c_str());
        }



        TEST_METHOD (TheLastRunShowsItsStartOrNothing)
        {
            TraceSaveDialog::Marks  marks;
            std::wstring            text;



            Assert::IsTrue (TraceSaveDialog::GetRunText (marks, L"en-US").empty());

            marks.runStart                   = 1000000;
            marks.stopCycle                  = 1023000;
            marks.runStartTime.wHour         = 19;
            marks.runStartTime.wMinute       = 35;
            marks.runStartTime.wSecond       = 24;
            marks.runStartTime.wMilliseconds = 7;
            text                             = TraceSaveDialog::GetRunText (marks, L"en-US");
            Assert::AreEqual (std::wstring (L"7:35:24 PM, cycle 1,000,000"), text);

            marks.historyBegin = 2000000;
            Assert::IsTrue (TraceSaveDialog::GetRunText (marks, L"en-US").empty(), L"a run that began before the oldest entry");
        }



        TEST_METHOD (TheBreakpointListStartsWithTheOneThatStopped)
        {
            TraceSaveDialog::Marks     marks;
            std::vector<std::wstring>  items;



            marks.breakpoints = { { 3, L"#3  $0300  LOOP" } };
            items             = TraceSaveDialog::GetBreakpointItems (marks);

            Assert::AreEqual ((size_t) 2, items.size());
            Assert::AreEqual (std::wstring (L"#3  $0300  LOOP"), items[1]);
        }



        TEST_METHOD (AConditionThatCannotBeReadIsNotTaken)
        {
            Fields          fields;
            DebuggerAction  action;
            std::wstring    error;



            fields.condition = L"((";
            Assert::IsFalse (MakeSave (fields, action, error));
            Assert::IsTrue  (error.starts_with (L"The filter can't be read"));
        }



        TEST_METHOD (ARowsMarkIsAtItsCycle)
        {
            DebuggerAction  action = SessionActions::GetHistoryMark (HistoryMark::End, 1234, CommandMode::AppleWin);



            Assert::AreEqual ((int) DebugVerb::MarkHistory, (int) action.command.verb);
            Assert::AreEqual ((int) HistoryMark::End,       (int) action.command.historyMark);
            Assert::AreEqual ((uint64_t) 1234,              action.command.fromCycle.value());
            Assert::AreEqual (std::string ("HISTORY MARK END 1234"), action.echo);
        }
    };
}
