#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/IDiskPortHook.h"

// Disk2Controller has two DiskImage instances; a stack frame with one
// exceeds the C6262 budget.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyDataActivityTests
//
//  Which Disk II accesses count as moving data, for running a floppy load at
//  Maximum speed: the Q6 and Q7 switches, read or written, with the motor on.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FloppyDataActivityTests)
{
public:

    static constexpr int   kSlot      = 6;
    static constexpr Word  kMotorOff  = 0xC0E8;
    static constexpr Word  kMotorOn   = 0xC0E9;
    static constexpr Word  kPhase0On  = 0xC0E1;
    static constexpr Word  kQ6Low     = 0xC0EC;
    static constexpr Word  kQ6High    = 0xC0ED;
    static constexpr Word  kQ7High    = 0xC0EF;


    //  A SmartPort chain that has the IWM, as a hard drive on the //c's port
    //  does while the guest talks to it.
    class SmartPortHook : public IDiskPortHook
    {
    public:
        bool  OnIwmAccess        (int, bool, Byte, Byte &) override { return true; }
        bool  AreFloppiesEnabled() const override                   { return false; }
    };


    TEST_METHOD (ReadOfTheLatchWithTheMotorOnCounts)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsTrue  (controller->ConsumeDataActivity());
        Assert::IsFalse (controller->ConsumeDataActivity(), L"the flag clears once read");
    }


    TEST_METHOD (WriteThroughTheLatchCounts)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        controller->Write (kMotorOn, 0);
        controller->Write (kQ7High, 0);
        controller->Write (kQ6High, 0xFF);

        Assert::IsTrue (controller->ConsumeDataActivity());
    }


    TEST_METHOD (MotorOnWithNoDataAccessDoesNotCount)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        controller->Write (kMotorOn, 0);
        (void) controller->Read (kPhase0On);
        controller->Tick (Disk2CardSequencer::kMotorSpindownCycles);

        Assert::IsFalse (controller->ConsumeDataActivity(), L"a program playing music with the drive running");
    }


    TEST_METHOD (LatchReadWithTheMotorOffDoesNotCount)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        (void) controller->Read (kQ6Low);
        controller->Write (kMotorOff, 0);

        Assert::IsFalse (controller->ConsumeDataActivity());
    }


    TEST_METHOD (RealSpeedDriveDoesNotCount)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        controller->SetRealSpeed (0, true);
        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsFalse (controller->ConsumeDataActivity());
    }


    TEST_METHOD (IwmReadOfTheInternalDriveCounts)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        controller->SetIwmMode (true);
        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsTrue (controller->ConsumeDataActivity(), L"the //c's 5.25-inch drive");
    }


    TEST_METHOD (IwmTrafficToASmartPortDeviceDoesNotCount)
    {
        auto           controller = std::make_unique<Disk2Controller> (kSlot);
        SmartPortHook  hook;



        controller->SetIwmMode (true);
        controller->SetPortHook (&hook);
        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsFalse (controller->ConsumeDataActivity(), L"a SmartPort hard drive on the same IWM");
    }
};
