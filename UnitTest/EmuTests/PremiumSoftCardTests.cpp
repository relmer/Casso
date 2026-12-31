#include "Pch.h"

#include "Core/ICoprocessor.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DebugHook.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "TestMachine.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCardTests
//
//  The Microsoft Premium SoftCard IIe in the auxiliary slot.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PremiumSoftCardTests)
{
public:

    //  The card's memory is the //e's auxiliary memory, for every switch that
    //  selects it.
    TEST_METHOD (BeforeTheRegisterIsWritten_TheMemoryIsTheAuxiliaryMemory)
    {
        for (const char * machineId : { "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine  machine (machineId, WithCard());
            TestMachine  plain   (machineId);



            Assert::IsNotNull (machine.GetPremiumSoftCard());
            Assert::IsNull    (plain.GetPremiumSoftCard());

            for (TestMachine * each : { &machine, &plain })
            {
                each->PowerCycle();
                StoreProbes (each->GetMemoryBus());
            }

            for (bool isAux : { false, true })
            {
                SelectMemory (machine.GetMemoryBus(), isAux);
                SelectMemory (plain.GetMemoryBus(),   isAux);

                for (Word address : kProbes)
                {
                    int  expected = plain.GetMemoryBus().ReadByte (address);



                    Assert::AreEqual ((int) GetFillByte (address, isAux), expected);
                    Assert::AreEqual (expected, (int) machine.GetMemoryBus().ReadByte (address));
                }
            }
        }
    }





    TEST_METHOD (TheLanguageCardIsTheZ80sTop16KB)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        SelectMemory (bus, true);

        SelectLanguageCardBank (bus, 1);
        bus.WriteByte (0xD123, 0x11);
        SelectLanguageCardBank (bus, 2);
        bus.WriteByte (0xD123, 0x22);
        bus.WriteByte (0xFEDC, 0x33);

        Assert::AreEqual (0x11, ReadZ80 (machine, 0xC123));
        Assert::AreEqual (0x22, ReadZ80 (machine, 0xD123));
        Assert::AreEqual (0x33, ReadZ80 (machine, 0xFEDC));
    }





    TEST_METHOD (Bit2InvertsTheAuxiliaryAddress)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        bus.WriteByte (kRegister, kInvert | kNotReset);
        SelectMemory  (bus, true);
        SelectLanguageCardBank (bus, 2);

        bus.WriteByte (0x8000, 0x01);
        bus.WriteByte (0x6300, 0x02);
        bus.WriteByte (0x0045, 0x03);
        bus.WriteByte (0xD456, 0x04);
        bus.WriteByte (0xE000, 0x05);

        Assert::AreEqual (0x01, ReadZ80 (machine, 0x0000));
        Assert::AreEqual (0x02, ReadZ80 (machine, 0xE300));
        Assert::AreEqual (0x03, ReadZ80 (machine, 0x8045));
        Assert::AreEqual (0x04, ReadZ80 (machine, 0x5456));
        Assert::AreEqual (0x05, ReadZ80 (machine, 0x6000));
        Assert::AreEqual (0x01, (int) bus.ReadByte (0x8000));
        Assert::AreEqual (0x04, (int) bus.ReadByte (0xD456));

        // With the bit clear, the same bytes are at the Z80's addresses.
        bus.WriteByte (kRegister, kNotReset);
        Assert::AreEqual (0x03, (int) bus.ReadByte (0x8045));
        Assert::AreEqual (0x04, (int) bus.ReadByte (0x5456));
    }





    //  Main memory is the same with the bit set.
    TEST_METHOD (Bit2DoesNotInvertMainAddresses)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        bus.WriteByte (0x1000, 0x44);
        bus.WriteByte (kRegister, kInvert | kNotReset);
        Assert::AreEqual (0x44, (int) bus.ReadByte (0x1000));
    }





    TEST_METHOD (TheTextPageIsSeparateFromTheZ80sMemory)
    {
        TestMachine   machine ("Apple2e", WithCard());
        MemoryBus   & bus     = machine.GetMemoryBus();
        const Byte  * display = machine.GetMmu()->GetAuxBuffer();



        machine.PowerCycle();
        bus.WriteByte (kRegister, kInvert | kNotReset);
        SelectMemory  (bus, true);

        bus.WriteByte (0x0400, 0x41);
        bus.WriteByte (0x07FF, 0x42);
        bus.WriteByte (0x8400, 0x51);
        bus.WriteByte (0x87FF, 0x52);

        Assert::AreEqual (0x41, (int) display[0x0400]);
        Assert::AreEqual (0x42, (int) display[0x07FF]);
        Assert::AreEqual (0x51, ReadZ80 (machine, 0x0400));
        Assert::AreEqual (0x52, ReadZ80 (machine, 0x07FF));
        Assert::AreEqual (0x41, (int) bus.ReadByte (0x0400));
        Assert::AreEqual (0x51, (int) bus.ReadByte (0x8400));

        machine.GetPremiumSoftCard()->WriteMemory (0x0400, 0x61);
        Assert::AreEqual (0x41, (int) display[0x0400]);
        Assert::AreEqual (0x61, (int) bus.ReadByte (0x8400));
    }





    //  The 6502 runs an endless loop while the Z80 runs its program, and the
    //  program's writes are only in the card's memory.
    TEST_METHOD (BothProcessorsRun)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus    = machine.GetMemoryBus();
        uint64_t     before = 0;



        machine.PowerCycle();
        LoadZ80 (machine, { 0x3E, 0x5A,                 // LD A,5AH
                            0x32, 0x00, 0x20,           // LD (2000H),A
                            0x32, 0x00, 0xC0,           // LD (C000H),A
                            0x18, 0xFE });              // JR $
        LoadLoop (machine);
        bus.WriteByte (0x2000, 0x99);
        bus.WriteByte (kRegister, kRun | kNotReset);
        before = machine.GetCpu()->GetTotalCycles();

        machine.GetRunner().RunCycles (60);

        Assert::IsTrue   (GetCard (machine).IsRunning());
        Assert::AreEqual (0x5A,   ReadZ80 (machine, 0x2000));
        Assert::AreEqual (0x5A,   ReadZ80 (machine, 0xC000));
        Assert::AreEqual (0x99,   (int) bus.ReadByte (0x2000));
        Assert::AreEqual (0x0008, (int) GetCard (machine).GetZ80().GetRegisters().pc);
        Assert::AreEqual (kMain,  (int) machine.GetCpu()->GetPC());
        Assert::IsTrue   (machine.GetCpu()->GetTotalCycles() - before >= 60);
    }





    TEST_METHOD (WithBit6ClearTheZ80StopsWhereItIs)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();
        int          pc  = 0;



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (30);
        bus.WriteByte (kRegister, kNotReset);
        pc = GetPC (machine);

        machine.GetRunner().RunCycles (30);
        Assert::AreNotEqual (0,  pc);
        Assert::AreEqual    (pc, GetPC (machine));

        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (30);
        Assert::IsTrue (GetPC (machine) > pc);
    }





    TEST_METHOD (WithBit0ClearTheZ80IsInReset)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (30);

        bus.WriteByte (kRegister, kRun);
        Assert::AreEqual (0, GetPC (machine));

        machine.GetRunner().RunCycles (30);
        Assert::AreEqual (0, GetPC (machine));
        Assert::IsFalse  (GetCard (machine).IsRunning());
    }





    //  CP/M's request, and the 6502's side of it.
    TEST_METHOD (SettingBit7OfIStopsTheZ80UntilTheRegisterIsWritten)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        LoadZ80 (machine, { 0x3E, 0x80,                 // LD A,80H
                            0xED, 0x47,                 // LD I,A
                            0xAF,                       // XOR A
                            0xED, 0x47,                 // LD I,A
                            0x04,                       // INC B
                            0x18, 0xFE });              // JR $
        LoadLoop (machine);
        bus.WriteByte (kRegister, kRun | kNotReset);
        SelectReads   (bus, true);
        Assert::AreEqual (0x00, (int) bus.ReadByte (0x2000));
        SelectReads   (bus, false);

        machine.GetRunner().RunCycles (100);
        Assert::IsFalse  (GetCard (machine).IsRunning());
        Assert::AreEqual (0x0004, GetPC (machine));

        SelectReads (bus, true);
        Assert::AreEqual (0x80, (int) bus.ReadByte (0x2000));
        SelectReads (bus, false);

        bus.WriteByte (kRegister, kNotReset);
        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (100);
        Assert::IsTrue   (GetCard (machine).IsRunning());
        Assert::AreEqual (0x0008, GetPC (machine));

        SelectReads (bus, true);
        Assert::AreEqual (0x00, (int) bus.ReadByte (0x2000));
    }





    //  A value with bit 7 clear, and a second one with it set, aren't requests.
    TEST_METHOD (OtherLoadsOfIDoNotStopTheZ80)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        LoadZ80 (machine, { 0x3E, 0x7F,                 // LD A,7FH
                            0xED, 0x47,                 // LD I,A
                            0x3E, 0x80,                 // LD A,80H
                            0xED, 0x47,                 // LD I,A
                            0x3E, 0xFF,                 // LD A,FFH
                            0xED, 0x47,                 // LD I,A
                            0x18, 0xFE });              // JR $
        LoadLoop (machine);
        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (100);
        Assert::AreEqual (0x0008, GetPC (machine));

        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (100);
        Assert::IsTrue   (GetCard (machine).IsRunning());
        Assert::AreEqual (0x000C, GetPC (machine));
    }





    //  Every auxiliary address but the text page's.
    TEST_METHOD (WhileTheZ80Runs_The6502ReadsIAndItsWritesAreLost)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        LoadZ80 (machine, { 0x3E, 0x38,                 // LD A,38H
                            0xED, 0x47,                 // LD I,A
                            0x18, 0xFE });              // JR $
        LoadLoop (machine);
        bus.WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (30);
        SelectMemory (bus, true);
        SelectLanguageCardBank (bus, 2);

        for (Word address : { 0x0045, 0x01FF, 0x0200, 0x0800, 0x2000, 0x8400, 0xBFFF, 0xD000, 0xFFFF })
        {
            int  before = ReadZ80 (machine, address);



            Assert::AreEqual (0x38, (int) bus.ReadByte (address));
            bus.WriteByte (address, (Byte) (before ^ 0xFF));
            Assert::AreEqual (before, ReadZ80 (machine, address));
            Assert::AreEqual (0x38, (int) bus.ReadByte (address));
        }

        bus.WriteByte (0x0400, 0xC1);
        Assert::AreEqual (0xC1, (int) bus.ReadByte (0x0400));
        Assert::AreEqual (0xC1, (int) machine.GetMmu()->GetAuxBuffer()[0x0400]);
    }





    //  A memory full of NOPs, for a 50th of a second.
    TEST_METHOD (TheZ80Runs6MillionTStatesASecond)
    {
        static constexpr uint32_t  kCycles   = 20410;
        static constexpr int       kNopTime  = 4;

        TestMachine  machine ("Apple2e", WithCard());
        uint64_t     before   = 0;
        double       seconds  = 0;
        double       expected = 0;



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);
        before = machine.GetCpu()->GetTotalCycles();
        machine.GetRunner().RunCycles (kCycles);
        RunZ80UntilNotDue (machine);

        seconds  = (double) (machine.GetCpu()->GetTotalCycles() - before) / machine.GetConfig().clockSpeed;
        expected = seconds * PremiumSoftCard::kClockHz / kNopTime;

        Assert::AreEqual (6'000'000u, PremiumSoftCard::kClockHz);
        Assert::AreEqual (expected, (double) GetPC (machine), 1.0);
    }





    //  A step is one instruction of one processor. The Z80's have no cycles,
    //  because the 6502 instruction before them has added its time to the clock.
    TEST_METHOD (EachStepIsOneInstructionOfOneProcessor)
    {
        static constexpr int  kSteps = 200;

        TestMachine      machine ("Apple2e", WithCard());
        MachineRunner  & runner    = machine.GetRunner();
        int              z80Steps  = 0;
        int              cpuSteps  = 0;



        machine.PowerCycle();
        LoadZ80 (machine, {});
        Load    (machine, kMain, { 0xE8, 0x4C, 0x00, 0x03 });       // INX, JMP $0300
        machine.GetCpu()->SetPC (kMain);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);

        for (int i = 0; i < kSteps; i++)
        {
            bool      isZ80    = GetCard (machine).IsDue();
            int       z80PC    = GetPC (machine);
            int       cpuPC    = machine.GetCpu()->GetPC();
            uint64_t  cycles   = machine.GetCpu()->GetTotalCycles();
            uint64_t  position = runner.GetPosition();
            Byte      spent    = runner.StepOne();



            Assert::AreEqual (position + 1, runner.GetPosition());
            Assert::AreEqual (cycles + spent, machine.GetCpu()->GetTotalCycles());
            Assert::AreEqual (isZ80, spent == 0);
            Assert::AreEqual (isZ80 ? z80PC + 1 : z80PC, GetPC (machine));
            Assert::AreEqual (isZ80, cpuPC == (int) machine.GetCpu()->GetPC());

            (isZ80 ? z80Steps : cpuSteps)++;
        }

        Assert::IsTrue (cpuSteps > 0);
        Assert::IsTrue (z80Steps > 2 * cpuSteps);
    }





    //  A hook's stop also ends a slice with no cycles for the last step, and an
    //  instruction of the Z80 isn't one.
    TEST_METHOD (AHookDoesNotEndTheSliceAtAZ80Instruction)
    {
        static constexpr uint64_t  kCycles = 1000;

        TestMachine  machine ("Apple2e", WithCard());
        FixedHook    hook    (false);



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().SetDebugHook (&hook);

        Assert::IsTrue (machine.GetRunner().RunCycles (kCycles) >= kCycles);
        machine.GetRunner().SetDebugHook (nullptr);
    }





    TEST_METHOD (AHookStopsBeforeA6502InstructionWithNothingRun)
    {
        TestMachine  machine ("Apple2e", WithCard());
        FixedHook    hook    (true);



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        machine.GetRunner().SetDebugHook (&hook);

        Assert::AreEqual ((uint64_t) 0, machine.GetRunner().RunCycles (1000));
        Assert::AreEqual ((uint64_t) 0, machine.GetRunner().RunCycles (1000));

        machine.GetRunner().SetDebugHook (nullptr);
        Assert::IsTrue   (machine.GetRunner().RunCycles (1000) >= 1000);
    }





    //  The state has the time left for the Z80's next instructions.
    TEST_METHOD (AStateSavedBetweenTwoZ80InstructionsLoads)
    {
        TestMachine  saved  ("Apple2e", WithCard());
        TestMachine  loaded ("Apple2e", WithCard());
        StateWriter  writer;
        HRESULT      hr     = S_OK;



        saved.PowerCycle();
        LoadZ80  (saved, {});
        LoadLoop (saved);
        saved.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);
        saved.GetRunner().StepOne();
        saved.GetRunner().StepOne();
        Assert::AreEqual (1, GetPC (saved));
        Assert::IsTrue   (GetCard (saved).IsDue());

        hr = GetCard (saved).SaveState (writer);
        Assert::AreEqual (S_OK, hr);

        loaded.PowerCycle();
        LoadZ80 (loaded, {});

        StateReader  reader (writer.GetBytes());
        hr = GetCard (loaded).LoadState (reader);
        Assert::AreEqual (S_OK, hr);

        RunZ80UntilNotDue (saved);
        RunZ80UntilNotDue (loaded);
        Assert::IsTrue   (GetPC (saved) > 1);
        Assert::AreEqual (GetPC (saved), GetPC (loaded));
    }





    //  A halted Z80 has no interrupt to start it again.
    TEST_METHOD (HaltStopsOnlyTheZ80)
    {
        TestMachine  machine ("Apple2e", WithCard());
        uint64_t     before = 0;



        machine.PowerCycle();
        LoadZ80  (machine, { 0xFB, 0x76, 0x04 });       // EI, HALT, INC B
        LoadLoop (machine);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);
        before = machine.GetCpu()->GetTotalCycles();
        machine.GetRunner().RunCycles (1000);

        Assert::IsTrue (GetCard (machine).GetZ80().GetRegisters().isHalted);
        Assert::IsTrue (machine.GetCpu()->GetTotalCycles() - before >= 1000);

        machine.GetMemoryBus().WriteByte (kRegister, 0);
        Assert::IsFalse (GetCard (machine).GetZ80().GetRegisters().isHalted);
    }





    TEST_METHOD (PortsReadAsUndriven)
    {
        TestMachine  machine ("Apple2e", WithCard());



        machine.PowerCycle();
        LoadZ80  (machine, { 0xD3, 0x10,                // OUT (10H),A
                             0xAF,                      // XOR A
                             0xDB, 0x10,                // IN A,(10H)
                             0x18, 0xFE });             // JR $
        LoadLoop (machine);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (30);

        Assert::AreEqual (0xFF, GetCard (machine).GetZ80().GetRegisters().af >> 8);
    }





    //  The auxiliary slot has no reset line.
    TEST_METHOD (AResetDoesNotChangeTheRegister)
    {
        TestMachine  machine ("Apple2e", WithCard());
        int          pc = 0;



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);
        machine.GetRunner().RunCycles (30);
        pc = GetPC (machine);

        machine.SoftReset();
        Assert::AreEqual (kRun | kNotReset, (int) GetCard (machine).GetRegister());
        Assert::AreEqual (pc, GetPC (machine));
        Assert::IsTrue   (GetCard (machine).IsRunning());
    }





    TEST_METHOD (APowerCycleClearsTheRegister)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        LoadZ80  (machine, {});
        LoadLoop (machine);
        bus.WriteByte (kRegister, kRun | kInvert | kNotReset);
        machine.GetRunner().RunCycles (30);

        machine.PowerCycle();
        Assert::AreEqual (0, (int) GetCard (machine).GetRegister());
        Assert::AreEqual (0, GetPC (machine));
        Assert::IsFalse  (GetCard (machine).IsRunning());

        SelectMemory  (bus, true);
        bus.WriteByte (0x3000, 0x77);
        Assert::AreEqual (0x77, ReadZ80 (machine, 0x3000));
        Assert::AreEqual (0x77, (int) bus.ReadByte (0x3000));
    }





    TEST_METHOD (TheRegisterStartsThePaddles)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        Load (machine, kMain, { 0xAD, 0x64, 0xC0,           // LDA $C064
                                0x4C, 0x00, 0x03 });        // JMP $0300
        machine.GetCpu()->SetPC (kMain);
        machine.GetRunner().RunCycles (kPaddleTimeout);
        Assert::AreEqual (0, bus.ReadByte (0xC064) & 0x80);

        bus.WriteByte (kRegister, 0);
        Assert::AreEqual (0x80, bus.ReadByte (0xC064) & 0x80);
    }





    TEST_METHOD (OtherAddressesAndReadsDoNotChangeTheRegister)
    {
        TestMachine  machine ("Apple2e", WithCard());
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        bus.WriteByte (kRegister, kNotReset);

        for (Word address = 0xC070; address < 0xC080; address++)
        {
            bus.ReadByte (address);

            if (address != kRegister)
            {
                bus.WriteByte (address, kRun | kInvert | kNotReset);
            }
        }

        Assert::AreEqual ((int) kNotReset, (int) GetCard (machine).GetRegister());
    }





    //  Double hi-res displays the card's memory, and the bus doesn't see the
    //  Z80's writes.
    TEST_METHOD (AZ80WriteToTheHiResPagesRedrawsTheScreen)
    {
        TestMachine        machine ("Apple2e", WithCard());
        MemoryBus        & bus  = machine.GetMemoryBus();
        PremiumSoftCard  & card = GetCard (machine);



        machine.PowerCycle();
        for (Word address : { 0x2000, 0x5FFF })
        {
            bus.ClearVideoDirty();
            card.WriteMemory (address, (Byte) (card.ReadMemory (address) ^ 0xFF));
            Assert::IsTrue (bus.IsVideoDirty());

            bus.ClearVideoDirty();
            card.WriteMemory (address, card.ReadMemory (address));
            Assert::IsFalse (bus.IsVideoDirty());
        }

        card.WriteMemory (0x1FFF, (Byte) (card.ReadMemory (0x1FFF) ^ 0xFF));
        card.WriteMemory (0x6000, (Byte) (card.ReadMemory (0x6000) ^ 0xFF));
        Assert::IsFalse (bus.IsVideoDirty());
    }





    //  A SoftCard in a slot stops the 6502, and the Premium SoftCard's Z80
    //  runs in the same time.
    TEST_METHOD (ASoftCardInASlotWorksToo)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config)
        {
            SlotConfig  slot;



            slot.slot   = 7;
            slot.device = kpszSoftCardDevice;

            config.auxCard = kpszPremiumSoftCard;
            config.slots.push_back (slot);
        });



        machine.PowerCycle();
        LoadZ80 (machine, {});
        Load    (machine, 0x1000, { 0x18, 0xFE });      // JR $
        Load    (machine, kMain,  { 0x8D, 0x00, 0xC7 });
        machine.GetCpu()->SetPC (kMain);
        machine.GetMemoryBus().WriteByte (kRegister, kRun | kNotReset);

        machine.GetRunner().RunCycles (60);
        Assert::IsTrue (machine.GetRefs().coprocessor->IsActive());
        Assert::IsTrue (GetPC (machine) > 60);
    }





    TEST_METHOD (MachinesWithNoAuxiliarySlotIgnoreTheCard)
    {
        for (const char * machineId : { "Apple2", "Apple2Plus", "Apple2c", "Apple2cPlus" })
        {
            TestMachine  machine (machineId, WithCard());



            Assert::IsNull (machine.GetPremiumSoftCard());
            Assert::IsNull (machine.GetRefs().parallelProcessor);
        }
    }





    TEST_METHOD (AnUnknownCardIsApples)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config) { config.auxCard = "ramworks"; });



        Assert::IsNull (machine.GetPremiumSoftCard());
    }

