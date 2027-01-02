#include "Pch.h"

#include "Z80/Z80Disassembler.h"
#include "Z80/Z80Opcode.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80OpcodeTests
{
    TEST_CLASS (Z80OpcodeTests)
    {
    public:

        static std::vector<std::string> Format (const std::vector<Z80Opcode> & opcodes)
        {
            std::vector<std::string>  texts;



            for (const Z80Opcode & each : opcodes)
            {
                texts.push_back (each.Format());
            }

            return texts;
        }



        TEST_METHOD (AnInstructionsOpcodeIsReadPastItsPrefixAndDisplacement)
        {
            struct Row
            {
                std::vector<Byte>  bytes;
                const char       * text;
            };

            static const Row  kRows[] =
            {
                { { 0x76 },                   "76" },
                { { 0x3E, 0xCB },             "3E" },
                { { 0xCB, 0x46 },             "CB 46" },
                { { 0xED, 0xB0 },             "ED B0" },
                { { 0xDD, 0x21, 0xCB, 0x46 }, "DD 21" },
                { { 0xFD, 0x7E, 0x05 },       "FD 7E" },
                { { 0xDD, 0xCB, 0x05, 0x46 }, "DD CB 46" },
                { { 0xFD, 0xCB, 0x05, 0x46 }, "FD CB 46" },
                { { 0xDD, 0xFD, 0x21, 0x00 }, "DD" },
            };
            Z80Opcode  opcode;



            for (const Row & row : kRows)
            {
                Assert::IsTrue   (Z80Opcode::TryRead (row.bytes, opcode));
                Assert::AreEqual (std::string (row.text), opcode.Format());
            }

            Assert::IsFalse (Z80Opcode::TryRead ({}, opcode));
            Assert::IsFalse (Z80Opcode::TryRead (std::vector<Byte> { 0xED }, opcode));
            Assert::IsFalse (Z80Opcode::TryRead (std::vector<Byte> { 0xDD, 0xCB, 0x05 }, opcode));
            Assert::AreEqual (std::string ("$DD $CB $46"), Z80Opcode { 0xDDCB, 0x46 }.Format ("$"));
        }



        TEST_METHOD (WrittenOpcodesFollowEachOther)
        {
            std::vector<Z80Opcode>    opcodes;
            std::string               error;
            std::vector<Byte>         several = { 0xED, 0xB0, 0x76, 0xDD, 0xCB, 0x46, 0xFD, 0x21, 0xCB, 0xCB, 0xED, 0xED, 0x00 };
            std::vector<std::string>  texts   = { "ED B0", "76", "DD CB 46", "FD 21", "CB CB", "ED ED", "00" };



            Assert::IsTrue (Z80Opcode::TryParse (several, opcodes, error));
            Assert::IsTrue (texts == Format (opcodes));

            for (const std::vector<Byte> & alone : std::vector<std::vector<Byte>> { { 0xCB }, { 0xED }, { 0x76, 0xDD }, { 0xDD, 0xCB }, { 0xDD, 0xDD, 0x21 }, { 0xFD, 0xED, 0xB0 } })
            {
                error.clear();
                Assert::IsFalse (Z80Opcode::TryParse (alone, opcodes, error));
                Assert::IsFalse (error.empty());
            }
        }



        TEST_METHOD (AMnemonicHasEachOfItsDocumentedOpcodes)
        {
            Assert::IsTrue (std::vector<std::string> { "ED B0" }                   == Format (Z80Opcode::Find ("ldir")));
            Assert::IsTrue (std::vector<std::string> { "76" }                      == Format (Z80Opcode::Find ("HALT")));
            Assert::IsTrue (std::vector<std::string> { "ED 44" }                   == Format (Z80Opcode::Find ("NEG")), L"not its undocumented duplicates");
            Assert::IsTrue (std::ranges::contains (Format (Z80Opcode::Find ("BIT")), "FD CB 46"));
            Assert::IsTrue (std::ranges::contains (Format (Z80Opcode::Find ("JP")),  "DD E9"));
            Assert::IsFalse (Z80Opcode::Find ("SLL").empty(), L"an instruction with only undocumented opcodes");
            Assert::IsFalse (std::ranges::contains (Format (Z80Opcode::Find ("RLC")), "CB"), L"a prefix alone isn't an opcode");
            Assert::IsTrue (Z80Opcode::Find ("LDA").empty());
            Assert::IsTrue (Z80Opcode::Find (Z80Disassembler::kUndefinedMnemonic).empty());
        }
    };
}
