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
            Assert::AreEqual ((int) Range::SinceStop, (int) TraceSaveDialog::GetInitialFields (true).range);
            Assert::AreEqual ((int) Range::Newest,    (int) TraceSaveDialog::GetInitialFields (false).range);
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



        TEST_METHOD (TheNumberFieldIsLabeledForTheChoice)
        {
            Assert::AreEqual (std::wstring (L"Entries"),    TraceSaveDialog::GetNumberLabel (Range::Newest));
            Assert::IsTrue   (TraceSaveDialog::GetNumberLabel (Range::Hits).empty(),   L"the breakpoint list in its place");
            Assert::AreEqual (std::wstring (L"Frames"),     TraceSaveDialog::GetNumberLabel (Range::Frames));
            Assert::IsTrue   (TraceSaveDialog::GetNumberLabel (Range::SinceStop).empty(), L"no number");
            Assert::IsTrue   (TraceSaveDialog::GetNumberLabel (Range::Marks).empty(),     L"the marks in its place");
            Assert::IsFalse  (TraceSaveDialog::GetNumberPlaceholder (Range::Frames).empty());
        }



        TEST_METHOD (TheMarksShowTheirCyclesOrThatTheyAreNotSet)
        {
            TraceSaveDialog::Marks  marks;
            std::wstring            text;



            marks.start = 1023000;
            text        = TraceSaveDialog::GetMarksText (marks, L"en-US");

            Assert::IsTrue (text.find (L"Start at cycle 1023000") != std::wstring::npos, text.c_str());
            Assert::IsTrue (text.find (L"End not set")            != std::wstring::npos, text.c_str());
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
