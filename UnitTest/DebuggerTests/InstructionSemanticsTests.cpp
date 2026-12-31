#include "Pch.h"

#include "Debugger/DebuggerController.h"
#include "Debugger/InstructionSemantics.h"
#include "EmuTests/TestMachine.h"
#include "InMemoryPipeTransport.h"
#include "MockExpressionContext.h"
#include "Shell/CpuManager.h"
#include "TestHelpers.h"
#include "Ui/Debugger/InstructionTouches.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionSemanticsTests
//
//  The one table in the debugger that describes the CPU rather than reading
//  it: which flags each operation writes. A table beside a CPU can drift from
//  it, so this runs EVERY opcode through the core and fails if an instruction
//  changes a flag or a register the table does not declare.
//
//  It cannot catch the other direction -- a flag declared but never written,
//  which is what an instruction writing the value that was already there
//  looks like -- and that is the safe way round: the pane shows a value that
//  did not need showing rather than hiding one that changed.
//
//  The undocumented opcodes are compared both ways. Each is run from many
//  states, and again with one register or flag changed. A change in the
//  result is a read, and the table lists exactly the reads and writes found.
//
////////////////////////////////////////////////////////////////////////////////

namespace InstructionSemanticsTests
{
    //  Values chosen to make flags move: a negative accumulator, an index
    //  that crosses a page, a full carry and a byte with both top bits set.
    static constexpr Byte  kOperandValues[] = { 0x00, 0x01, 0x7F, 0x80, 0xC0, 0xFF };
    static constexpr Byte  kFlagStates[]    = { 0x00, 0xFF };



    class Rig
    {
    public:
        TestMachine                          machine;
        CpuManager                           cpuManager;
        InMemoryPipeTransport                transport;
        InMemoryFileSystem                   files;
        std::unique_ptr<DebuggerController>  controller;



        Rig() : machine ("Apple2e", TestMachine::Slots::Empty)
        {
            controller = std::make_unique<DebuggerController> (machine, cpuManager, transport, files, nullptr, 1);
        }
    };



    //  The registers and flags an instruction reads and writes, one bit each:
    //  the flags in the low byte, as in P, then A, X, Y and S.
    struct Use
    {
        uint32_t  reads  = 0;
        uint32_t  writes = 0;
    };



    //  A CPU that lists each write and doesn't make it, so one instance runs
    //  an instruction from any number of states over the same memory.
    class ListingCpu : public TestCpu
    {
    public:
        void WriteByte (Word address, Byte value) override { writes.push_back ({ address, value }); }

        std::vector<ShadowCpu::Write>  writes;
    };



