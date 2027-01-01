#include "Pch.h"

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/PascalHandlers.h"
#include "Debugger/ReplyJson.h"
#include "DebuggerTests/Pascal/PascalSessionRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlersTests
//
//  The PASCAL and BP PASCAL commands over a session whose memory has a
//  program stopped in procedure 2 of segment 1.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalHandlersTests)
    {
    public:

        static void AssertHas (const std::string & text, const char * part)
        {
            Assert::IsTrue (text.find (part) != std::string::npos, TextEncoding::NarrowToWide (std::string (part) + " in: " + text).c_str());
        }

        TEST_METHOD (Each_query_lists_its_part)
        {
            PascalSessionRig  rig;



            rig.builder.Push (0x1234);

            AssertHas (rig.GetText (rig.RunOk ("PASCAL")),           "procedure 2, offset 3");
            AssertHas (rig.GetText (rig.RunOk ("PASCAL SEGMENTS")),  "$8000");
            AssertHas (rig.GetText (rig.RunOk ("PASCAL REGISTERS")), "MP=7000");
            AssertHas (rig.GetText (rig.RunOk ("PASCAL STACK")),     "1234");
            AssertHas (rig.GetText (rig.RunOk ("PASCAL PCODE")),     ">    3");
            AssertHas (rig.GetText (rig.RunOk ("PASCAL PCODE 1 1")), "Segment 1");

            rig.RunFails ("PASCAL PCODE 1 9", "no p-code");
            rig.RunFails ("PASCAL WHAT",      "invalid arguments");
        }

        TEST_METHOD (A_register_and_a_stack_word_are_written)
        {
            PascalSessionRig  rig;



            rig.builder.Push (0x1111);

            AssertHas (rig.GetText (rig.RunOk ("PASCAL SET NP 2345")), "NP=2345");
            AssertHas (rig.GetText (rig.RunOk ("PASCAL STACK 0 4321")), "4321");

            rig.RunFails ("PASCAL SET XX 1",    "not a variable");
            rig.RunFails ("PASCAL SET MP",      "invalid arguments");
            rig.RunFails ("PASCAL STACK 9 1",   "not written");
        }

        TEST_METHOD (The_step_unit_is_set)
        {
            PascalSessionRig  rig;



            rig.RunOk ("PASCAL STEP PCODE");
            Assert::IsTrue (rig.session.GetFiles().GetStepUnit() == StepUnit::PCode);
            rig.RunOk ("PASCAL STEP LINE");
            Assert::IsTrue (rig.session.GetFiles().GetStepUnit() == StepUnit::SourceLine);
            rig.RunOk ("PASCAL STEP 6502");
            Assert::IsTrue (rig.session.GetFiles().GetStepUnit() == StepUnit::Instruction);
            rig.RunOk ("SRC PCODE");
            Assert::IsTrue (rig.session.GetFiles().GetStepUnit() == StepUnit::PCode);
            rig.RunFails ("PASCAL STEP X", "invalid arguments");
        }

        TEST_METHOD (The_reply_to_a_step_unit_is_about_the_Pascal_program)
        {
            PascalSessionRig  rig;
            std::string       text;



            text = rig.GetText (rig.RunOk ("PASCAL STEP LINE"));
            AssertHas       (text, "Steps go by source line.");
            Assert::IsFalse (text.contains ("debug file"));
            AssertHas       (rig.GetText (rig.RunOk ("PASCAL STEP PCODE")), "Steps go by p-code instruction.");
            AssertHas       (rig.GetText (rig.RunOk ("PASCAL STEP 6502")),  "Steps go by 6502 instruction.");
        }

        TEST_METHOD (A_breakpoint_is_set_at_the_start_of_its_instruction)
        {
            PascalSessionRig  rig;
            Breakpoint        entry;



            rig.RunOk ("BP PASCAL 1.2+4 IF A == 1");
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
            entry = rig.session.GetBreakpoints().GetAll()[0];

            Assert::IsTrue   (entry.kind == BreakpointKind::PascalCode);
            Assert::AreEqual (3, entry.pascalSpec->position.offset, L"offset 4 is the operand of the instruction at 3");
            Assert::IsFalse  (entry.pascalSpec->position.segmentHash.empty());
            Assert::IsFalse  (entry.condition.IsEmpty());

            rig.RunFails ("BP PASCAL 1.9",      "invalid arguments");
            rig.RunFails ("BP PASCAL 1.2+999",  "invalid arguments");
            rig.RunFails ("BP PASCAL NONE.1",   "invalid arguments");
        }

        TEST_METHOD (The_saved_text_of_a_breakpoint_sets_it_again)
        {
            PascalSessionRig  rig;
            Breakpoint        entry;
            std::string       text;



            rig.RunOk ("BP PASCAL 1.2+3");
            entry = rig.session.GetBreakpoints().GetAll()[0];
            text  = BreakpointHandlers::MakeDefinition (BreakpointHandlers::MakeInfo (entry));

            rig.RunOk ("BPC *");
            Assert::IsTrue (rig.session.GetBreakpoints().GetAll().empty());
            rig.RunOk (text);
            Assert::IsTrue (*entry.pascalSpec == *rig.session.GetBreakpoints().GetAll()[0].pascalSpec);
        }

        TEST_METHOD (A_step_by_pcode_is_a_run_with_a_step_armed)
        {
            PascalSessionRig  rig;



            rig.RunOk ("PASCAL STEP PCODE");
            rig.RunOk ("P");
            Assert::IsTrue (rig.session.GetPascal().GetMonitor().HasStep());
            Assert::IsTrue (rig.target.hookInstalled);
        }

        TEST_METHOD (With_no_interpreter_the_queries_fail)
        {
            HandlerRig<PascalHandlers>  rig;



            Assert::AreEqual ((int) CommandStatus::NotAvailable, (int) rig.Run ("PASCAL").status);
            Assert::AreEqual ((int) CommandStatus::NotAvailable, (int) rig.Run ("PASCAL SET MP 1").status);
            rig.RunFails ("PASCAL PCODE", "no p-code");
        }
    };
}
