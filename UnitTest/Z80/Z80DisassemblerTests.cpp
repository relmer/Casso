#include "Pch.h"

#include "TestZ80Bus.h"
#include "Z80VectorFile.h"
#include "Core/TextEncoding.h"
#include "Z80/CpuZ80.h"
#include "Z80/Z80Disassembler.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  s_kMainText
//
//  The instructions with no prefix, in opcode order, from Zilog's Z80 CPU
//  User Manual. n is a byte, nn a word, and e a relative jump's target. The
//  prefixes are empty.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char  * s_kMainText[256] =
{
    "NOP",       "LD BC,nn",   "LD (BC),A",  "INC BC",     "INC B",       "DEC B",     "LD B,n",    "RLCA",
    "EX AF,AF'", "ADD HL,BC",  "LD A,(BC)",  "DEC BC",     "INC C",       "DEC C",     "LD C,n",    "RRCA",
    "DJNZ e",    "LD DE,nn",   "LD (DE),A",  "INC DE",     "INC D",       "DEC D",     "LD D,n",    "RLA",
    "JR e",      "ADD HL,DE",  "LD A,(DE)",  "DEC DE",     "INC E",       "DEC E",     "LD E,n",    "RRA",
    "JR NZ,e",   "LD HL,nn",   "LD (nn),HL", "INC HL",     "INC H",       "DEC H",     "LD H,n",    "DAA",
    "JR Z,e",    "ADD HL,HL",  "LD HL,(nn)", "DEC HL",     "INC L",       "DEC L",     "LD L,n",    "CPL",
    "JR NC,e",   "LD SP,nn",   "LD (nn),A",  "INC SP",     "INC (HL)",    "DEC (HL)",  "LD (HL),n", "SCF",
    "JR C,e",    "ADD HL,SP",  "LD A,(nn)",  "DEC SP",     "INC A",       "DEC A",     "LD A,n",    "CCF",
    "LD B,B",    "LD B,C",     "LD B,D",     "LD B,E",     "LD B,H",      "LD B,L",    "LD B,(HL)", "LD B,A",
    "LD C,B",    "LD C,C",     "LD C,D",     "LD C,E",     "LD C,H",      "LD C,L",    "LD C,(HL)", "LD C,A",
    "LD D,B",    "LD D,C",     "LD D,D",     "LD D,E",     "LD D,H",      "LD D,L",    "LD D,(HL)", "LD D,A",
    "LD E,B",    "LD E,C",     "LD E,D",     "LD E,E",     "LD E,H",      "LD E,L",    "LD E,(HL)", "LD E,A",
    "LD H,B",    "LD H,C",     "LD H,D",     "LD H,E",     "LD H,H",      "LD H,L",    "LD H,(HL)", "LD H,A",
    "LD L,B",    "LD L,C",     "LD L,D",     "LD L,E",     "LD L,H",      "LD L,L",    "LD L,(HL)", "LD L,A",
    "LD (HL),B", "LD (HL),C",  "LD (HL),D",  "LD (HL),E",  "LD (HL),H",   "LD (HL),L", "HALT",      "LD (HL),A",
    "LD A,B",    "LD A,C",     "LD A,D",     "LD A,E",     "LD A,H",      "LD A,L",    "LD A,(HL)", "LD A,A",
    "ADD A,B",   "ADD A,C",    "ADD A,D",    "ADD A,E",    "ADD A,H",     "ADD A,L",   "ADD A,(HL)", "ADD A,A",
    "ADC A,B",   "ADC A,C",    "ADC A,D",    "ADC A,E",    "ADC A,H",     "ADC A,L",   "ADC A,(HL)", "ADC A,A",
    "SUB B",     "SUB C",      "SUB D",      "SUB E",      "SUB H",       "SUB L",     "SUB (HL)",  "SUB A",
    "SBC A,B",   "SBC A,C",    "SBC A,D",    "SBC A,E",    "SBC A,H",     "SBC A,L",   "SBC A,(HL)", "SBC A,A",
    "AND B",     "AND C",      "AND D",      "AND E",      "AND H",       "AND L",     "AND (HL)",  "AND A",
    "XOR B",     "XOR C",      "XOR D",      "XOR E",      "XOR H",       "XOR L",     "XOR (HL)",  "XOR A",
    "OR B",      "OR C",       "OR D",       "OR E",       "OR H",        "OR L",      "OR (HL)",   "OR A",
    "CP B",      "CP C",       "CP D",       "CP E",       "CP H",        "CP L",      "CP (HL)",   "CP A",
    "RET NZ",    "POP BC",     "JP NZ,nn",   "JP nn",      "CALL NZ,nn",  "PUSH BC",   "ADD A,n",   "RST $00",
    "RET Z",     "RET",        "JP Z,nn",    "",           "CALL Z,nn",   "CALL nn",   "ADC A,n",   "RST $08",
    "RET NC",    "POP DE",     "JP NC,nn",   "OUT (n),A",  "CALL NC,nn",  "PUSH DE",   "SUB n",     "RST $10",
    "RET C",     "EXX",        "JP C,nn",    "IN A,(n)",   "CALL C,nn",   "",          "SBC A,n",   "RST $18",
    "RET PO",    "POP HL",     "JP PO,nn",   "EX (SP),HL", "CALL PO,nn",  "PUSH HL",   "AND n",     "RST $20",
    "RET PE",    "JP (HL)",    "JP PE,nn",   "EX DE,HL",   "CALL PE,nn",  "",          "XOR n",     "RST $28",
    "RET P",     "POP AF",     "JP P,nn",    "DI",         "CALL P,nn",   "PUSH AF",   "OR n",      "RST $30",
    "RET M",     "LD SP,HL",   "JP M,nn",    "EI",         "CALL M,nn",   "",          "CP n",      "RST $38",
};





