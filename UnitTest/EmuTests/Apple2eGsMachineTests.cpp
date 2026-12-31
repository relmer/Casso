#include "Pch.h"

#include "AssetBootstrap.h"
#include "Config/StockMachines.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/IAciaEndpoint.h"
#include "Devices/Scc8530Channel.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "Machines/Apple2/Apple2eGs/GsIoPage.h"
#include "Machines/Apple2/Apple2gs/FpiClock.h"
#include "TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Apple2eGsTestNs
{
    static constexpr const char *  kMachine     = "Apple2eGs";
    static constexpr const char *  kEnhanced    = "Apple2eEnhanced";
    static constexpr uint64_t      kStartCap    = 5'000'000ULL;
    static constexpr uint64_t      kFrameCycles = 17'030;
    static constexpr Word          kProgram     = 0x0300;
    static constexpr Word          kResult      = 0x0380;
    static constexpr Byte          kFast        = FpiClock::kFastBit;
    static constexpr Byte          kDetected    = FpiClock::kFastBit | FpiClock::kSlot6Detector;





    ////////////////////////////////////////////////////////////////////////////
    //
    //  SentBytes
    //
    ////////////////////////////////////////////////////////////////////////////

    class SentBytes : public IAciaEndpoint
    {
    public:
        void  OnByteTransmitted (Byte value) override { bytes.push_back (value); }

        std::vector<Byte>  bytes;
    };





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Apple2eGsMachineTests
    //
    //  The hidden //e with a IIgs's serial chip and CPU clock: it boots, it
    //  passes for a IIgs at the ROM's ID call, its CPU runs at 2.8 MHz except
    //  for a disk, its ports send at their rate, and it isn't in the lists of
    //  machines.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Apple2eGsMachineTests)
    {
    public:
        TEST_METHOD (PowerOn_ReachesTheBasicPrompt)
        {
            TestMachine  machine (kMachine, TestMachine::Slots::Empty);



            PowerOnToBasic (machine);
        }


        //  SEC, JSR $FE1F, then the C flag to kResult: clear on a IIgs, and
        //  set on a //e, whose ROM has an RTS there.
        TEST_METHOD (TheIdCall_ClearsCarry)
        {
            Assert::AreEqual<Byte> (0, RunIdCall (kMachine));
            Assert::AreEqual<Byte> (1, RunIdCall (kEnhanced));
        }


        TEST_METHOD (ALoopInRam_Runs28TimesAsFastLessTheRefresh)
        {
            uint64_t  enhanced = TimeTheLoop (kEnhanced, 0);
            uint64_t  gs       = TimeTheLoop (kMachine, kDetected);
            double    ratio    = (double) enhanced / (double) gs;
            double    expected = FpiClock::kFastHz * 0.92 / 1'020'484;



            Assert::AreEqual (expected, ratio, 0.02);
        }


        TEST_METHOD (WithTheSpeedBitClear_ALoopRunsAtOneMegahertz)
        {
            Assert::AreEqual (TimeTheLoop (kEnhanced, 0), TimeTheLoop (kMachine, 0));
        }


        //  A slot 6 motor slows the machine only with the slot's detector on.
        //  The loop count at the fast speed can differ by one, as the RAM's
        //  refresh starts at a different point in each run.
        TEST_METHOD (ADiskMotor_SlowsTheMachineWithItsDetectorOn)
        {
            uint64_t  enhanced = TimeTheLoop (kEnhanced, 0);
            uint64_t  still    = TimeTheLoop (kMachine, kDetected);



            Assert::AreEqual (enhanced, TimeTheLoop (kMachine, kDetected, true), L"the detector on");
            Assert::AreEqual ((double) still, (double) TimeTheLoop (kMachine, kFast, true), 1.0, L"the detector off");
        }


        TEST_METHOD (AByteToTheModemPort_ArrivesAfterACharacterTime)
        {
            constexpr double  kCharacterCycles = 10.0 * 1'020'484 / 115'200;
            TestMachine       machine (kMachine, TestMachine::Slots::Empty);
            SentBytes         modem;
            SentBytes         printer;
            uint64_t          spent = 0;



            PowerOnToBasic (machine);
            machine.GetRefs().serialChips[0]->SetEndpoint (&printer);
            machine.GetRefs().serialChips[1]->SetEndpoint (&modem);

            OpenChannel (machine, 0xC038);
            machine.GetMemoryBus().WriteByte (0xC03A, 0x5A);

            while (modem.bytes.empty() && spent < kFrameCycles)
            {
                spent += machine.GetRunner().StepOne();
            }

            Assert::AreEqual (kCharacterCycles, (double) spent, 8.0);
            Assert::AreEqual<Byte> (0x5A, modem.bytes[0]);
            Assert::IsTrue (printer.bytes.empty(), L"$C038 and $C03A are the modem port alone");
        }


        //  $C031 to $C03F click the speaker on a //e. Here they are a IIgs's
        //  registers.
        TEST_METHOD (TheSpeaker_IsAtOneAddress)
        {
            TestMachine  machine (kMachine, TestMachine::Slots::Empty);
            float        before  = 0.0f;



            PowerOnToBasic (machine);
            before = machine.GetRefs().speaker->GetSpeakerState();

            for (Word address = 0xC031; address <= 0xC03F; address++)
            {
                machine.GetMemoryBus().ReadByte (address);
                Assert::AreEqual (before, machine.GetRefs().speaker->GetSpeakerState(), std::format (L"${:04X}", address).c_str());
            }

            machine.GetMemoryBus().ReadByte (0xC030);
            Assert::AreNotEqual (before, machine.GetRefs().speaker->GetSpeakerState());
        }


        TEST_METHOD (TheSpeedRegister_ReadsBackAndPeeksTheSame)
        {
            TestMachine  machine (kMachine, TestMachine::Slots::Empty);
            Byte         value = 0;



            machine.PowerCycle();
            Assert::AreEqual<Byte> (kDetected, machine.GetMemoryBus().ReadByte (FpiClock::kSpeedRegister));

            machine.GetMemoryBus().WriteByte (FpiClock::kSpeedRegister, 0x81);
            Assert::AreEqual<Byte> (0x81, machine.GetMemoryBus().ReadByte (FpiClock::kSpeedRegister));
            Assert::IsTrue (machine.GetRefs().gsIoPage->TryPeekIo (FpiClock::kSpeedRegister, value));
            Assert::AreEqual<Byte> (0x81, value);

            machine.SoftReset();
            Assert::AreEqual<Byte> (kDetected, machine.GetMemoryBus().ReadByte (FpiClock::kSpeedRegister));
        }


        //  As Your Card does in a IIgs's Control Panel.
        TEST_METHOD (ACardInSlot1_TakesThePortsPlace)
        {
            constexpr Word  kIdByte = 0xC10C;
            constexpr Byte  kPortId = 0x31;
            TestMachine     machine (kMachine, TestMachine::Slots::Empty);
            TestMachine     carded (kMachine, TestMachine::Slots::Empty, [] (MachineConfig & config, MachineBuildServices &)
            {
                SlotConfig  slot;

                slot.slot   = 1;
                slot.device = "mockingboard-c";
                config.slots.push_back (slot);
            });



            Assert::AreEqual    (kPortId, machine.GetMemoryBus().ReadByte (kIdByte));
            Assert::AreNotEqual (kPortId, carded.GetMemoryBus().ReadByte (kIdByte));
            Assert::AreEqual    (kPortId, carded.GetMemoryBus().ReadByte ((Word) (kIdByte + 0x100)), L"slot 2 has its port");
        }


        TEST_METHOD (ASavedState_ContinuesTheSame)
        {
            TestMachine        machine (kMachine, TestMachine::Slots::Empty);
            std::vector<Byte>  start;
            std::vector<Byte>  first;
            HRESULT            hr = S_OK;



            PowerOnToBasic (machine);
            OpenChannel (machine, 0xC038);
            machine.GetMemoryBus().WriteByte (0xC03A, 0x5A);

            start = Save (machine);
            machine.GetRunner().RunCycles (kFrameCycles * 3);
            first = Save (machine);

            {
                StateReader  reader (start);

                hr = machine.GetStateStream().LoadState (reader);
                Assert::IsTrue (SUCCEEDED (hr), L"load");
            }

            machine.GetRunner().RunCycles (kFrameCycles * 3);
            Assert::IsTrue (first == Save (machine));
        }


        TEST_METHOD (TheListsOfMachines_LeaveItOutByDefault)
        {
            Assert::IsFalse (HasMachine (StockMachines::GetAll()));
            Assert::IsTrue  (HasMachine (StockMachines::GetAll (true)));

            Assert::IsFalse (AssetBootstrap::IsMachineListed (L"Apple2eGs", false));
            Assert::IsTrue  (AssetBootstrap::IsMachineListed (L"Apple2eGs", true));
            Assert::IsTrue  (AssetBootstrap::IsMachineListed (L"Apple2eEnhanced", false));

            Assert::IsTrue    (StockMachines::FormatUnknown ("Foo").find (L"Apple2eGs") == std::wstring::npos);
            Assert::IsNotNull (StockMachines::Find ("apple2egs"), L"but it is found by id");
        }


    private:
        static void  PowerOnToBasic (TestMachine & machine)
        {
            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            GuestRun::RunUntilText (machine, "]", kStartCap, L"the BASIC prompt");
        }


        static void  Load (TestMachine & machine, std::initializer_list<Byte> program)
        {
            Word  address = kProgram;



            for (Byte value : program)
            {
                machine.GetMemoryBus().WriteByte (address++, value);
            }

            machine.GetCpu()->SetPC (kProgram);
        }


        //  Runs to `done`, and returns the machine cycles spent.
        static uint64_t  RunTo (TestMachine & machine, Word done)
        {
            constexpr uint64_t  kCap  = 1'000'000;
            uint64_t            spent = 0;



            while (machine.GetCpu()->GetPC() != done && spent < kCap)
            {
                spent += machine.GetRunner().StepOne();
            }

            Assert::IsTrue (spent < kCap, L"the program finishes");
            return spent;
        }


        static Byte  RunIdCall (const char * machineId)
        {
            constexpr Word  kDone = kProgram + 10;
            TestMachine     machine (machineId, TestMachine::Slots::Empty);



            PowerOnToBasic (machine);

            //  SEC; JSR $FE1F; LDA #0; ROL; STA kResult; NOP
            Load  (machine, { 0x38, 0x20, 0x1F, 0xFE, 0xA9, 0x00, 0x2A, 0x8D, 0x80, 0x03, 0xEA });
            RunTo (machine, kDone);

            return machine.GetMemoryBus().ReadByte (kResult);
        }


        //  The machine cycles 16 times 256 DEX loops take, with interrupts
        //  off, `speed` in the speed register, and a read that turns slot 6's
        //  motor on when `isMotorOn` is true.
        static uint64_t  TimeTheLoop (const char * machineId, Byte speed, bool isMotorOn = false)
        {
            constexpr Word  kDone = kProgram + 11;
            TestMachine     machine (machineId, TestMachine::Slots::Empty);



            PowerOnToBasic (machine);

            //  SEI; LDY #16; LDX #0; DEX; BNE; DEY; BNE; NOP
            Load (machine, { 0x78, 0xA0, 0x10, 0xA2, 0x00, 0xCA, 0xD0, 0xFD, 0x88, 0xD0, 0xF8, 0xEA });

            machine.GetMemoryBus().WriteByte (FpiClock::kSpeedRegister, speed);

            if (isMotorOn)
            {
                machine.GetMemoryBus().ReadByte (0xC0E9);
            }

            return RunTo (machine, kDone);
        }


        //  115,200 baud, 8N1, from the crystal divided by 32.
        static void  OpenChannel (TestMachine & machine, Word command)
        {
            for (Byte value : { 4, 0x84, 14, 0x00, 11, 0x80, 1, 0x00, 3, 0xC1, 5, 0xEA })
            {
                machine.GetMemoryBus().WriteByte (command, value);
            }
        }


        static std::vector<Byte>  Save (const MachineHost & machine)
        {
            StateWriter  writer;
            HRESULT      hr = machine.GetStateStream().SaveState (writer);



            Assert::IsTrue (SUCCEEDED (hr), L"save");
            return writer.GetBytes();
        }


        static bool  HasMachine (std::span<const StockMachine> machines)
        {
            return std::any_of (machines.begin(), machines.end(), [] (const StockMachine & machine) { return std::string (machine.id) == kMachine; });
        }
    };
}
