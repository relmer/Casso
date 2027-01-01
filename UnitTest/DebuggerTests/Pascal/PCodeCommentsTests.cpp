#include "Pch.h"

#include "Debugger/Pascal/PCodeComments.h"
#include "PCodeDisassembler.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeCommentsTests
//
//  What a p-code instruction does, in words.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeCommentsTests)
    {
    public:

        static std::vector<PCodeLine> Disassemble (const std::vector<Byte> & code)
        {
            std::vector<PCodeLine>  lines;



            PCodeDisassembler::Disassemble (PCodeDialect::Get (PCodeDialectId::Apple2), code, 0, code.size(), code.size(), lines);
            return lines;
        }

        static std::string GetText (const std::vector<Byte> & code, size_t at = 0, const PCodeComments::Identifiers & identifiers = {})
        {
            return PCodeComments::Describe (Disassemble (code), at, 1, identifiers);
        }

        //  Every opcode that the interpreter has.
        TEST_METHOD (Every_instruction_has_a_comment)
        {
            for (int opcode = 0; opcode <= 0xFF; opcode++)
            {
                std::vector<PCodeLine>  lines = Disassemble ({ (Byte) opcode, 2, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0 });



                if (lines.front().isDefined)
                {
                    Assert::IsFalse (PCodeComments::Describe (lines, 0, 1, {}).empty(), TextEncoding::NarrowToWide (lines.front().mnemonic).c_str());
                }
            }
        }

        TEST_METHOD (An_operand_is_in_the_comment)
        {
            Assert::AreEqual (std::string ("Push 12"),                                      GetText ({ 12 }));
            Assert::AreEqual (std::string ("Push 300"),                                     GetText ({ (Byte) PCodeOp::Ldci, 0x2C, 0x01 }));
            Assert::AreEqual (std::string ("Push word 3"),                                  GetText ({ (Byte) PCodeOp::Sldl + 2 }));
            Assert::AreEqual (std::string ("Pop into word 20"),                             GetText ({ (Byte) PCodeOp::Stl, 20 }));
            Assert::AreEqual (std::string ("Push the address of global 4"),                 GetText ({ (Byte) PCodeOp::Lao, 4 }));
            Assert::AreEqual (std::string ("Pop an address, push the word 1 word past it"), GetText ({ (Byte) PCodeOp::Sind + 1 }));
            Assert::AreEqual (std::string ("Return a result (1 word)"),                     GetText ({ (Byte) PCodeOp::Rnp, 1 }));
            Assert::AreEqual (std::string ("Jump to 4"),                                    GetText ({ (Byte) PCodeOp::Ujp, 2, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop }));
            Assert::AreEqual (std::string ("Pop two strings, push TRUE if they are equal"), GetText ({ (Byte) PCodeOp::Equ, 4 }));
            Assert::AreEqual (std::string ("Pop B, then A, push A - B"),                    GetText ({ (Byte) PCodeOp::Sbi }));
            Assert::AreEqual (std::string ("Resize the set on top to 4 words"),             GetText ({ (Byte) PCodeOp::Adj, 4 }));
            Assert::AreEqual (std::string ("SIN: pop a real, push its sine"),               GetText ({ (Byte) PCodeOp::Csp, (Byte) PCodeStandard::Sin }));
        }

        //  B is on top of the stack. Arrays are compared through their addresses.
        TEST_METHOD (A_comparison_has_its_operands_in_order)
        {
            Assert::AreEqual (std::string ("Pop B, then A, push TRUE if A <= B"),                                          GetText ({ (Byte) PCodeOp::Leqi }));
            Assert::AreEqual (std::string ("Pop B, then A, push TRUE if A > B"),                                           GetText ({ (Byte) PCodeOp::Grt, 2 }));
            Assert::AreEqual (std::string ("Pop two integers, push TRUE if they are not equal"),                           GetText ({ (Byte) PCodeOp::Neqi }));
            Assert::AreEqual (std::string ("Pop sets B, then A, push TRUE if B has every member of A"),                    GetText ({ (Byte) PCodeOp::Leq, 8 }));
            Assert::AreEqual (std::string ("Pop the addresses of two byte arrays, push TRUE if the arrays are equal"),     GetText ({ (Byte) PCodeOp::Equ, 10, 6 }));
            Assert::AreEqual (std::string ("Pop the addresses of byte arrays B, then A, push TRUE if A < B"),              GetText ({ (Byte) PCodeOp::Les, 10, 6 }));
            Assert::AreEqual (std::string ("Pop the addresses of two word arrays, push TRUE if the arrays are not equal"), GetText ({ (Byte) PCodeOp::Neq, 12, 6 }));
        }

        TEST_METHOD (An_identifier_is_ahead_of_a_number)
        {
            PCodeComments::Identifiers  identifiers;



            identifiers.findVariable  = [] (PCodeComments::Scope scope, int level, int number)
            {
                return (scope == PCodeComments::Scope::Outer && level == 1 && number == 2) ? std::string ("TOTAL") : std::string();
            };
            identifiers.findProcedure = [] (int segment, int procedure) { return (segment == 1 && procedure == 3) ? std::string ("INNER") : std::string(); };

            Assert::AreEqual (std::string ("Push TOTAL"),                             GetText ({ (Byte) PCodeOp::Lod, 1, 2 }, 0, identifiers));
            Assert::AreEqual (std::string ("Push word 3 of the enclosing procedure"), GetText ({ (Byte) PCodeOp::Lod, 1, 3 }, 0, identifiers));
            Assert::AreEqual (std::string ("Call INNER"),                             GetText ({ (Byte) PCodeOp::Clp, 3 }, 0, identifiers));
            Assert::AreEqual (std::string ("Call procedure 4"),                       GetText ({ (Byte) PCodeOp::Clp, 4 }, 0, identifiers));
        }

        TEST_METHOD (A_case_has_its_value_and_its_place)
        {
            std::vector<Byte>  code = { (Byte) PCodeOp::Nop, (Byte) PCodeOp::Xjp, 1, 0, 2, 0, (Byte) PCodeOp::Ujp, 4, 8, 0, 9, 0, (Byte) PCodeOp::Nop };



            Assert::AreEqual (std::string ("CASE: pop a value, jump to its case (1 to 2), or continue if there isn't one"), GetText (code, 1));
            Assert::AreEqual (std::string ("Case 1: go to 0"),                                                              GetText (code, 3));
            Assert::AreEqual (std::string ("Case 2: go to 1"),                                                              GetText (code, 4));
        }

        //  Two words are a real, except under a set's count.
        TEST_METHOD (A_real_constant_has_its_value)
        {
            std::vector<Byte>  real = { (Byte) PCodeOp::Ldc, 2, 0xC0, 0x3F, 0x00, 0x00, (Byte) PCodeOp::Nop };
            std::vector<Byte>  set  = { (Byte) PCodeOp::Ldc, 2, 0xC0, 0x3F, 0x00, 0x00, 2 };



            Assert::IsTrue   (PCodeComments::IsRealConstant (Disassemble (real), 0));
            Assert::IsFalse  (PCodeComments::IsRealConstant (Disassemble (set),  0));
            Assert::AreEqual (std::string ("Push a constant of 2 words"), GetText (set));
            Assert::IsTrue   (GetText (real).starts_with ("Push ") && GetText (real) != GetText (set));
        }
    };
}
