#include "Pch.h"

#include "Devices/Via6522.h"
#include "Core/InterruptController.h"
#include "ICpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;




namespace Via6522TestNs
{
    ////////////////////////////////////////////////////////////////////////////
    //
    //  ViaTestCpu
    //
    //  Minimal ICpu double recording the maskable IRQ line state so a VIA
    //  wired through a real InterruptController can be observed end to end.
    //
    ////////////////////////////////////////////////////////////////////////////

    class ViaTestCpu : public ICpu
    {
    public:
        HRESULT     Reset         () override                     { return S_OK; }
        HRESULT     Step          (uint32_t & outCycles) override { outCycles = 0; return S_OK; }
        uint64_t    GetCycleCount() const override               { return 0; }

        void        SetInterruptLine (CpuInterruptKind kind, bool asserted) override
        {
            if (kind == CpuInterruptKind::kMaskable)
            {
                m_irqAsserted = asserted;
            }
        }

        bool        IrqAsserted() const { return m_irqAsserted; }

    private:
        bool    m_irqAsserted = false;
    };




    ////////////////////////////////////////////////////////////////////////////
    //
    //  Via6522Tests
    //
    //  The VIA: port direction, the two timers, and the interrupt flag and
    //  enable registers.
    //
    //  The DATA DIRECTION registers decide whether a port bit is driven or
    //  read, so they are asserted before anything else -- a port left as an
    //  output after reset would drive whatever the output register held.
    //
    //  Timer 1's free-run versus one-shot modes are covered separately, since
    //  the Mockingboard drives its interrupt cadence from T1 and the two modes
    //  differ in whether a later underflow sets the flag.
    //
    //  The IFR/IER pair gets its own attention because setting a flag does not
    //  raise the line unless the matching enable is set -- and clearing works
    //  by WRITING the bit, which is the opposite of what the name suggests and
    //  the classic way an interrupt ends up stuck asserted.
    //
    //  Written from the datasheet, so these encode documented behavior rather
    //  than another implementation's choices.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Via6522Tests)
    {
    public:
        TEST_METHOD (ResetClearsRegistersAndInterrupts)
        {
            Via6522    via;



            Assert::AreEqual<Byte> (0, via.GetIfr());
            Assert::AreEqual<Byte> (Via6522::kIrqAny, via.GetIer());
            Assert::IsFalse (via.IsIrqAsserted());
            Assert::AreEqual<uint16_t> (0, via.GetTimer1());
            Assert::AreEqual<uint16_t> (0, via.GetTimer2());
        }


        TEST_METHOD (PortAOutputReadsBackThroughDdr)
        {
            Via6522    via;



            // All outputs: the output register drives every pin.
            via.WriteRegister (Via6522::kRegDdra, 0xFF);
            via.WriteRegister (Via6522::kRegOra, 0x5A);
            Assert::AreEqual<Byte> (0x5A, via.GetPortA());
            Assert::AreEqual<Byte> (0x5A, via.ReadRegister (Via6522::kRegOra));

            // All inputs: the external latch drives every pin.
            via.WriteRegister (Via6522::kRegDdra, 0x00);
            via.SetPortAInput (0x3C);
            Assert::AreEqual<Byte> (0x3C, via.GetPortA());
        }


        TEST_METHOD (PortBMixedDirectionMergesOutputAndInput)
        {
            Via6522    via;



            // Low nibble output, high nibble input.
            via.WriteRegister (Via6522::kRegDdrb, 0x0F);
            via.WriteRegister (Via6522::kRegOrb, 0xAA);   // outputs -> low nibble 0xA
            via.SetPortBInput (0x55);                     // inputs  -> high nibble 0x5

            Assert::AreEqual<Byte> (0x5A, via.GetPortB());
        }


        TEST_METHOD (Timer1OneShotFiresExactlyOnce)
        {
            Via6522    via;



            EnableTimer1Irq (via);

            // Latch = 100 -> underflow 101 cycles after the T1C-H load.
            LoadTimer1 (via, 100);

            via.Tick (100);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                             L"Must not fire one cycle early");

            via.Tick (1);
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                            L"Timer 1 must fire on underflow");
            Assert::IsTrue (via.IsIrqAsserted());

