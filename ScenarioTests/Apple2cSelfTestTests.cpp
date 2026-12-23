#include "Pch.h"

#include "GuestRun.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSelfTestTests
//
//  Both Apple keys down during a reset start the self-test in the //c's ROM,
//  which passes on a //c and a //c Plus, with memory expansion and without.
//  The keys are pressed as EmulatorShell::RequestReset presses them. The test
//  runs for seconds of emulated time, which is why it is not a unit test.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cSelfTestTests)
{
public:

    static constexpr uint64_t  kStartCap = 5'000'000ULL;
    static constexpr uint64_t  kTestCap  = 100'000'000ULL;
    static constexpr uint32_t  kTick     = 10'000;


    static void AssertSelfTestPasses (const char * machineId, int memoryKB)
    {
        TestMachine        machine  (machineId, TestMachine::Video::Timed, [memoryKB] (MachineConfig & config) { config.memoryExpansionKB = memoryKB; });
        Apple2eKeyboard  * keyboard = machine.GetRefs().iieKeyboard;
        uint64_t           ran      = 0;



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, "Apple", kStartCap, L"the ROM's banner");

        keyboard->HoldAppleKeysThroughReset (true, true);
        machine.SoftReset();

        ran = GuestRun::RunUntil (machine, [&machine, keyboard] ()
        {
            keyboard->TickResetHold (kTick);

            return GuestRun::IsOnScreen (machine, "System OK");
        }, kTestCap, L"the self-test passes", kTick);

        Logger::WriteMessage (std::format ("{} with {} KB: {} cycles\n", machineId, memoryKB, ran).c_str());
    }


    TEST_METHOD (Apple2c_BothAppleKeysPassTheSelfTest)
    {
        AssertSelfTestPasses ("Apple2c", 0);
    }


    TEST_METHOD (Apple2c_WithMemoryExpansion_BothAppleKeysPassTheSelfTest)
    {
        AssertSelfTestPasses ("Apple2c", 1024);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusSelfTestTests
//
//  The same self-test in the //c Plus's ROM.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cPlusSelfTestTests)
{
public:

    TEST_METHOD (Apple2cPlus_BothAppleKeysPassTheSelfTest)
    {
        Apple2cSelfTestTests::AssertSelfTestPasses ("Apple2cPlus", 0);
    }


    TEST_METHOD (Apple2cPlus_WithMemoryExpansion_BothAppleKeysPassTheSelfTest)
    {
        Apple2cSelfTestTests::AssertSelfTestPasses ("Apple2cPlus", 1024);
    }
};
