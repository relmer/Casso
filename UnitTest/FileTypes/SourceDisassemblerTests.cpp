#include "Pch.h"

#include "Core/Cpu65C02Table.h"
#include "Core/TextEncoding.h"
#include "FileTypes/ExecutionTrace.h"
#include "FileTypes/SourceDisassembler.h"
#include "Microcode.h"
#include "../TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassemblerTests
//
//  Programs built in each test, disassembled to source. SourceDisassembler
//  assembles its source and compares the bytes, so `matches` is the round trip.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SourceDisassemblerTests)
{
public:

    static const Microcode * GetTable (bool isCmos)
    {
        static TestCpu  s_cpu;



        return isCmos ? GetCpu65C02InstructionSet() : s_cpu.GetInstructionSet();
    }


    static SourceDisassemblyRequest MakeRequest (const std::vector<Byte> & bytes, Word origin = 0x6000, bool isCmos = false)
    {
        SourceDisassemblyRequest  request;



        request.bytes          = bytes;
        request.origin         = origin;
        request.instructionSet = GetTable (isCmos);
        request.isCmos         = isCmos;

        return request;
    }


    static std::string GetSource (const SourceDisassemblyRequest & request)
    {
        SourceDisassembly  result = SourceDisassembler::Disassemble (request);



        Assert::IsTrue (result.matches, TextEncoding::NarrowToWide (result.problem + "\n" + result.source).c_str());
        return result.source;
    }


    static void AssertHas (const std::string & source, const std::string & text)
    {
        Assert::IsTrue (source.find (text) != std::string::npos, TextEncoding::NarrowToWide ("missing: " + text + "\n" + source).c_str());
    }


    static void AssertHasNot (const std::string & source, const std::string & text)
    {
        Assert::IsTrue (source.find (text) == std::string::npos, TextEncoding::NarrowToWide ("unexpected: " + text + "\n" + source).c_str());
    }


    //  Each opcode at the start, with an operand in zero page, one that
    //  is a ROM address, and a branch in each direction.
    TEST_METHOD (EveryOpcodeOnBothProcessors_AssemblesToTheSameBytes)
    {
        const std::vector<std::pair<Byte, Byte>>  operands = { { 0x12, 0x00 }, { 0xED, 0xFD }, { 0x02, 0x7F }, { 0xFE, 0x80 } };



        for (bool isCmos : { false, true })
        {
            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                for (const auto & [low, high] : operands)
                {
                    std::vector<Byte>  bytes  = { (Byte) opcode, low, high, 0xEA, 0x60 };
                    std::string        source = GetSource (MakeRequest (bytes, 0x6000, isCmos));

                    AssertHasNot (source, "???");
                }
            }
        }
    }


    TEST_METHOD (EveryDocumentedOpcode_IsAnInstruction)
    {
        size_t  checked = 0;



        for (bool isCmos : { false, true })
        {
            const Microcode  * table = GetTable (isCmos);

            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                const Microcode  & microcode = table[opcode];
                std::vector<Byte>  bytes     = { (Byte) opcode, 0x34, 0x12, 0xEA, 0x60 };

                if (!microcode.isLegal || microcode.assemblerHidden)
                {
                    continue;
                }

                AssertHas (GetSource (MakeRequest (bytes, 0x6000, isCmos)), std::string ("\n        ") + microcode.instructionName);
                checked++;
            }
        }

        Assert::IsTrue (checked > 0x100, L"The sweep covers the documented opcodes of both processors");
    }


    //  An NMOS opcode with no documented instruction is its bytes, with its
    //  mnemonic in a comment.
    TEST_METHOD (EveryUndocumentedNmosOpcode_IsBytesWithItsMnemonic)
    {
        const Microcode  * table   = GetTable (false);
        size_t             checked = 0;



        for (int opcode = 0; opcode < 0x100; opcode++)
        {
            std::vector<Byte>  bytes = { (Byte) opcode, 0x34, 0x12, 0xEA, 0x60 };
            std::string        source;

            if (table[opcode].isLegal && !table[opcode].assemblerHidden)
            {
                continue;
            }

            source = GetSource (MakeRequest (bytes));

            AssertHas (source, std::format ("\n        .byte ${:02X}", opcode));
            AssertHas (source, "(undocumented)");
            checked++;
        }

        Assert::AreEqual ((size_t) 105, checked);
    }


    TEST_METHOD (UndocumentedLoad_HasItsOperandInTheComment)
    {
        std::string  source = GetSource (MakeRequest ({ 0xA7, 0x12, 0x60 }));



        AssertHas (source, ".byte $A7,$12");
        AssertHas (source, "; LAX $12 (undocumented)");
    }


    //  LDA $0012 assembles to the zero page form, which is one byte shorter.
    TEST_METHOD (AbsoluteOperandInZeroPage_IsBytes)
    {
        std::string  source = GetSource (MakeRequest ({ 0xAD, 0x12, 0x00, 0xB9, 0x12, 0x00, 0x60 }));



        AssertHas (source, ".byte $AD,$12,$00");
        AssertHas (source, "; LDA $0012\n");
        AssertHas (source, "LDA   $0012,Y\n");
    }


    //  JMP ($6004), its pointer, and a routine only the pointer leads to.
    TEST_METHOD (JumpTable_IsBytesAndTheJumpIsListed)
    {
        SourceDisassembly  result = SourceDisassembler::Disassemble (MakeRequest ({ 0x6C, 0x03, 0x60, 0x05, 0x60, 0xA9, 0x01, 0x60 }));



        Assert::IsTrue   (result.matches, TextEncoding::NarrowToWide (result.problem).c_str());
        Assert::AreEqual ((size_t) 1, result.unfollowed.size());
        Assert::AreEqual (std::string ("$6000  JMP (L6003)"), result.unfollowed[0]);
        AssertHas (result.source, ";   $6000  JMP (L6003)\n");
        AssertHas (result.source, "L6003:\n        .byte $05,$60,$A9,$01,$60\n");
        Assert::AreEqual ((size_t) 3, result.codeBytes);
    }


    //  LDA, PHA, LDA, PHA, RTS: the jump through a table of addresses.
    TEST_METHOD (ReturnToAPushedAddress_IsListed)
    {
        SourceDisassembly  result = SourceDisassembler::Disassemble (MakeRequest ({ 0xA9, 0x60, 0x48, 0xA9, 0x07, 0x48, 0x60, 0xEA, 0x60 }));



        Assert::AreEqual ((size_t) 1, result.unfollowed.size());
        Assert::AreEqual (std::string ("$6006  RTS to an address the program pushed"), result.unfollowed[0]);
    }


    TEST_METHOD (OrdinaryReturn_IsNotListed)
    {
        Assert::AreEqual ((size_t) 0, SourceDisassembler::Disassemble (MakeRequest ({ 0x20, 0x04, 0x60, 0x60, 0xEA, 0x60 })).unfollowed.size());
    }


    TEST_METHOD (EntryPoint_IsCodeWithALabel)
    {
        std::vector<Byte>         bytes   = { 0x60, 0xA9, 0x01, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes);



        AssertHas (GetSource (request), ".byte $A9,$01,$60");

        request.entryPoints = { 0x6001 };

        AssertHas (GetSource (request), "L6001:\n        LDA   #$01\n        RTS\n");
    }


    //  The bytes at the start decode as an instruction that runs into the
    //  entry point's.
    TEST_METHOD (EntryPoint_TakesPrecedenceOverTheFirstByte)
    {
        std::vector<Byte>         bytes   = { 0x01, 0xA9, 0x05, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes, 0x0800);



        request.entryPoints = { 0x0801 };

        AssertHas (GetSource (request), "L0801:\n        LDA   #$05\n        RTS\n");
    }


    TEST_METHOD (DataRange_IsNeverCode)
    {
        std::vector<Byte>         bytes   = { 0xEA, 0xA9, 0x01, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes);



        request.dataRanges = { { 0x6001, 0x6002 } };

        AssertHas (GetSource (request), "NOP\n        .byte $A9,$01");
    }


    TEST_METHOD (CallerLabels_AreLabelsInTheProgramAndEquatesOutsideIt)
    {
        std::vector<Byte>         bytes   = { 0x20, 0xED, 0xFD, 0x4C, 0x00, 0x60, 0xA5, 0x06, 0xB1, 0x06, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes);
        std::string               source;



        request.labels      = { { 0x6000, "START" }, { 0xFDED, "COUT" }, { 0x0006, "PTR" } };
        request.entryPoints = { 0x6006 };
        source              = GetSource (request);

        AssertHas (source, "COUT    equ   $FDED\n");
        AssertHas (source, "PTR     equ   $06\n");
        AssertHas (source, "START:\n        JSR   COUT\n        JMP   START\n");
        AssertHas (source, "LDA   PTR\n        LDA   (PTR),Y\n");
    }


    TEST_METHOD (CallerLabelWithAGeneratedName_DoesNotCollide)
    {
        std::vector<Byte>         bytes   = { 0x4C, 0x03, 0x60, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes);



        request.labels = { { 0xFDED, "L6003" } };

        AssertHas (GetSource (request), "JMP   L6003_\n");
    }


    //  In zero page the operand of LDA $08 is an address in the program that
    //  has a label further down.
    TEST_METHOD (ProgramInZeroPage_KeepsShortOperands)
    {
        GetSource (MakeRequest ({ 0xA5, 0x08, 0xD0, 0x02, 0xAD, 0x08, 0x00, 0x60, 0x55 }, 0x0000));
        GetSource (MakeRequest ({ 0xAD, 0x05, 0x00, 0xA5, 0x05, 0x60 }, 0x0000));
    }


    //  $FFF0 is a branch back past $0000, and out of the assembler's range.
    TEST_METHOD (BranchPastTheEndOfMemory_IsBytes)
    {
        AssertHas (GetSource (MakeRequest ({ 0xD0, 0x80, 0x60 }, 0x0000)), ".byte $D0,$80");
    }


    TEST_METHOD (JumpOn65C02_StaysAJump)
    {
        AssertHas (GetSource (MakeRequest ({ 0x80, 0x00, 0x4C, 0x00, 0x60 }, 0x6000, true)), "JMP   L6000\n");
    }


    TEST_METHOD (BitBranchOn65C02_HasALabelForItsDestination)
    {
        AssertHas (GetSource (MakeRequest ({ 0x0F, 0x12, 0x01, 0xEA, 0x60 }, 0x6000, true)), "BBR0  $12,L6004\n");
    }


    TEST_METHOD (MliCall_IsFollowedByItsParameters)
    {
        std::string  source = GetSource (MakeRequest ({ 0x20, 0x00, 0xBF, 0xC8, 0x07, 0x60, 0x60, 0x01 }));



        AssertHas (source, "JSR   $BF00\n        .byte $C8");
        AssertHas (source, ".word L6007");
        AssertHas (source, "RTS\n\nL6007:\n        .byte $01\n");
    }


    //  BIT $01A9 over a two-byte LDA that a branch goes to.
    TEST_METHOD (BranchPastABitOpcode_IsCodeAtTheDestination)
    {
        std::string  source = GetSource (MakeRequest ({ 0xF0, 0x03, 0xA9, 0x00, 0x2C, 0xA9, 0x01, 0x60 }));



        AssertHas (source, "LDA   #$00\n        .byte $2C\nL6005:\n        LDA   #$01\n");
    }


    TEST_METHOD (TextInData_IsInTheComment)
    {
        std::string  source = GetSource (MakeRequest ({ 0x60, 0xC8, 0xC5, 0xCC, 0xCC, 0xCF, 0x00, 'h', 'e', 'l', 'l', 'o' }));



        AssertHas (source, "; HELLO.he\n");
    }


    //  A backslash at the end of a line joins the next line to it, which is an
    //  instruction here.
    TEST_METHOD (TextThatEndsWithABackslash_DoesNotJoinTheNextLine)
    {
        std::vector<Byte>         bytes   = { 0x60, 'P', 'A', 'T', 'H', '\\', 0xA9, 0x01, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes);



        request.entryPoints = { 0x6006 };

        AssertHas (GetSource (request), "; PATH.\n");
    }


    //  The trace has the pointer's two destinations, so the routines are code
    //  and the jump's line has where it went.
    TEST_METHOD (Trace_AddsTheCodeAJumpWentTo)
    {
        std::vector<Byte>         bytes   = { 0x6C, 0x03, 0x60, 0x05, 0x60, 0xA9, 0x01, 0x60, 0xA9, 0x02, 0x60 };
        SourceDisassemblyRequest  request = MakeRequest (bytes);
        ExecutionTrace            trace;
        std::istringstream        text    { "Casso CPU execution trace\n"
                                            "00000000  PC=$6000  op=$6C OPS=$03 $60 (JMP)\n"
                                            "00000001  PC=$6005  op=$A9 OPS=$01 $60 (LDA)\n"
                                            "00000002  PC=$6007  op=$60 OPS=$A9 $02 (RTS)\n"
                                            "00000003  PC=$6000  op=$6C OPS=$03 $60 (JMP)\n"
                                            "00000004  PC=$6008  op=$A9 OPS=$02 $60 (LDA)\n"
                                            "00000005  PC=$600A  op=$20 OPS=$00 $00 (JSR)\n" };
        SourceDisassembly         result;



        Assert::AreEqual (S_OK, trace.Read (text));

        request.trace = &trace;
        result        = SourceDisassembler::Disassemble (request);

        Assert::IsTrue   (result.matches, TextEncoding::NarrowToWide (result.problem).c_str());
        Assert::AreEqual ((size_t) 4, result.tracedInProgram);
        Assert::AreEqual ((size_t) 1, result.tracedDifferent);
        Assert::AreEqual ((size_t) 1, result.unfollowed.size());
        Assert::AreEqual (std::string ("$6000  JMP (L6003), which went to $6005, $6008 in the trace"), result.unfollowed[0]);
        AssertHas (result.source, "LDA   #$01\n        RTS\n\n        LDA   #$02\n        RTS\n");
    }


    TEST_METHOD (ProgramThatEndsAtTheTopOfMemory_AssemblesToTheSameBytes)
    {
        std::vector<Byte>  bytes (0x800, 0xEA);



        bytes[0x7FF] = 0x60;

        GetSource (MakeRequest (bytes, 0xF800));
    }


    TEST_METHOD (AllOfMemory_AssemblesToTheSameBytes)
    {
        std::vector<Byte>  bytes (0x10000, 0x00);



        bytes[0xFFFF] = 0x60;

        GetSource (MakeRequest (bytes, 0x0000));
    }


    //  Bytes with no structure at all, which make overlapping code, branches
    //  into instructions and references to every page.
    TEST_METHOD (ArbitraryBytes_AssembleToTheSameBytes)
    {
        constexpr int       kPrograms  = 200;
        constexpr size_t    kSize      = 400;
        constexpr uint32_t  kSeed      = 6502;
        constexpr int       kAnyByte   = 0x100;

        std::mt19937        random     { kSeed };
        const Word          origins[]  = { 0x0000, 0x0080, 0x0800, 0x6000, 0xBE80, 0xFE70 };



        for (int program = 0; program < kPrograms; program++)
        {
            std::vector<Byte>         bytes (kSize);
            SourceDisassemblyRequest  request;

            for (Byte & value : bytes)
            {
                value = (Byte) (random() % kAnyByte);
            }

            request             = MakeRequest (bytes, origins[program % std::size (origins)], (program / std::size (origins)) % 2 == 1);
            request.entryPoints = { (Word) (request.origin + 100), (Word) (request.origin + 201), (Word) (request.origin + 302) };
            request.labels      = { { (Word) (request.origin + 50), "FIRST" }, { (Word) (request.origin + 151), "SECOND" }, { 0x0044, "POINTER" }, { 0xFDED, "COUT" } };

            GetSource (request);
        }
    }
};
