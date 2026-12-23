#include "Pch.h"

#include "GuestRun.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Devices/IInputEventSink.h"
#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusMachineTests
//
//  The //c Plus's accelerator in a whole machine: the same delay loop takes
//  about a quarter of the //c's machine cycles, ROM 05 reads Open Apple within
//  Apple2eKeyboard::kResetHoldCycles of a Ctrl-Open-Apple-Reset, and Esc at
//  power-on or a reset turns the accelerator off.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cPlusMachineTests)
{
public:

    static constexpr uint64_t      kStartCap = 5'000'000ULL;
    static constexpr const char *  kBanner   = "Apple";


    //  SEI; turn the slowdowns off with $80 at $C05E; 16 times 256 DEX
    //  loops; then JMP to itself at $0310.
    static constexpr Word  kProgram = 0x0300;
    static constexpr Word  kDone    = 0x0310;


    static void PowerOnToTheBanner (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, kBanner, kStartCap, L"the ROM's banner");
    }


    static uint64_t TimeTheLoop (const char * machineId)
    {
        constexpr uint64_t  kCap = 1'000'000;

        const Byte    program[] = { 0x78, 0xA9, 0x80, 0x8D, 0x5E, 0xC0, 0xA0, 0x10, 0xA2, 0x00,
                                    0xCA, 0xD0, 0xFD, 0x88, 0xD0, 0xF8, 0x4C, 0x10, 0x03 };
        TestMachine   machine (machineId);
        uint64_t      spent   = 0;



        PowerOnToTheBanner (machine);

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
        TestMachine        machine ("Apple2cPlus");
        ButtonReads        sink;
        MachineObservers   observers;
        Apple2eKeyboard  * keyboard = machine.GetRefs().iieKeyboard;
        uint64_t           resetAt  = 0;



        sink.machine    = &machine;
        observers.input = &sink;

        PowerOnToTheBanner (machine);
        machine.GetObserverWiring().AttachObservers (observers);

        resetAt = machine.GetCpu()->GetTotalCycles();
        keyboard->HoldAppleKeysThroughReset (true, false);
        machine.SoftReset();

        for (uint32_t ran = 0; ran < Apple2eKeyboard::kResetHoldCycles && sink.readAt.empty(); ran += kTick)
        {
            RunOneTick (machine);
        }

        Assert::IsFalse (sink.readAt.empty(), L"ROM 05 reads $C061 within kResetHoldCycles");
        Assert::IsTrue (sink.readAt[0] - resetAt < Apple2eKeyboard::kResetHoldCycles);
        Assert::AreEqual<int> (0x80, sink.values[0] & 0x80, L"and reads Open Apple down");
    }


    //  ROM 05 turns the accelerator off when it finds Esc down, both at
    //  power-on and on a reset. The setting presses Esc for the user. The
    //  reason is read at the banner, which ROM 05 prints after it reads Esc.
    TEST_METHOD (PowerOn_LeavesTheAcceleratorOnByDefault)
    {
        TestMachine  machine ("Apple2cPlus");



        RunToTheBanner (machine);
        Assert::IsFalse (IsAcceleratorOff (machine));
    }


    TEST_METHOD (EscapeAtPowerOn_TurnsTheAcceleratorOff)
    {
        TestMachine  machine ("Apple2cPlus", [] (MachineConfig & config) { config.accelerator = false; });



        RunToTheBanner (machine);
        Assert::IsTrue (IsAcceleratorOff (machine), L"Turned off in the settings");
    }


    TEST_METHOD (EscapeHeldThroughAReset_TurnsTheAcceleratorOff)
    {
        TestMachine  machine ("Apple2cPlus");



        RunToTheBanner (machine);
        Assert::IsFalse (IsAcceleratorOff (machine), L"on before the reset");

        machine.HoldEscapeThroughReset();
        machine.SoftReset();

        GuestRun::RunUntil (machine, [this, &machine] ()
        {
            machine.GetRefs().iieKeyboard->TickResetHold (kTick);

            return IsAcceleratorOff (machine);
        }, kStartCap, L"off after the reset", kTick);
    }


private:

    static constexpr uint32_t  kTick = 1'000;


    static void RunOneTick (TestMachine & machine)
    {
        machine.GetRunner().RunCycles (kTick);
        machine.GetRefs().iieKeyboard->TickResetHold (kTick);
    }


    //  Counts down the time a key is down after a reset, as the shell does.
    static void RunToTheBanner (TestMachine & machine)
    {
        constexpr int  kTicksPerLook = 50;

        uint64_t  ran = 0;



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);

        while (!GuestRun::IsOnScreen (machine, kBanner) && ran < kStartCap)
        {
            for (int tick = 0; tick < kTicksPerLook; tick++)
            {
                RunOneTick (machine);
            }

            ran += kTick * kTicksPerLook;
        }

        Assert::IsTrue (GuestRun::IsOnScreen (machine, kBanner), L"the ROM's banner");
    }


    static bool IsAcceleratorOff (TestMachine & machine)
    {
        machine.GetAccelerator()->TakeSpeedSample();
        RunOneTick (machine);

        return machine.GetAccelerator()->GetSlowdownReason() == SlowdownReason::Off;
    }


    //  A sink that notes the cycle and value of each read of Open Apple.
    class ButtonReads : public IInputEventSink
    {
    public:
        MachineHost           * machine = nullptr;
        std::vector<uint64_t>   readAt;
        std::vector<Byte>       values;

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