    TEST_CLASS (InstructionSemanticsTests)
    {
    public:

        static constexpr uint32_t  kFlagBits      = InstructionSemantics::kCarry   | InstructionSemantics::kZero     | InstructionSemantics::kIrqOff |
                                                    InstructionSemantics::kDecimal | InstructionSemantics::kOverflow | InstructionSemantics::kNegative;
        static constexpr int       kRegisterShift = 8;
        static constexpr int       kByteBits      = 8;
        static constexpr int       kRegisterCount = 4;
        static constexpr Word      kProgram       = 0x0300;



        static Byte & GetRegister (Cpu6502Registers & registers, int index)
        {
            Byte  * all[kRegisterCount] = { &registers.a, &registers.x, &registers.y, &registers.sp };



            return *all[index];
        }



        //  What InstructionTouches lists for the instruction at kProgram.
        static Use GetListedUse (const IDebugExpressionContext & memory, const Microcode * set, const Cpu6502Registers & registers)
        {
            static constexpr std::string_view  kFlagNames     = "CZID??VN";
            static constexpr std::string_view  kRegisterNames = "AXYS";
            InstructionTouches::Result         touches        = InstructionTouches::Find (memory, set, registers, kProgram, 1);
            Use                                use;



            for (const InstructionTouches::Item & item : touches.items)
            {
                uint32_t  bit = 0;



                if (item.kind == InstructionTouches::Kind::Address)
                {
                    continue;
                }

                bit = (item.kind == InstructionTouches::Kind::Flag) ? 1u << kFlagNames.find (item.name)
                                                                    : 1u << (kRegisterShift + kRegisterNames.find (item.name));

                use.reads  |= item.isRead  ? bit : 0;
                use.writes |= item.isWrite ? bit : 0;
            }

            return use;
        }



        static void Run (ListingCpu & cpu, const Cpu6502Registers & before, Cpu6502Registers & after, std::vector<ShadowCpu::Write> & writes)
        {
            cpu.writes.clear();
            cpu.SetRegisters (before);
            cpu.Step();

            after  = cpu.GetRegisters();
            writes = cpu.writes;
        }



        //  Whether two runs whose inputs differ in one bit, a register's or a
        //  flag's, come out different in anything but that input passed
        //  through.
        static bool IsOutputDifferent (Cpu6502Registers first, Cpu6502Registers firstAfter, const std::vector<ShadowCpu::Write> & firstWrites,
                                       Cpu6502Registers other, Cpu6502Registers otherAfter, const std::vector<ShadowCpu::Write> & otherWrites)
        {
            uint32_t  flags       = (firstAfter.p ^ otherAfter.p) & kFlagBits;
            uint32_t  passed      = ~(uint32_t) ((first.p ^ firstAfter.p) | (other.p ^ otherAfter.p)) & (first.p ^ other.p);
            bool      isDifferent = (flags & ~passed) != 0 || firstAfter.pc != otherAfter.pc || firstWrites.size() != otherWrites.size();



            for (int i = 0; i < kRegisterCount; i++)
            {
                bool  isPassed = GetRegister (first, i) == GetRegister (firstAfter, i) && GetRegister (other, i) == GetRegister (otherAfter, i);

                isDifferent = isDifferent || (GetRegister (firstAfter, i) != GetRegister (otherAfter, i) && !isPassed);
            }

            for (size_t i = 0; !isDifferent && i < firstWrites.size(); i++)
            {
                isDifferent = firstWrites[i].address != otherWrites[i].address || firstWrites[i].value != otherWrites[i].value;
            }

            return isDifferent;
        }



        //  What the CPU reads and writes for the instruction at kProgram from
        //  one state, added to what earlier states found.
        static void AddObservedUse (ListingCpu & cpu, const Cpu6502Registers & before, Use & use)
        {
            Cpu6502Registers               start      = before;
            Cpu6502Registers               after;
            Cpu6502Registers               otherAfter;
            std::vector<ShadowCpu::Write>  writes;
            std::vector<ShadowCpu::Write>  otherWrites;



            Run (cpu, start, after, writes);

            use.writes |= (start.p ^ after.p) & kFlagBits;

            for (int i = 0; i < kRegisterCount; i++)
            {
                use.writes |= (GetRegister (start, i) != GetRegister (after, i)) ? 1u << (kRegisterShift + i) : 0;
            }

            for (int bit = 0; bit < kByteBits * (1 + kRegisterCount); bit++)
            {
                Cpu6502Registers  other = start;
                int               index = bit / kByteBits - 1;
                Byte              mask  = (Byte) (1u << (bit % kByteBits));

                if (index < 0 && (mask & kFlagBits) == 0)
                {
                    continue;
                }

                (index < 0 ? other.p : GetRegister (other, index)) ^= mask;
                Run (cpu, other, otherAfter, otherWrites);

                if (IsOutputDifferent (start, after, writes, other, otherAfter, otherWrites))
                {
                    use.reads |= (index < 0) ? mask : 1u << (kRegisterShift + index);
                }
            }
        }



        //  Each undocumented opcode but the NOPs, whose indexed forms use a
        //  register for an address and do nothing with it, reads and writes
        //  the registers and flags listed for it, and no others.
        TEST_METHOD (EachUndocumentedOpcodeUsesExactlyWhatIsListed)
        {
            static constexpr int   kStates    = 48;
            static constexpr Word  kDataFirst = 0x0400;
            static constexpr Word  kDataLast  = 0x08FF;
            static constexpr Byte  kDataPage  = 0x04;
            static constexpr Byte  kPageMask  = 0x03;

            ListingCpu             cpu;
            MockExpressionContext  context;
            const Microcode      * set     = cpu.GetInstructionSet();
            std::mt19937           random (1);
            int                    checked = 0;
            auto                   poke    = [&] (Word address, Byte value)
            {
                cpu.Poke (address, value);
                context.memory[address] = value;
            };



            cpu.InitForTest();

            //  Any zero-page pointer is to the data, and the data varies.
            for (int address = 0; address <= 0xFF; address++)
            {
                poke ((Word) address, (Byte) (kDataPage + (random() & kPageMask)));
            }

            for (int address = kDataFirst; address <= kDataLast; address++)
            {
                poke ((Word) address, (Byte) random());
            }

            for (int opcode = 0; opcode <= 0xFF; opcode++)
            {
                Use               listed;
                Use               observed;
                Cpu6502Registers  before;
                std::wstring      what     = std::format (L"${:02X}", opcode);

                if (!set[opcode].isLegal || !set[opcode].assemblerHidden || set[opcode].operation == Microcode::NoOperation)
                {
                    continue;
                }

                poke (kProgram,              (Byte) opcode);
                poke ((Word) (kProgram + 2), (Byte) (kDataPage + 1));

                for (int state = 0; state < kStates; state++)
                {
                    poke ((Word) (kProgram + 1), (Byte) random());

                    before.pc = kProgram;
                    before.a  = (Byte) random();
                    before.x  = (Byte) random();
                    before.y  = (Byte) random();
                    before.sp = (Byte) random();
                    before.p  = (Byte) random();

                    AddObservedUse (cpu, before, observed);
                }

                listed = GetListedUse (context, set, before);

                Assert::AreEqual (std::format (L"{} reads {:03X}",  what, observed.reads),  std::format (L"{} reads {:03X}",  what, listed.reads));
                Assert::AreEqual (std::format (L"{} writes {:03X}", what, observed.writes), std::format (L"{} writes {:03X}", what, listed.writes));
                checked++;
            }

            Assert::IsTrue (checked > 60, L"the sweep ran over the undocumented opcodes");
        }



        TEST_METHOD (NoInstructionChangesAFlagTheTableDoesNotDeclare)
        {
            Rig            rig;
            DebugSession & session = rig.controller->GetSession();
            IDebugTarget & target  = session.GetTarget();
            int            checked = 0;



            for (int opcode = 0; opcode <= 0xFF; opcode++)
            {
                for (Byte operand : kOperandValues)
                {
                    for (Byte flags : kFlagStates)
                    {
                        Cpu6502Registers            before    = target.GetRegisters();
                        InstructionTouches::Result  touches;
                        Byte                        declared  = 0;
                        Byte                        moved     = 0;
                        wchar_t                     line[160] = {};



                        //  The instruction at $0300, with something to work
                        //  on at $0400 and a pointer at $0010.
                        (void) target.TryPoke (0x0300, (Byte) opcode);
                        (void) target.TryPoke (0x0301, operand);
                        (void) target.TryPoke (0x0302, 0x04);
                        (void) target.TryPoke (0x0010, 0x00);
                        (void) target.TryPoke (0x0011, 0x04);
                        (void) target.TryPoke (0x0400, operand);
                        (void) target.TryPoke (0x0401, operand);

                        before.pc = 0x0300;
                        before.sp = 0xF8;
                        before.a  = operand;
                        before.x  = 0x01;
                        before.y  = 0x01;
                        before.p  = flags;

                        touches = InstructionTouches::Find (session, target.GetInstructionSet(), before, 0x0300, 1);

                        if (!touches.isKnown)
                        {
                            continue;
                        }

                        for (const InstructionTouches::Item & item : touches.items)
                        {
                            static constexpr std::pair<char, Byte>  kBits[] =
                            {
                                { 'C', InstructionSemantics::kCarry    }, { 'Z', InstructionSemantics::kZero     },
                                { 'I', InstructionSemantics::kIrqOff   }, { 'D', InstructionSemantics::kDecimal  },
                                { 'V', InstructionSemantics::kOverflow }, { 'N', InstructionSemantics::kNegative },
                            };

                            for (const auto & [letter, bit] : kBits)
                            {
                                if (item.kind == InstructionTouches::Kind::Flag && item.isWrite && item.name[0] == letter)
                                {
                                    declared |= bit;
                                }
                            }
                        }

                        //  Bit 5 is always set and the break flag lives only
                        //  in what a push writes, so neither is compared.
                        moved = (Byte) ((before.p ^ touches.after.p) & ~(Byte) (0x20 | InstructionSemantics::kBreak));

                        swprintf_s (line, L"opcode $%02X operand $%02X flags $%02X: changed $%02X, declared $%02X",
                                    opcode, operand, flags, moved, declared);
                        Assert::AreEqual (0, (int) (moved & ~declared), line);

                        checked++;
                    }
                }
            }

            Assert::IsTrue (checked > 1000, L"the sweep ran over the whole opcode table");
        }
    };
}
