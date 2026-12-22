#include "Pch.h"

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
//  Closed Apple alone doesn't start it: the ROM tests Open Apple first. The
//  keys are pressed as EmulatorShell::RequestReset presses them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cSelfTestTests)
{
public:

    static constexpr uint64_t  kPowerOnCycles = 10'000'000ULL;
    static constexpr uint64_t  kTestCycles    = 100'000'000ULL;
    static constexpr uint32_t  kTick          = 10'000;
    static constexpr uint32_t  kSlice         = 1'000'000;


    //  The screen after a reset with the keys down, once it has `needle` or
    //  the cycles run out.
    static std::vector<std::string> ResetWithKeys (const char * machineId, int memoryKB, bool openApple, bool closedApple, const std::string & needle, uint64_t cycles)
    {
        TestMachine               machine (machineId, TestMachine::Video::Timed, [memoryKB] (MachineConfig & config) { config.memoryExpansionKB = memoryKB; });
        std::vector<std::string>  rows;
        uint64_t                  ran   = 0;
        bool                      found = false;



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (kPowerOnCycles);

        machine.GetRefs().iieKeyboard->HoldAppleKeysThroughReset (openApple, closedApple);
        machine.SoftReset();

        while (!found && ran < cycles)
        {
            for (uint32_t slice = 0; slice < kSlice; slice += kTick)
            {
                ran += machine.GetRunner().RunCycles (kTick);
                machine.GetRefs().iieKeyboard->TickResetHold (kTick);
            }

            rows.clear();
            GuestSession::CollectRows (machine, rows);
            found = GuestSession::AnyRowContains (rows, needle);
        }

        Logger::WriteMessage (std::format ("{} with {} KB: {} cycles, PC ${:04X}\n", machineId, memoryKB, ran, machine.GetCpu()->GetPC()).c_str());

        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }

        return rows;
    }


    static void AssertSelfTestPasses (const char * machineId, int memoryKB)
    {
        std::vector<std::string>  rows = ResetWithKeys (machineId, memoryKB, true, true, "System OK", kTestCycles);



        Assert::IsTrue (GuestSession::AnyRowContains (rows, "System OK"));
    }


    TEST_METHOD (Apple2c_BothAppleKeysPassTheSelfTest)
    {
        AssertSelfTestPasses ("Apple2c", 0);
    }


    TEST_METHOD (Apple2c_WithMemoryExpansion_BothAppleKeysPassTheSelfTest)
    {
        AssertSelfTestPasses ("Apple2c", 1024);
    }


    TEST_METHOD (ClosedAppleAloneDoesNotStartTheSelfTest)
    {
        for (const char * id : { "Apple2c", "Apple2cPlus" })
        {
            std::vector<std::string>  rows = ResetWithKeys (id, 0, false, true, "System OK", kPowerOnCycles);



            Assert::IsFalse (GuestSession::AnyRowContains (rows, "System OK"));
        }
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
