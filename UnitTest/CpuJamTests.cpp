#include "Pch.h"

#include "ICpu.h"
#include "TestCpu65C02.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuJamTests
//
//  An NMOS JAM opcode halts the CPU until a reset: PC stays at the JAM, and
//  interrupts are ignored. The 65C02 has no JAM opcodes.
//
////////////////////////////////////////////////////////////////////////////////

namespace CpuJamTests
{
    static constexpr Word   kStartPc    = 0x8000;
    static constexpr Word   kIrqHandler = 0x9000;
    static constexpr Byte   kJam        = 0x02;
    static constexpr Byte   kAne        = 0x8B;
    static constexpr Byte   kNop        = 0xEA;
    static constexpr int    kSteps      = 5;

    static constexpr Byte   s_kJamOpcodes[] =
    {
        0x02, 0x12, 0x22, 0x32, 0x42, 0x52, 0x62, 0x72, 0x92, 0xB2, 0xD2, 0xF2,
    };


    TEST_CLASS (CpuJamTests)
    {
    public:
        TEST_METHOD (Jam_HaltsCpuAtTheJam)
        {
            TestCpu  cpu;



            cpu.InitForTest (kStartPc);
            cpu.Poke (kStartPc, kJam);
            cpu.Poke (kStartPc + 1, kNop);

            for (int step = 0; step < kSteps; step++)
            {
                cpu.StepOne();
            }

            Assert::IsTrue (cpu.IsJammed());
            Assert::AreEqual (kStartPc, cpu.RegPC());
        }


        TEST_METHOD (EveryJamOpcode_Halts)
        {
            for (Byte opcode : s_kJamOpcodes)
            {
                TestCpu  cpu;



                cpu.InitForTest (kStartPc);
                cpu.Poke (kStartPc, opcode);
                cpu.StepOne();

                Assert::IsTrue (cpu.IsJammed(), std::format (L"${:02X} should jam", opcode).c_str());
            }
        }


        TEST_METHOD (OtherX2Opcodes_DoNotHalt)
        {
            for (int opcode = 0; opcode <= 0xFF; opcode++)
            {
                TestCpu  cpu;
                bool     isJam = std::find (std::begin (s_kJamOpcodes), std::end (s_kJamOpcodes), (Byte) opcode) != std::end (s_kJamOpcodes);



                if (isJam)
                {
                    continue;
                }

                cpu.InitForTest (kStartPc);
                cpu.Poke (kStartPc, (Byte) opcode);
                cpu.StepOne();

                Assert::IsFalse (cpu.IsJammed(), std::format (L"${:02X} should not jam", opcode).c_str());
            }
        }


        TEST_METHOD (JammedCpu_IgnoresIrq)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            uint32_t    cycles = 0;
            HRESULT     hr     = S_OK;



            cpu.InitForTest (kStartPc);
            cpu.PokeWord (0xFFFE, kIrqHandler);
            cpu.Poke (kStartPc, kJam);
            cpu.StepOne();

            cpu.Status().flags.interruptDisable = 0;
            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            hr = iface.Step (cycles);

            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (kStartPc, cpu.RegPC());
        }


        TEST_METHOD (Reset_ClearsJam)
        {
            TestCpu     cpu;
            ICpu      & iface = cpu;
            HRESULT     hr    = S_OK;



            cpu.InitForTest (kStartPc);
            cpu.Poke (kStartPc, kJam);
            cpu.StepOne();

            hr = iface.Reset();

            Assert::AreEqual (S_OK, hr);
            Assert::IsFalse (cpu.IsJammed());
        }


        TEST_METHOD (UnstableOpcode_RunsAsNop)
        {
            TestCpu  cpu;



            cpu.InitForTest (kStartPc);
            cpu.Poke (kStartPc, kAne);
            cpu.StepOne();

            Assert::IsFalse (cpu.IsJammed());
            Assert::AreEqual ((Word) (kStartPc + 1), cpu.RegPC());
        }


        TEST_METHOD (Cmos_X2Opcode_DoesNotHalt)
        {
            TestCpu65C02  cpu;



            cpu.InitForTest (kStartPc);
            cpu.Poke (kStartPc, kJam);
            cpu.StepOne();

            Assert::IsFalse (cpu.IsJammed());
            Assert::AreNotEqual (kStartPc, cpu.RegPC());
        }
    };
}
