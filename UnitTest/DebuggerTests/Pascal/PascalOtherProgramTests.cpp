#include "Pch.h"

#include "DebuggerTests/Pascal/PCodeText.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PascalOtherProgramTests
    //
    //  A stopped program that another compiler wrote, such as Apple FORTRAN's, and a
    //  machine with no Pascal interpreter in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PascalOtherProgramTests)
    {
    public:

        static BuiltSegment MakeFortran()
        {
            BuiltSegment  segment;



            segment.name       = "MAINSEGX";
            segment.procedures = { PCodeText::Make ("CLP 2; RBP 0", 0, 2, 2), PCodeText::Make ("SLDL 1; STL 2; SLDL 2; SRO 5; RNP 0", 1, 1, 1) };
            return segment;
        }

        TEST_METHOD (Another_compilers_program_is_debugged_by_p_code)
        {
            PascalSessionRig  rig (MakeFortran());
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



            rig.InsertDisk (MakeFortran());
            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));

            Assert::IsTrue (rig.GetText (rig.RunOk ("PASCAL PCODE")).contains ("SRO"));
            Assert::IsTrue (window->GetPCode()->GetMarkedRow() >= 0, L"the next instruction");
            Assert::IsTrue (window->GetLocals()->GetLists().front()->GetRowCount() > 0, L"words by offset");

            rig.RunOk ("PASCAL STEP PCODE");
            Assert::IsTrue (rig.session.GetFiles().GetStepUnit() == StepUnit::PCode);

            rig.RunOk ("BP PASCAL MAINSEGX.2+0");
            Assert::AreEqual ((size_t) 1, window->MakeSnapshot (rig.session)->breakpoints.size());
        }

        TEST_METHOD (Each_of_its_procedures_has_the_reason_it_is_not_Pascal)
        {
            PascalSessionRig  rig (MakeFortran());



            rig.InsertDisk (MakeFortran());

            for (const char * command : { "PASCAL DECOMPILE", "PASCAL DECOMPILE MAINSEGX 1", "PASCAL DECOMPILE MAINSEGX 2" })
            {
                std::string  text = rig.GetText (rig.RunOk (command));



                Assert::IsTrue (text.contains ("it was built with another compiler"), TextEncoding::NarrowToWide (command + (": " + text)).c_str());
            }
        }

        TEST_METHOD (With_no_interpreter_every_command_has_the_reason)
        {
            HandlerRig<PascalHandlers>  rig;



            for (const char * command : { "PASCAL", "PASCAL SEGMENTS", "PASCAL REGISTERS", "PASCAL STACK", "PASCAL VARIABLES", "PASCAL PCODE",
                                          "PASCAL DECOMPILE", "PASCAL SET MP 1", "PASCAL LABEL PROC2 ADDUP" })
            {
                Reply  reply = rig.Run (command);



                Assert::IsTrue  (reply.status != CommandStatus::Ok, TextEncoding::NarrowToWide (command).c_str());
                Assert::IsFalse (reply.text.empty(),                TextEncoding::NarrowToWide (command).c_str());
            }
        }
    };
}
