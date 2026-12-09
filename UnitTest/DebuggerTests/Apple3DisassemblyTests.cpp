#include "Pch.h"

#include "Debugger/DebugAddress.h"
#include "Disassembler.h"
#include "IDisassemblyMachine.h"
#include "Machines/Apple3/Apple3DisassemblyMachine.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/SosCallNames.h"
#include "Shell/MachineHost.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDisassemblyMachine
//
//  One inline call opcode and one resolved access, for the disassembler's
//  side of the machine helper.
//
////////////////////////////////////////////////////////////////////////////////

class FakeDisassemblyMachine : public IDisassemblyMachine
{
public:
    std::optional<Word>  resolvedAt;
    std::string          resolvedText;

    bool TryGetResolvedAccess (Word address, std::string & outText) const override
    {
        if (resolvedAt != address)
        {
            return false;
        }

        outText = resolvedText;
        return true;
    }

    bool TryGetInlineCall (Byte opcode, Byte callNumber, std::string & outMnemonic, std::string & outName) const override
    {
        static constexpr Byte  kNamedCall = 0xC8;



        if (opcode != 0x00)
        {
            return false;
        }

        outMnemonic = "SOS";
        outName     = (callNumber == kNamedCall) ? "OPEN" : "";
        return true;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyTests
//
//  The disassembly of the Apple ///'s extended indirect access, with the bank
//  and address it resolves to, and of SOS calls as one statement.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Apple3DisassemblyTests)
    {
    public:

        static constexpr Byte  kZeroPage = 0x1A;
        static constexpr Byte  kRomFill  = 0xA5;


        TEST_METHOD (SosCall_IsOneStatementOverItsInlineBytes)
        {
            TestCpu                  cpu;
            Disassembler             disassembler (cpu.GetInstructionSet());
            FakeDisassemblyMachine   machine;
            DisassembledInstruction  line;
            const Byte               bytes[] = { 0x00, 0xC8, 0x40, 0x31 };



            disassembler.SetMachine (&machine);

            Assert::AreEqual (S_OK, disassembler.DisassembleOne (0x3120, bytes, line));
            Assert::AreEqual ((size_t) Disassembler::kInlineCallBytes, line.bytes.size(), L"the next line starts after the parameter address");
            Assert::AreEqual (std::string ("SOS"),          line.mnemonic);
            Assert::AreEqual (std::string ("OPEN, $3140"),  line.operand);
            Assert::IsTrue   (line.hasOperandAddress);
            Assert::AreEqual ((Word) 0x3140, line.operandAddress);
            Assert::AreEqual (std::string ("3120  00 C8 40 31  SOS OPEN, $3140"), Disassembler::FormatLine (line, Disassembler::kLongBytesWidth));
        }


        TEST_METHOD (SosCall_UnnamedNumberIsWrittenAsANumber)
        {
            TestCpu                  cpu;
            Disassembler             disassembler (cpu.GetInstructionSet());
            FakeDisassemblyMachine   machine;
            DisassembledInstruction  line;
            const Byte               bytes[] = { 0x00, 0x77, 0x40, 0x31 };



            disassembler.SetMachine (&machine);

            Assert::AreEqual (S_OK, disassembler.DisassembleOne (0x3120, bytes, line));
            Assert::AreEqual (std::string ("$77, $3140"), line.operand);
        }


        TEST_METHOD (Brk_WithoutTheParameterBytes_IsABrk)
        {
            TestCpu                  cpu;
            Disassembler             disassembler (cpu.GetInstructionSet());
            FakeDisassemblyMachine   machine;
            DisassembledInstruction  line;
            const Byte               bytes[] = { 0x00, 0xC8, 0x40 };



            disassembler.SetMachine (&machine);

            Assert::AreEqual (S_OK, disassembler.DisassembleOne (0x3120, bytes, line));
            Assert::AreEqual (std::string ("BRK"), line.mnemonic);
        }


        TEST_METHOD (ResolvedAccess_IsAppendedOnlyAtItsAddress)
        {
            TestCpu                  cpu;
            Disassembler             disassembler (cpu.GetInstructionSet());
            FakeDisassemblyMachine   machine;
            DisassembledInstruction  line;
            const Byte               bytes[] = { 0xB1, 0x50, 0x00 };



            machine.resolvedAt   = 0x3040;
            machine.resolvedText = "BANK3:4A10";
            disassembler.SetMachine (&machine);

            Assert::AreEqual (S_OK, disassembler.DisassembleOne (0x3040, bytes, line));
            Assert::AreEqual (std::string ("-> BANK3:4A10"), line.comment);

            Assert::AreEqual (S_OK, disassembler.DisassembleOne (0x3042, bytes, line));
            Assert::IsTrue   (line.comment.empty(), L"another address");
        }


        TEST_METHOD (NoMachine_ListsTheBytesAsBefore)
        {
            TestCpu                  cpu;
            Disassembler             disassembler (cpu.GetInstructionSet());
            DisassembledInstruction  line;
            const Byte               bytes[] = { 0x00, 0xC8, 0x40, 0x31 };



            Assert::AreEqual (S_OK, disassembler.DisassembleOne (0x3120, bytes, line));
            Assert::AreEqual (std::string ("BRK"), line.mnemonic);
            Assert::IsTrue   (line.bytes.size() < Disassembler::kInlineCallBytes);
        }


        TEST_METHOD (Apple3Machine_SosCallNames)
        {
            Apple3DisassemblyMachine  machine;
            std::string               mnemonic;
            std::string               name;



            Assert::IsTrue   (machine.TryGetInlineCall (0x00, 0xC8, mnemonic, name));
            Assert::AreEqual (std::string ("SOS"), mnemonic);
            Assert::AreEqual (std::string (SosCallNames::GetName (0xC8)), name);
            Assert::IsFalse  (machine.TryGetInlineCall (0x00, 0x00, mnemonic, name), L"not a SOS call number");
            Assert::IsFalse  (machine.TryGetInlineCall (0xEA, 0xC8, mnemonic, name), L"not a BRK");
        }


        TEST_METHOD (Apple3Machine_ResolvesTheExtendedAccessAtTheStop)
        {
            //  LDA ($50),Y with the pointer $4A10 in zero page $1A and the
            //  extension byte $81, bank 1, at $1651.
            MachineHost               host;
            auto                      system  = std::make_unique<Apple3System> (host.GetMemoryBus());
            Apple3System            * apple3  = system.get();
            std::vector<Byte>         rom (Apple3Mmu::kRomBytes, kRomFill);
            Apple3DisassemblyMachine  machine;
            std::string               text;
            DebugAddress              expected;



            Assert::AreEqual (S_OK, system->Initialize (host.GetInterruptController(), Apple3Mmu::kRam128K, rom));
            host.SetApple3 (std::move (system));

            apple3->GetMmu().SetZeroPage (kZeroPage);
            apple3->GetMmu().SetEnvironment (Apple3Mmu::kEnvPrimaryStack);

            host.GetMemoryBus().WriteByte (0xB000, 0xB1);
            host.GetMemoryBus().WriteByte (0xB001, 0x50);
            host.GetMemoryBus().WriteByte (0x0050, 0x10);
            host.GetMemoryBus().WriteByte (0x0051, 0x4A);
            host.GetMemoryBus().WriteByte (0x1651, 0x81);

            Assert::IsTrue (apple3->GetMmu().TryResolveExtendedAccess (0x51, 0x4A10, expected));
            Assert::IsTrue (expected == DebugAddress::MakeBank (1, 0x6A10));

            machine.SetStop (apple3->GetMmu(), 0xB000, 0, 0, [&host] (Word address) { return host.GetMemoryBus().ReadByte (address); });

            Assert::IsTrue   (machine.TryGetResolvedAccess (0xB000, text));
            Assert::AreEqual (expected.Format (DebugAddress::kColon), text);
            Assert::IsFalse  (machine.TryGetResolvedAccess (0xB002, text), L"another line");

            machine.ClearStop();
            Assert::IsFalse (machine.TryGetResolvedAccess (0xB000, text), L"no stop");
        }
    };
}





