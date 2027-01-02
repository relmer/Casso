#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Devices/Floppy35/CycleClock.h"
#include "Devices/Floppy35/Iwm.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/IDiskPort.h"
#include "../Floppy35Tests/FakeFloppyDrive.h"

// Disk2Controller has two DiskImage instances; a stack frame with one
// exceeds the C6262 budget.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortControllerTests
//
//  The //c's Disk II controller with a disk port that has the IWM: the
//  controller's accesses go to the port's IWM, and only a 5.25-inch drive's
//  bytes are added to the controller's access log.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskPortControllerTests)
{
public:

    static constexpr int   kSlot      = 6;
    static constexpr Word  kMotorOn   = 0xC0E9;
    static constexpr Word  kDrive2    = 0xC0EB;
    static constexpr Word  kQ6Low     = 0xC0EC;
    static constexpr Word  kQ6High    = 0xC0ED;
    static constexpr Word  kQ7Low     = 0xC0EE;
    static constexpr Word  kQ7High    = 0xC0EF;
    static constexpr Byte  kMode      = 0x0F;
    static constexpr int   kReads     = 64;
    static constexpr int   kReadGap   = 32;


    //  A disk port whose IWM drives a device that reads 1s, which counts as
    //  a 5.25-inch drive only after a call to SetFloppy (true).
    class FakeDiskPort : public IDiskPort
    {
    public:
        FakeDiskPort()
        {
            m_clock.SetSource (nullptr, kAppleCpuClock);
            m_iwm.AttachDrive (0, &m_device);
            m_iwm.AttachDrive (1, &m_device);
        }

        Iwm         & GetIwm         () override { return m_iwm; }
        CycleClock  & GetClock       () override { return m_clock; }
        Byte          Access         (int offset, bool isWrite, Byte value) override { return m_iwm.Access (offset, isWrite, value, m_clock.GetNowNs()); }
        void          AttachFloppies (IDiskDriveBus &, IDiskDriveBus &) override {}
        bool          IsFloppyDriven() override { return m_isFloppy; }

        void          SetFloppy      (bool isFloppy) { m_isFloppy = isFloppy; }

    private:
        Iwm              m_iwm;
        CycleClock       m_clock;
        FakeFloppyDrive  m_device;
        bool             m_isFloppy = false;
    };


    //  Reads the data register while the port's clock runs, so bytes finish.
    static uint32_t ReadBytes (Disk2Controller & controller, FakeDiskPort & port, bool isFloppy)
    {
        port.SetFloppy (isFloppy);

        controller.Read (kDrive2);
        controller.Read (kMotorOn);
        controller.Read (kQ6Low);
        controller.Read (kQ7Low);

        for (int i = 0; i < kReads; i++)
        {
            port.GetClock().Advance (kReadGap);
            (void) controller.Read (kQ6Low);
        }

        return controller.GetDrive (1).GetAccessLog().GetNibblesTaken (0);
    }


    TEST_METHOD (SmartPortBytesStayOutOfTheFloppyLog)
    {
        auto          controller = std::make_unique<Disk2Controller> (kSlot);
        FakeDiskPort  port;



        controller->SetIwmMode (true);
        controller->SetPort (&port);

        Assert::AreEqual (0u, ReadBytes (*controller, port, false), L"a SmartPort device's bytes");
        Assert::IsFalse  (controller->GetLines().IsMotorOn(), L"SmartPort traffic doesn't run the 5.25-inch motor");
    }


    TEST_METHOD (FloppyBytesReachTheLog)
    {
        auto          controller = std::make_unique<Disk2Controller> (kSlot);
        FakeDiskPort  port;



        controller->SetIwmMode (true);
        controller->SetPort (&port);

        Assert::IsTrue (ReadBytes (*controller, port, true) > 0, L"a 5.25-inch drive's bytes");
    }


    TEST_METHOD (SoftResetClearsThePortsMode)
    {
        auto          controller = std::make_unique<Disk2Controller> (kSlot);
        FakeDiskPort  port;



        controller->SetIwmMode (true);
        controller->SetPort (&port);

        controller->Read  (kQ6High);
        controller->Write (kQ7High, kMode);

        Assert::AreEqual<Byte> (kMode, port.GetIwm().GetMode(), L"the mode goes to the port's IWM");

        controller->SoftReset();

        Assert::AreEqual<Byte> (0, port.GetIwm().GetMode(), L"a reset clears it");
    }
};
