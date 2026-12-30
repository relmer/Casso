#include "Pch.h"

#include "DebuggerTests/Pascal/PascalVariableRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalConditionTests
//
//  Conditions and change breakpoints in a session, polled as the machine passes its
//  p-code instructions.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalConditionTests)
    {
    public:

        struct Rig : PascalVariableRig
        {
            static constexpr Word  kCount = kBase + 16;
            static constexpr Word  kDepth = 10 + 2 * 5;      // from MP

            BreakpointHandlers  breakpoints;
            Word                fetch = PascalImageBuilder::GetRow (PascalVersion::Apple2_13).info.fetch;

            Rig()
            {
                session.AddHandler (&breakpoints);
            }

            PascalStopMonitor & GetMonitor() { return session.GetPascal().GetMonitor(); }

            bool PollAt (int procedure, int offset, Word mp)
            {
                builder.Run (seg, procedure, offset, mp);
                return GetMonitor().Poll (fetch, session);
            }

            void SetWord (Word address, int value) { builder.PokeData (address, (Word) value); }
        };

        TEST_METHOD (A_condition_stops_only_while_it_is_true)
        {
            Rig  rig;



            rig.RunOk ("BP PASCAL 1.3+5 IF N = 12");
            Assert::IsFalse (rig.PollAt (3, 5, Rig::kInner),  L"N is 11");
            Assert::IsTrue  (rig.PollAt (3, 5, Rig::kCaller), L"N is 12");
        }

        //  LIST[2] > 10 is an expression of the debugger's and of C's too.
        TEST_METHOD (A_text_every_grammar_reads_is_of_the_Pascal_variables)
        {
            for (const auto & [condition, isTrue] : { std::pair { "LIST[2] > 10", true }, { "LIST[2] > 20", false }, { "COUNT > 6", true }, { "COUNT > 7", false },
                                                      { "HEAD^.VALUE = -5", true }, { "WHO = 'KAY'", true }, { "WHO <> 'KAY'", false }, { "X = 1.5", true } })
            {
                Rig  rig;



                rig.RunOk (std::string ("BP PASCAL 1.3+5 IF ") + condition);
                Assert::AreEqual (isTrue, rig.PollAt (3, 5, Rig::kInner), TextEncoding::NarrowToWide (condition).c_str());
            }
        }

        TEST_METHOD (A_condition_with_no_value_stops_once)
        {
            Rig  rig;



            rig.RunOk ("BP PASCAL 1.3+5 IF LIST[COUNT] = 0");
            rig.SetWord (Rig::kCount, 101);
            Assert::IsTrue   (rig.PollAt (3, 5, Rig::kInner));
            Assert::AreEqual (std::string ("The index 101 is outside 1..100."), rig.session.GetBreakpoints().GetLastConditionError());
            Assert::IsFalse  (rig.PollAt (3, 5, Rig::kInner), L"the second time");

            rig.SetWord (Rig::kCount, 1);
            Assert::IsFalse  (rig.PollAt (3, 5, Rig::kInner), L"it is false");
        }

        TEST_METHOD (A_global_that_changes_stops_at_the_next_line)
        {
            Rig  rig;



            rig.RunOk ("BP PASCAL CHANGE COUNT");
            Assert::IsFalse (rig.PollAt (2, 0, Rig::kOuter));
            rig.SetWord (Rig::kCount, 9);
            Assert::IsFalse (rig.PollAt (2, 3, Rig::kOuter), L"in the middle of the line");
            Assert::IsTrue  (rig.PollAt (2, 5, Rig::kOuter), L"at the next line");

            Assert::AreEqual (std::string ("COUNT"), rig.GetMonitor().GetStop().variable);
            Assert::AreEqual (std::string ("7"),     rig.GetMonitor().GetStop().previous);
            Assert::AreEqual (std::string ("9"),     rig.GetMonitor().GetStop().value);

            Assert::IsFalse (rig.PollAt (2, 0, Rig::kOuter), L"the value is the same");
        }

        TEST_METHOD (A_local_is_compared_in_its_own_call)
        {
            Rig  rig;



            rig.RunOk ("BP PASCAL CHANGE DEPTH");
            Assert::IsFalse (rig.PollAt (3, 5, Rig::kInner));
            Assert::IsFalse (rig.PollAt (3, 5, Rig::kCaller), L"the caller's DEPTH is another variable");
            Assert::IsFalse (rig.PollAt (2, 0, Rig::kOuter),  L"DEPTH is in no active call");

            Assert::IsFalse (rig.PollAt (3, 5, Rig::kCaller));
            rig.SetWord (Rig::kCaller + Rig::kDepth, 44);
            Assert::IsTrue   (rig.PollAt (3, 8, Rig::kCaller));
            Assert::AreEqual (std::string ("2"),  rig.GetMonitor().GetStop().previous);
            Assert::AreEqual (std::string ("44"), rig.GetMonitor().GetStop().value);
        }

        //  The fetch of another build is some other instruction in this one.
        TEST_METHOD (The_values_are_there_after_the_fetch_address_of_another_build)
        {
            Rig  rig;
            int  others = 0;



            rig.RunOk ("BP PASCAL CHANGE COUNT");
            Assert::IsFalse (rig.PollAt (2, 0, Rig::kOuter));
            rig.SetWord (Rig::kCount, 9);

            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                if (row.info.fetch != rig.fetch)
                {
                    rig.target.registers.pc = row.info.fetch;
                    Assert::IsFalse (rig.GetMonitor().Poll (row.info.fetch, rig.session));
                    others++;
                }
            }

            rig.target.registers.pc = rig.fetch;
            Assert::IsTrue (others > 0);
            Assert::IsTrue (rig.PollAt (2, 5, Rig::kOuter));
        }

        TEST_METHOD (An_expression_and_a_structure_change)
        {
            for (const char * expression : { "COUNT > 7", "LIST", "LIST[60] + 1" })
            {
                Rig  rig;



                rig.RunOk (std::string ("BP PASCAL CHANGE ") + expression);
                Assert::IsFalse (rig.PollAt (2, 0, Rig::kOuter));
                rig.SetWord (Rig::kCount, 8);
                rig.SetWord (Rig::kBase + 10 + 2 * (12 + 59), 1);
                Assert::IsTrue  (rig.PollAt (2, 5, Rig::kOuter), TextEncoding::NarrowToWide (expression).c_str());
            }
        }

        //  An address breakpoint's A is the register, and COUNT is the variable.
        TEST_METHOD (A_condition_of_an_address_is_Pascal_for_a_variable_that_is_no_register)
        {
            Rig  rig;



            Assert::IsTrue  (rig.session.IsPascalExpression ("COUNT = 7"));
            Assert::IsTrue  (rig.session.IsPascalExpression ("HEAD^.VALUE < 0"));
            Assert::IsFalse (rig.session.IsPascalExpression ("X = 7"));
            Assert::IsFalse (rig.session.IsPascalExpression ("NOWHERE = 7"));
            rig.RunOk    ("BPX 300 IF COUNT = 7");
            rig.RunOk    ("BPX 300 IF WHO = 'KAY'");
            rig.RunFails ("BPX 300 IF NOWHERE = 'KAY'", "invalid condition");
        }

        TEST_METHOD (A_watch_with_a_syntax_error_has_the_reason_from_Pascal)
        {
            Rig  rig;



            rig.RunOk ("WA EXPR LIST[COUNT] + 1");
            Assert::AreEqual (std::string ("] is missing at column 7."), rig.RunFails ("WA EXPR LIST[2", "invalid arguments").error.detail);
        }

        TEST_METHOD (The_dialog_has_the_text_that_sets_the_same_breakpoint)
        {
            Rig             rig;
            Reply           reply = rig.RunOk ("BP PASCAL CHANGE DEPTH");
            BreakpointInfo  info  = std::get<BreakpointSetData> (reply.data).breakpoint;
            std::string     text  = BreakpointDialog::GetPascalAddress (info);



            Assert::IsTrue (text.starts_with ("DEPTH AT 1.3 IN "), TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (*info.pascalSpec == *std::get<BreakpointSetData> (rig.RunOk ("BP PASCAL CHANGE " + text).data).breakpoint.pascalSpec);
        }

        TEST_METHOD (A_change_needs_a_variable_in_scope)
        {
            Rig  rig;



            for (const char * expression : { "NOWHERE", "1 + 2", "COUNT +" })
            {
                rig.RunFails (std::string ("BP PASCAL CHANGE ") + expression, "invalid arguments");
            }
        }
    };
}
