#include "Pch.h"

#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/Disk2Controller.h"

#include "TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRebootTests
//
//  The Reboot button restarts the software without a power cycle: memory and
//  cards stay, and each model's ROM is brought to its cold start.
//
//  The //e and //c are reset with Open Apple down, as with Ctrl+Open
//  Apple+Reset. The ][+ is reset with its power-up byte made invalid, so the
//  Autostart ROM cold-starts. The ]['s monitor doesn't boot a disk after a
//  reset, so the CPU jumps to the startup disk controller's ROM once the
//  monitor waits for a key.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineRebootTests)
{
public:

    TEST_METHOD (RebootColdStartsAIIeAndKeepsItsMemory)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);

        BootToPrompt (machine);
        PretendAProgramIsLoaded (machine);
        machine.GetMemoryBus().WriteByte (kMarkerAddress, kMarker);

        machine.Reboot();
        RunTickingTheHold (machine, kSettleCycles);

        Assert::AreEqual<Word> (kEmptyProgramEnd, ProgramEnd (machine), L"a reboot is a cold start, and the program is gone");
        Assert::AreEqual<Byte> (kMarker, machine.GetMemoryBus().ReadByte (kMarkerAddress), L"a reboot is not a power cycle, and memory stays");
    }


    TEST_METHOD (RebootRestartsAIIcThroughItsDrive)
    {
        TestMachine  machine ("Apple2c", TestMachine::Slots::Empty);

        BootToPrompt (machine);

        machine.Reboot();
        RunTickingTheHold (machine, kIIcSettleCycles);

        Assert::IsTrue (machine.GetRefs().diskController->GetLines().IsMotorOn(),
            L"a rebooted //c starts its built-in drive, as Ctrl+Open Apple+Reset does");
    }


    TEST_METHOD (RebootColdStartsAIIPlusWithAValidWarmStartVector)
    {
        TestMachine  machine ("Apple2Plus", TestMachine::Slots::Empty);
        Byte         entryHi = 0;
        Byte         powerUp = 0;
        Word         pc      = 0;

        BootToPrompt (machine);
        PointTheWarmStartAtALoop (machine);
        machine.GetMemoryBus().WriteByte (kMarkerAddress, kMarker);

        machine.Reboot();

        entryHi = machine.GetMemoryBus().ReadByte (kSoftEntryHi);
        powerUp = machine.GetMemoryBus().ReadByte (kPowerUpByte);
        Assert::AreNotEqual<Byte> (static_cast<Byte> (entryHi ^ kPowerUpXor), powerUp, L"the power-up byte fails the warm-start check");

        machine.GetRunner().RunCycles (kSettleCycles);

        pc = machine.GetCpu()->GetPC();
        Assert::IsFalse (pc >= kLoopAddress && pc < kLoopEnd, L"a reboot cold-starts instead of taking the warm-start vector");
        Assert::AreEqual<Byte> (kMarker, machine.GetMemoryBus().ReadByte (kMarkerAddress), L"and memory stays");
    }


    TEST_METHOD (AResetOfAIIPlusWithAValidWarmStartVectorTakesIt)
    {
        TestMachine  machine ("Apple2Plus", TestMachine::Slots::Empty);
        Word         pc      = 0;

        //  The witness for the test above: a plain reset of the same machine
        //  ends in the loop.
        BootToPrompt (machine);
        PointTheWarmStartAtALoop (machine);

        machine.SoftReset();
        machine.GetRunner().RunCycles (kSettleCycles);

        pc = machine.GetCpu()->GetPC();
        Assert::IsTrue (pc >= kLoopAddress && pc < kLoopEnd, L"a plain reset takes the warm-start vector");
    }


    TEST_METHOD (RebootStartsTheDiskControllerOnAnAppleII)
    {
        TestMachine  rebooted ("Apple2", TestMachine::Slots::DiskOnly);
        TestMachine  reset    ("Apple2", TestMachine::Slots::DiskOnly);

        BootToPrompt (rebooted);
        BootToPrompt (reset);

        reset.SoftReset();
        reset.GetRunner().RunCycles (kSettleCycles);
        Assert::IsFalse (reset.GetRefs().diskController->GetLines().IsMotorOn(),
            L"a plain reset of a ][ stops at the monitor's prompt");

        rebooted.Reboot();
        rebooted.GetRunner().RunCycles (kSettleCycles);
        Assert::IsTrue (rebooted.GetRefs().diskController->GetLines().IsMotorOn(),
            L"a rebooted ][ runs the disk controller's boot ROM");
    }


