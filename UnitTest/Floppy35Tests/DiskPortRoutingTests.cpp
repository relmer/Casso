#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/UniDisk35Drive.h"
#include "FakeFloppyDrive.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortRoutingTests
//
//  Which device each of the IWM's two drives is connected to on the //c's
//  and the //c Plus's disk port, with a UniDisk 3.5 on the chain and a
//  5.25-inch drive after it: the SmartPort bus while it is enabled, and the
//  5.25-inch drive otherwise.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskPortRoutingTests)
{
public:

    static constexpr int       kPhase0Off    = 0x0;
    static constexpr int       kPhase0On     = 0x1;
    static constexpr int       kPhase1Off    = 0x2;
    static constexpr int       kPhase1On     = 0x3;
    static constexpr int       kPhase2Off    = 0x4;
    static constexpr int       kPhase2On     = 0x5;
    static constexpr int       kPhase3Off    = 0x6;
    static constexpr int       kPhase3On     = 0x7;
    static constexpr int       kMotorOff     = 0x8;
    static constexpr int       kMotorOn      = 0x9;
    static constexpr int       kDrive1       = 0xA;
    static constexpr int       kDrive2       = 0xB;
    static constexpr int       kQ6On         = 0xD;
    static constexpr int       kQ7Off        = 0xE;
    static constexpr int       kQ7On         = 0xF;
    static constexpr Byte      kMode         = 0x0F;
    static constexpr Byte      kModeMask     = 0x1F;
    static constexpr uint64_t  kSomeBytes    = 256;
    static constexpr uint64_t  kPastTheDelay = 1'300'000;


    //  A port with a UniDisk 3.5 on its chain and a 5.25-inch drive after
    //  it, on a clock the test moves.
    struct Rig
    {
        uint64_t                                cycles = 0;
        FakeFloppyDrive                         one;
        FakeFloppyDrive                         two;
        std::unique_ptr<Apple2cSmartPort>       apple2c;
        std::unique_ptr<Apple2cPlusDiskPort>    plus;
        IDiskPort                             * port   = nullptr;
        SmartPortHost                         * host   = nullptr;
    };


    static void Build (Rig & rig, bool isPlus)
    {
        if (isPlus)
        {
            rig.plus = std::make_unique<Apple2cPlusDiskPort>();
            rig.plus->SetFloppyCount (Iwm::kDrives);
            rig.port = rig.plus.get();
            rig.host = &rig.plus->GetPort();
        }
        else
        {
            rig.apple2c = std::make_unique<Apple2cSmartPort> (true);
            rig.port    = rig.apple2c.get();
            rig.host    = &rig.apple2c->GetPort();
        }

        rig.host->AddDrive (std::make_unique<UniDisk35Drive>());
        rig.host->SetHostClock (&rig.cycles, &rig.cycles, kAppleCpuClock);
        rig.port->AttachFloppies (rig.one, rig.two);
    }


    static void Touch (Rig & rig, int offset, bool isWrite = false, Byte value = 0)
    {
        (void) rig.port->Access (offset, isWrite, value);
    }


    static void Run (Rig & rig, uint64_t cycles)
    {
        rig.cycles += cycles;
        rig.host->CatchUp();
    }


    //  Drive 2 selected and enabled, with phases 1 and 3 enabling the bus.
    static void EnableTheBus (Rig & rig)
    {
        Touch (rig, kDrive2);
        Touch (rig, kPhase1On);
        Touch (rig, kPhase3On);
        Touch (rig, kMotorOn);
        rig.two.ClearCounts();
    }


    static void CheckBusTrafficLeavesDriveTwoAlone (bool isPlus)
    {
        Rig  rig;



        Build (rig, isPlus);
        EnableTheBus (rig);

        Assert::IsFalse (rig.port->IsFloppyDriven(), L"the bus has the port");

        Touch (rig, kPhase0On);
        Touch (rig, kPhase2On);
        Touch (rig, kQ6On);
        Touch (rig, kQ7On);
        Touch (rig, kQ7On, true, 0xFF);
        Run   (rig, kSomeBytes);
        Touch (rig, kQ7On, true, 0xFF);
        Run   (rig, kSomeBytes);
        Touch (rig, kQ7Off);
        Touch (rig, kPhase0Off);
        Touch (rig, kPhase2Off);

        Assert::AreEqual (0, rig.two.GetWrites(),   L"the cells written go to the bus only");
        Assert::AreEqual (0, rig.two.GetPhaseOns(), L"the bus's phases don't step the head");
        Assert::AreEqual (0, rig.two.GetEnables(),  L"the motor doesn't start");

        Touch (rig, kPhase1Off);

        Assert::IsTrue (rig.port->IsFloppyDriven(), L"with the bus disabled, the 5.25-inch drive has the port");

        Touch (rig, kPhase3Off);

        Assert::AreEqual (0, rig.two.GetPhaseOns(), L"a phase on at the switch doesn't step the head when it goes off");
        Assert::IsTrue   (rig.two.IsEnabled(),      L"the drive is enabled once connected");

        Touch (rig, kPhase0On);

        Assert::AreEqual (1, rig.two.GetPhaseOns(), L"a phase turned on afterward steps the head");
    }


    static void CheckModeWriteReachesBothUses (bool isPlus)
    {
        Rig  rig;



        Build (rig, isPlus);

        Touch (rig, kMotorOn);
        Touch (rig, kMotorOff);
        Run   (rig, kPastTheDelay);

        Touch (rig, kQ6On);
        Touch (rig, kQ7On, true, kMode);
        Touch (rig, kQ7Off);

        Touch (rig, kDrive1);
        Assert::IsTrue (rig.port->IsFloppyDriven(), L"drive 1 is the 5.25-inch drive");
        Assert::AreEqual<Byte> (kMode, rig.port->Access (kQ7Off, false, 0) & kModeMask, L"the 5.25-inch drive's status has the mode");

        EnableTheBus (rig);
        Assert::IsFalse (rig.port->IsFloppyDriven(), L"drive 2 is the bus");
        Assert::AreEqual<Byte> (kMode, rig.port->Access (kQ7Off, false, 0) & kModeMask, L"the bus's status has the mode");
    }


    TEST_METHOD (Apple2c_BusTrafficLeavesTheFloppyAlone)
    {
        CheckBusTrafficLeavesDriveTwoAlone (false);
    }


    TEST_METHOD (Apple2cPlus_BusTrafficLeavesTheFloppyAlone)
    {
        CheckBusTrafficLeavesDriveTwoAlone (true);
    }


    TEST_METHOD (Apple2c_ModeWriteReachesBothUses)
    {
        CheckModeWriteReachesBothUses (false);
    }


    TEST_METHOD (Apple2cPlus_ModeWriteReachesBothUses)
    {
        CheckModeWriteReachesBothUses (true);
    }


    //  On the //c, drive 1 is the built-in drive, and drive 2 the bus with a
    //  UniDisk on the chain; with a 5.25-inch drive after it, only while the
    //  bus is enabled.
    TEST_METHOD (Apple2c_DriveTwoIsTheBusWithAUniDisk)
    {
        FakeFloppyDrive   one;
        FakeFloppyDrive   two;
        Apple2cSmartPort  plain (false);
        Apple2cSmartPort  withFloppy (true);



        plain.GetPort().AddDrive (std::make_unique<UniDisk35Drive>());
        withFloppy.GetPort().AddDrive (std::make_unique<UniDisk35Drive>());
        plain.AttachFloppies (one, two);
        withFloppy.AttachFloppies (one, two);

        (void) plain.Access (kDrive1, false, 0);
        Assert::IsTrue (plain.IsFloppyDriven(), L"drive 1 is the built-in drive");

        (void) plain.Access (kDrive2, false, 0);
        Assert::IsFalse (plain.IsFloppyDriven(), L"drive 2 is the bus");

        (void) withFloppy.Access (kDrive2, false, 0);
        Assert::IsTrue (withFloppy.IsFloppyDriven(), L"the 5.25-inch drive has the port");

        (void) withFloppy.Access (kPhase1On, false, 0);
        (void) withFloppy.Access (kPhase3On, false, 0);
        Assert::IsFalse (withFloppy.IsFloppyDriven(), L"phases 1 and 3 enable the bus");
    }
};