////////////////////////////////////////////////////////////////////////////////
//
//  s_kEdText
//
//  ED 40-7F. A * before the text marks an instruction that isn't in Zilog's
//  manual.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char  * s_kEdText[64] =
{
    "IN B,(C)",  "OUT (C),B",  "SBC HL,BC", "LD (nn),BC", "NEG",  "RETN",  "IM 0",  "LD I,A",
    "IN C,(C)",  "OUT (C),C",  "ADC HL,BC", "LD BC,(nn)", "*NEG", "RETI",  "*IM 0", "LD R,A",
    "IN D,(C)",  "OUT (C),D",  "SBC HL,DE", "LD (nn),DE", "*NEG", "*RETN", "IM 1",  "LD A,I",
    "IN E,(C)",  "OUT (C),E",  "ADC HL,DE", "LD DE,(nn)", "*NEG", "*RETN", "IM 2",  "LD A,R",
    "IN H,(C)",  "OUT (C),H",  "SBC HL,HL", "LD (nn),HL", "*NEG", "*RETN", "*IM 0", "RRD",
    "IN L,(C)",  "OUT (C),L",  "ADC HL,HL", "LD HL,(nn)", "*NEG", "*RETN", "*IM 0", "RLD",
    "*IN F,(C)", "*OUT (C),0", "SBC HL,SP", "LD (nn),SP", "*NEG", "*RETN", "*IM 1", "*NOP*",
    "IN A,(C)",  "OUT (C),A",  "ADC HL,SP", "LD SP,(nn)", "*NEG", "*RETN", "*IM 2", "*NOP*",
};





static constexpr const char  * s_kRegisterText[8] = { "B", "C", "D", "E", "H", "L", "(HL)", "A" };





