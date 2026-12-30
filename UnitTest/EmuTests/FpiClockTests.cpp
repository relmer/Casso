#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Apple2gs/FpiClock.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace FpiClockTestNs
{
    static constexpr uint32_t  kBusHz    = 1'020'484;
    static constexpr Word      kRamCode  = 0x2000;
    static constexpr Word      kRomCode  = 0xF800;
    static constexpr Byte      kFast     = FpiClock::kFastBit;
    static constexpr Byte      kDetected = FpiClock::kFastBit | FpiClock::kDetectorBits;





    ////////////////////////////////////////////////////////////////////////////
    //
    //  FpiClockTests
    //
    //  The IIgs's CPU clock: what an instruction costs in machine cycles, the
    //  speed register, and the disk motor detectors.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (FpiClockTests)
    {
    public:
        TEST_METHOD (CodeInRom_RunsAtTheFullSpeed)
        {
            Assert::AreEqual (10'000.0 * kBusHz / FpiClock::kFastHz, MeasureCycles (kRomCode, 0), 1.0);
        }


        TEST_METHOD (CodeInRam_LosesEightPercentToRefresh)
        {
            Assert::AreEqual (10'000.0 * kBusHz / (FpiClock::kFastHz * 0.92), MeasureCycles (kRamCode, 0), 1.0);
        }


        TEST_METHOD (EachSlowAccess_TakesAMachineCycle)
        {
            double  perFastCycle = (double) kBusHz / FpiClock::kFastHz;



            //  2,500 instructions of four cycles each.
            Assert::AreEqual (2'500.0 * (3.0 * perFastCycle + 1.0), MeasureCycles (kRomCode, 1), 1.0, L"one access an instruction");
            Assert::AreEqual (2'500.0 * (2.0 * perFastCycle + 2.0), MeasureCycles (kRomCode, 2), 1.0, L"two");
        }


        TEST_METHOD (TheFpisRegistersAndTheInterruptRom_AreNotSlow)
        {
            for (Word address : { 0xC035, 0xC036, 0xC037, 0xC071, 0xC07F })
            {
                Assert::AreEqual (MeasureCycles (kRomCode, 0), MeasureCycles (kRomCode, 1, address), 1.0, std::format (L"${:04X}", address).c_str());
            }

            for (Word address : { 0xC000, 0xC034, 0xC038, 0xC070, 0xC080, 0xC100, 0xCFFF })
            {
                Assert::AreEqual (MeasureCycles (kRomCode, 1), MeasureCycles (kRomCode, 1, address), 1.0, std::format (L"${:04X}", address).c_str());
            }
        }


        TEST_METHOD (TheSpeedRegister_ReadsBackAndSetsTheSpeed)
        {
            FpiClock  clock (nullptr, kBusHz, kFast, nullptr);
            Byte      value = 0;



            Assert::IsTrue (clock.IsFast());

            Assert::IsTrue   (clock.OnIoAccess (FpiClock::kSpeedRegister, true, 0x14, value), L"the clock takes the write");
            Assert::IsFalse  (clock.IsFast());
            Assert::IsTrue   (clock.GetSlowdownReason() == SlowdownReason::Off);
            Assert::AreEqual ((int) 7, (int) clock.Scale (7), L"at 1 MHz a cycle is a cycle");

            Assert::IsTrue   (clock.OnIoAccess (FpiClock::kSpeedRegister, false, 0, value), L"and the read");
            Assert::AreEqual<Byte> (0x14, value);

            Assert::IsFalse  (clock.OnIoAccess (0xC035, false, 0, value), L"no other address");
        }


        TEST_METHOD (EachDetector_SlowsTheMachineWhileItsMotorIsOn)
        {
            for (int slot = 4; slot <= 7; slot++)
            {
                FpiClock      clock (nullptr, kBusHz, (Byte) (kFast | (1 << (slot - 4))), nullptr);
                std::wstring  what = std::format (L"slot {}", slot);

                for (int other = 1; other <= 7; other++)
                {
                    if (other != slot)
                    {
                        Touch (clock, GetSwitch (other, 9));
                    }
                }

                Assert::IsTrue  (clock.IsFast(), what.c_str());
                Touch (clock, GetSwitch (slot, 9));
                Assert::IsFalse (clock.IsFast(), what.c_str());
                Assert::IsTrue  (clock.GetSlowdownReason() == SlowdownReason::Disk, what.c_str());

                Touch (clock, GetSwitch (slot, 12));
                Assert::IsFalse (clock.IsFast(), what.c_str());
                Touch (clock, GetSwitch (slot, 8));
                Assert::IsTrue  (clock.IsFast(), what.c_str());
            }
        }


        TEST_METHOD (WithTheDetectorsOff_AMotorDoesNotSlowTheMachine)
        {
            FpiClock  clock (nullptr, kBusHz, kFast, nullptr);



            Touch (clock, GetSwitch (6, 9));
            Assert::IsTrue (clock.IsFast());
        }


        TEST_METHOD (ClearingADetector_EndsItsSlowdown)
        {
            FpiClock  clock (nullptr, kBusHz, kDetected, nullptr);
            Byte      value = 0;



            Touch (clock, GetSwitch (5, 9));
            Touch (clock, GetSwitch (6, 9));

            clock.OnIoAccess (FpiClock::kSpeedRegister, true, (Byte) (kDetected & ~FpiClock::kSlot6Detector), value);
            Assert::IsFalse (clock.IsFast(), L"slot 5's motor is on");

            Touch (clock, GetSwitch (5, 8));
            Assert::IsTrue (clock.IsFast());
        }


        TEST_METHOD (AReset_RestoresTheResetValue)
        {
            FpiClock  clock (nullptr, kBusHz, kDetected, nullptr);
            Byte      value = 0;



            Touch (clock, GetSwitch (6, 9));
            clock.OnIoAccess (FpiClock::kSpeedRegister, true, 0, value);
            clock.Reset();

            Assert::AreEqual<Byte> (kDetected, clock.GetSpeedRegister());
            Assert::IsTrue (clock.IsFast());
        }


        TEST_METHOD (ASample_HasTheCyclesAtEachSpeed)
        {
            FpiClock                clock (nullptr, kBusHz, kDetected, nullptr);
            AcceleratorSpeedSample  sample;
            uint64_t                total = 0;



            for (int i = 0; i < 100; i++)
            {
                total += clock.Scale (4);
            }

            Touch (clock, GetSwitch (6, 9));
            total += clock.Scale (4);
            sample = clock.TakeSpeedSample();

            Assert::AreEqual (total, sample.cycles);
            Assert::AreEqual ((uint64_t) 4, sample.slowCycles);
            Assert::IsTrue   (sample.reason == SlowdownReason::Disk);
            Assert::AreEqual ((uint64_t) 0, clock.TakeSpeedSample().cycles);
        }


        TEST_METHOD (ASavedState_ContinuesTheSame)
        {
            FpiClock     clock (nullptr, kBusHz, kDetected, nullptr);
            FpiClock     copy  (nullptr, kBusHz, kDetected, nullptr);
            StateWriter  writer;
            HRESULT      hr = S_OK;



            clock.Scale (5);
            Touch (clock, GetSwitch (6, 9));

            hr = clock.SaveState (writer);
            Assert::IsTrue (SUCCEEDED (hr));

            {
                StateReader  reader (writer.GetBytes());

                hr = copy.LoadState (reader);
                Assert::IsTrue (SUCCEEDED (hr));
            }

            Assert::IsFalse (copy.IsFast());
            Touch (clock, GetSwitch (6, 8));
            Touch (copy,  GetSwitch (6, 8));

            for (int i = 0; i < 100; i++)
            {
                Assert::AreEqual ((int) clock.Scale (3), (int) copy.Scale (3));
            }
        }


        TEST_METHOD (TheBus_ReportsTheSlotRomToThisClockOnly)
        {
            struct SwitchObserver : public IIoAccessObserver
            {
                bool  OnIoAccess (Word, bool, Byte, Byte &) override { count++; return false; }

                int  count = 0;
            };

            MemoryBus       bus;
            FpiClock        clock (nullptr, kBusHz, kFast, nullptr);
            SwitchObserver  switches;



            bus.SetIoObserver (&switches);
            bus.ReadByte  (0xC100);
            bus.WriteByte (0xCFFF, 0);
            Assert::AreEqual (0, switches.count);
            bus.ReadByte (0xC0FF);
            Assert::AreEqual (1, switches.count);

            bus.SetIoObserver (&clock);
            bus.ReadByte  (0xC100);
            bus.WriteByte (0xCFFF, 0);
            bus.ReadByte  (0xD000);
            Assert::AreEqual (2, (int) clock.Scale (2), L"both are slow accesses");
            bus.SetIoObserver (nullptr);
        }


    private:
        static Word  GetSwitch (int slot, int offset) { return (Word) (0xC080 + slot * 16 + offset); }


        static void  Touch (FpiClock & clock, Word address)
        {
            Byte  value = 0;



            clock.OnIoAccess (address, false, 0, value);
            clock.Scale (0);
        }


        //  The machine cycles 10,000 CPU cycles take, as instructions of four
        //  cycles at `code`, each with `accesses` reads of `address`.
        static double  MeasureCycles (Word code, int accesses, Word address = 0xC000)
        {
            constexpr int   kInstructions = 2'500;
            constexpr Byte  kCycles       = 4;
            Word            start         = code;
            FpiClock        clock (&start, kBusHz, kFast, [] (Word at) { return at >= 0xD000; });
            Byte            value         = 0;
            uint64_t        total         = 0;



            for (int i = 0; i < kInstructions; i++)
            {
                for (int access = 0; access < accesses; access++)
                {
                    clock.OnIoAccess (address, false, 0, value);
                }

                total += clock.Scale (kCycles);
            }

            return (double) total;
        }
    };
}
