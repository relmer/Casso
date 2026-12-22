#include "Pch.h"

#include "GuestSession.h"
#include "TestMachine.h"
#include "Devices/IInputEventSink.h"
#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusTests
//
//  The //c Plus's accelerator in a whole machine: the same delay loop takes
//  about a quarter of the //c's machine cycles, and ROM 05 reads Open Apple
//  within Apple2eKeyboard::kResetHoldCycles of a Ctrl-Open-Apple-Reset.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cPlusTests)
{
public:

    //  SEI; turn the slowdowns off with $80 at $C05E; 16 times 256 DEX
    //  loops; then JMP to itself at $0310.
    static constexpr Word  kProgram = 0x0300;
    static constexpr Word  kDone    = 0x0310;

    static uint64_t TimeTheLoop (const char * machineId)
    {
        constexpr uint64_t  kSettle = 2'000'000;
        constexpr uint64_t  kCap    = 10'000'000;

        const Byte    program[] = { 0x78, 0xA9, 0x80, 0x8D, 0x5E, 0xC0, 0xA0, 0x10, 0xA2, 0x00,
                                    0xCA, 0xD0, 0xFD, 0x88, 0xD0, 0xF8, 0x4C, 0x10, 0x03 };
        TestMachine   machine (machineId);
        uint64_t      spent   = 0;



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (kSettle);

        for (size_t i = 0; i < std::size (program); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kProgram + i), program[i]);
        }

        machine.GetCpu()->SetPC (kProgram);

        while (machine.GetCpu()->GetPC() != kDone && spent < kCap)
        {
            spent += machine.GetRunner().StepOne();
        }

        Assert::IsTrue (spent < kCap, L"the loop finishes");

        return spent;
    }


    TEST_METHOD (DelayLoop_RunsFourTimesAsFast)
    {
        uint64_t  apple2c     = TimeTheLoop ("Apple2c");
        uint64_t  apple2cPlus = TimeTheLoop ("Apple2cPlus");
        double    ratio       = (double) apple2c / (double) apple2cPlus;



        Assert::IsTrue (ratio > 3.8 && ratio < 4.0, std::format (L"//c {} cycles, //c Plus {} cycles", apple2c, apple2cPlus).c_str());
    }


    //  After a reset the shell starts with Open Apple down, the key reads as
    //  down for Apple2eKeyboard::kResetHoldCycles CPU cycles, and the //c
    //  Plus's cycles pass four times as fast. ROM 05 reads the key within
    //  that window.
    TEST_METHOD (OpenAppleReset_ReadsTheKeyWhileTheHoldIsOn)
    {
        constexpr uint64_t  kPowerOn = 30'000'000;
        constexpr uint32_t  kTick    = 1'000;

        TestMachine        machine ("Apple2cPlus");
        ButtonReads        sink;
        MachineObservers   observers;
        Apple2eKeyboard  * keyboard = machine.GetRefs().iieKeyboard;
        uint64_t           resetAt  = 0;



        sink.machine    = &machine;
        observers.input = &sink;

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (kPowerOn);
        machine.GetObserverWiring().AttachObservers (observers);

        resetAt = machine.GetCpu()->GetTotalCycles();
        keyboard->HoldAppleKeysThroughReset (true, false);
        machine.SoftReset();

        for (uint32_t ran = 0; ran < Apple2eKeyboard::kResetHoldCycles && sink.readAt.empty(); ran += kTick)
        {
            machine.GetRunner().RunCycles (kTick);
            keyboard->TickResetHold (kTick);
        }

        Assert::IsFalse (sink.readAt.empty(), L"ROM 05 reads $C061 within kResetHoldCycles");
        Assert::IsTrue (sink.readAt[0] - resetAt < Apple2eKeyboard::kResetHoldCycles);
        Assert::AreEqual<int> (0x80, sink.values[0] & 0x80, L"and reads Open Apple down");
    }


    //  ROM 05 turns the accelerator off when it finds Esc down, both at
    //  power-on and on a reset. The setting presses Esc for the user.
    TEST_METHOD (EscapeAtPowerOnOrReset_TurnsTheAcceleratorOff)
    {
        Assert::IsFalse (IsSlowAfterStart (true,  false), L"Default: the accelerator is on");
        Assert::IsTrue  (IsSlowAfterStart (false, false), L"Turned off in the settings");
        Assert::IsTrue  (IsSlowAfterStart (true,  true),  L"Esc held through a reset");
    }


private:

    static bool IsSlowAfterStart (bool isAcceleratorOn, bool isEscapeReset)
    {
        constexpr uint64_t  kBoot = 30'000'000;
        constexpr uint32_t  kTick = 1'000;

        TestMachine  machine ("Apple2cPlus", [isAcceleratorOn] (MachineConfig & config) { config.accelerator = isAcceleratorOn; });



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        Run (machine, kBoot, kTick);

        if (isEscapeReset)
        {
            machine.HoldEscapeThroughReset();
            machine.SoftReset();
            Run (machine, kBoot, kTick);
        }

        machine.GetAccelerator()->TakeSpeedSample();
        Run (machine, kTick, kTick);

        return machine.GetAccelerator()->GetSlowdownReason() == SlowdownReason::Off;
    }

    static void Run (TestMachine & machine, uint64_t cycles, uint32_t tick)
    {
        for (uint64_t ran = 0; ran < cycles; ran += tick)
        {
            machine.GetRunner().RunCycles (tick);
            machine.GetRefs().iieKeyboard->TickResetHold (tick);
        }
    }

    //  A sink that notes the cycle and value of each read of Open Apple.
    class ButtonReads : public IInputEventSink
    {
    public:
        MachineHost *          machine = nullptr;
        std::vector<uint64_t>  readAt;
        std::vector<Byte>      values;

        void OnKbdDataRead    (Word, Byte, bool) override {}
        void OnKbdStrobe      (Word, Byte, bool) override {}
        void OnPaddleTrigger  (Word) override {}
        void OnPaddleRead     (Word, Byte) override {}
        void OnHostAutoRepeat (Byte) override {}
        void OnHostKeyDown    (Byte) override {}
        void OnHostKeyUp      (Byte) override {}

        void OnButtonRead (Word address, Byte value) override
        {
            if (address == 0xC061)
            {
                readAt.push_back (machine->GetCpu()->GetTotalCycles());
                values.push_back (value);
            }
        }
    };
};
