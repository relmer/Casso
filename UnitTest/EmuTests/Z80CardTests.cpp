#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Core/ICoprocessor.h"
#include "Debugger/DebugHook.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "TestMachine.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CardTests
//
//  A SoftCard in a whole machine, with short programs for each processor. The
//  6502's program is at $0300 and the Z80's is at Z80 address 0, $1000.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Z80CardTests)
{
public:

    TEST_METHOD (WritesToTheCardSwitchProcessors)
    {
        for (const char * machineId : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine  machine (machineId, WithSoftCard (4));



            Load (machine, kMain, { 0x8D, 0x00, 0xC4,         // STA $C400
                                    0xE6, 0x02,               // INC $02
                                    0x8D, 0xFF, 0xC4 });      // STA $C4FF
            Load (machine, kZ80,  { 0x3E, 0x5A,               // LD A,5AH
                                    0x32, 0x00, 0x20,         // LD (2000H),A
                                    0x32, 0x00, 0xE4,         // LD (E400H),A
                                    0x3C,                     // INC A
                                    0x32, 0x01, 0x20 });      // LD (2001H),A

            Step (machine, 1);
            Assert::IsTrue (GetCard (machine).IsActive());

            // The Z80 starts at address 0, and the 6502 doesn't move.
            Step (machine, 3);
            Assert::IsFalse  (GetCard (machine).IsActive());
            Assert::AreEqual (0x5A,      Peek (machine, 0x3000));
            Assert::AreEqual (kMain + 3, (int) machine.GetCpu()->GetPC());

            // The Z80 continues after the write that stopped it.
            Step (machine, 2);
            Assert::IsTrue   (GetCard (machine).IsActive());
            Step (machine, 2);
            Assert::AreEqual (0x5B,      Peek (machine, 0x3001));
        }
    }





    TEST_METHOD (ReadingTheCardDoesNotSwitch)
    {
        TestMachine  machine ("Apple2e", WithSoftCard (4));



        Load (machine, kMain, { 0xAD, 0x00, 0xC4 });    // LDA $C400
        Step (machine, 1);
        Assert::IsFalse (GetCard (machine).IsActive());
    }





    TEST_METHOD (EverySlotHasItsControlPage)
    {
        for (const char * machineId : { "Apple2Plus", "Apple2e" })
        {
            for (int slot = 1; slot <= 7; slot++)
            {
                TestMachine  machine (machineId, WithSoftCard (slot));



                machine.GetMemoryBus().WriteByte (0xC00B, 0);    // SLOTC3ROM on a //e

                for (int other = 1; other <= 7; other++)
                {
                    if (other != slot)
                    {
                        machine.GetMemoryBus().WriteByte (GetPage (other), 0);
                    }
                }

                Assert::IsFalse (GetCard (machine).IsActive());

                machine.GetMemoryBus().WriteByte (GetPage (slot), 0);
                Assert::IsTrue (GetCard (machine).IsActive());
            }
        }
    }





    //  On a //e INTCXROM selects the internal ROM at $C100-$CFFF, and a slot
    //  can't access it.
    TEST_METHOD (InternalRomHidesTheCard)
    {
        for (int slot = 1; slot <= 7; slot++)
        {
            TestMachine  machine ("Apple2e", WithSoftCard (slot));



            machine.GetMemoryBus().WriteByte (0xC00B, 0);
            machine.GetMemoryBus().WriteByte (0xC007, 0);    // INTCXROM on
            machine.GetMemoryBus().WriteByte (GetPage (slot), 0);
            Assert::IsFalse (GetCard (machine).IsActive());
        }
    }





    TEST_METHOD (ResetStopsTheZ80AtAddressZero)
    {
        TestMachine  machine ("Apple2e", WithSoftCard (4));



        Load (machine, kMain, { 0x8D, 0x00, 0xC4 });
        Load (machine, kZ80,  { 0x00, 0x00, 0x00, 0x00, 0x00 });
        Step (machine, 4);
        Assert::AreEqual (3, (int) GetCard (machine).GetZ80().GetRegisters().pc);

        machine.SoftReset();
        Assert::IsFalse  (GetCard (machine).IsActive());
        Assert::AreEqual (0, (int) GetCard (machine).GetZ80().GetRegisters().pc);

        machine.GetMemoryBus().WriteByte (0xC400, 0);
        Assert::IsTrue   (GetCard (machine).IsActive());

        machine.PowerCycle();
        Assert::IsFalse  (GetCard (machine).IsActive());
    }





    //  A debugger's step while the Z80 runs. The 6502 is stopped, so its
    //  registers are the ones from its last instruction.
    TEST_METHOD (AStepIsOneZ80Instruction)
    {
        TestMachine  machine  ("Apple2e", WithSoftCard (4));
        const int    kAfter[] = { 2, 5, 6, 0x10, 0x11 };
        Byte         a        = 0;
        Byte         x        = 0;
        Byte         sp       = 0;



        Load (machine, kMain,                { 0xA9, 0x12,            // LDA #$12
                                               0xA2, 0x34,            // LDX #$34
                                               0x8D, 0x00, 0xC4 });   // STA $C400
        Load (machine, kZ80,                 { 0x3E, 0x99,            // LD A,99H
                                               0x32, 0x00, 0x20,      // LD (2000H),A
                                               0x3C,                  // INC A
                                               0x18, 0x08 });         // JR 0010H
        Load (machine, (Word) (kZ80 + 0x10), { 0x00 });               // NOP

        Step (machine, 3);
        a  = machine.GetCpu()->GetA();
        x  = machine.GetCpu()->GetX();
        sp = machine.GetCpu()->GetSP();

        for (int pc : kAfter)
        {
            Step (machine, 1);
            Assert::AreEqual (pc,        (int) GetCard (machine).GetZ80().GetRegisters().pc);
            Assert::AreEqual (kMain + 7, (int) machine.GetCpu()->GetPC());
        }

        Assert::AreEqual (0x12,     (int) a);
        Assert::AreEqual (0x34,     (int) x);
        Assert::AreEqual ((int) a,  (int) machine.GetCpu()->GetA());
        Assert::AreEqual ((int) x,  (int) machine.GetCpu()->GetX());
        Assert::AreEqual ((int) sp, (int) machine.GetCpu()->GetSP());
    }





    //  LD A,n is 7 T-states, so an odd one is left over after every second
    //  instruction.
    TEST_METHOD (TwoTStatesAreOneCycle)
    {
        TestMachine  machine ("Apple2e", WithSoftCard (4));
        uint64_t     before = 0;



        Load (machine, kMain, { 0x8D, 0x00, 0xC4 });

        for (int address = 0; address < 200; address += 2)
        {
            Load (machine, (Word) (kZ80 + address), { 0x3E, 0x00 });
        }

        Step (machine, 1);
        before = machine.GetCpu()->GetTotalCycles();
        Step (machine, 100);
        Assert::AreEqual ((uint64_t) 350, machine.GetCpu()->GetTotalCycles() - before);
    }





    //  A NOP is 2 cycles, and a budget ends within one instruction.
    TEST_METHOD (RunCyclesAdvancesTheClockByItsBudget)
    {
        TestMachine  machine ("Apple2e", WithSoftCard (4));



        Load (machine, kMain, { 0x8D, 0x00, 0xC4 });
        Load (machine, kZ80,  { 0x18, 0xFE });    // JR to itself, 6 cycles
        Step (machine, 1);

        for (uint64_t budget : { 1ULL, 1'000ULL, 17'030ULL, 170'300ULL })
        {
            uint64_t  before = machine.GetCpu()->GetTotalCycles();
            uint64_t  spent  = machine.GetRunner().RunCycles (budget);



            Assert::AreEqual (spent, machine.GetCpu()->GetTotalCycles() - before);
            Assert::IsTrue   (spent >= budget && spent < budget + 6);
        }

        Assert::IsTrue (GetCard (machine).IsActive());
    }





    TEST_METHOD (InterruptWaitsForThe6502)
    {
        TestMachine  machine ("Apple2Plus", WithSoftCard (4));
        IrqSourceId  source = 0;
        Word         vector = 0;



        Load (machine, kMain, { 0x58, 0x8D, 0x00, 0xC4, 0xEA });    // CLI, STA $C400, NOP
        Load (machine, kZ80,  { 0xFB, 0x00, 0x00,                   // EI, NOP, NOP
                                0x32, 0x00, 0xE4 });                // LD (E400H),A
        Step (machine, 2);

        AssertSucceeded (machine.GetInterruptController().RegisterSource (source));
        machine.GetInterruptController().Assert (source);
        Step (machine, 3);
        Assert::AreEqual (3, (int) GetCard (machine).GetZ80().GetRegisters().pc, L"the Z80 doesn't take it");

        Step (machine, 1);
        Assert::IsFalse (GetCard (machine).IsActive());

        vector = (Word) (machine.GetMemoryBus().ReadByte (0xFFFE) | (machine.GetMemoryBus().ReadByte (0xFFFF) << 8));
        Step (machine, 1);
        Assert::AreEqual ((int) vector, (int) machine.GetCpu()->GetPC());
    }





    TEST_METHOD (Z80ReachesTheKeyboardAndPorts)
    {
        TestMachine  machine ("Apple2e", WithSoftCard (4));



        Load (machine, kMain, { 0x8D, 0x00, 0xC4 });
        Load (machine, kZ80,  { 0x3A, 0x00, 0xE0,        // LD A,(E000H)
                                0x32, 0x00, 0x20,        // LD (2000H),A
                                0x32, 0x10, 0xE0,        // LD (E010H),A
                                0x3A, 0x00, 0xE0,        // LD A,(E000H)
                                0x32, 0x01, 0x20,        // LD (2001H),A
                                0xDB, 0x10,              // IN A,(10H)
                                0x32, 0x02, 0x20,        // LD (2002H),A
                                0xD3, 0x10 });           // OUT (10H),A

        machine.GetRefs().keyboard->PressKey ('A');
        Step (machine, 9);

        Assert::AreEqual (0xC1, Peek (machine, 0x3000));
        Assert::AreEqual (0x41, Peek (machine, 0x3001));
        Assert::AreEqual (0xFF, Peek (machine, 0x3002));
    }





    //  A paddle's timer runs for up to about 2,800 cycles after a strobe, by
    //  the machine's clock.
    TEST_METHOD (DevicesSeeTimePassWhileTheZ80Runs)
    {
        static constexpr int  kMostSteps = 2000;

        TestMachine  machine ("Apple2e", WithSoftCard (4));
        int          steps   = 0;



        Load (machine, kMain, { 0x8D, 0x00, 0xC4 });
        Load (machine, kZ80,  { 0x3A, 0x70, 0xE0,        // LD A,(E070H)
                                0x3A, 0x64, 0xE0,        // LD A,(E064H)
                                0xB7,                    // OR A
                                0xFA, 0x03, 0x00,        // JP M,0003H
                                0x76 });                 // HALT
        Step (machine, 3);
        Assert::IsTrue ((GetCard (machine).GetZ80().GetRegisters().af & 0x8000) != 0, L"the timer is running");

        while (!GetCard (machine).GetZ80().GetRegisters().isHalted && steps < kMostSteps)
        {
            Step (machine, 1);
            steps++;
        }

        Assert::IsTrue (steps < kMostSteps, L"the timer ends");
    }





    TEST_METHOD (HaltAdvancesTheClockUntilAReset)
    {
        TestMachine  machine ("Apple2e", WithSoftCard (4));
        uint64_t     before = 0;



        Load (machine, kMain, { 0x8D, 0x00, 0xC4 });
        Load (machine, kZ80,  { 0x76 });
        Step (machine, 1);

        before = machine.GetCpu()->GetTotalCycles();
        machine.GetRunner().RunCycles (10'000);
        Assert::IsTrue  (machine.GetCpu()->GetTotalCycles() - before >= 10'000);
        Assert::IsTrue  (GetCard (machine).IsActive());

        machine.SoftReset();
        Step (machine, 10);
        Assert::IsFalse (GetCard (machine).IsActive());
    }





    //  While the Z80 runs, the 6502's program counter is at the instruction it
    //  runs next, and the breakpoint there is for the 6502.
    TEST_METHOD (A6502BreakpointIsNotForTheZ80)
    {
        PcHook       hook;
        TestMachine  machine ("Apple2e", WithSoftCard (4));



        machine.PowerCycle();
        Load (machine, kZ80,  { 0x3C,                     // 0000  INC A
                                0x3C,                     // 0001  INC A
                                0x32, 0x00, 0xE4,         // 0002  LD (E400H),A
                                0x18, 0xF9 });            // 0005  JR 0000H
        Load (machine, kMain, { 0x8D, 0x00, 0xC4,         // 0300  STA $C400
                                0xEA });                  // 0303  NOP

        hook.stops = { 0x0000, 0x0001, 0x0002, kMain + 3 };
        machine.GetRunner().SetDebugHook (&hook);
        machine.GetRunner().RunCycles (1000);

        Assert::AreEqual (kMain + 3, (int) machine.GetCpu()->GetPC());
        Assert::IsFalse  (GetCard (machine).IsActive(), L"the Z80 ran to the write that stops it");
        Assert::AreEqual (5, (int) GetCard (machine).GetZ80().GetRegisters().pc);
        Assert::IsTrue   (hook.asked == std::vector<Word> { kMain, kMain + 3 });

        machine.GetRunner().SetDebugHook (nullptr);
    }





    //  The card has no ROM and no registers. The machine has a video scanner, so
    //  the floating bus has the screen's bytes.
    TEST_METHOD (AReadReturnsTheFloatingBus)
    {
        for (const char * machineId : { "Apple2Plus", "Apple2e" })
        {
            TestMachine  machine (machineId, TestMachine::Video::Timed, WithSoftCard (4));



            machine.PowerCycle();

            for (Word address : { 0xC0C0, 0xC0CF, 0xC400, 0xC405, 0xC4FF })
            {
                int  expected = machine.GetMemoryBus().ReadFloatingBus();



                Assert::AreEqual (expected, (int) machine.GetMemoryBus().ReadByte (address), std::format (L"{:04X}", address).c_str());
            }

            Assert::IsFalse (GetCard (machine).IsActive());
        }
    }





    TEST_METHOD (ASecondSoftCardIsNotInstalled)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config)
        {
            config.slots = { MakeSlot (4), MakeSlot (5) };
        });



        machine.GetMemoryBus().WriteByte (0xC500, 0);
        Assert::IsFalse  (GetCard (machine).IsActive());
        Assert::AreEqual (4, GetCard (machine).GetSlot());
    }

private:

    //  Stops before the instructions at `stops`, and has the addresses it was
    //  called with.
    class PcHook : public DebugHook
    {
    public:
        bool  ShouldStopBefore (Word pc) override
        {
            asked.push_back (pc);

            return std::ranges::contains (stops, pc);
        }

        bool  HasPendingStop() const override { return false; }

        std::vector<Word>  stops;
        std::vector<Word>  asked;
    };

    static constexpr Word  kMain = 0x0300;
    static constexpr Word  kZ80  = 0x1000;

    static SlotConfig MakeSlot (int slot)
    {
        SlotConfig  config;



        config.slot   = slot;
        config.device = kpszSoftCardDevice;

        return config;
    }

    static std::function<void (MachineConfig &)> WithSoftCard (int slot)
    {
        return [slot] (MachineConfig & config) { config.slots = { MakeSlot (slot) }; };
    }

    static Word GetPage (int slot)
    {
        return (Word) (0xC000 + slot * 0x100);
    }

    static Z80Card & GetCard (TestMachine & machine)
    {
        Z80Card  * card = dynamic_cast<Z80Card *> (machine.GetRefs().coprocessor);



        Assert::IsNotNull (card);

        return *card;
    }

    static int Peek (TestMachine & machine, Word address)
    {
        return machine.GetMemoryBus().ReadByte (address);
    }

    // Loads a program, and puts the 6502 at kMain.
    static void Load (TestMachine & machine, Word address, std::initializer_list<Byte> bytes)
    {
        for (Byte value : bytes)
        {
            machine.GetMemoryBus().WriteByte (address++, value);
        }

        machine.GetCpu()->SetPC (kMain);
    }

    static void Step (TestMachine & machine, int count)
    {
        for (int i = 0; i < count; i++)
        {
            machine.GetRunner().StepOne();
        }
    }
};
