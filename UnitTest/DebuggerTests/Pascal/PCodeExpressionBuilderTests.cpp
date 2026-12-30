#include "Pch.h"

#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilderTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeExpressionBuilderTests)
    {
    public:

        using Rig = PascalDecompileRig;

        TEST_METHOD (An_assignment_and_arithmetic)
        {
            Rig::CheckBody ("SLDC 5; SRO 3",                                     "  G3 := 5\n");
            Rig::CheckBody ("LDCI 1000; NGI; SRO 3",                             "  G3 := -1000\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; ADI; SRO 5",                        "  G5 := G3 + G4\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; DVI; SRO 5",                        "  G5 := G3 DIV G4\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; MODI; SRO 5",                       "  G5 := G3 MOD G4\n");
        }

        TEST_METHOD (Parentheses_are_only_where_precedence_needs_them)
        {
            Rig::CheckBody ("SLDO 3; SLDO 4; MPI; SLDO 5; ADI; SRO 6",           "  G6 := G3 * G4 + G5\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; ADI; SLDO 5; MPI; SRO 6",           "  G6 := (G3 + G4) * G5\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; SLDO 5; ADI; ADI; SRO 6",           "  G6 := G3 + (G4 + G5)\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; SBI; SLDO 5; SBI; SRO 6",           "  G6 := G3 - G4 - G5\n");
            Rig::CheckBody ("SLDO 3; SLDO 4; ADI; NGI; SRO 6",                   "  G6 := -(G3 + G4)\n");
        }

        TEST_METHOD (Comparisons_and_Boolean_operators)
        {
            Rig::CheckBody ("SLDO 3; SLDC 5; LESI; SRO 4",                       "  G4 := G3 < 5\n");
            Rig::CheckBody ("SLDO 3; SLDC 5; NEQI; SRO 4",                       "  G4 := G3 <> 5\n");
            Rig::CheckBody ("SLDO 3; SLDC 5; LESI; SLDO 4; SLDC 7; EQUI; LAND; SRO 5", "  G5 := (G3 < 5) AND (G4 = 7)\n");
            Rig::CheckBody ("SLDO 3; SLDC 5; LESI; SLDO 4; SLDC 7; EQUI; LOR; SRO 5",  "  G5 := (G3 < 5) OR (G4 = 7)\n");
            Rig::CheckBody ("SLDO 3; SLDC 5; LESI; LNOT; SRO 5",                 "  G5 := NOT (G3 < 5)\n");
        }

        TEST_METHOD (An_array_element_is_loaded_and_stored)
        {
            Rig::CheckBody ("LAO 4; SLDO 3; SLDC 1; SLDC 5; CHK; SLDC 1; SBI; IXA 1; SLDC 9; STO",          "  G4[G3] := 9\n");
            Rig::CheckBody ("LAO 4; SLDO 3; SLDC 1; SLDC 5; CHK; SLDC 1; SBI; IXA 1; SIND 0; SRO 10",       "  G10 := G4[G3]\n");
        }

        TEST_METHOD (A_field_and_a_pointer)
        {
            Rig::CheckBody ("SLDO 3; INC 1; SLDC 7; STO; SLDO 3; SLDC 8; STO",   "  G3^.R1F1 := 7;\n  G3^.R1F0 := 8\n");
            Rig::CheckBody ("SLDO 3; SIND 1; SRO 4; SLDO 3; SIND 0; SRO 5",      "  G4 := G3^.R1F1;\n  G5 := G3^.R1F0\n");
            Rig::CheckBody ("LDCN; SRO 3",                                       "  G3 := NIL\n");
        }

        TEST_METHOD (Strings)
        {
            Rig::CheckBody ("LAO 3; LSA 'HELLO'; SAS 80",                        "  G3 := 'HELLO'\n");
            Rig::CheckBody ("LAO 3; LSA 'A B'; SAS 80",                       "  G3 := 'A B'\n");
            Rig::CheckBody ("LAO 3; LSA 'HELLO'; EQU 4; SRO 60",                 "  G60 := G3 = 'HELLO'\n");
        }

        TEST_METHOD (A_set)
        {
            Rig::CheckBody ("SLDO 3; LDC 62; SLDC 1; INN; SRO 4",                "  G4 := G3 IN [1..5]\n");
            Rig::CheckBody ("SLDO 3; LDC 10; SLDC 1; INN; SRO 4",                "  G4 := G3 IN [1, 3]\n");
        }

        TEST_METHOD (Calls_with_arguments)
        {
            BuiltProcedure  valueAndVar = PCodeText::Make ("SLDL 2; SLDL 1; STO; RNP 0", 1, 2, 0);
            BuiltProcedure  function    = PCodeText::Make ("SLDL 3; SLDC 1; ADI; STL 1; RNP 1", 1, 3, 0);
            BuiltProcedure  program     = PCodeText::Make ("SLDC 5; SLDC 0; SLDC 0; CLP 3; SRO 3; LAO 3; SLDC 4; CLP 2; SLDO 3; SRO 4; RBP 0", 0, 2);



            Rig::CheckHas (Rig::Decompile ({ program, valueAndVar, function }), "  G3 := FUNC3 (5);\n  PROC2 (G3, 4);\n");
        }

        TEST_METHOD (A_standard_procedure_by_its_identifier)
        {
            Rig::CheckBody ("LOD 1,3; LSA 'HI'; SLDC 0; CXP 0,19; CSP 0; LOD 1,3; CXP 0,22; CSP 0",         "  WRITELN ('HI')\n");
            Rig::CheckBody ("LOD 1,3; SLDO 3; SLDC 6; CXP 0,13; CSP 0",          "  WRITE (G3:6)\n");
            Rig::CheckBody ("CSP 34; SRO 3",                                     "  G3 := IORESULT\n");
        }

        TEST_METHOD (A_check_that_is_absent_has_an_option_comment)
        {
            Rig::CheckBody ("LOD 1,3; LSA 'HI'; SLDC 0; CXP 0,19; LOD 1,3; CXP 0,22",                       "  (*$I-*)\n  WRITELN ('HI')\n");
        }

        TEST_METHOD (A_stack_that_is_not_empty_at_the_end_is_not_a_pattern_Casso_recognizes)
        {
            PascalDecompiledText  text = Rig::Decompile ({ PCodeText::Make ("SLDC 1; SLDC 2; SRO 3; RBP 0", 0, 2) });



            Rig::CheckHas (text, "(* Casso can't show this procedure as Pascal: it has an instruction pattern Casso doesn't recognize.\n");
        }
    };
}
