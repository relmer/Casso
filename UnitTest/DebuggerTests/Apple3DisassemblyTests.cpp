#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DisassemblyLineList.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/MonitorFormatter.h"
#include "Debugger/Reply.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/TraceDisassemblyMachine.h"
#include "Debugger/WinDbgFormatter.h"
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


        TEST_METHOD (ResolvedAccess_EndsItsLineInAListing)
        {
            DisassemblyData  data;
            DisassemblyLine  line;
            Reply            appleWin;
            Reply            monitor;
            Reply            winDbg;
            std::string      json;



            line.instruction.address  = 0x3040;
            line.instruction.bytes    = { 0xB1, 0x50 };
            line.instruction.mnemonic = "LDA";
            line.instruction.operand  = "($50),Y";
            line.instruction.comment  = "-> BANK3:4A10";
            data.lines.push_back (line);

            line.instruction.comment.clear();
            data.lines.push_back (line);

            appleWin.data = data;
            monitor.data  = data;
            winDbg.data   = data;

            AppleWinFormatter::Format (appleWin);
            MonitorFormatter::Format  (monitor);
            WinDbgFormatter::Format   (winDbg);

            for (const Reply * reply : { &appleWin, &monitor, &winDbg })
            {
                Assert::AreEqual ((size_t) 2, reply->text.size());
                Assert::IsTrue   (reply->text[0].ends_with ("  ; -> BANK3:4A10"), TextEncoding::NarrowToWide (reply->text[0]).c_str());
                Assert::IsFalse  (reply->text[1].contains (';'), TextEncoding::NarrowToWide (reply->text[1]).c_str());
            }

            //  The JSON line has the comment as a member, and a line without
            //  one has no such member.
            json = ReplyJson::WriteReply (appleWin, 1);

            Assert::IsTrue   (json.find ("\"comment\"") == json.rfind ("\"comment\""), TextEncoding::NarrowToWide (json).c_str());
            Assert::IsTrue   (json.contains ("\"comment\":\"-> BANK3:4A10\""), TextEncoding::NarrowToWide (json).c_str());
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


        TEST_METHOD (TraceMachine_ListsTheRecordedAccessOfAnIndirectInstruction)
        {
            FakeDisassemblyMachine   live;
            TraceDisassemblyMachine  machine (&live);
            TraceRecord              record;
            std::string              text;



            record.pc          = 0x3040;
            record.opcode      = 0xB1;
            record.hasAccess   = true;
            record.accessSpace = DebugAddress::MakeBank (3, 0x4A10);
            machine.SetRecord (record);

            Assert::IsTrue   (machine.TryGetResolvedAccess (0x3040, text));
            Assert::AreEqual (std::string ("BANK3:4A10"), text);
            Assert::IsFalse  (machine.TryGetResolvedAccess (0x3042, text), L"another line");

            record.opcode = 0xAD;
            machine.SetRecord (record);
            Assert::IsFalse (machine.TryGetResolvedAccess (0x3040, text), L"not indirect");

            record.opcode      = 0xB1;
            record.accessSpace = DebugAddress (0x4A10);
            machine.SetRecord (record);
            Assert::IsFalse (machine.TryGetResolvedAccess (0x3040, text), L"current view");
        }


        TEST_METHOD (TraceMachine_WithoutALiveMachine_AddsNothing)
        {
            TraceDisassemblyMachine  machine (nullptr);
            TraceRecord              record;
            std::string              text;
            std::string              mnemonic;
            std::string              name;



            record.pc          = 0x3040;
            record.opcode      = 0xB1;
            record.hasAccess   = true;
            record.accessSpace = DebugAddress::MakeBank (3, 0x4A10);
            machine.SetRecord (record);

            Assert::IsFalse (machine.TryGetResolvedAccess (0x3040, text));
            Assert::IsFalse (machine.TryGetInlineCall (0x00, 0xC8, mnemonic, name));
        }


        TEST_METHOD (TraceMachine_InlineCallsComeFromTheLiveMachine)
        {
            FakeDisassemblyMachine   live;
            TraceDisassemblyMachine  machine (&live);
            std::string              mnemonic;
            std::string              name;



            Assert::IsTrue   (machine.TryGetInlineCall (0x00, 0xC8, mnemonic, name));
            Assert::AreEqual (std::string ("OPEN"), name);
        }


        TEST_METHOD (DebugTarget_HasNoDisassemblyMachineOnAnAppleII)
        {
            MachineHost         host;
            MachineDebugTarget  target (host);



            Assert::IsNull (target.GetDisassemblyMachine (false, DebugAddress::kColon));
        }


        TEST_METHOD (DebugTarget_ListsSosCallsOnAnApple3)
        {
            MachineHost                  host;
            auto                         system  = std::make_unique<Apple3System> (host.GetMemoryBus());
            std::vector<Byte>            rom (Apple3Mmu::kRomBytes, kRomFill);
            MachineDebugTarget           target (host);
            const IDisassemblyMachine  * machine = nullptr;
            std::string                  mnemonic;
            std::string                  name;



            Assert::AreEqual (S_OK, system->Initialize (host.GetInterruptController(), Apple3Mmu::kRam128K, rom));
            host.SetApple3 (std::move (system));

            machine = target.GetDisassemblyMachine (false, DebugAddress::kColon);
            Assert::IsNotNull (machine);
            Assert::IsTrue    (machine->TryGetInlineCall (0x00, 0xC8, mnemonic, name));
        }


        TEST_METHOD (LineList_InlineCallIsOneLine)
        {
            auto                         image  = std::make_unique<DebugMemoryImage>();
            FakeDisassemblyMachine       machine;
            DisassemblyLineList          list;
            DisassemblyLineList::Inputs  inputs;
            const Byte                   call[] = { 0x00, 0xC8, 0x40, 0x31 };



            image->bytes.fill (0xEA);
            std::ranges::copy (call, image->bytes.begin() + 0x3120);
            inputs.image = image.get();
            inputs.lengths.fill (1);

            list.Build (inputs);
            Assert::AreEqual ((int) 1, (int) list.GetLines()[(size_t) list.FindLine (0x3120)].length, L"no machine");

            inputs.machine = &machine;
            list.Build (inputs);
            Assert::AreEqual ((int) Disassembler::kInlineCallBytes, (int) list.GetLines()[(size_t) list.FindLine (0x3120)].length);
            Assert::AreEqual ((Word) 0x3124, list.GetLines()[(size_t) list.FindLine (0x3124)].address, L"the next line starts after the call");
        }
    };
}