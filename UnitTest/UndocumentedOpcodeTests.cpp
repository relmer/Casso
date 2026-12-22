#include "Pch.h"

#include "TestHelpers.h"
#include "OpcodeTable.h"




using namespace Microsoft::VisualStudio::CppUnitTestFramework;




namespace CpuOperationTests
{


    ////////////////////////////////////////////////////////////////////////////////
    //
    //  UndocumentedSemanticsTests
    //
    //  Representative per-operation checks that document intent and guard the
    //  result + flag behavior of each combined opcode.
    //
    //  The Tom Harte vectors (HarteTestRunner) now cover this tier too, and
    //  cover it far more thoroughly. These stay because they say what the
    //  behavior is meant to be and why, which a randomized corpus cannot; a
    //  failure here names the operation, where a Harte failure names a byte.
    //  What they cannot do is find a misunderstanding, since they were written
    //  from the same understanding as the implementation. That is the corpus's
    //  job.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (UndocumentedSemanticsTests)
    {
    public:


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Sax_StoresAAndX_NoFlags
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Sax_StoresAAndX_NoFlags)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0xF0;
            cpu.RegX() = 0x3C;
            cpu.WriteBytes (0x8000, { 0x87, 0x10 });    // SAX $10
            cpu.Step();

            Assert::AreEqual ((Byte) 0x30, cpu.Peek (0x10));    // 0xF0 & 0x3C
            Assert::IsFalse (cpu.Status().flags.zero);
            Assert::IsFalse (cpu.Status().flags.negative);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Lax_LoadsBothAAndX_SetsNZ
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Lax_LoadsBothAAndX_SetsNZ)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.WriteBytes (0x8000, { 0xA7, 0x10 });    // LAX $10
            cpu.WriteBytes (0x10,   { 0x80 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x80, cpu.RegA());
            Assert::AreEqual ((Byte) 0x80, cpu.RegX());
            Assert::IsTrue  (cpu.Status().flags.negative);
            Assert::IsFalse (cpu.Status().flags.zero);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Slo_ShiftsMemoryThenOrsIntoA
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Slo_ShiftsMemoryThenOrsIntoA)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0x01;
            cpu.WriteBytes (0x8000, { 0x07, 0x10 });    // SLO $10
            cpu.WriteBytes (0x10,   { 0x40 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x80, cpu.Peek (0x10));    // ASL $40
            Assert::AreEqual ((Byte) 0x81, cpu.RegA());        // 0x01 | 0x80
            Assert::IsFalse (cpu.Status().flags.carry);        // bit 7 of $40 was 0
            Assert::IsTrue  (cpu.Status().flags.negative);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Slo_ShiftCarryOutSurvivesOra
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Slo_ShiftCarryOutSurvivesOra)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0x01;
            cpu.WriteBytes (0x8000, { 0x07, 0x10 });
            cpu.WriteBytes (0x10,   { 0x80 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x00, cpu.Peek (0x10));    // ASL $80
            Assert::AreEqual ((Byte) 0x01, cpu.RegA());        // 0x01 | 0x00
            Assert::IsTrue (cpu.Status().flags.carry);         // bit 7 of $80 was 1
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Rla_RotatesMemoryThroughCarryThenAnds
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Rla_RotatesMemoryThroughCarryThenAnds)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0xFF;
            cpu.Status().flags.carry = 1;
            cpu.WriteBytes (0x8000, { 0x27, 0x10 });    // RLA $10
            cpu.WriteBytes (0x10,   { 0x80 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x01, cpu.Peek (0x10));    // ROL $80 with carry in
            Assert::AreEqual ((Byte) 0x01, cpu.RegA());        // 0xFF & 0x01
            Assert::IsTrue (cpu.Status().flags.carry);         // bit 7 of $80 was 1
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Sre_ShiftsMemoryRightThenXors
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Sre_ShiftsMemoryRightThenXors)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0xFF;
            cpu.WriteBytes (0x8000, { 0x47, 0x10 });    // SRE $10
            cpu.WriteBytes (0x10,   { 0x03 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x01, cpu.Peek (0x10));    // LSR $03
            Assert::AreEqual ((Byte) 0xFE, cpu.RegA());        // 0xFF ^ 0x01
            Assert::IsTrue (cpu.Status().flags.carry);         // bit 0 of $03 was 1
            Assert::IsTrue (cpu.Status().flags.negative);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Rra_RotatesMemoryRightThenAdds
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Rra_RotatesMemoryRightThenAdds)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0x10;
            cpu.Status().flags.carry = 0;
            cpu.WriteBytes (0x8000, { 0x67, 0x10 });    // RRA $10
            cpu.WriteBytes (0x10,   { 0x02 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x01, cpu.Peek (0x10));    // ROR $02
            Assert::AreEqual ((Byte) 0x11, cpu.RegA());        // 0x10 + 0x01 + carry 0
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Rra_HonorsDecimalModeInAdcStep
        //
        //  The ROR carry-out feeds the ADC, and the ADC respects the D flag --
        //  proving RRA composes the real decimal-mode adder rather than a bare
        //  binary add.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Rra_HonorsDecimalModeInAdcStep)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.Status().flags.decimal = 1;
            cpu.RegA() = 0x09;
            cpu.Status().flags.carry = 0;
            cpu.WriteBytes (0x8000, { 0x67, 0x10 });
            cpu.WriteBytes (0x10,   { 0x04 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x02, cpu.Peek (0x10));    // ROR $04
            Assert::AreEqual ((Byte) 0x11, cpu.RegA());        // BCD 0x09 + 0x02
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Isc_IncrementsMemoryThenSubtracts
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Isc_IncrementsMemoryThenSubtracts)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0x20;
            cpu.Status().flags.carry = 1;              // no borrow in
            cpu.WriteBytes (0x8000, { 0xE7, 0x10 });    // ISC $10
            cpu.WriteBytes (0x10,   { 0x0F });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x10, cpu.Peek (0x10));    // INC $0F
            Assert::AreEqual ((Byte) 0x10, cpu.RegA());        // 0x20 - 0x10
            Assert::IsTrue (cpu.Status().flags.carry);         // no borrow out
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Dcp_DecrementsMemoryThenCompares
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Dcp_DecrementsMemoryThenCompares)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0x10;
            cpu.WriteBytes (0x8000, { 0xC7, 0x10 });    // DCP $10
            cpu.WriteBytes (0x10,   { 0x10 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x0F, cpu.Peek (0x10));    // DEC $10
            Assert::IsTrue  (cpu.Status().flags.carry);        // A >= decremented value
            Assert::IsFalse (cpu.Status().flags.zero);
            Assert::IsFalse (cpu.Status().flags.negative);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  NopImplied_AdvancesOneByte_LeavesRegisters
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (NopImplied_AdvancesOneByte_LeavesRegisters)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.RegA() = 0x42;
            cpu.WriteBytes (0x8000, { 0x1A });          // NOP (implied)
            cpu.Step();

            Assert::AreEqual ((Word) 0x8001, cpu.RegPC());
            Assert::AreEqual ((Byte) 0x42,   cpu.RegA());
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  NopDouble_AdvancesTwoBytes
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (NopDouble_AdvancesTwoBytes)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.WriteBytes (0x8000, { 0x04, 0x10 });    // DOP $10
            cpu.Step();

            Assert::AreEqual ((Word) 0x8002, cpu.RegPC());
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  NopTriple_AdvancesThreeBytes
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (NopTriple_AdvancesThreeBytes)
        {
            TestCpu cpu;

            cpu.InitForTest();
            cpu.WriteBytes (0x8000, { 0x0C, 0x34, 0x12 });  // TOP $1234
            cpu.Step();

            Assert::AreEqual ((Word) 0x8003, cpu.RegPC());
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  OperandBytes_AreNotExecuted
        //
        //  Each operand byte is $C8, INY. After an opcode decoded one byte long, PC
        //  is on its operand, and the next step increments Y.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (OperandBytes_AreNotExecuted)
        {
            struct Case
            {
                Byte  opcode;
                Word  length;
            };

            static constexpr Case  s_kCases[] =
            {
                { 0x0B, 2 }, { 0x2B, 2 }, { 0x4B, 2 }, { 0x6B, 2 }, { 0xCB, 2 }, { 0xEB, 2 }, { 0xBB, 3 },
                { 0x8B, 2 }, { 0xAB, 2 }, { 0x93, 2 }, { 0x9F, 3 }, { 0x9E, 3 }, { 0x9C, 3 }, { 0x9B, 3 },
            };

            std::wstring  failures;



            for (const Case & test : s_kCases)
            {
                TestCpu  cpu;
                Word     pc = 0;



                cpu.InitForTest();
                cpu.WriteBytes (0x8000, { test.opcode, 0xC8, 0xC8, 0xC8 });
                cpu.StepAndCountCycles();
                pc = cpu.RegPC();

                if (pc != 0x8000 + test.length)
                {
                    cpu.StepAndCountCycles();
                    failures += std::format (L"${:02X}: PC=${:04X}, and Y={} after the next step\n", test.opcode, pc, cpu.RegY());
                }
            }

            Assert::IsTrue (failures.empty(), failures.c_str());
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Anc_CopiesNegativeIntoCarry
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Anc_CopiesNegativeIntoCarry)
        {
            for (Byte opcode : { (Byte) 0x0B, (Byte) 0x2B })
            {
                TestCpu  cpu;



                cpu.InitForTest();
                cpu.RegA() = 0xF0;
                cpu.WriteBytes (0x8000, { opcode, 0x8F, opcode, 0x7F });
                cpu.Step();

                Assert::AreEqual ((Byte) 0x80, cpu.RegA());        // 0xF0 & 0x8F
                Assert::IsTrue (cpu.Status().flags.negative);
                Assert::IsTrue (cpu.Status().flags.carry);

                cpu.Step();

                Assert::AreEqual ((Byte) 0x00, cpu.RegA());        // 0x80 & 0x7F
                Assert::IsTrue  (cpu.Status().flags.zero);
                Assert::IsFalse (cpu.Status().flags.carry);
            }
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Alr_AndsThenShiftsRight
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Alr_AndsThenShiftsRight)
        {
            TestCpu  cpu;



            cpu.InitForTest();
            cpu.RegA() = 0xFF;
            cpu.WriteBytes (0x8000, { 0x4B, 0x83 });    // ALR #$83
            cpu.Step();

            Assert::AreEqual ((Byte) 0x41, cpu.RegA());        // 0x83 >> 1
            Assert::IsTrue  (cpu.Status().flags.carry);        // bit 0 of 0x83
            Assert::IsFalse (cpu.Status().flags.negative);
            Assert::IsFalse (cpu.Status().flags.zero);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Arr_Binary_TakesCarryAndOverflowFromBits6And5
        //
        //  C is bit 6 of the result, and V is bit 6 XOR bit 5.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Arr_Binary_TakesCarryAndOverflowFromBits6And5)
        {
            CheckArr (false, true,  0xFF, 0xFF, true,  false);   // bits 6 and 5 set
            CheckArr (false, false, 0x80, 0x40, true,  true);    // bit 6 only
            CheckArr (false, false, 0x40, 0x20, false, true);    // bit 5 only
            CheckArr (false, true,  0x01, 0x80, false, false);   // neither; bit 0 is not the carry
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Arr_Decimal_AdjustsEachNibble
        //
        //  The low nibble gains 6 when the AND result's low nibble plus its bit 0
        //  exceeds 5, and the high nibble is unaffected. The high nibble gains 6 on
        //  the matching test, and that test's outcome is C.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Arr_Decimal_AdjustsEachNibble)
        {
            CheckArr (true, false, 0x44, 0x22, false, true);     // neither nibble
            CheckArr (true, false, 0x05, 0x08, false, false);    // low: 5 + 1 > 5
            CheckArr (true, false, 0x1F, 0x05, false, false);    // low: $F + 6 wraps within the nibble
            CheckArr (true, false, 0x50, 0x88, true,  true);     // high: $50 + $10 > $50
            CheckArr (true, true,  0xFF, 0x55, true,  false);    // both
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Sbx_SubtractsFromAAndX_IgnoringCarryAndDecimal
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Sbx_SubtractsFromAAndX_IgnoringCarryAndDecimal)
        {
            TestCpu  cpu;



            cpu.InitForTest();
            cpu.RegA()                  = 0xF0;
            cpu.RegX()                  = 0x3C;
            cpu.Status().flags.carry    = 0;
            cpu.Status().flags.decimal  = 1;
            cpu.Status().flags.overflow = 1;
            cpu.WriteBytes (0x8000, { 0xCB, 0x01, 0xCB, 0x40 });
            cpu.Step();

            Assert::AreEqual ((Byte) 0x2F, cpu.RegX());        // (0xF0 & 0x3C) - 1
            Assert::AreEqual ((Byte) 0xF0, cpu.RegA());
            Assert::IsTrue (cpu.Status().flags.carry);         // no borrow
            Assert::IsTrue (cpu.Status().flags.overflow);

            cpu.Step();

            Assert::AreEqual ((Byte) 0xE0, cpu.RegX());        // (0xF0 & 0x2F) - 0x40
            Assert::IsFalse (cpu.Status().flags.carry);
            Assert::IsTrue  (cpu.Status().flags.negative);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  SbcEb_MatchesSbcE9
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (SbcEb_MatchesSbcE9)
        {
            for (Byte decimal : { (Byte) 0, (Byte) 1 })
            {
                TestCpu  documented;
                TestCpu  undocumented;



                for (TestCpu * cpu : { &documented, &undocumented })
                {
                    cpu->InitForTest();
                    cpu->RegA()                 = 0x42;
                    cpu->Status().flags.decimal = decimal;
                    cpu->WriteBytes (0x8000, { cpu == &documented ? (Byte) 0xE9 : (Byte) 0xEB, 0x13 });
                    cpu->Step();
                }

                Assert::AreEqual ((Byte) (decimal ? 0x28 : 0x2E), undocumented.RegA());
                Assert::AreEqual (documented.RegA(),              undocumented.RegA());
                Assert::AreEqual (documented.Status().status,     undocumented.Status().status);
            }
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Las_AndsMemoryWithSp_IntoAXAndSp
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Las_AndsMemoryWithSp_IntoAXAndSp)
        {
            TestCpu  cpu;



            cpu.InitForTest();
            cpu.RegSP() = 0xF3;
            cpu.RegY()  = 0x02;
            cpu.WriteBytes (0x8000, { 0xBB, 0x00, 0x20 });    // LAS $2000,Y
            cpu.Poke (0x2002, 0x9E);
            cpu.Step();

            Assert::AreEqual ((Byte) 0x92, cpu.RegA());        // 0xF3 & 0x9E
            Assert::AreEqual ((Byte) 0x92, cpu.RegX());
            Assert::AreEqual ((Byte) 0x92, cpu.RegSP());
            Assert::AreEqual ((Byte) 0x9E, cpu.Peek (0x2002));
            Assert::IsTrue (cpu.Status().flags.negative);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Ane_And_Lxa_OrTheConstantIntoA
        //
        //  $EE is the constant. With an operand of 0, or $FF in A, the result is the
        //  same on every chip.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Ane_And_Lxa_OrTheConstantIntoA)
        {
            CheckUnstableLoad (0x8B, 0x01, 0xF7, 0xFF, 0xE7, 0xF7);    // ($01 | $EE) & $F7 & $FF
            CheckUnstableLoad (0x8B, 0xFF, 0x3C, 0x0F, 0x0C, 0x3C);
            CheckUnstableLoad (0x8B, 0x55, 0xFF, 0x00, 0x00, 0xFF);

            CheckUnstableLoad (0xAB, 0x01, 0x00, 0x7F, 0x6F, 0x6F);    // ($01 | $EE) & $7F
            CheckUnstableLoad (0xAB, 0xFF, 0x00, 0x91, 0x91, 0x91);
            CheckUnstableLoad (0xAB, 0x55, 0xFF, 0x00, 0x00, 0x00);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  UnstableStores_AndWithHighBytePlusOne
        //
        //  The base address is $20F0. An index of $02 stays on the page, so the byte
        //  is ANDed with $21 and written to $20F2. An index of $20 crosses to $2110,
        //  and the stored byte replaces the high byte of that address.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (UnstableStores_AndWithHighBytePlusOne)
        {
            struct Case
            {
                Byte     opcode;
                Byte     a;
                Byte     x;
                Byte     y;
                Word     expectedAddress;
                Byte     expectedByte;
                Byte     expectedSp;
                Byte     expectedCycles;
            };

            static constexpr Case  s_kCases[] =
            {
                { 0x9F, 0xF1, 0x7F, 0x02, 0x20F2, 0x21, 0xFF, 5 },
                { 0x9F, 0xF0, 0x7F, 0x20, 0x2010, 0x20, 0xFF, 5 },
                { 0x93, 0xF1, 0x7F, 0x02, 0x20F2, 0x21, 0xFF, 6 },
                { 0x93, 0xF0, 0x7F, 0x20, 0x2010, 0x20, 0xFF, 6 },
                { 0x9E, 0x00, 0x0F, 0x02, 0x20F2, 0x01, 0xFF, 5 },
                { 0x9E, 0x00, 0x0F, 0x20, 0x0110, 0x01, 0xFF, 5 },
                { 0x9C, 0x00, 0x02, 0x0F, 0x20F2, 0x01, 0xFF, 5 },
                { 0x9C, 0x00, 0x20, 0x0F, 0x0110, 0x01, 0xFF, 5 },
                { 0x9B, 0xF1, 0x7F, 0x02, 0x20F2, 0x21, 0x71, 5 },
                { 0x9B, 0xF0, 0x7F, 0x20, 0x2010, 0x20, 0x70, 5 },
            };



            for (const Case & test : s_kCases)
            {
                TestCpu       cpu;
                Byte          cycles = 0;
                Byte          status = 0;
                std::wstring  label  = std::format (L"${:02X} X=${:02X} Y=${:02X}", test.opcode, test.x, test.y);



                cpu.InitForTest();
                cpu.RegA() = test.a;
                cpu.RegX() = test.x;
                cpu.RegY() = test.y;
                cpu.PokeWord (0x0040, 0x20F0);
                cpu.WriteBytes (0x8000, { test.opcode, 0xF0, 0x20 });

                if (test.opcode == 0x93)
                {
                    cpu.Poke (0x8001, 0x40);
                }

                status = cpu.Status().status;
                cycles = cpu.StepAndCountCycles();

                Assert::AreEqual (test.expectedByte,   cpu.Peek (test.expectedAddress), label.c_str());
                Assert::AreEqual (test.expectedSp,     cpu.RegSP(),                     label.c_str());
                Assert::AreEqual (test.expectedCycles, cycles,                          label.c_str());
                Assert::AreEqual (status,              cpu.Status().status,             label.c_str());

                if (test.expectedAddress != 0x20F2)
                {
                    Assert::AreEqual ((Byte) 0, cpu.Peek (0x2110), label.c_str());
                }
            }
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  UnstableStores_DoNotReadTheirTarget
        //
        //  A read of an I/O location can change a device, so a store only writes.
        //  LAS reads the address, so its count is 1.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (UnstableStores_DoNotReadTheirTarget)
        {
            for (Byte opcode : { (Byte) 0x9F, (Byte) 0x9E, (Byte) 0x9C, (Byte) 0x9B, (Byte) 0x93, (Byte) 0xBB })
            {
                ReadCountingCpu  cpu;



                cpu.InitForTest();
                cpu.RegX() = 0x07;
                cpu.RegY() = 0x07;
                cpu.PokeWord (0x00B0, 0xC0B0);
                cpu.WriteBytes (0x8000, { opcode, 0xB0, 0xC0 });
                cpu.StepAndCountCycles();

                Assert::AreEqual (opcode == 0xBB ? 1 : 0, cpu.m_reads, std::format (L"${:02X}", opcode).c_str());
            }
        }


    private:
        //  A CPU with a count of the reads of one I/O address.
        class ReadCountingCpu : public TestCpu
        {
        public:
            static constexpr Word  kWatched = 0xC0B7;

            Byte  ReadByteSlow (Word address) override
            {
                if (address == kWatched)
                {
                    m_reads++;
                }

                return TestCpu::ReadByteSlow (address);
            }

            int  m_reads = 0;
        };


        static void CheckUnstableLoad (Byte opcode, Byte a, Byte x, Byte operand, Byte expectedA, Byte expectedX)
        {
            TestCpu       cpu;
            std::wstring  label = std::format (L"${:02X} A=${:02X} X=${:02X} #${:02X}", opcode, a, x, operand);



            cpu.InitForTest();
            cpu.RegA() = a;
            cpu.RegX() = x;
            cpu.WriteBytes (0x8000, { opcode, operand });
            cpu.Step();

            Assert::AreEqual (expectedA,               cpu.RegA(),                         label.c_str());
            Assert::AreEqual (expectedX,               cpu.RegX(),                         label.c_str());
            Assert::AreEqual (expectedA == 0,          (bool) cpu.Status().flags.zero,     label.c_str());
            Assert::AreEqual ((expectedA & 0x80) != 0, (bool) cpu.Status().flags.negative, label.c_str());
        }


        //  ARR #$FF, so `a` is the AND result.
        static void CheckArr (bool isDecimal, bool carryIn, Byte a, Byte expectedA, bool expectedCarry, bool expectedOverflow)
        {
            TestCpu       cpu;
            std::wstring  label = std::format (L"A=${:02X} C={} D={}", a, carryIn, isDecimal);



            cpu.InitForTest();
            cpu.RegA()                 = a;
            cpu.Status().flags.carry   = carryIn;
            cpu.Status().flags.decimal = isDecimal;
            cpu.WriteBytes (0x8000, { 0x6B, 0xFF });
            cpu.Step();

            Assert::AreEqual (expectedA,        cpu.RegA(),                           label.c_str());
            Assert::AreEqual (expectedCarry,    (bool) cpu.Status().flags.carry,      label.c_str());
            Assert::AreEqual (expectedOverflow, (bool) cpu.Status().flags.overflow,   label.c_str());
            Assert::AreEqual (carryIn,          (bool) cpu.Status().flags.negative,   label.c_str());
            Assert::IsFalse  (cpu.Status().flags.zero, label.c_str());
        }
    };


    ////////////////////////////////////////////////////////////////////////////////
    //
    //  UndocumentedRegistrationTests
    //
    //  Table-level properties: base cycle counts (which the Harte state vectors
    //  do NOT check), the legal/assembler-hidden flags, and the guarantee that
    //  the shared opcode table never lets the assembler emit an undocumented
    //  opcode.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (UndocumentedRegistrationTests)
    {
    public:


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  BaseCycles_MatchStandard6502Timing
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (BaseCycles_MatchStandard6502Timing)
        {
            TestCpu cpu;

            Assert::AreEqual ((Byte) 5, cpu.GetMicrocode (0x07).baseCycles);    // SLO zp
            Assert::AreEqual ((Byte) 6, cpu.GetMicrocode (0x17).baseCycles);    // SLO zp,X
            Assert::AreEqual ((Byte) 6, cpu.GetMicrocode (0x0F).baseCycles);    // SLO abs
            Assert::AreEqual ((Byte) 7, cpu.GetMicrocode (0x1F).baseCycles);    // SLO abs,X
            Assert::AreEqual ((Byte) 8, cpu.GetMicrocode (0x03).baseCycles);    // SLO (zp,X)
            Assert::AreEqual ((Byte) 8, cpu.GetMicrocode (0x13).baseCycles);    // SLO (zp),Y

            Assert::AreEqual ((Byte) 3, cpu.GetMicrocode (0x87).baseCycles);    // SAX zp
            Assert::AreEqual ((Byte) 4, cpu.GetMicrocode (0x8F).baseCycles);    // SAX abs
            Assert::AreEqual ((Byte) 6, cpu.GetMicrocode (0x83).baseCycles);    // SAX (zp,X)

            Assert::AreEqual ((Byte) 3, cpu.GetMicrocode (0xA7).baseCycles);    // LAX zp
            Assert::AreEqual ((Byte) 5, cpu.GetMicrocode (0xB3).baseCycles);    // LAX (zp),Y
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  NopFamily_BaseCyclesAndByteCounts
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (NopFamily_BaseCyclesAndByteCounts)
        {
            TestCpu cpu;

            Assert::AreEqual ((Byte) 2, cpu.GetMicrocode (0x1A).baseCycles);    // NOP implied
            Assert::AreEqual ((Byte) 3, cpu.GetMicrocode (0x04).baseCycles);    // DOP zp
            Assert::AreEqual ((Byte) 4, cpu.GetMicrocode (0x14).baseCycles);    // DOP zp,X
            Assert::AreEqual ((Byte) 2, cpu.GetMicrocode (0x80).baseCycles);    // DOP #imm
            Assert::AreEqual ((Byte) 4, cpu.GetMicrocode (0x0C).baseCycles);    // TOP abs
            Assert::AreEqual ((Byte) 4, cpu.GetMicrocode (0x1C).baseCycles);    // TOP abs,X
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ImmediateAndLas_BilledCycles
        //
        //  LAS is an indexed read, so it takes one more cycle when the index
        //  crosses a page.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ImmediateAndLas_BilledCycles)
        {
            TestCpu  cpu;



            for (Byte opcode : { (Byte) 0x0B, (Byte) 0x2B, (Byte) 0x4B, (Byte) 0x6B, (Byte) 0x8B, (Byte) 0xAB, (Byte) 0xCB, (Byte) 0xEB })
            {
                cpu.InitForTest();
                cpu.WriteBytes (0x8000, { opcode, 0x10 });

                Assert::IsTrue (cpu.GetMicrocode (opcode).isLegal, std::format (L"${:02X}", opcode).c_str());
                Assert::AreEqual ((Byte) 2, cpu.StepAndCountCycles(), std::format (L"${:02X}", opcode).c_str());
            }

            cpu.InitForTest();
            cpu.RegY() = 0x01;
            cpu.WriteBytes (0x8000, { 0xBB, 0x00, 0x20 });
            Assert::AreEqual ((Byte) 4, cpu.StepAndCountCycles(), L"LAS within a page");

            cpu.InitForTest();
            cpu.RegY() = 0x01;
            cpu.WriteBytes (0x8000, { 0xBB, 0xFF, 0x20 });
            Assert::AreEqual ((Byte) 5, cpu.StepAndCountCycles(), L"LAS across a page");
        }

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Undocumented_AreLegalButAssemblerHidden
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Undocumented_AreLegalButAssemblerHidden)
        {
            TestCpu cpu;

            const Microcode & slo = cpu.GetMicrocode (0x07);

            Assert::IsTrue (slo.isLegal);
            Assert::IsTrue (slo.assemblerHidden);
            Assert::AreEqual ((int) Microcode::ShiftLeftAndOr, (int) slo.operation);
        }


        ////////////////////////////////////////////////////////////////////////////////
        //
        //  Assembler_CannotEmitUndocumented_ButNopStaysCanonical
        //
        //  Every undocumented mnemonic is hidden from OpcodeTable::TryLookup, so the
        //  assembler cannot emit one, and the only NOP it resolves is the
        //  canonical $EA -- never one of the undocumented NOP fillers.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Assembler_CannotEmitUndocumented_ButNopStaysCanonical)
        {
            TestCpu     cpu;
            OpcodeEntry entry = {};
            OpcodeTable table (cpu.GetInstructionSet());

            Assert::IsFalse (table.TryLookup ("SLO", GlobalAddressingMode::ZeroPage, entry));
            Assert::IsFalse (table.TryLookup ("LAX", GlobalAddressingMode::ZeroPage, entry));
            Assert::IsFalse (table.TryLookup ("ANC", GlobalAddressingMode::Immediate, entry));

            Assert::IsTrue (table.TryLookup ("SBC", GlobalAddressingMode::Immediate, entry));
            Assert::AreEqual ((Byte) 0xE9, entry.opcode);

            Assert::IsTrue (table.TryLookup ("NOP", GlobalAddressingMode::SingleByteNoOperand, entry));
            Assert::AreEqual ((Byte) 0xEA, entry.opcode);
        }
    };
}