            // Clear the flag and confirm one-shot never re-fires.
            via.ReadRegister (Via6522::kRegT1CL);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0);

            via.Tick (100000);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                             L"One-shot must not re-arm on its own");
        }


        TEST_METHOD (Timer1ContinuousReloadsAndRefires)
        {
            Via6522    via;



            EnableTimer1Irq (via);
            via.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            LoadTimer1 (via, 100);

            via.Tick (101);
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                            L"First continuous underflow");
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1(),
                                        L"The counter reads $FFFF for the cycle after zero");

            via.Tick (1);
            Assert::AreEqual<uint16_t> (100, via.GetTimer1(),
                                        L"Continuous mode then reloads from the latch");

            via.ReadRegister (Via6522::kRegT1CL);   // clears the flag
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0);

            via.Tick (100);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                             L"Must not re-fire one cycle early");

            via.Tick (1);
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                            L"Continuous mode re-fires every latch+2 cycles");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timer1ContinuousPeriodIsLatchPlusTwo
        //
        //  The free-run timing in the Rockwell R6522 data sheet (Figure 16)
        //  and the WDC W65C22 data sheet (Figure 2-4): the first interrupt
        //  comes N+1.5 cycles after the T1C-H write, and each one after it
        //  N+2 cycles after the one before. Stepped a cycle at a time, the
        //  first time-out lands on cycle N+1 and every gap after it is N+2.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Timer1ContinuousPeriodIsLatchPlusTwo)
        {
            constexpr uint16_t  kLatch    = 50;
            constexpr size_t    kTimeOuts = 5;
            constexpr int       kLimit    = 1000;
            Via6522             via;
            std::vector<int>    firedAt;
            int                 cycle     = 0;
            size_t              i         = 0;



            EnableTimer1Irq (via);
            via.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            LoadTimer1 (via, kLatch);

            for (cycle = 1; cycle <= kLimit && firedAt.size() < kTimeOuts; cycle++)
            {
                via.Tick (1);

                if ((via.GetIfr() & Via6522::kIrqTimer1) != 0)
                {
                    firedAt.push_back (cycle);
                    via.ReadRegister (Via6522::kRegT1CL);   // clears the flag
                }
            }

            Assert::AreEqual (kTimeOuts, firedAt.size(), L"Timer 1 must keep firing");
            Assert::AreEqual (kLatch + 1, firedAt[0], L"The first time-out comes N+1 cycles after the load");

            for (i = 1; i < firedAt.size(); i++)
            {
                Assert::AreEqual (kLatch + 2, firedAt[i] - firedAt[i - 1], L"Each later time-out comes N+2 cycles after the last");
            }
        }


        TEST_METHOD (Timer1ContinuousBatchedTickMatchesSingleCycles)
        {
            constexpr uint16_t  kLatch = 37;
            constexpr int       kSpan  = 4 * (kLatch + 2);
            Via6522             stepped;
            Via6522             batched;
            int                 total  = 0;



            stepped.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            LoadTimer1 (stepped, kLatch);

            for (total = 1; total <= kSpan; total++)
            {
                stepped.Tick (1);

                batched.Reset();
                batched.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
                LoadTimer1 (batched, kLatch);
                batched.Tick (static_cast<uint32_t> (total));

                Assert::AreEqual (stepped.GetTimer1(), batched.GetTimer1(),
                                  std::format (L"Counter after {} cycles in one tick", total).c_str());
            }
        }


        TEST_METHOD (Timer1ReloadCycleReadsFfffUntilACycleGoesBy)
        {
            Via6522    via;



            via.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            LoadTimer1 (via, 0x1234);
            via.Tick (0x1235);

            via.Tick (0);
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1(),
                                        L"A tick of no cycles leaves the $FFFF cycle");
            Assert::AreEqual<Byte> (0xFF, via.ReadRegister (Via6522::kRegT1CL));
            Assert::AreEqual<Byte> (0xFF, via.ReadRegister (Via6522::kRegT1CH));

            via.Tick (1);
            Assert::AreEqual<uint16_t> (0x1234, via.GetTimer1(),
                                        L"The next cycle loads the latch");
        }


        TEST_METHOD (Timer1ContinuousCountSequence)
        {
            static constexpr uint16_t  kExpected[] = { 2, 1, 0, 0xFFFF, 2, 1, 0, 0xFFFF, 2 };

            Via6522    via;
            bool       isFlagSet = false;



            via.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            LoadTimer1 (via, 2);

            for (uint16_t expected : kExpected)
            {
                isFlagSet = (via.GetIfr() & Via6522::kIrqTimer1) != 0;

                Assert::AreEqual<uint16_t> (expected, via.GetTimer1());
                Assert::AreEqual (expected == 0xFFFF, isFlagSet,
                                  L"The flag is set on the underflow cycle only");

                via.ReadRegister (Via6522::kRegT1CL);   // clears the flag
                via.Tick (1);
            }
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timer1BatchedTickMatchesSingleTicks
        //
        //  A batch must end with the same count and flag as the same number of
        //  single ticks, from every starting count, in both modes. The latch of
        //  $FFFF is included because its loaded counter reads the same as an
        //  underflowed one.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Timer1BatchedTickMatchesSingleTicks)
        {
            static constexpr uint16_t  kLatches[]    = { 0, 1, 5, 0xFFFF };
            static constexpr Byte      kModes[]      = { 0, Via6522::kAcrT1Continuous };
            static constexpr uint32_t  kMaxLead      = 9;
            static constexpr uint32_t  kMaxBatch     = 20;



            for (uint16_t latch : kLatches)
            {
                for (Byte mode : kModes)
                {
                    for (uint32_t lead = 0; lead <= kMaxLead; lead++)
                    {
                        for (uint32_t batch = 0; batch <= kMaxBatch; batch++)
                        {
                            CheckBatchMatchesSingles (latch, mode, lead, batch);
                        }
                    }
                }
            }
        }


        TEST_METHOD (Timer1ContinuousLargeBatchKeepsThePeriod)
        {
            static constexpr uint32_t  kPeriod  = 0x1234 + 2;
            static constexpr uint32_t  kPeriods = 100000;

            Via6522    via;



            via.WriteRegister (Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            LoadTimer1 (via, 0x1234);

            // One cycle before an underflow, after many periods.
            via.Tick (kPeriod * kPeriods - 2);
            Assert::AreEqual<uint16_t> (0, via.GetTimer1());

            via.ReadRegister (Via6522::kRegT1CL);   // clears the flag

            via.Tick (1);
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1());
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer1) != 0);

            // From the underflowed count, whole periods return to it.
            via.Tick (kPeriod * kPeriods);
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1());

            via.Tick (1);
            Assert::AreEqual<uint16_t> (0x1234, via.GetTimer1());
        }


        TEST_METHOD (Timer1OneShotReloadsWithoutSettingTheFlagAgain)
        {
            static constexpr uint16_t  kLatch = 0x0280;

            Via6522    via;



            LoadTimer1 (via, kLatch);

            via.Tick (kLatch + 1);
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1());
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer1) != 0);

            via.Tick (1);
            Assert::AreEqual<uint16_t> (kLatch, via.GetTimer1(),
                                        L"One-shot mode reloads from the latch");

            via.ReadRegister (Via6522::kRegT1CL);   // clears the flag

            via.Tick (kLatch + 1);
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1(), L"Second underflow");
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                             L"A second underflow must not set the flag");
        }


        TEST_METHOD (ResetPreservesTimersAndShiftRegister)
        {
            Via6522    via;



            SetEveryRegister (via);
            via.Reset();

            Assert::AreEqual<uint16_t> (0x1234, via.GetTimer1());
            Assert::AreEqual<uint16_t> (0x5678, via.GetTimer2());
            Assert::AreEqual<Byte> (0x34, via.ReadRegister (Via6522::kRegT1LL));
            Assert::AreEqual<Byte> (0x12, via.ReadRegister (Via6522::kRegT1LH));
            Assert::AreEqual<Byte> (0x9A, via.ReadRegister (Via6522::kRegSr));

            // Both ports are inputs after a reset, and their pins read as 1.
            Assert::AreEqual<Byte> (0, via.GetOra());
            Assert::AreEqual<Byte> (0, via.GetOrb());
            Assert::AreEqual<Byte> (Via6522::kUndrivenPort, via.ReadRegister (Via6522::kRegOra));
            Assert::AreEqual<Byte> (Via6522::kUndrivenPort, via.ReadRegister (Via6522::kRegOrb));
            Assert::AreEqual<Byte> (0, via.ReadRegister (Via6522::kRegDdra));
            Assert::AreEqual<Byte> (0, via.ReadRegister (Via6522::kRegDdrb));
            Assert::AreEqual<Byte> (0, via.ReadRegister (Via6522::kRegAcr));
            Assert::AreEqual<Byte> (0, via.ReadRegister (Via6522::kRegPcr));
            Assert::AreEqual<Byte> (0, via.GetIfr());
            Assert::AreEqual<Byte> (Via6522::kIrqAny, via.GetIer());

            // Timer 2's low latch is write-only, so load the counter from it.
            via.WriteRegister (Via6522::kRegT2CH, 0x00);
            Assert::AreEqual<uint16_t> (0x0078, via.GetTimer2());
        }


        TEST_METHOD (ResetDisarmsTimers)
        {
            Via6522    via;



            LoadTimer1 (via, 100);
            via.WriteRegister (Via6522::kRegT2CL, 100);
            via.WriteRegister (Via6522::kRegT2CH, 0);

            via.Reset();
            via.Tick (101);

            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer1(), L"Timer 1 counts through a reset");
            Assert::AreEqual<uint16_t> (0xFFFF, via.GetTimer2(), L"Timer 2 counts through a reset");
            Assert::AreEqual<Byte> (0, via.GetIfr(),
                                    L"A timer started before a reset must not set a flag after it");
        }


        TEST_METHOD (PowerCycleZeroesEverything)
        {
            Via6522    via;



            SetEveryRegister (via);
            via.PowerCycle();

            Assert::AreEqual<Byte> (0, via.GetOra());
            Assert::AreEqual<Byte> (0, via.GetOrb());

            for (Byte reg = 0; reg < Via6522::kRegisterCount; reg++)
            {
                Byte  value = 0;



                switch (reg)
                {
                    case Via6522::kRegIer:
                        value = Via6522::kIrqAny;
                        break;

                    case Via6522::kRegOra:
                    case Via6522::kRegOrb:
                    case Via6522::kRegOraNh:
                        value = Via6522::kUndrivenPort;
                        break;
                }

                Assert::AreEqual<Byte> (value, via.ReadRegister (reg));
            }

            // Timer 2's low latch is write-only, so load the counter from it.
            via.WriteRegister (Via6522::kRegT2CH, 0x00);
            Assert::AreEqual<uint16_t> (0, via.GetTimer2());
        }


        TEST_METHOD (Timer1CounterCountsDownOnPartialTick)
        {
            Via6522    via;



            LoadTimer1 (via, 0x1000);
            via.Tick (0x100);

            Assert::AreEqual<uint16_t> (0x0F00, via.GetTimer1());
            Assert::AreEqual<Byte> (0x00, via.ReadRegister (Via6522::kRegT1CL));
            Assert::AreEqual<Byte> (0x0F, via.ReadRegister (Via6522::kRegT1CH));
        }


        TEST_METHOD (Timer1FlagClearedByWritingLatchHigh)
        {
            Via6522    via;



            EnableTimer1Irq (via);
            LoadTimer1 (via, 10);
            via.Tick (11);
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer1) != 0);

            via.WriteRegister (Via6522::kRegT1LH, 0x00);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer1) != 0,
                             L"Writing T1L-H clears the Timer 1 flag");
        }


        TEST_METHOD (Timer2InPulseMode_CountsPulsesAndNotTheClock)
        {
            Via6522  via;



            via.WriteRegister (Via6522::kRegAcr,  Via6522::kAcrT2PulseCount);
            via.WriteRegister (Via6522::kRegIer,  Via6522::kIerSetClear | Via6522::kIrqTimer2);
            via.WriteRegister (Via6522::kRegT2CL, 3);
            via.WriteRegister (Via6522::kRegT2CH, 0);

            via.Tick (1000);
            Assert::AreEqual ((int) 3, (int) via.GetTimer2());
            Assert::AreEqual (Via6522::kNoInterrupt, via.GetCyclesToInterrupt());
            Assert::AreEqual (4u, via.GetPulsesToInterrupt());

            via.CountPulses (3);
            Assert::AreEqual ((int) 0, (int) via.GetTimer2());
            Assert::IsFalse (via.IsIrqAsserted());

            via.CountPulses (1);
            Assert::AreEqual ((int) 0xFFFF, (int) via.GetTimer2());
            Assert::IsTrue (via.IsIrqAsserted());

            via.WriteRegister (Via6522::kRegAcr, 0);
            via.CountPulses (5);
            Assert::AreEqual ((int) 0xFFFF, (int) via.GetTimer2(), L"the timed mode doesn't count pulses");
        }


        TEST_METHOD (Timer2OneShotFiresOnce)
        {
            Via6522    via;



            via.WriteRegister (Via6522::kRegIer,
                               static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer2));

            // Latch low then load counter high: count = 0x0032 = 50.
            via.WriteRegister (Via6522::kRegT2CL, 0x32);
            via.WriteRegister (Via6522::kRegT2CH, 0x00);

            via.Tick (50);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer2) != 0);

            via.Tick (1);
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqTimer2) != 0,
                            L"Timer 2 fires on underflow");
            Assert::IsTrue (via.IsIrqAsserted());

            via.ReadRegister (Via6522::kRegT2CL);   // clears the flag
            via.Tick (100000);
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqTimer2) != 0,
                             L"Timer 2 is one-shot only");
        }


        TEST_METHOD (IfrSummaryBitTracksEnabledFlags)
        {
            Via6522    via;



            LoadTimer1 (via, 5);
            via.Tick (6);

            // Flag pending but not enabled: no summary bit, no line.
            Assert::IsFalse ((via.GetIfr() & Via6522::kIrqAny) != 0);
            Assert::IsFalse (via.IsIrqAsserted());

            // Enabling the source now surfaces the summary bit and the line.
            via.WriteRegister (Via6522::kRegIer,
                               static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1));
            Assert::IsTrue ((via.GetIfr() & Via6522::kIrqAny) != 0);
            Assert::IsTrue (via.IsIrqAsserted());
        }


        TEST_METHOD (IerSetAndClearControl)
        {
            Via6522    via;



            via.WriteRegister (Via6522::kRegIer,
                               static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1 | Via6522::kIrqTimer2));
            Assert::AreEqual<Byte> (static_cast<Byte> (Via6522::kIrqAny | Via6522::kIrqTimer1 | Via6522::kIrqTimer2),
                                    via.GetIer());

            // Clearing (bit 7 = 0) disables only the flagged sources.
            via.WriteRegister (Via6522::kRegIer, Via6522::kIrqTimer2);
            Assert::AreEqual<Byte> (static_cast<Byte> (Via6522::kIrqAny | Via6522::kIrqTimer1),
                                    via.GetIer());
        }


        TEST_METHOD (InterruptControllerSeesTimerIrq)
        {
            ViaTestCpu             cpu;
            Via6522                via;
            HRESULT                hr = S_OK;
            InterruptController    ic (&cpu);



            hr = via.AttachInterruptController (&ic);
            Assert::AreEqual (S_OK, hr);

            EnableTimer1Irq (via);
            LoadTimer1 (via, 20);

            via.Tick (21);
            Assert::IsTrue (cpu.IrqAsserted(),
                            L"Timer 1 underflow must drive the shared IRQ line");

            via.ReadRegister (Via6522::kRegT1CL);
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"Clearing the flag must de-assert the line");
        }


        TEST_METHOD (Ca1FallingEdgeSetsFlag)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegPcr, 0);          // CA1 falling edge

            via.SetCa1 (true);
            Assert::AreEqual (0, (int) (via.GetIfr() & Via6522::kIrqCa1),
                              L"Idle-high line must not raise a flag");

            via.SetCa1 (false);
            Assert::AreEqual ((int) Via6522::kIrqCa1, (int) (via.GetIfr() & Via6522::kIrqCa1),
                              L"Falling edge must latch the CA1 flag");
        }


        TEST_METHOD (Ca1EdgeSelectFollowsPcr)
        {
            Via6522   viaFall;
            Via6522   viaRise;



            viaFall.WriteRegister (Via6522::kRegPcr, 0);
            viaRise.WriteRegister (Via6522::kRegPcr, Via6522::kPcrCa1Rising);

            // Same stimulus, opposite configured edge: exactly one must latch.
            viaFall.SetCa1 (false);
            viaRise.SetCa1 (false);

            Assert::AreEqual ((int) Via6522::kIrqCa1, (int) (viaFall.GetIfr() & Via6522::kIrqCa1),
                              L"Falling-edge VIA must latch on a high-to-low transition");
            Assert::AreEqual (0, (int) (viaRise.GetIfr() & Via6522::kIrqCa1),
                              L"Rising-edge VIA must ignore a high-to-low transition");

            viaRise.SetCa1 (true);
            Assert::AreEqual ((int) Via6522::kIrqCa1, (int) (viaRise.GetIfr() & Via6522::kIrqCa1),
                              L"Rising-edge VIA must latch on a low-to-high transition");
        }


        TEST_METHOD (AcrPb7OutputIsAcceptedAndLeavesTimer1Continuous)
        {
            Via6522   via;



            // The ordinary way to arm a Mockingboard timer: T1 continuous and
            // PB7 output in one store. PB7 drives nothing on this card, but the
            // write must be accepted -- this once asserted and stopped the
            // machine on a title doing something routine.
            via.WriteRegister (Via6522::kRegAcr,
                               static_cast<Byte> (Via6522::kAcrT1Continuous
                                                  | Via6522::kAcrT1Pb7Output));

            Assert::AreEqual ((int) (Via6522::kAcrT1Continuous | Via6522::kAcrT1Pb7Output),
                              (int) via.ReadRegister (Via6522::kRegAcr),
                              L"The ACR must read back as written");

            // Continuous mode still selected alongside the inert bit.
            via.WriteRegister (Via6522::kRegT1CL, 0x10);
            via.WriteRegister (Via6522::kRegT1CH, 0x00);

            via.Tick (0x2000);

            Assert::AreEqual ((int) Via6522::kIrqTimer1, (int) (via.GetIfr() & Via6522::kIrqTimer1),
                              L"and Timer 1 must still reload and flag repeatedly");
        }


        TEST_METHOD (Ca2OutputModeIsAcceptedAndLeavesTheCa1EdgeIntact)
        {
            Via6522   via;



            // What an SSI-263 driver writes to arm the handshake: CA2 parked
            // low in the same store that selects the CA1 falling edge. This
            // once asserted and stopped the machine.
            via.WriteRegister (Via6522::kRegPcr, 0x0C);

            Assert::AreEqual (0x0C, (int) via.ReadRegister (Via6522::kRegPcr),
                              L"The CA2 mode field must read back as written");
            Assert::IsFalse (via.GetCa2(), L"CA2 must be driven low");

            via.SetCa1 (false);

            Assert::AreEqual ((int) Via6522::kIrqCa1, (int) (via.GetIfr() & Via6522::kIrqCa1),
                              L"and the falling-edge select must still latch CA1");
        }


        TEST_METHOD (Cb1UsesItsOwnPcrBit)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegPcr, Via6522::kPcrCb1Rising);

            via.SetCb1 (false);
            Assert::AreEqual (0, (int) (via.GetIfr() & Via6522::kIrqCb1),
                              L"CB1 configured rising must ignore a falling edge");

            via.SetCb1 (true);
            Assert::AreEqual ((int) Via6522::kIrqCb1, (int) (via.GetIfr() & Via6522::kIrqCb1),
                              L"CB1 must latch on its configured edge");
        }


        TEST_METHOD (Ca1FlagClearsOnPortAAccessButNotNoHandshakeAlias)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegPcr, 0);

            via.SetCa1 (false);
            via.ReadRegister (Via6522::kRegOraNh);
            Assert::AreEqual ((int) Via6522::kIrqCa1, (int) (via.GetIfr() & Via6522::kIrqCa1),
                              L"$F is the no-handshake alias and must NOT clear CA1");

            via.ReadRegister (Via6522::kRegOra);
            Assert::AreEqual (0, (int) (via.GetIfr() & Via6522::kIrqCa1),
                              L"Reading ORA must clear the CA1 flag");
        }


        TEST_METHOD (Ca1InterruptVectorsAndAcknowledgeDoesNotRelatch)
        {
            ViaTestCpu            cpu;
            InterruptController   ic (&cpu);
            Via6522               via;



            via.AttachInterruptController (&ic);

            via.WriteRegister (Via6522::kRegPcr, 0);
            via.WriteRegister (Via6522::kRegIer,
                               static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqCa1));

            via.SetCa1 (false);
            Assert::IsTrue (cpu.IrqAsserted(),
                            L"An enabled CA1 edge must drive the shared IRQ line");

            via.ReadRegister (Via6522::kRegOra);
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"Acknowledging must de-assert the line");

            // The line is still low. A level that never transitions again must
            // not re-latch -- the flag is edge-triggered, not level-triggered.
            via.Tick (1000);
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"A held-low line must not spuriously re-latch");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  UndrivenControlLinesChangeNothing
        //
        //  The compatibility hinge for the Mockingboard A/C split (spec 024
        //  R13). A card with no handshaking peripheral never calls SetCa1 or
        //  SetCb1, so the lines sit at their idle-high reset value, no edge is
        //  ever seen, and the VIA cannot acquire an interrupt source it did not
        //  have before control lines were modeled.
        //
        //  Enabling EVERY interrupt source and running the timers is the point:
        //  if anything about the control-line machinery could raise a flag on
        //  its own, this is where it would show.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (UndrivenControlLinesChangeNothing)
        {
            ViaTestCpu            cpu;
            InterruptController   ic (&cpu);
            Via6522               via;
            Byte                  ifr = 0;



            via.AttachInterruptController (&ic);

            via.WriteRegister (Via6522::kRegIer, static_cast<Byte> (Via6522::kIerSetClear | 0x7F));

            via.Tick (100000);

            ifr = via.GetIfr();

            Assert::AreEqual (0, (int) (ifr & Via6522::kIrqCa1),
                              L"An undriven CA1 must never latch");
            Assert::AreEqual (0, (int) (ifr & Via6522::kIrqCb1),
                              L"An undriven CB1 must never latch");
            Assert::AreEqual (0, (int) (ifr & (Via6522::kIrqCa2 | Via6522::kIrqCb2)),
                              L"An undriven CA2 or CB2 must never latch");
            Assert::AreEqual (0, (int) (ifr & Via6522::kIrqShift),
                              L"A disabled shift register must never latch");
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"No timer armed and no line driven must leave the IRQ line idle");
        }


        TEST_METHOD (Ca2Input_SetsItsFlagOnTheSelectedEdge)
        {
            Via6522   viaFall;
            Via6522   viaRise;



            viaFall.WriteRegister (Via6522::kRegPcr, Pcr (Via6522::kC2InFalling, 0));
            viaRise.WriteRegister (Via6522::kRegPcr, Pcr (Via6522::kC2InRising, 0));

            viaFall.SetCa2 (false);
            viaRise.SetCa2 (false);

            Assert::AreEqual ((int) Via6522::kIrqCa2, (int) (viaFall.GetIfr() & Via6522::kIrqCa2));
            Assert::AreEqual (0,                      (int) (viaRise.GetIfr() & Via6522::kIrqCa2));

            viaRise.SetCa2 (true);
            Assert::AreEqual ((int) Via6522::kIrqCa2, (int) (viaRise.GetIfr() & Via6522::kIrqCa2));
        }


        TEST_METHOD (Ca2Flag_ClearsOnPortAAccessUnlessIndependent)
        {
            Via6522   via;
            Via6522   independent;



            via.WriteRegister         (Via6522::kRegPcr, Pcr (Via6522::kC2InFalling, 0));
            independent.WriteRegister (Via6522::kRegPcr, Pcr (Via6522::kC2InFallingIndependent, 0));

            via.SetCa2         (false);
            independent.SetCa2 (false);

            via.ReadRegister         (Via6522::kRegOra);
            independent.ReadRegister (Via6522::kRegOra);

            Assert::AreEqual (0,                      (int) (via.GetIfr()         & Via6522::kIrqCa2));
            Assert::AreEqual ((int) Via6522::kIrqCa2, (int) (independent.GetIfr() & Via6522::kIrqCa2));
        }


        TEST_METHOD (Ca2Output_DrivesTheModesLevel)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegPcr, Pcr (Via6522::kC2OutLow, 0));
            Assert::IsFalse (via.GetCa2());

            via.WriteRegister (Via6522::kRegPcr, Pcr (Via6522::kC2OutHigh, 0));
            Assert::IsTrue (via.GetCa2());

            via.WriteRegister (Via6522::kRegPcr, Pcr (Via6522::kC2OutHandshake, 0));
            Assert::IsTrue (via.GetCa2(), L"A handshake starts high");

            via.ReadRegister (Via6522::kRegOra);
            Assert::IsFalse (via.GetCa2(), L"An ORA access drives it low");

            via.SetCa1 (false);
            Assert::IsTrue (via.GetCa2(), L"The CA1 edge returns it high");
        }


        TEST_METHOD (Cb2Input_SetsItsFlag_AndClearsOnPortBAccessUnlessIndependent)
        {
            Via6522   via;
            Via6522   independent;



            via.WriteRegister         (Via6522::kRegPcr, Pcr (0, Via6522::kC2InFalling));
            independent.WriteRegister (Via6522::kRegPcr, Pcr (0, Via6522::kC2InFallingIndependent));

            via.SetCb2         (false);
            independent.SetCb2 (false);

            Assert::AreEqual ((int) Via6522::kIrqCb2, (int) (via.GetIfr() & Via6522::kIrqCb2));

            via.ReadRegister         (Via6522::kRegOrb);
            independent.ReadRegister (Via6522::kRegOrb);

            Assert::AreEqual (0,                      (int) (via.GetIfr()         & Via6522::kIrqCb2));
            Assert::AreEqual ((int) Via6522::kIrqCb2, (int) (independent.GetIfr() & Via6522::kIrqCb2));
        }


        TEST_METHOD (Cb2Handshake_GoesLowOnlyOnAPortBWrite)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegPcr, Pcr (0, Via6522::kC2OutHandshake));

            via.ReadRegister (Via6522::kRegOrb);
            Assert::IsTrue (via.GetCb2(), L"A read does not start the handshake");

            via.WriteRegister (Via6522::kRegOrb, 0);
            Assert::IsFalse (via.GetCb2());

            via.SetCb1 (false);
            Assert::IsTrue (via.GetCb2(), L"The CB1 edge returns it high");
        }


        TEST_METHOD (ShiftInUnderCb1_TakesCb2OnRisingEdges_AndFlagsAfterEightBits)
        {
            constexpr Byte  kPattern = 0xA5;
            Via6522         via;



            via.WriteRegister (Via6522::kRegAcr, Acr (Via6522::kSrInCb1));
            via.WriteRegister (Via6522::kRegSr,  0);

            for (int bit = 7; bit >= 0; bit--)
            {
                Assert::AreEqual (0, (int) (via.GetIfr() & Via6522::kIrqShift));

                via.SetCb2 (((kPattern >> bit) & 1) != 0);
                PulseCb1   (via);
            }

            Assert::AreEqual ((int) Via6522::kIrqShift, (int) (via.GetIfr() & Via6522::kIrqShift));
            Assert::AreEqual ((int) kPattern,           (int) via.PeekRegister (Via6522::kRegSr));
            Assert::AreEqual (0,                        (int) (via.GetIfr() & Via6522::kIrqCb2),
                              L"CB2 is the shift data line and doesn't set a flag");

            PulseCb1 (via);
            Assert::AreEqual ((int) kPattern, (int) via.PeekRegister (Via6522::kRegSr),
                              L"The register stops after eight bits");
        }


        TEST_METHOD (ShiftOutUnderCb1_FlagsEveryEightPulses)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegAcr, Acr (Via6522::kSrOutCb1));
            via.WriteRegister (Via6522::kRegSr,  0x81);

            via.SetCb1 (false);
            Assert::IsTrue (via.GetCb2(), L"Bit 7 is shifted out on the falling edge");
            via.SetCb1 (true);

            for (int i = 1; i < 8; i++)
            {
                PulseCb1 (via);
            }

            Assert::AreEqual ((int) Via6522::kIrqShift, (int) (via.GetIfr() & Via6522::kIrqShift));
            Assert::AreEqual (0x81,                     (int) via.PeekRegister (Via6522::kRegSr));

            via.WriteRegister (Via6522::kRegIfr, Via6522::kIrqShift);

            for (int i = 0; i < 7; i++)
            {
                PulseCb1 (via);
            }

            Assert::AreEqual (0, (int) (via.GetIfr() & Via6522::kIrqShift));

            PulseCb1 (via);
            Assert::AreEqual ((int) Via6522::kIrqShift, (int) (via.GetIfr() & Via6522::kIrqShift),
                              L"The count goes on with no register access");
        }


        TEST_METHOD (ShiftUnderPhi2_TakesTwoCyclesPerBit)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegAcr, Acr (Via6522::kSrInPhi2));
            via.SetCb2        (true);
            via.WriteRegister (Via6522::kRegSr,  0);

            via.Tick (15);
            Assert::AreEqual (0,    (int) (via.GetIfr() & Via6522::kIrqShift));
            Assert::AreEqual (0x7F, (int) via.PeekRegister (Via6522::kRegSr));

            via.Tick (1);
            Assert::AreEqual ((int) Via6522::kIrqShift, (int) (via.GetIfr() & Via6522::kIrqShift));
            Assert::AreEqual (0xFF,                     (int) via.PeekRegister (Via6522::kRegSr));
        }


        TEST_METHOD (ShiftUnderT2_TakesTwiceTheLowLatchPlusTwoPerBit)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegAcr,  Acr (Via6522::kSrOutT2));
            via.WriteRegister (Via6522::kRegT2CL, 3);
            via.WriteRegister (Via6522::kRegSr,   0x80);

            via.Tick (10);
            Assert::IsTrue (via.GetCb2(), L"The first bit out is bit 7");

            via.Tick (69);
            Assert::AreEqual (0, (int) (via.GetIfr() & Via6522::kIrqShift));

            via.Tick (1);
            Assert::AreEqual ((int) Via6522::kIrqShift, (int) (via.GetIfr() & Via6522::kIrqShift));
        }


        TEST_METHOD (FreeRunningShiftOut_RotatesAndNeverFlags)
        {
            Via6522   via;



            via.WriteRegister (Via6522::kRegAcr,  Acr (Via6522::kSrOutFreeT2));
            via.WriteRegister (Via6522::kRegT2CL, 0);
            via.WriteRegister (Via6522::kRegSr,   0x01);

            via.Tick (4 * (8 * 100 + 3));

            Assert::AreEqual (0,    (int) (via.GetIfr() & Via6522::kIrqShift));
            Assert::AreEqual (0x08, (int) via.PeekRegister (Via6522::kRegSr));
        }


    private:
        static Byte Pcr (Byte ca2Mode, Byte cb2Mode)
        {
            return static_cast<Byte> ((ca2Mode << Via6522::kPcrCa2Shift) | (cb2Mode << Via6522::kPcrCb2Shift));
        }

        static Byte Acr (Byte shiftMode)
        {
            return static_cast<Byte> (shiftMode << Via6522::kAcrSrShift);
        }

        static void PulseCb1 (Via6522 & via)
        {
            via.SetCb1 (false);
            via.SetCb1 (true);
        }

        static void CheckBatchMatchesSingles (uint16_t latch, Byte mode, uint32_t lead, uint32_t batch)
        {
            Via6522    batched;
            Via6522    single;



            batched.WriteRegister (Via6522::kRegAcr, mode);
            single.WriteRegister (Via6522::kRegAcr, mode);
            LoadTimer1 (batched, latch);
            LoadTimer1 (single, latch);

            for (uint32_t i = 0; i < lead; i++)
            {
                batched.Tick (1);
                single.Tick (1);
            }

            batched.ReadRegister (Via6522::kRegT1CL);   // clears the flag
            single.ReadRegister (Via6522::kRegT1CL);

            batched.Tick (batch);

            for (uint32_t i = 0; i < batch; i++)
            {
                single.Tick (1);
            }

            Assert::AreEqual<uint16_t> (single.GetTimer1(), batched.GetTimer1());
            Assert::AreEqual<Byte> (single.GetIfr(), batched.GetIfr());
        }

        // Distinct nonzero values in both timers, the shift register, the ports
        // and the control registers, with every interrupt source enabled and
        // CA1 pending.
        static void SetEveryRegister (Via6522 & via)
        {
            via.WriteRegister (Via6522::kRegOra,  0x11);
            via.WriteRegister (Via6522::kRegOrb,  0x22);
            via.WriteRegister (Via6522::kRegDdra, 0xFF);
            via.WriteRegister (Via6522::kRegDdrb, 0xFF);
            LoadTimer1 (via, 0x1234);
            via.WriteRegister (Via6522::kRegT2CL, 0x78);
            via.WriteRegister (Via6522::kRegT2CH, 0x56);
            via.WriteRegister (Via6522::kRegSr,   0x9A);
            via.WriteRegister (Via6522::kRegAcr,  Via6522::kAcrT1Continuous);
            via.WriteRegister (Via6522::kRegIer,  static_cast<Byte> (Via6522::kIerSetClear | 0x7F));
            via.SetCa1 (false);
            via.WriteRegister (Via6522::kRegPcr,  Via6522::kPcrCb1Rising);
        }

        static void EnableTimer1Irq (Via6522 & via)
        {
            via.WriteRegister (Via6522::kRegIer,
                               static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1));
        }

        static void LoadTimer1 (Via6522 & via, uint16_t latch)
        {
            via.WriteRegister (Via6522::kRegT1CL, static_cast<Byte> (latch & 0xFF));
            via.WriteRegister (Via6522::kRegT1CH, static_cast<Byte> ((latch >> 8) & 0xFF));
        }
    };
}