private:

    static constexpr uint32_t  kBootCycles      = 5'000'000;
    static constexpr uint32_t  kSettleCycles    = 2'000'000;
    static constexpr uint32_t  kIIcSettleCycles = 3'000'000;
    static constexpr uint32_t  kTickCycles      = 1'000;
    static constexpr Word      kProgramEndLo    = 0x00AF;
    static constexpr Word      kEmptyProgramEnd = 0x0803;
    static constexpr Word      kFakeProgramEnd  = 0x2000;
    static constexpr Word      kMarkerAddress   = 0x6000;
    static constexpr Byte      kMarker          = 0x5A;
    static constexpr Word      kSoftEntryLo     = 0x03F2;
    static constexpr Word      kSoftEntryHi     = 0x03F3;
    static constexpr Word      kPowerUpByte     = 0x03F4;
    static constexpr Byte      kPowerUpXor      = 0xA5;
    static constexpr Word      kLoopAddress     = 0x0300;
    static constexpr Word      kLoopEnd         = 0x0303;
    static constexpr Byte      kJmpAbsolute     = 0x4C;


    static void BootToPrompt (MachineHost & machine)
    {
        machine.PowerCycle();
        machine.GetRunner().RunCycles (kBootCycles);
    }


    static void PretendAProgramIsLoaded (MachineHost & machine)
    {
        machine.GetMemoryBus().WriteByte (kProgramEndLo,     (Byte) (kFakeProgramEnd & 0xFF));
        machine.GetMemoryBus().WriteByte (kProgramEndLo + 1, (Byte) (kFakeProgramEnd >> 8));
    }


    //  JMP to itself at $0300, with the warm-start vector and a valid
    //  power-up byte pointing there.
    static void PointTheWarmStartAtALoop (MachineHost & machine)
    {
        MemoryBus  & bus = machine.GetMemoryBus();

        bus.WriteByte (kLoopAddress,     kJmpAbsolute);
        bus.WriteByte (kLoopAddress + 1, (Byte) (kLoopAddress & 0xFF));
        bus.WriteByte (kLoopAddress + 2, (Byte) (kLoopAddress >> 8));

        bus.WriteByte (kSoftEntryLo, (Byte) (kLoopAddress & 0xFF));
        bus.WriteByte (kSoftEntryHi, (Byte) (kLoopAddress >> 8));
        bus.WriteByte (kPowerUpByte, (Byte) ((kLoopAddress >> 8) ^ kPowerUpXor));
    }


    //  Runs the machine a slice at a time, as the CPU thread does, and counts
    //  down the Open Apple timer by the cycles of each slice.
    static void RunTickingTheHold (MachineHost & machine, uint32_t cycles)
    {
        for (uint32_t ran = 0; ran < cycles; ran += kTickCycles)
        {
            machine.GetRunner().RunCycles (kTickCycles);
            machine.GetRefs().iieKeyboard->TickResetHold (kTickCycles);
        }
    }


    static Word ProgramEnd (MachineHost & machine)
    {
        return (Word) (machine.GetMemoryBus().ReadByte (kProgramEndLo)
                     | (machine.GetMemoryBus().ReadByte (kProgramEndLo + 1) << 8));
    }
};
