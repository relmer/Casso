#include "Pch.h"

#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInferenceTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalTypeInferenceTests)
    {
    public:

        using Rig = PascalDecompileRig;

        static void CheckVariables (const std::string & code, const std::vector<std::string> & expected)
        {
            PascalDecompiledText  text = Rig::Decompile ({ PCodeText::Make (code + "; RBP 0", 0, 2, 100) });



            for (const std::string & each : expected)
            {
                Rig::CheckHas (text, each);
            }
        }

        TEST_METHOD (The_instruction_that_uses_a_word_gives_its_type)
        {
            CheckVariables ("SLDO 3; SLDO 4; ADI; SRO 5",                            { "G3 : INTEGER;", "G4 : INTEGER;", "G5 : INTEGER;" });
            CheckVariables ("SLDO 3; LNOT; FJP DONE; SLDC 1; SRO 4; DONE: NOP",      { "G3 : BOOLEAN;" });
            CheckVariables ("SLDO 3; SLDC 5; LESI; SRO 4",                           { "G3 : INTEGER;", "G4 : BOOLEAN;" });
            CheckVariables ("LOD 1,3; SLDO 3; SLDC 0; CXP 0,17; CSP 0",              { "G3 : " "CHAR;" });
            CheckVariables ("LAO 3; LAO 3; LDM 2; LAO 5; LDM 2; ADR; STM 2",         { "G3 : REAL;", "G5 : REAL;" });
            CheckVariables ("LAO 3; LSA 'HELLO'; SAS 20; LAO 14; LSA 'A B'; SAS 80", { "G3 : STRING[20];", "G14 : STRING;" });
        }

        TEST_METHOD (A_set_an_array_and_a_record)
        {
            CheckVariables ("SLDO 3; SLDO 4; SLDC 1; INN; SRO 20",                                                    { "G4 : SET1;", "SET1 = SET OF 0..15;" });
            CheckVariables ("LAO 4; SLDO 3; SLDC 1; SLDC 5; CHK; SLDC 1; SBI; IXA 1; SLDC 9; STO",                     { "ARR1 = ARRAY[1..5] OF INTEGER;", "G4 : ARR1;", "G3 : INTEGER;" });
            CheckVariables ("SLDO 3; INC 2; SLDC 7; STO; SLDO 3; SLDO 3; SIND 2; SLDC 1; ADI; STO",                    { "PTR1 = ^REC1;", "R1F0 : INTEGER;", "R1F2 : INTEGER", "G3 : PTR1;" });
        }

        TEST_METHOD (A_type_goes_through_an_assignment)
        {
            CheckVariables ("SLDO 3; SRO 4; SLDO 4; LNOT; FJP DONE; SLDC 1; SRO 5; DONE: NOP", { "G3 : BOOLEAN;", "G4 : BOOLEAN;" });
        }

        TEST_METHOD (A_type_goes_through_a_parameter)
        {
            BuiltProcedure        procedure = PCodeText::Make ("SLDL 1; FJP DONE; SLDC 1; SRO 5; DONE: RNP 0", 1, 1, 0);
            PascalDecompiledText  text      = Rig::Decompile ({ PCodeText::Make ("SLDO 3; CLP 2; RBP 0", 0, 2), procedure });



            Rig::CheckHas (text, "PROCEDURE PROC2 (P1 : BOOLEAN);");
            Rig::CheckHas (text, "G3 : BOOLEAN;");
        }

        TEST_METHOD (A_word_with_no_evidence_is_an_integer)
        {
            CheckVariables ("SLDO 3; SRO 4", { "G3 : INTEGER;", "G4 : INTEGER;" });
        }

        //  No type has both uses, so the value is converted where one of them is.
        TEST_METHOD (A_word_with_two_uses_has_one_type)
        {
            PascalDecompiledText  text = Rig::Decompile ({ PCodeText::Make ("SLDO 3; SLDO 4; MPI; SRO 5; SLDO 3; FJP DONE; SLDC 1; SRO 5; DONE: RBP 0", 0, 2) });



            Rig::CheckHas (text, "G3 : INTEGER;");
            Rig::CheckHas (text, "IF ODD (G3) THEN");
        }
    };
}
