#include "Pch.h"

#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriterTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalWriterTests)
    {
    public:

        using Rig = PascalDecompileRig;

        static std::vector<BuiltProcedure> MakeProgram()
        {
            return { PCodeText::Make ("SLDC 5; CLP 2; RBP 0", 0, 2, 4),
                     PCodeText::Make ("SLDL 1; SLDC 0; GRTI; FJP DONE; SLDL 1; SLDC 1; SBI; CGP 3; DONE: RNP 0", 1, 1, 0),
                     PCodeText::Make ("SLDL 1; SRO 3; SLDL 1; CGP 2; RNP 0", 1, 1, 0) };
        }

        TEST_METHOD (A_procedure_called_before_its_text_is_declared_forward)
        {
            PascalDecompiledText  text = Rig::Decompile (MakeProgram());



            Rig::CheckHas (text, "PROCEDURE PROC2 (P1 : INTEGER); FORWARD;\n");
            Rig::CheckHas (text, "PROCEDURE PROC3 (P1 : INTEGER); FORWARD;\n");
            Rig::CheckHas (text,
                           "PROCEDURE PROC2;\n"
                           "BEGIN\n"
                           "  IF P1 > 0 THEN\n"
                           "    PROC3 (P1 - 1)\n"
                           "END;\n"
                           "\n"
                           "PROCEDURE PROC3;\n"
                           "BEGIN\n"
                           "  G3 := P1;\n"
                           "  PROC2 (P1)\n"
                           "END;\n");
        }

        TEST_METHOD (Variables_are_in_the_order_of_their_words)
        {
            PascalDecompiledText  text = Rig::Decompile ({ PCodeText::Make ("SLDC 1; SRO 5; SLDC 2; SRO 3; SLDC 3; SRO 4; RBP 0", 0, 2, 3) });



            Rig::CheckHas (text, "VAR G3 : INTEGER;\n    G4 : INTEGER;\n    G5 : INTEGER;\n");
        }

        //  Each offset of a procedure is of one line, from its first instruction on.
        TEST_METHOD (The_lines_have_all_of_a_procedures_code)
        {
            PascalDecompiledText  text = Rig::Decompile (MakeProgram());



            Assert::AreEqual ((size_t) 3, text.procedures.size());
            Assert::IsFalse  (text.ranges.empty());

            for (const DecompiledProcedure & procedure : text.procedures)
            {
                std::vector<std::pair<int, int>>  ranges;
                int                               at      = 0;

                for (const PascalLineRange & range : text.ranges)
                {
                    if (range.first.procedure == procedure.procedure)
                    {
                        ranges.emplace_back (range.first.offset, range.end);
                        Assert::IsTrue (range.line >= procedure.first && range.line <= procedure.last);
                    }
                }

                Assert::IsFalse (ranges.empty());
                std::ranges::sort (ranges);

                for (const auto & [first, end] : ranges)
                {
                    Assert::AreEqual (at, first);
                    at = end;
                }
            }
        }

        TEST_METHOD (A_line_has_its_statements_offsets)
        {
            PascalDecompiledText  text  = Rig::Decompile ({ PCodeText::Make ("SLDC 5; SRO 3; SLDC 6; SRO 4; RBP 0", 0, 2) });
            int                   found = 0;



            for (const PascalLineRange & range : text.ranges)
            {
                if (range.isStart && text.lines[(size_t) range.line - 1] == "  G4 := 6")
                {
                    Assert::AreEqual (3, range.first.offset);
                    Assert::AreEqual (6, range.end);
                    found++;
                }
            }

            Assert::AreEqual (1, found);
        }

        TEST_METHOD (A_range_check_that_is_absent_has_an_option_comment)
        {
            Rig::CheckBody ("LAO 4; SLDO 3; SLDC 1; SLDC 5; CHK; SLDC 1; SBI; IXA 1; SLDC 9; STO; LAO 4; SLDO 3; SLDC 1; SBI; IXA 1; SLDC 9; STO",
                            "  G4[G3] := 9;\n  (*$R-*)\n  G4[G3] := 9\n");
        }

        TEST_METHOD (A_long_statement_is_wrapped)
        {
            std::string  code = "SLDO 3";
            std::string  body;
            std::string  line;



            for (int i = 0; i < 30; i++)
            {
                code += "; SLDO 4; ADI";
            }

            body = Rig::GetBody (code + "; SRO 5");

            std::istringstream  lines (body);

            Assert::IsTrue (std::ranges::count (body, '\n') > 1);

            while (std::getline (lines, line))
            {
                Assert::IsTrue (line.size() <= 78, TextEncoding::NarrowToWide (line).c_str());
            }
        }
    };
}