namespace Z80Tests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80DisassemblerTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80DisassemblerTests)
    {
    public:

        static constexpr Word  kOrigin = 0x1000;





        TEST_METHOD (MainGroupMatchesZilogsManual)
        {
            for (int opcode = 0; opcode < 256; opcode++)
            {
                if (s_kMainText[opcode][0] != '\0')
                {
                    Check ({ (Byte) opcode, 0x05, 0x84, 0x20 }, FillIn (s_kMainText[opcode], 0x05, 0x8405, 0x1007), true);
                }
            }
        }





        TEST_METHOD (CbGroupMatchesZilogsManual)
        {
            for (int opcode = 0; opcode < 256; opcode++)
            {
                bool  isSll = opcode >= 0x30 && opcode < 0x38;



                Check ({ 0xCB, (Byte) opcode }, GetCbText (opcode) + s_kRegisterText[opcode % 8], !isSll);
            }
        }





        TEST_METHOD (EdGroupMatchesZilogsManual)
        {
            static constexpr const char  * kBlocks[4][4] =
            {
                { "LDI",  "CPI",  "INI",  "OUTI" },
                { "LDD",  "CPD",  "IND",  "OUTD" },
                { "LDIR", "CPIR", "INIR", "OTIR" },
                { "LDDR", "CPDR", "INDR", "OTDR" },
            };

            for (int opcode = 0; opcode < 256; opcode++)
            {
                std::string  text         = "NOP*";
                bool         isDocumented = false;



                if (opcode >= 0x40 && opcode < 0x80)
                {
                    text         = s_kEdText[opcode - 0x40];
                    isDocumented = text[0] != '*';
                    text         = isDocumented ? text : text.substr (1);
                }
                else if (opcode >= 0xA0 && opcode < 0xC0 && opcode % 8 < 4)
                {
                    text         = kBlocks[(opcode - 0xA0) / 8][opcode % 8];
                    isDocumented = true;
                }

                Check ({ 0xED, (Byte) opcode, 0x05, 0x84 }, FillIn (text, 0, 0x8405, 0), isDocumented);
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  PrefixesSelectTheIndexRegisters
        //
        //  The text compared is made from the main group's: (HL) is (IX+d), with H
        //  and L as they are; otherwise HL is IX, and H and L are its halves. JP (HL)
        //  is JP (IX), and EX DE,HL doesn't change.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (PrefixesSelectTheIndexRegisters)
        {
            static constexpr Byte  kJpHl   = 0xE9;
            static constexpr Byte  kExDeHl = 0xEB;

            for (auto [prefix, index] : { std::pair<Byte, std::string> { 0xDD, "IX" }, { 0xFD, "IY" } })
            {
                for (int opcode = 0; opcode < 256; opcode++)
                {
                    std::string  before   = s_kMainText[opcode];
                    std::string  text     = before;
                    bool         isMemory = text.find ("(HL)") != std::string::npos && opcode != kJpHl;
                    bool         isPair   = false;



                    if (text.empty())
                    {
                        continue;
                    }

                    if (isMemory)
                    {
                        text.replace (text.find ("(HL)"), 4, "(" + index + "+$05)");
                        Check ({ prefix, (Byte) opcode, 0x05, 0x84 }, FillIn (text, 0x84, 0, 0), true);
                        continue;
                    }

                    if (opcode != kExDeHl && text != "HALT")
                    {
                        isPair = text.find ("HL") != std::string::npos;
                        text   = isPair ? ReplaceAll (text, "HL", index) : ReplaceHalves (text, index);
                    }

                    Check ({ prefix, (Byte) opcode, 0x05, 0x84 }, FillIn (text, 0x05, 0x8405, 0x1008), isPair);
                }
            }
        }





        TEST_METHOD (IndexedCbGroupsHaveTheDisplacement)
        {
            for (auto [prefix, index] : { std::pair<Byte, std::string> { 0xDD, "IX" }, { 0xFD, "IY" } })
            {
                for (int opcode = 0; opcode < 256; opcode++)
                {
                    bool         isSll    = opcode >= 0x30 && opcode < 0x38;
                    bool         isBit    = opcode >= 0x40 && opcode < 0x80;
                    bool         isMemory = opcode % 8 == 6;
                    std::string  text     = GetCbText (opcode) + "(" + index + "-$03)";



                    if (!isBit && !isMemory)
                    {
                        text += std::string (",") + s_kRegisterText[opcode % 8];
                    }

                    Check ({ prefix, 0xCB, 0xFD, (Byte) opcode }, text, isMemory && !isSll);
                }
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  IndexedInstructionsAsWritten
        //
        //  A sample written out in full, so the rules in the tests above are checked
        //  against text that isn't made by a rule.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (IndexedInstructionsAsWritten)
        {
            Check ({ 0xDD, 0x21, 0x34, 0x12 }, "LD IX,$1234",         true);
            Check ({ 0xFD, 0x2A, 0x34, 0x12 }, "LD IY,($1234)",       true);
            Check ({ 0xDD, 0x36, 0x80, 0x41 }, "LD (IX-$80),$41",     true);
            Check ({ 0xFD, 0x7E, 0x7F },       "LD A,(IY+$7F)",       true);
            Check ({ 0xDD, 0x66, 0x00 },       "LD H,(IX+$00)",       true);
            Check ({ 0xFD, 0x75, 0xFF },       "LD (IY-$01),L",       true);
            Check ({ 0xDD, 0x29 },             "ADD IX,IX",           true);
            Check ({ 0xFD, 0xE9 },             "JP (IY)",             true);
            Check ({ 0xDD, 0xE3 },             "EX (SP),IX",          true);
            Check ({ 0xDD, 0x65 },             "LD IXH,IXL",          false);
            Check ({ 0xFD, 0x8C },             "ADC A,IYH",           false);
            Check ({ 0xDD, 0xEB },             "EX DE,HL",            false);
            Check ({ 0xDD, 0x47 },             "LD B,A",              false);
            Check ({ 0xDD, 0xCB, 0x02, 0x46 }, "BIT 0,(IX+$02)",      true);
            Check ({ 0xFD, 0xCB, 0x02, 0xC7 }, "SET 0,(IY+$02),A",    false);
        }





        TEST_METHOD (APrefixBeforeAPrefixIsALineOfItsOwn)
        {
            for (Byte prefix : { 0xDD, 0xFD })
            {
                for (Byte next : { 0xDD, 0xFD, 0xED })
                {
                    Z80Instruction  instruction = Decode ({ prefix, next, 0x44, 0x00 });



                    Assert::AreEqual (std::string ("NOP*"), instruction.line.mnemonic);
                    Assert::AreEqual ((size_t) 1, instruction.line.bytes.size());
                    Assert::IsFalse (instruction.line.documented);
                }
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  BytesThatEndInsideAnInstruction
        //
        //  Every shorter run of an instruction's bytes is undefined, and is all in
        //  the line.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (BytesThatEndInsideAnInstruction)
        {
            for (const std::vector<Byte> & bytes : std::vector<std::vector<Byte>> { { 0xC3, 0x34, 0x12 }, { 0xCB, 0x46 }, { 0xED, 0x4B, 0x34, 0x12 },
                                                                                   { 0xDD, 0x36, 0x01, 0x02 }, { 0xFD, 0xCB, 0x01, 0x46 } })
            {
                for (size_t count = 0; count < bytes.size(); count++)
                {
                    std::span<const Byte>  part (bytes.data(), count);
                    Z80Instruction         instruction;



                    Assert::IsFalse  (Z80Disassembler::TryDecode (kOrigin, part, instruction));
                    Assert::IsFalse  (instruction.line.isDefined);
                    Assert::AreEqual (std::string ("???"), instruction.line.mnemonic);
                    Assert::AreEqual (count, instruction.line.bytes.size());
                    Assert::AreEqual ((size_t) 0, Z80Disassembler::GetLength (part));
                }

                Assert::AreEqual (bytes.size(), Z80Disassembler::GetLength (bytes));
            }
        }





        TEST_METHOD (TargetsAndOperandAddresses)
        {
            CheckTarget  ({ 0x18, 0xFE },             0x1000);
            CheckTarget  ({ 0x10, 0x80 },             0x0F82);
            CheckTarget  ({ 0x38, 0x7F },             0x1081);
            CheckTarget  ({ 0xC3, 0x34, 0x12 },       0x1234);
            CheckTarget  ({ 0xE2, 0x34, 0x12 },       0x1234);
            CheckTarget  ({ 0xCD, 0x05, 0x00 },       0x0005);
            CheckTarget  ({ 0xFC, 0x34, 0x12 },       0x1234);
            CheckTarget  ({ 0xFF },                   0x0038);
            CheckTarget  ({ 0xE9 },                   std::nullopt);
            CheckTarget  ({ 0xC9 },                   std::nullopt);
            CheckTarget  ({ 0x3A, 0x34, 0x12 },       std::nullopt);

            CheckAddress ({ 0xCD, 0x05, 0x00 },       0x0005);
            CheckAddress ({ 0x18, 0xFE },             0x1000);
            CheckAddress ({ 0x3A, 0x34, 0x12 },       0x1234);
            CheckAddress ({ 0x22, 0x34, 0x12 },       0x1234);
            CheckAddress ({ 0xED, 0x7B, 0x34, 0x12 }, 0x1234);
            CheckAddress ({ 0xFD, 0x22, 0x34, 0x12 }, 0x1234);
            CheckAddress ({ 0x21, 0x34, 0x12 },       std::nullopt);
            CheckAddress ({ 0x7E },                   std::nullopt);
            CheckAddress ({ 0xD3, 0x10 },             std::nullopt);
        }





        TEST_METHOD (ARelativeTargetWrapsAtTheEndOfMemory)
        {
            Z80Instruction           instruction;
            const std::vector<Byte>  bytes = { 0x18, 0x10 };



            Assert::IsTrue   (Z80Disassembler::TryDecode (0xFFF8, bytes, instruction));
            Assert::AreEqual (std::string ("$000A"), instruction.line.operand);
        }





        TEST_METHOD (LinesHaveTheAddressAndBytes)
        {
            Assert::AreEqual (std::string ("1000  DD CB 05 46  BIT 0,(IX+$05)"),
                              Disassembler::FormatLine (Decode ({ 0xDD, 0xCB, 0x05, 0x46 }).line, Disassembler::kLongBytesWidth));
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  KindsOfEveryOpcode
        //
        //  The kind compared is found from the manual's text for the opcode.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (KindsOfEveryOpcode)
        {
            for (int opcode = 0; opcode < 256; opcode++)
            {
                std::string  text = s_kMainText[opcode];



                if (!text.empty())
                {
                    Assert::AreEqual ((int) GetKindFromText (text), (int) Decode ({ (Byte) opcode, 0x00, 0x00 }).kind, Widen (text).c_str());
                    Assert::AreEqual ((int) GetKindFromText (text), (int) GetKind ({ 0xDD, (Byte) opcode, 0x00, 0x00 }), Widen (text).c_str());
                }

                Assert::AreEqual ((int) Z80FlowKind::Plain, (int) GetKind ({ 0xCB, (Byte) opcode }));
                Assert::AreEqual ((int) Z80FlowKind::Plain, (int) GetKind ({ 0xDD, 0xCB, 0x00, (Byte) opcode }));

                text = Decode ({ 0xED, (Byte) opcode, 0x00, 0x00 }).line.mnemonic;
                Assert::AreEqual ((int) GetKindFromText (text), (int) GetKind ({ 0xED, (Byte) opcode, 0x00, 0x00 }), Widen (text).c_str());
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  LengthIsWhatTheCpuFetches
        //
        //  Runs each vector and counts the reads from the instruction's address up,
        //  which are its fetches. An instruction that reads the byte after itself as
        //  data would count one too many, so the least count for an opcode is used.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (LengthIsWhatTheCpuFetches)
        {
            Z80VectorFile            file;
            Z80VectorFile::Vector    vector;
            FetchCountingBus         bus;
            CpuZ80                   cpu (bus);
            int                      opcodesRun = 0;



            Assert::IsTrue (file.TryLoad(), L"the Z80 vectors are missing or damaged");

            for (const Z80VectorFile::Opcode & opcode : file.GetOpcodes())
            {
                size_t  offset  = opcode.offset;
                size_t  fetched = SIZE_MAX;
                size_t  length  = 0;



                for (int i = 0; i < opcode.vectorCount; i++)
                {
                    uint32_t             tStates = 0;
                    std::array<Byte, 4>  bytes   = {};
                    Word                 pc      = 0;



                    file.ReadVector (offset, vector);
                    pc = vector.before.registers.pc;

                    for (auto [address, value] : vector.before.ram)
                    {
                        bus.memory[address] = value;
                    }

                    for (size_t at = 0; at < bytes.size(); at++)
                    {
                        bytes[at] = bus.memory[(Word) (pc + at)];
                    }

                    length = Z80Disassembler::GetLength (bytes);

                    bus.next    = pc;
                    bus.fetched = 0;
                    cpu.SetRegisters (vector.before.registers);
                    Assert::AreEqual (S_OK, cpu.Step (tStates));
                    fetched = (std::min) (fetched, bus.fetched);

                    std::ranges::fill (bus.memory, (Byte) 0);
                }

                Assert::AreEqual (fetched, length, Widen (std::format ("{} {:02X}", Z80VectorFile::GetGroupName (opcode.group), opcode.opcode)).c_str());
                opcodesRun++;
            }

            Assert::IsTrue (opcodesRun > 0, L"no opcodes were run");
        }

    private:

        //  Counts the reads that go up from `next` with no gap.
        class FetchCountingBus : public TestZ80Bus
        {
        public:
            Byte  ReadMemory (Word address) override
            {
                if (address == next)
                {
                    next++;
                    fetched++;
                }

                return memory[address];
            }

            Word    next    = 0;
            size_t  fetched = 0;
        };





        static std::wstring  Widen (const std::string & text) { return TextEncoding::NarrowToWide (text); }





        static Z80FlowKind GetKind (const std::vector<Byte> & bytes)
        {
            return Z80Disassembler::GetKind (bytes);
        }





        static Z80Instruction Decode (const std::vector<Byte> & bytes)
        {
            Z80Instruction  instruction;



            Assert::IsTrue (Z80Disassembler::TryDecode (kOrigin, bytes, instruction));
            return instruction;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Check
        //
        ////////////////////////////////////////////////////////////////////////////////

        static void Check (const std::vector<Byte> & bytes, const std::string & expected, bool isDocumented)
        {
            Z80Instruction  instruction = Decode (bytes);
            std::string     actual      = instruction.line.mnemonic;



            if (!instruction.line.operand.empty())
            {
                actual += " " + instruction.line.operand;
            }

            Assert::AreEqual (expected, actual);
            Assert::AreEqual (isDocumented, instruction.line.documented, Widen (expected).c_str());
            Assert::IsTrue   (instruction.line.isDefined, Widen (expected).c_str());
            Assert::IsTrue   (std::ranges::equal (instruction.line.bytes, std::span (bytes).first (instruction.line.bytes.size())), Widen (expected).c_str());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  CheckTarget
        //
        ////////////////////////////////////////////////////////////////////////////////

        static void CheckTarget (const std::vector<Byte> & bytes, std::optional<Word> expected)
        {
            DisassembledInstruction  line = Decode (bytes).line;



            Assert::AreEqual (expected.has_value(), line.hasTarget, Widen (line.mnemonic).c_str());
            Assert::AreEqual ((int) expected.value_or (0), (int) line.target, Widen (line.mnemonic).c_str());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  CheckAddress
        //
        ////////////////////////////////////////////////////////////////////////////////

        static void CheckAddress (const std::vector<Byte> & bytes, std::optional<Word> expected)
        {
            DisassembledInstruction  line = Decode (bytes).line;



            Assert::AreEqual (expected.has_value(), line.hasOperandAddress, Widen (line.mnemonic).c_str());
            Assert::AreEqual ((int) expected.value_or (0), (int) line.operandAddress, Widen (line.mnemonic).c_str());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  FillIn
        //
        //  Puts the values in place of n, nn, and e. They are lower case, and
        //  everything else in the text is upper case.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static std::string FillIn (const std::string & text, Byte n, Word nn, Word e)
        {
            std::string  result = ReplaceAll (text, "nn", std::format ("${:04X}", nn));



            result = ReplaceAll (result, "n", std::format ("${:02X}", n));
            return ReplaceAll (result, "e", std::format ("${:04X}", e));
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ReplaceAll
        //
        ////////////////////////////////////////////////////////////////////////////////

        static std::string ReplaceAll (std::string text, const std::string & from, const std::string & to)
        {
            for (size_t at = text.find (from); at != std::string::npos; at = text.find (from, at + to.size()))
            {
                text.replace (at, from.size(), to);
            }

            return text;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ReplaceHalves
        //
        //  H and L as whole operands. An operand starts after a space or a comma.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static std::string ReplaceHalves (const std::string & text, const std::string & index)
        {
            std::string  result;



            for (size_t at = 0; at < text.size(); at++)
            {
                bool  isStart = at > 0 && (text[at - 1] == ' ' || text[at - 1] == ',');
                bool  isEnd   = at + 1 == text.size() || text[at + 1] == ',';



                result += isStart && isEnd && (text[at] == 'H' || text[at] == 'L') ? index + text[at] : std::string (1, text[at]);
            }

            return result;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  GetCbText
        //
        //  The text of a CB opcode up to its operand.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static std::string GetCbText (int opcode)
        {
            static constexpr const char  * kShifts[8] = { "RLC ", "RRC ", "RL ", "RR ", "SLA ", "SRA ", "SLL ", "SRL " };
            std::string                    text       = kShifts[opcode / 8 % 8];



            if (opcode >= 0xC0)
            {
                text = std::format ("SET {},", (opcode - 0xC0) / 8);
            }
            else if (opcode >= 0x80)
            {
                text = std::format ("RES {},", (opcode - 0x80) / 8);
            }
            else if (opcode >= 0x40)
            {
                text = std::format ("BIT {},", (opcode - 0x40) / 8);
            }

            return text;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  GetKindFromText
        //
        //  JP, JR, CALL, and RET have a condition when their operand has a comma, or
        //  for RET when it has an operand.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static Z80FlowKind GetKindFromText (const std::string & text)
        {
            bool         hasComma = text.find (',') != std::string::npos;
            std::string  mnemonic = text.substr (0, text.find (' '));
            Z80FlowKind  kind     = Z80FlowKind::Plain;



            if (mnemonic == "JP" || mnemonic == "JR")
            {
                kind = hasComma ? Z80FlowKind::ConditionalJump : Z80FlowKind::Jump;
            }
            else if (mnemonic == "DJNZ")
            {
                kind = Z80FlowKind::ConditionalJump;
            }
            else if (mnemonic == "CALL")
            {
                kind = hasComma ? Z80FlowKind::ConditionalCall : Z80FlowKind::Call;
            }
            else if (mnemonic == "RET")
            {
                kind = text == "RET" ? Z80FlowKind::Return : Z80FlowKind::ConditionalReturn;
            }
            else if (mnemonic == "RETN" || mnemonic == "RETI")
            {
                kind = Z80FlowKind::Return;
            }
            else if (mnemonic == "RST")
            {
                kind = Z80FlowKind::Restart;
            }
            else if (mnemonic == "HALT")
            {
                kind = Z80FlowKind::Halt;
            }
            else if (mnemonic == "LDIR" || mnemonic == "LDDR" || mnemonic == "CPIR" || mnemonic == "CPDR"
                  || mnemonic == "INIR" || mnemonic == "INDR" || mnemonic == "OTIR" || mnemonic == "OTDR")
            {
                kind = Z80FlowKind::RepeatingBlock;
            }

            return kind;
        }
    };
}
