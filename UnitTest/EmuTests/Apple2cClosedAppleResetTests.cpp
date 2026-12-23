#include "Pch.h"

#include "GuestRun.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cClosedAppleResetTests
//
//  Closed Apple alone down during a reset doesn't start the self-test in the
//  //c's ROM or the //c Plus's: the ROM tests Open Apple first, and the reset
//  ends at BASIC's prompt, which the self-test never returns to. The key is
//  pressed as EmulatorShell::RequestReset presses it. The self-test itself
//  takes seconds, so it is in the scenario suite's Apple2cSelfTestTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cClosedAppleResetTests)
{
public:

    static void AssertResetEndsAtBasic (const char * machineId)
    {
        constexpr uint64_t  kStartCap = 5'000'000ULL;
        constexpr uint32_t  kTick     = 10'000;

        TestMachine       machine  (machineId, TestMachine::Video::Timed);
        Apple2eKeyboard * keyboard = machine.GetRefs().iieKeyboard;



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, "Apple", kStartCap, L"the ROM's banner");

        keyboard->HoldAppleKeysThroughReset (false, true);
        machine.SoftReset();

        GuestRun::RunUntil (machine, [&machine, keyboard] ()
        {
            keyboard->TickResetHold (kTick);

            return GuestSession::IsAtBarePrompt (machine);
        }, kStartCap, L"BASIC's prompt after the reset", kTick);
    }


    TEST_METHOD (Apple2c_ClosedAppleAloneDoesNotStartTheSelfTest)
    {
        AssertResetEndsAtBasic ("Apple2c");
    }


    TEST_METHOD (Apple2cPlus_ClosedAppleAloneDoesNotStartTheSelfTest)
    {
        AssertResetEndsAtBasic ("Apple2cPlus");
    }
};
