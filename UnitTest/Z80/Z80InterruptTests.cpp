#include "Pch.h"

#include "TestZ80Bus.h"
#include "Z80/CpuZ80.h"
#include "Z80/Z80Alu.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80Tests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80InterruptTests
    //
    //  Reset, interrupts, HALT, and prefix sequences, which the per-instruction
    //  vectors don't have.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80InterruptTests)
    {
    public:

        TEST_METHOD (ResetStartsAtZero)
        {
            Z80Registers  registers = MakeRegisters();



            registers.i             = 0x12;
            registers.r             = 0x34;
            registers.interruptMode = 2;
            registers.isHalted      = true;

            m_cpu.SetRegisters (registers);
            Assert::AreEqual (S_OK, m_cpu.Reset());
            registers = m_cpu.GetRegisters();

            Assert::AreEqual (0,      (int) registers.pc);
            Assert::AreEqual (0xFFFF, (int) registers.sp);
            Assert::AreEqual (0xFFFF, (int) registers.af);
            Assert::AreEqual (0,      (int) registers.i);
            Assert::AreEqual (0,      (int) registers.r);
            Assert::AreEqual (0,      (int) registers.interruptMode);
            Assert::IsFalse  (registers.iff1);
            Assert::IsFalse  (registers.iff2);
            Assert::IsFalse  (registers.isHalted);
        }





        TEST_METHOD (ModeOneCallsAddress38)
        {
            m_cpu.SetRegisters (MakeRegisters());
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            Assert::AreEqual (13, Step());
            CheckCall (0x0038);
            Assert::IsFalse (m_cpu.GetRegisters().iff1);
            Assert::IsFalse (m_cpu.GetRegisters().iff2);
        }





        TEST_METHOD (ModeZeroExecutesTheByteOnTheBus)
        {
            Z80Registers  registers = MakeRegisters();



            registers.interruptMode = 0;
            m_bus.interruptByte     = 0xD7;    // RST 10H
            m_cpu.SetRegisters (registers);
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            Assert::AreEqual (13, Step());
            CheckCall (0x0010);
        }





        TEST_METHOD (ModeTwoReadsTheVectorTable)
        {
            Z80Registers  registers = MakeRegisters();



            registers.interruptMode = 2;
            registers.i             = 0x40;
            m_bus.interruptByte     = 0x20;
            m_bus.Load (0x4020, { 0x78, 0x56 });
            m_cpu.SetRegisters (registers);
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            Assert::AreEqual (19, Step());
            CheckCall (0x5678);
        }





        TEST_METHOD (DisabledInterruptWaits)
        {
            m_bus.Load (kStart, { 0xF3, 0x00, 0xFB, 0x00, 0x00 });    // DI, NOP, EI, NOP, NOP
            m_cpu.SetRegisters (MakeRegisters());

            Step();
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            Step();
            Assert::AreEqual (kStart + 2, (int) m_cpu.GetRegisters().pc);

            // The instruction after EI executes before the interrupt.
            Step();
            Assert::IsTrue (m_cpu.GetRegisters().isEiPending);
            Step();
            Assert::AreEqual (kStart + 4, (int) m_cpu.GetRegisters().pc);
            Step();
            Assert::AreEqual (0x0038, (int) m_cpu.GetRegisters().pc);
        }





        TEST_METHOD (NonMaskableIsAcceptedOncePerEdge)
        {
            Z80Registers  registers = MakeRegisters();



            m_cpu.SetRegisters (registers);
            m_cpu.SetInterruptLine (CpuInterruptKind::kNonMaskable, true);

            Assert::AreEqual (11, Step());
            CheckCall (0x0066);

            registers = m_cpu.GetRegisters();
            Assert::IsFalse (registers.iff1);
            Assert::IsTrue  (registers.iff2, L"IFF2 isn't changed, so RETN can restore IFF1");

            Assert::AreEqual (4, Step());
            Assert::AreEqual (0x0067, (int) m_cpu.GetRegisters().pc);
        }





        //  EI delays a maskable interrupt by one instruction. Zilog's manual
        //  has no such delay for NMI.
        TEST_METHOD (NonMaskableIsAcceptedAfterEi)
        {
            m_bus.Load (kStart, { 0xFB, 0x00 });    // EI, NOP
            m_cpu.SetRegisters (MakeRegisters());

            Assert::AreEqual (4, Step());
            m_cpu.SetInterruptLine (CpuInterruptKind::kNonMaskable, true);

            Assert::AreEqual (11, Step());
            Assert::AreEqual (0x0066, (int) m_cpu.GetRegisters().pc);
        }





        TEST_METHOD (HaltRepeatsUntilAnInterrupt)
        {
            m_bus.Load (kStart, { 0x76, 0x04 });    // HALT, INC B
            m_cpu.SetRegisters (MakeRegisters());

            for (int i = 0; i < 5; i++)
            {
                Assert::AreEqual (4, Step());
            }

            Assert::IsTrue   (m_cpu.GetRegisters().isHalted);
            Assert::AreEqual (kStart + 1, (int) m_cpu.GetRegisters().pc);
            Assert::AreEqual (5, (int) m_cpu.GetRegisters().r, L"a halted Z80 refreshes memory");

            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            Step();
            Assert::IsFalse  (m_cpu.GetRegisters().isHalted);
            Assert::AreEqual (0x0038, (int) m_cpu.GetRegisters().pc);
            Assert::AreEqual (0x01, (int) m_bus.memory[kStack - 2], L"the return address is after the HALT");
        }





        TEST_METHOD (InterruptComesBetweenPassesOfLdir)
        {
            Z80Registers  registers = MakeRegisters();



            m_bus.Load (kStart, { 0xED, 0xB0 });
            registers.hl = 0x3000;
            registers.de = 0x4000;
            registers.bc = 3;
            m_cpu.SetRegisters (registers);

            Assert::AreEqual (21, Step());
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            Step();

            registers = m_cpu.GetRegisters();
            Assert::AreEqual (0x0038, (int) registers.pc);
            Assert::AreEqual (2,      (int) registers.bc);
            Assert::AreEqual (0x00,   (int) m_bus.memory[kStack - 2], L"the return address is the LDIR");
        }





        TEST_METHOD (InterruptAfterLoadFromIClearsParity)
        {
            m_bus.Load (kStart, { 0xED, 0x57, 0x00 });    // LD A,I, NOP
            m_cpu.SetRegisters (MakeRegisters());

            Step();
            Assert::IsTrue (HasParityFlag());

            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            Step();
            Assert::IsFalse (HasParityFlag());
        }





        TEST_METHOD (UndefinedEdOpcodesDoNothing)
        {
            static constexpr Byte  kUndefined[] = { 0x00, 0x3F, 0x77, 0x7F, 0x80, 0x9F, 0xA4, 0xBF, 0xC0, 0xFF };

            for (Byte opcode : kUndefined)
            {
                Z80Registers  before = MakeRegisters();
                Z80Registers  after;



                m_bus.Load (kStart, { 0xED, opcode });
                m_cpu.SetRegisters (before);

                Assert::AreEqual (8, Step());
                after = m_cpu.GetRegisters();

                Assert::AreEqual (kStart + 2,       (int) after.pc);
                Assert::AreEqual ((int) before.af,  (int) after.af);
                Assert::AreEqual ((int) before.bc,  (int) after.bc);
                Assert::AreEqual ((int) before.hl,  (int) after.hl);
                Assert::AreEqual ((int) before.sp,  (int) after.sp);
            }
        }





        TEST_METHOD (LastPrefixSelectsTheIndexRegister)
        {
            m_bus.Load (kStart, { 0xDD, 0xFD, 0x21, 0x34, 0x12 });    // LD IY,1234H after an unused DD
            m_cpu.SetRegisters (MakeRegisters());
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, false);

            Assert::AreEqual (8, Step());

            // An interrupt can't come between a prefix and its instruction.
            m_cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            Assert::AreEqual (10, Step());
            Assert::AreEqual (0x1234, (int) m_cpu.GetRegisters().iy);
            Assert::AreEqual (0,      (int) m_cpu.GetRegisters().ix);
        }





        TEST_METHOD (EdAfterAPrefixIsAnOrdinaryEd)
        {
            m_bus.Load (kStart, { 0xDD, 0xED, 0x6A });    // ADC HL,HL, not ADC IX,IX
            m_cpu.SetRegisters (MakeRegisters());

            Assert::AreEqual (19, Step());
            Assert::AreEqual (0x2222, (int) m_cpu.GetRegisters().hl);
        }





        TEST_METHOD (MemoryFullOfPrefixesDoesNotHang)
        {
            std::fill (m_bus.memory.begin(), m_bus.memory.end(), (Byte) 0xDD);
            m_cpu.SetRegisters (MakeRegisters());

            for (int i = 0; i < 100; i++)
            {
                Assert::IsTrue (Step() > 0);
            }
        }





        TEST_METHOD (CycleCountIsTheSumOfTheSteps)
        {
            m_bus.Load (0, { 0x21, 0x00, 0x30, 0x34 });    // LD HL,3000H, INC (HL)
            Assert::AreEqual (S_OK, m_cpu.Reset());

            Step();
            Step();
            Assert::AreEqual ((uint64_t) 21, m_cpu.GetCycleCount());
        }

    private:

        static constexpr int  kStart = 0x2000;
        static constexpr int  kStack = 0x8000;

        // Interrupts enabled in mode 1, HL = 1111H, and no flags set.
        static Z80Registers MakeRegisters()
        {
            Z80Registers  registers;



            registers.af            = 0;
            registers.hl            = 0x1111;
            registers.pc            = kStart;
            registers.sp            = kStack;
            registers.interruptMode = 1;
            registers.iff1          = true;
            registers.iff2          = true;

            return registers;
        }

        int Step()
        {
            uint32_t  tStates = 0;



            Assert::AreEqual (S_OK, m_cpu.Step (tStates));

            return (int) tStates;
        }

        bool HasParityFlag() const
        {
            return (m_cpu.GetRegisters().af & Z80Alu::kParity) != 0;
        }

        // PC is at the handler, and the interrupted address is on the stack.
        void CheckCall (Word handler)
        {
            Z80Registers  registers = m_cpu.GetRegisters();



            Assert::AreEqual ((int) handler,    (int) registers.pc);
            Assert::AreEqual (kStack - 2,       (int) registers.sp);
            Assert::AreEqual (kStart & 0xFF,    (int) m_bus.memory[kStack - 2]);
            Assert::AreEqual (kStart >> 8,      (int) m_bus.memory[kStack - 1]);
        }

        TestZ80Bus    m_bus;
        CpuZ80        m_cpu { m_bus };
    };
}
