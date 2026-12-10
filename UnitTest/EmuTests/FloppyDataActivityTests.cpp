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


    //  A controller with a blank disk in drive 1, since an empty drive's
    //  reads don't count.
    struct Rig
    {
        std::unique_ptr<DiskImage>        disk;
        std::unique_ptr<Disk2Controller>  controller;
    };


    static Rig MakeRig()
    {
        static constexpr size_t  kDskBytes = 143360;
        Rig                      rig;



        rig.disk       = std::make_unique<DiskImage>();
        rig.controller = std::make_unique<Disk2Controller> (kSlot);

        rig.disk->LoadFromBytes (DiskFormat::Dsk, vector<Byte> (kDskBytes, 0), "blank.dsk");
        rig.controller->SetExternalDisk (0, rig.disk.get());

        return rig;
    }


    TEST_METHOD (EmptyDriveReadsDoNotCount)
    {
        auto  controller = std::make_unique<Disk2Controller> (kSlot);



        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsFalse (controller->ConsumeDataActivity(), L"the boot ROM reads an empty drive while it waits for a disk");
    }


    TEST_METHOD (ReadOfTheLatchWithTheMotorOnCounts)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsTrue  (controller->ConsumeDataActivity());
        Assert::IsFalse (controller->ConsumeDataActivity(), L"the flag clears once read");
    }


    TEST_METHOD (WriteThroughTheLatchCounts)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        controller->Write (kMotorOn, 0);
        controller->Write (kQ7High, 0);
        controller->Write (kQ6High, 0xFF);

        Assert::IsTrue (controller->ConsumeDataActivity());
    }


    TEST_METHOD (MotorOnWithNoDataAccessDoesNotCount)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        controller->Write (kMotorOn, 0);
        (void) controller->Read (kPhase0On);
        controller->Tick (Disk2CardSequencer::kMotorSpindownCycles);

        Assert::IsFalse (controller->ConsumeDataActivity(), L"a program playing music with the drive running");
    }


    TEST_METHOD (LatchReadWithTheMotorOffDoesNotCount)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        (void) controller->Read (kQ6Low);
        controller->Write (kMotorOff, 0);

        Assert::IsFalse (controller->ConsumeDataActivity());
    }


    TEST_METHOD (RealSpeedDriveDoesNotCount)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        controller->SetRealSpeed (0, true);
        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsFalse (controller->ConsumeDataActivity());
    }


    TEST_METHOD (IwmReadOfTheInternalDriveCounts)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        controller->SetIwmMode (true);
        controller->Write (kMotorOn, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsTrue (controller->ConsumeDataActivity(), L"the //c's 5.25-inch drive");
    }

    TEST_METHOD (IwmReadDuringTheMotorOffDelayDoesNotCount)
    {
        Rig     rig        = MakeRig();
        auto &  controller = rig.controller;



        controller->SetIwmMode (true);
        controller->Write (kMotorOn, 0);
        controller->Write (kMotorOff, 0);
        (void) controller->Read (kQ6Low);

        Assert::IsFalse (controller->ConsumeDataActivity(), L"the drive spins for a second after the motor switch goes off");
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
