#include "Pch.h"

#include "Apple3TestFixture.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3System.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ResetKeyTests
//
//  The Apple ///'s Reset key without Control: an NMI gated by environment
//  bit 4, which also resets the slot cards under the Apple II lockout.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3ResetKeyTests)
{
public:

    static constexpr uint64_t  kBootTicks    = 204097;    // a tenth of a second
    static constexpr Word      kDirectionB   = 0xFFD3;
    static constexpr Word      kEnvironment  = 0xFFDF;
    static constexpr Byte      kAllOutputs   = 0xFF;
    static constexpr Byte      kResetOn      = 0x77;
    static constexpr Byte      kResetOff     = 0x67;


    static void RunWithEnvironment (TestMachine & machine, Byte environment)
    {
        machine.GetRunner().RunCycles (kBootTicks);
        machine.GetCpu()->WriteByte (kDirectionB,  kAllOutputs);
        machine.GetCpu()->WriteByte (kEnvironment, environment);
    }


    static void SetLockout (TestMachine & machine)
    {
        machine.GetCpu()->WriteByte (0xFFEF, 0x41);
        machine.GetCpu()->WriteByte (0xFFE3, 0x4F);
        machine.GetCpu()->WriteByte (0xFFEF, 0x01);
        Assert::IsTrue (machine.GetApple3()->GetVias().IsLockedOut());
    }


    static bool IsNmiPending (TestMachine & machine)
    {
        return machine.GetCpu()->GetCpu6502()->IsNmiPending();
    }


    //  The environment register reads the value written, since the VIAs
    //  aren't reset, and the PC is where it was.
    static void CheckKey (const char * machineId, Byte environment, bool isNmi)
    {
        TestMachine  machine (machineId);
        Word         pc      = 0;



        RunWithEnvironment (machine, environment);
        pc = machine.GetCpu()->GetPC();

        Assert::IsTrue (machine.DoesResetNeedControl(), L"a reset needs Control");
        Assert::IsTrue (machine.DoesResetKeyWorkAlone());

        machine.PressResetKey();

        Assert::AreEqual (isNmi,       IsNmiPending (machine));
        Assert::AreEqual (environment, machine.GetApple3()->GetMmu().GetEnvironment(), L"the VIAs aren't reset");
        Assert::AreEqual (pc,          machine.GetCpu()->GetPC(),                      L"the CPU isn't reset");
    }


    TEST_METHOD (ResetKey_RaisesTheNmi_WithBit4Set)      { CheckKey ("Apple3",     kResetOn,  true);  }
    TEST_METHOD (ResetKey_IsIgnored_WithBit4Clear)       { CheckKey ("Apple3",     kResetOff, false); }
    TEST_METHOD (ResetKey_RaisesTheNmi_OnThePlus)        { CheckKey ("Apple3Plus", kResetOn,  true);  }


    TEST_METHOD (ResetKey_UnderTheLockout_ResetsTheSlotCards_AndTheLockoutIsOn)
    {
        TestMachine      machine ("Apple3");
        RecordingDevice  card;



        RunWithEnvironment (machine, kResetOn);
        machine.GetApple3()->GetSlots().SetCard (1, &card);

        SetLockout (machine);

        machine.PressResetKey();

        Assert::AreEqual (1, card.m_resetCount,                         L"the slot card is reset");
        Assert::IsTrue   (machine.GetApple3()->GetVias().IsLockedOut(), L"the lockout is on");
        Assert::IsTrue   (IsNmiPending (machine),                       L"the NMI is raised");

        machine.GetApple3()->GetSlots().SetCard (1, nullptr);
    }


    TEST_METHOD (ResetKey_OutsideTheLockout_ResetsNoSlotCard)
    {
        TestMachine      machine ("Apple3");
        RecordingDevice  card;



        RunWithEnvironment (machine, kResetOn);
        machine.GetApple3()->GetSlots().SetCard (1, &card);

        machine.PressResetKey();

        Assert::AreEqual (0, card.m_resetCount);
        Assert::IsTrue   (IsNmiPending (machine));

        machine.GetApple3()->GetSlots().SetCard (1, nullptr);
    }


    TEST_METHOD (Lockout_EndsAtAPowerCycle)
    {
        TestMachine  machine ("Apple3");



        RunWithEnvironment (machine, kResetOn);
        SetLockout (machine);

        machine.PowerCycle();
        Assert::IsFalse (machine.GetApple3()->GetVias().IsLockedOut());
    }
};