private:

    static constexpr int       kMain          = 0x0300;
    static constexpr Word      kRegister      = PremiumSoftCard::kRegisterAddress;
    static constexpr Byte      kNotReset      = PremiumSoftCard::kNotReset;
    static constexpr Byte      kInvert        = PremiumSoftCard::kInvertAddress;
    static constexpr Byte      kRun           = PremiumSoftCard::kRun;
    static constexpr uint32_t  kPaddleTimeout = 5000;

    //  Stops before every 6502 instruction, or before none.
    class FixedHook : public DebugHook
    {
    public:
        explicit FixedHook (bool isStopping) : m_isStopping (isStopping) {}

        bool  ShouldStopBefore (Word) override       { return m_isStopping; }
        bool  HasPendingStop   () const override     { return false; }

    private:
        bool  m_isStopping = false;
    };

    //  One address in each region that a switch selects.
    static constexpr Word      kProbes[]      = { 0x0045, 0x01FE, 0x0234, 0x0456, 0x0801, 0x2002, 0x4003, 0x8404, 0xBFFE, 0xD005, 0xE006, 0xFFF0 };

    static std::function<void (MachineConfig &)> WithCard()
    {
        return [] (MachineConfig & config) { config.auxCard = kpszPremiumSoftCard; };
    }

    static PremiumSoftCard & GetCard (TestMachine & machine)
    {
        return *machine.GetPremiumSoftCard();
    }

    static int GetPC (TestMachine & machine)
    {
        return GetCard (machine).GetZ80().GetRegisters().pc;
    }

    //  Runs the instructions left over at the end of a slice.
    static void RunZ80UntilNotDue (TestMachine & machine)
    {
        while (GetCard (machine).IsDue())
        {
            machine.GetRunner().StepOne();
        }
    }

    static int ReadZ80 (TestMachine & machine, Word address)
    {
        return GetCard (machine).ReadMemory (address);
    }

    static Byte GetFillByte (Word address, bool isAux)
    {
        return (Byte) ((address >> 8) ^ address ^ (isAux ? 0x80 : 0x00));
    }

    static void SelectReads (MemoryBus & bus, bool isAux)
    {
        bus.WriteByte (isAux ? 0xC003 : 0xC002, 0);
    }

    //  RAMRD, RAMWRT, and ALTZP.
    static void SelectMemory (MemoryBus & bus, bool isAux)
    {
        SelectReads   (bus, isAux);
        bus.WriteByte (isAux ? 0xC005 : 0xC004, 0);
        bus.WriteByte (isAux ? 0xC009 : 0xC008, 0);
    }

    //  For reads and writes of its RAM.
    static void SelectLanguageCardBank (MemoryBus & bus, int bank)
    {
        Word  address = bank == 1 ? 0xC08B : 0xC083;



        bus.ReadByte (address);
        bus.ReadByte (address);
    }

    static void StoreProbes (MemoryBus & bus)
    {
        SelectLanguageCardBank (bus, 2);

        for (bool isAux : { false, true })
        {
            SelectMemory (bus, isAux);

            for (Word address : kProbes)
            {
                bus.WriteByte (address, GetFillByte (address, isAux));
            }
        }
    }

    static void Load (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (Byte value : bytes)
        {
            machine.GetMemoryBus().WriteByte (address++, value);
        }
    }

    //  JMP $0300 at $0300, for a 6502 with nothing to do.
    static void LoadLoop (TestMachine & machine)
    {
        Load (machine, kMain, { 0x4C, 0x00, 0x03 });
        machine.GetCpu()->SetPC (kMain);
    }

    //  `bytes` at address 0, and NOPs in the rest of the memory.
    static void LoadZ80 (TestMachine & machine, const std::vector<Byte> & bytes)
    {
        for (int address = 0; address < 0x10000; address++)
        {
            GetCard (machine).WriteMemory ((Word) address, (size_t) address < bytes.size() ? bytes[(size_t) address] : (Byte) 0);
        }
    }
};
