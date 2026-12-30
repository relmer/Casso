#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Disassembler.h"
#include "Cpu.h"
#include "Microcode.h"
#include "Core/Cpu65C02Table.h"
#include "../TestCpu65C02.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblerListingTests
//
//  Every addressing mode on both tables, one opcode each, with the operand
//  text stated by hand; the table under test is the same one the emulator
//  executes from, so a mnemonic here is checked against the core, not
//  against a second copy of the opcode map.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DisassemblerListingTests)
{
public:

    static constexpr Word  kOrigin = 0x0300;



    struct Expected
    {
        const char *  mnemonic;
        const char *  operand;
        size_t        length;
    };



    static void AssertLines (const std::vector<DisassembledInstruction> & lines,
                             const Expected                             * expected,
                             size_t                                       count)
    {
        size_t  i = 0;

        Assert::AreEqual (count, lines.size(), L"one line per instruction");

        for (i = 0; i < count; i++)
        {
            Assert::AreEqual (std::string (expected[i].mnemonic), lines[i].mnemonic);
            Assert::AreEqual (std::string (expected[i].operand),  lines[i].operand);
            Assert::AreEqual (expected[i].length, lines[i].bytes.size());
            Assert::IsTrue   (lines[i].isDefined);
        }
    }



    TEST_METHOD (FormatHex_HasLeadingZerosAndCapitals)
    {
        for (int value = 0; value <= 0xFF; value++)
        {
            Assert::AreEqual (std::format ("{:02X}", value), Disassembler::FormatHexByte ((Byte) value));
        }

        for (int value : { 0x0000, 0x0009, 0x00AF, 0x0C30, 0x1234, 0xABCD, 0xFFFF })
        {
            Assert::AreEqual (std::format ("{:04X}", value), Disassembler::FormatHexWord ((Word) value));
        }
    }



    TEST_METHOD (Nmos_EveryAddressingMode)
    {
        Cpu                            cpu;
        std::vector<Byte>              bytes =
        {
            0xA9, 0x01,          // LDA #$01
            0xA5, 0x10,          // LDA $10
            0xB5, 0x10,          // LDA $10,X
            0xB6, 0x10,          // LDX $10,Y
            0xAD, 0x34, 0x12,    // LDA $1234
            0xBD, 0x34, 0x12,    // LDA $1234,X
            0xB9, 0x34, 0x12,    // LDA $1234,Y
            0xA1, 0x10,          // LDA ($10,X)
            0xB1, 0x10,          // LDA ($10),Y
            0x0A,                // ASL A
            0x4C, 0x34, 0x12,    // JMP $1234
            0x6C, 0x34, 0x12,    // JMP ($1234)
            0xD0, 0x02,          // BNE +2 -> $0320
            0xEA,                // NOP
        };
        const Expected                 expected[] =
        {
            { "LDA", "#$01",     2 },
            { "LDA", "$10",      2 },
            { "LDA", "$10,X",    2 },
            { "LDX", "$10,Y",    2 },
            { "LDA", "$1234",    3 },
            { "LDA", "$1234,X",  3 },
            { "LDA", "$1234,Y",  3 },
            { "LDA", "($10,X)",  2 },
            { "LDA", "($10),Y",  2 },
            { "ASL", "A",        1 },
            { "JMP", "$1234",    3 },
            { "JMP", "($1234)",  3 },
            { "BNE", "$0320",    2 },
            { "NOP", "",         1 },
        };
        std::vector<DisassembledInstruction>  lines;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines);

        AssertLines (lines, expected, std::size (expected));

        Assert::AreEqual ((int) kOrigin,      (int) lines[0].address);
        Assert::AreEqual ((int) kOrigin + 28, (int) lines[12].address);
    }



    TEST_METHOD (Cmos_TheAddedAddressingModes)
    {
        std::vector<Byte>              bytes =
        {
            0xB2, 0x10,          // LDA ($10)
            0x7C, 0x34, 0x12,    // JMP ($1234,X)
            0x0F, 0x10, 0x03,    // BBR0 $10,+3 -> $030B
            0x64, 0x10,          // STZ $10
            0x80, 0x05,          // BRA +5 -> $0311
            0x1A,                // INC A
        };
        std::vector<DisassembledInstruction>  lines;

        Disassembler::Disassemble (bytes, kOrigin, GetCpu65C02InstructionSet(), lines);

        Assert::AreEqual ((size_t) 6, lines.size());

        Assert::AreEqual (std::string ("LDA"),        lines[0].mnemonic);
        Assert::AreEqual (std::string ("($10)"),      lines[0].operand);
        Assert::AreEqual (std::string ("JMP"),        lines[1].mnemonic);
        Assert::AreEqual (std::string ("($1234,X)"),  lines[1].operand);
        Assert::IsTrue   (lines[2].mnemonic.rfind ("BBR", 0) == 0, L"the bit branch keeps its mnemonic");
        Assert::AreEqual (std::string ("$10,$030B"),  lines[2].operand);
        Assert::AreEqual (std::string ("STZ"),        lines[3].mnemonic);
        Assert::AreEqual (std::string ("$10"),        lines[3].operand);
        Assert::AreEqual (std::string ("BRA"),        lines[4].mnemonic);
        Assert::AreEqual (std::string ("$0311"),      lines[4].operand);
        Assert::AreEqual (std::string ("INC"),        lines[5].mnemonic);
        Assert::AreEqual (std::string ("A"),          lines[5].operand);
    }



    TEST_METHOD (Cmos_DefinesEveryOpcode)
    {
        const Microcode  * table  = GetCpu65C02InstructionSet();
        int                opcode = 0;

        for (opcode = 0; opcode < 256; opcode++)
        {
            std::vector<Byte>                     bytes = { (Byte) opcode, 0x00, 0x00 };
            std::vector<DisassembledInstruction>  lines;

            Disassembler::Disassemble (bytes, kOrigin, table, lines);

            Assert::IsTrue (!lines.empty() && lines[0].isDefined,
                            L"the 65C02 assigns every opcode an instruction");
        }
    }



    TEST_METHOD (Nmos_AnUndefinedOpcodeRendersAsOneByte)
    {
        Cpu                                     cpu;
        const Microcode                       * table     = cpu.GetInstructionSet();
        int                                     undefined = -1;
        int                                     opcode    = 0;
        std::vector<Byte>                       bytes;
        std::vector<DisassembledInstruction>    lines;

        for (opcode = 0; opcode < 256 && undefined < 0; opcode++)
        {
            if (!table[opcode].isLegal)
            {
                undefined = opcode;
            }
        }

        Assert::IsTrue (undefined >= 0, L"the NMOS table leaves at least one opcode undefined");

        bytes = { (Byte) undefined, 0xEA };

        Disassembler::Disassemble (bytes, kOrigin, table, lines);

        Assert::AreEqual ((size_t) 2, lines.size());
        Assert::AreEqual (std::string (Disassembler::kUndefinedMnemonic), lines[0].mnemonic);
        Assert::AreEqual ((size_t) 1, lines[0].bytes.size());
        Assert::IsFalse  (lines[0].isDefined);
        Assert::AreEqual (std::string ("NOP"), lines[1].mnemonic);
    }



    TEST_METHOD (AnOperandCutOffByTheBuffer_IsNotInvented)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes = { 0xEA, 0xAD, 0x34 };
        std::vector<DisassembledInstruction>  lines;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines);

        Assert::AreEqual ((size_t) 2, lines.size());
        Assert::AreEqual (std::string (Disassembler::kUndefinedMnemonic), lines[1].mnemonic);
        Assert::AreEqual ((size_t) 2, lines[1].bytes.size());
        Assert::IsFalse  (lines[1].isDefined);
    }



    TEST_METHOD (FormatLine_ColumnsAddressBytesAndText)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes = { 0xA9, 0x01 };
        std::vector<DisassembledInstruction>  lines;

        Disassembler::Disassemble (bytes, 0x2000, cpu.GetInstructionSet(), lines);

        Assert::AreEqual (std::string ("2000  A9 01     LDA #$01"), Disassembler::FormatLine (lines[0]));
    }



    TEST_METHOD (NmosUndocumented_DecodesJam)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes   = { 0x0B, 0x7F, 0x9C, 0x00, 0x20, 0x02 };
        std::vector<DisassembledInstruction>  lines;
        DisassemblyContext                    options;

        options.nmosUndocumented = true;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines, options);

        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::AreEqual (std::string ("0300  0B 7F     ANC #$7F"),    Disassembler::FormatLine (lines[0]));
        Assert::AreEqual (std::string ("0302  9C 00 20  SHY $2000,X"), Disassembler::FormatLine (lines[1]));
        Assert::AreEqual (std::string ("0305  02        JAM"),         Disassembler::FormatLine (lines[2]));

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines);
        Assert::AreEqual (std::string (Disassembler::kUndefinedMnemonic), lines[2].mnemonic, L"Without the option, the opcode is undefined");
    }



    //  The disk checker and the code tracer treat these opcodes as a sign of
    //  data. The CPU runs them, so isLegal does not identify them.
    TEST_METHOD (IsUndocumented_OnlyForRareNmosOpcodes)
    {
        Cpu           nmos;
        TestCpu65C02  cmos;

        for (Byte opcode : { (Byte) 0x0B, (Byte) 0x9C, (Byte) 0xEB, (Byte) 0x02 })
        {
            Assert::IsTrue  (Disassembler::IsUndocumented (nmos.GetInstructionSet(), opcode));
            Assert::IsFalse (Disassembler::IsUndocumented (cmos.GetInstructionSet(), opcode));
        }

        Assert::IsFalse (Disassembler::IsUndocumented (nmos.GetInstructionSet(), 0xA9), L"LDA");
        Assert::IsFalse (Disassembler::IsUndocumented (nmos.GetInstructionSet(), 0x07), L"SLO");
    }



    TEST_METHOD (Symbols_NameAbsoluteOperands_AndNotZeroPage)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes   = { 0x20, 0xED, 0xFD, 0xBD, 0x00, 0xC0, 0xA5, 0x24, 0x6C, 0xF2, 0x03 };
        std::vector<DisassembledInstruction>  lines;
        DisassemblyContext                    options;
        std::map<Word, std::string>    symbols = { { 0xFDED, "COUT" }, { 0xC000, "KBD" }, { 0x0024, "CH" }, { 0x03F2, "SOFTEV" } };

        options.symbols = &symbols;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines, options);

        Assert::AreEqual (std::string ("COUT"),     lines[0].operand);
        Assert::AreEqual (std::string ("KBD,X"),    lines[1].operand, L"with its index");
        Assert::AreEqual (std::string ("$24"),      lines[2].operand, L"zero page stays a number");
        Assert::AreEqual (std::string ("(SOFTEV)"), lines[3].operand, L"and an indirect jump has its parentheses");
    }



    //  LDA $C000, STA $C000, STX $C000.
    TEST_METHOD (Symbols_AStoreTakesTheWriteName)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes   = { 0xAD, 0x00, 0xC0, 0x8D, 0x00, 0xC0, 0x8E, 0x00, 0xC0 };
        std::vector<DisassembledInstruction>  lines;
        DisassemblyContext                    options;
        std::map<Word, std::string>    reads  = { { 0xC000, "KBD" } };
        std::map<Word, std::string>    writes = { { 0xC000, "80STOREOFF" } };



        options.symbols      = &reads;
        options.writeSymbols = &writes;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines, options);

        Assert::AreEqual (std::string ("KBD"),        lines[0].operand, L"a read keeps the read name");
        Assert::AreEqual (std::string ("80STOREOFF"), lines[1].operand);
        Assert::AreEqual (std::string ("80STOREOFF"), lines[2].operand);
    }



    //  LDA $C08C,X, LDA $C080,Y, LDA $C080.
    TEST_METHOD (Symbols_IndexedSlotIoTakesTheSlotName)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes   = { 0xBD, 0x8C, 0xC0, 0xB9, 0x80, 0xC0, 0xAD, 0x80, 0xC0 };
        std::vector<DisassembledInstruction>  lines;
        DisassemblyContext                    options;
        std::map<Word, std::string>    names = { { 0xC080, "READBSR2" }, { 0xC08C, "UNUSED" } };
        std::map<Word, std::string>    slots = { { 0xC08C, "Q6L" } };



        options.symbols     = &names;
        options.slotSymbols = &slots;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines, options);

        Assert::AreEqual (std::string ("Q6L,X"),    lines[0].operand);
        Assert::AreEqual (std::string ("$C080,Y"),  lines[1].operand, L"never the language card's name");
        Assert::AreEqual (std::string ("READBSR2"), lines[2].operand, L"an absolute operand keeps its name");
    }



    TEST_METHOD (FindLongSymbol_IoInBanksZeroE0AndE1)
    {
        DisassemblyContext               options;
        std::map<Word, std::string>      names = { { 0xC029, "NEWVIDEO" }, { 0xFDED, "COUT" } };
        std::map<uint32_t, std::string>  longs = { { 0xE10000, "TOOLS" } };



        options.symbols     = &names;
        options.longSymbols = &longs;

        Assert::AreEqual (std::string ("TOOLS"),    *Disassembler::FindLongSymbol (options, 0xE10000, false, false));
        Assert::AreEqual (std::string ("NEWVIDEO"), *Disassembler::FindLongSymbol (options, 0xE0C029, false, false));
        Assert::AreEqual (std::string ("NEWVIDEO"), *Disassembler::FindLongSymbol (options, 0x00C029, false, false));
        Assert::IsNull   (Disassembler::FindLongSymbol (options, 0x02C029, false, false), L"another bank's $C029 is memory");
        Assert::IsNull   (Disassembler::FindLongSymbol (options, 0x00FDED, false, false), L"only I/O carries over to a long address");
    }



    TEST_METHOD (MliCall_IsFollowedByItsCallNumberAndParameterList)
    {
        Cpu                                   cpu;
        std::vector<Byte>                     bytes   = { 0x20, 0x00, 0xBF, 0xC8, 0x00, 0x03, 0x60 };
        std::vector<DisassembledInstruction>  lines;
        DisassemblyContext                    options;
        std::map<Byte, std::string>    calls = { { 0xC8, "OPEN" } };

        options.mliEntry = (Word) 0xBF00;
        options.mliCalls = &calls;

        Disassembler::Disassemble (bytes, kOrigin, cpu.GetInstructionSet(), lines, options);

        Assert::AreEqual ((size_t) 4, lines.size());
        Assert::AreEqual (std::string ("0303  C8        DFB $C8  ; OPEN"), Disassembler::FormatLine (lines[1]));
        Assert::AreEqual (std::string ("0304  00 03     DW $0300"),        Disassembler::FormatLine (lines[2]));
        Assert::AreEqual (std::string ("RTS"),                             lines[3].mnemonic, L"and the code goes on after them");
    }
};
