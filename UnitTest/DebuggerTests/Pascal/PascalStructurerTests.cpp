#include "Pch.h"

#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurerTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalStructurerTests)
    {
    public:

        using Rig = PascalDecompileRig;

        TEST_METHOD (If)
        {
            Rig::CheckBody ("SLDO 3; SLDC 0; EQUI; FJP DONE; SLDC 1; SRO 4; DONE: NOP",
                            "  IF G3 = 0 THEN\n    G4 := 1\n");
            Rig::CheckBody ("SLDO 3; SLDC 0; EQUI; FJP ELSE; SLDC 1; SRO 4; UJP DONE; ELSE: SLDC 2; SRO 4; DONE: NOP",
                            "  IF G3 = 0 THEN\n    G4 := 1\n  ELSE\n    G4 := 2\n");
        }

        TEST_METHOD (While_and_repeat)
        {
            Rig::CheckBody ("LOOP: SLDO 3; SLDC 0; GRTI; FJP DONE; SLDO 3; SLDC 1; SBI; SRO 3; UJP LOOP; DONE: NOP",
                            "  WHILE G3 > 0 DO\n    G3 := G3 - 1\n");
            Rig::CheckBody ("LOOP: SLDO 3; SLDC 1; SBI; SRO 3; SLDO 3; SLDC 0; EQUI; FJP LOOP",
                            "  REPEAT\n    G3 := G3 - 1\n  UNTIL G3 = 0\n");
        }

        TEST_METHOD (For_up_and_down)
        {
            Rig::CheckBody ("SLDC 1; SRO 3; SLDC 10; SRO 8; LOOP: SLDO 3; SLDO 8; LEQI; FJP DONE; SLDO 3; SRO 4; SLDO 3; SLDC 1; ADI; SRO 3; UJP LOOP; DONE: NOP",
                            "  FOR G3 := 1 TO 10 DO\n    G4 := G3\n");
            Rig::CheckBody ("SLDC 10; SRO 3; SLDC 1; SRO 8; LOOP: SLDO 3; SLDO 8; GEQI; FJP DONE; SLDO 3; SRO 4; SLDO 3; SLDC 1; SBI; SRO 3; UJP LOOP; DONE: NOP",
                            "  FOR G3 := 10 DOWNTO 1 DO\n    G4 := G3\n");
        }

        TEST_METHOD (Case_with_a_value_that_has_no_arm)
        {
            Rig::CheckBody ("SLDO 3; UJP TABLE; ONE: SLDC 7; SRO 4; UJP DONE; TWO: SLDC 8; SRO 4; UJP DONE; TABLE: XJP 1,4; ELSE: UJP DONE; DW ONE; DW TWO; DW ELSE; DW TWO; DONE: NOP",
                            "  CASE G3 OF\n    1 : G4 := 7;\n    2, 4 : G4 := 8\n  END\n");
        }

        TEST_METHOD (Case_with_otherwise)
        {
            Rig::CheckBody ("SLDO 3; UJP TABLE; ONE: SLDC 7; SRO 4; UJP DONE; TABLE: XJP 1,1; UJP ELSE; DW ONE; ELSE: SLDC 9; SRO 4; DONE: NOP",
                            "  CASE G3 OF\n    1 : G4 := 7;\n    OTHERWISE\n      G4 := 9\n  END\n");
        }

        TEST_METHOD (An_else_in_a_loop_in_an_if)
        {
            Rig::CheckBody ("SLDO 3; SLDC 0; GRTI; FJP DONE; LOOP: SLDO 3; SLDC 0; GRTI; FJP DONE; SLDO 3; SLDC 5; EQUI; FJP ELSE; SLDC 1; SRO 4; UJP NEXT; ELSE: SLDC 2; SRO 4;"
                            "NEXT: SLDO 3; SLDC 1; SBI; SRO 3; UJP LOOP; DONE: NOP",
                            "  IF G3 > 0 THEN\n    WHILE G3 > 0 DO\n      BEGIN\n        IF G3 = 5 THEN\n          G4 := 1\n        ELSE\n          G4 := 2;\n        G3 := G3 - 1\n      END\n");
        }

        TEST_METHOD (Exit_from_the_program)
        {
            Rig::CheckBody ("SLDO 3; SLDC 0; EQUI; FJP DONE; SLDC 1; SLDC 1; CSP 4; DONE: SLDC 1; SRO 3",
                            "  IF G3 = 0 THEN\n    EXIT (PROGRAM);\n  G3 := 1\n");
        }

        TEST_METHOD (A_jump_out_of_two_loops_is_a_goto)
        {
            std::string  body = Rig::GetBody ("LOOP: SLDO 3; SLDC 0; GRTI; FJP DONE; INNER: SLDO 4; SLDC 0; GRTI; FJP NEXT; SLDO 4; SLDC 7; EQUI; FJP SKIP; UJP OUT; SKIP: SLDO 4; SLDC 1; SBI; SRO 4; UJP INNER;"
                                              "NEXT: SLDO 3; SLDC 1; SBI; SRO 3; UJP LOOP; DONE: SLDC 5; SRO 5; OUT: SLDC 6; SRO 6");



            Assert::IsTrue (body.contains ("GOTO 1;"),          TextEncoding::NarrowToWide (body).c_str());
            Assert::IsTrue (body.contains ("1:\n  G6 := 6\n"), TextEncoding::NarrowToWide (body).c_str());
        }

        TEST_METHOD (With_from_the_word_that_has_its_address)
        {
            BuiltProcedure  procedure = PCodeText::Make ("SLDO 3; STL 1; SLDL 1; INC 1; SLDC 7; STO; SLDL 1; SIND 2; SRO 4; SLDL 1; SLDL 1; SIND 1; STO; RNP 0", 1, 0, 1);
            BuiltProcedure  program   = PCodeText::Make ("CLP 2; RBP 0", 0, 2);



            Rig::CheckHas (Rig::Decompile ({ program, procedure }), "  WITH G3^ DO\n    BEGIN\n      R1F1 := 7;\n      G4 := R1F2;\n      R1F0 := R1F1\n    END\n");
        }
    };
}
