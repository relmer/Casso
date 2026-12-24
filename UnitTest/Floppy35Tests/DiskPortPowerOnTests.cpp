#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/TestMachine.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPowerOnTests
//
//  The //c and //c Plus from power-on with nothing to boot: the ROM's probe of
//  the disk port ends, and the 3.5-inch drives' motors stop.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskPortPowerOnTests)
{
public:

    static constexpr const char *  kDiskPath   = "C:\\disks\\800k.po";
    static constexpr const char *  kNoBootDisk = "UNABLE TO FIND A BOOTABLE DISK";
    static constexpr uint64_t      kStartCap   = 3'000'000ULL;
    static constexpr uint64_t      kBootCap    = 80'000'000ULL;
    static constexpr size_t        kBlocks800K = 1600;


    //  A //C WITH A WRITE-PROTECTED DISK IN DRIVE 2 starts at once. At power-on
    //  the ROM selects drive 2 and reads the IWM's sense line; with it high,
    //  as a write-protected disk sets it, the ROM's SmartPort probe writes the
    //  bus and polls the HANDSHAKE register for each byte.
    TEST_METHOD (Apple2c_WithAProtectedDiskInDriveTwo_GetsPastTheSmartPortProbe)
    {
        TestMachine        machine ("Apple2c");
        std::vector<Byte>  blank   (NibbleFormat::kImageByteSize, 0);



        Assert::IsNull (machine.GetRefs().apple2cSmartPort, L"no chain on the disk port");
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "boot.dsk",   DiskFormat::Dsk, blank));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "second.dsk", DiskFormat::Dsk, blank));
        machine.GetDiskStore().GetImage (6, 1)->SetUserWriteProtected (true);

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, "Apple", kStartCap, L"the banner is on the screen after power-on");
    }


    //  A //C PLUS POWER CYCLED AGAIN after running a while starts at once. The
    //  power cycle zeroes the Apple's cycle count, and the disk port's clock,
    //  which follows that count, advances from its time at the power cycle.
    TEST_METHOD (Apple2cPlus_SecondPowerCycleStartsAtOnce)
    {
        //  The first run is longer than the second's cap, so a clock that stops
        //  until the count is back where it was fails the second.
        constexpr uint64_t  kRanFirst  = 2'000'000ULL;
        constexpr uint64_t  kSecondCap = 1'500'000ULL;

        TestMachine  machine ("Apple2cPlus");



        machine.PowerCycle();
        GuestRun::RunUntilText (machine, "Apple", kStartCap, L"the banner is on the screen after the first power-on");

        machine.GetRunner().RunCycles (kRanFirst);
        machine.PowerCycle();

        GuestRun::RunUntilText (machine, "Apple", kSecondCap, L"and as soon after the second");
    }


    //  A //C PLUS WITH NO DISK IS QUIET after ROM 05 reports that it can't find
    //  a bootable disk: the motor-on commands of its startup don't turn an
    //  empty drive's spindle, so the motors are stopped and there is no motor
    //  sound.
    TEST_METHOD (Apple2cPlus_EmptyDrivesStayStopped)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  ports (2);
        bool                     wasInternalOn = false;
        bool                     wasExternalOn = false;



        ports[0].name   = "internal";
        ports[0].device = kpszApple35DriveDevice;
        ports[1].name   = "disk";
        ports[1].chain.resize (1);
        ports[1].chain[0].device = kpszApple35DriveDevice;

        TestMachine            machine ("Apple2cPlus", ports, io);
        Apple2cPlusDiskPort  & port = *machine.GetRefs().apple2cPlusDiskPort;

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);

        GuestRun::RunUntil (machine, [&] ()
        {
            wasInternalOn = wasInternalOn || port.GetInternalDrive().IsMotorOn();
            wasExternalOn = wasExternalOn || port.GetExternalDrive (0).IsMotorOn();

            return GuestRun::IsOnScreen (machine, kNoBootDisk);
        }, kBootCap, L"ROM 05 reports that there is no bootable disk", GuestRun::kTextSliceCycles);

        Assert::IsFalse (wasInternalOn, L"the internal drive's motor didn't turn");
        Assert::IsFalse (wasExternalOn, L"the Apple 3.5 Drive's motor didn't turn");
    }


    //  EACH 3.5-INCH DISK HAS ITS PLACE in the machine's configuration, where
    //  the settings have its file.
    TEST_METHOD (Apple2cPlus_StartupDisksHaveTheirPlacesInTheConfiguration)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  ports (2);
        PortConfig               external;
        PortConfig               uniDisk;



        for (const char * path : { "C:\\disks\\a.po", "C:\\disks\\b.po" })
        {
            io.files[path]  = std::vector<Byte> (kBlocks800K * BlockDeviceMedia::kBlockBytes, 0);
            io.stamps[path] = FileStamp { io.files[path].size(), 1 };
        }

        external.device = kpszApple35DriveDevice;
        uniDisk.device  = kpszUniDisk35Device;
        uniDisk.image   = "C:\\disks\\b.po";
        ports[0].name   = "internal";
        ports[0].device = kpszApple35DriveDevice;
        ports[0].image  = "C:\\disks\\a.po";
        ports[1].name   = "disk";
        ports[1].chain  = { external, uniDisk };

        TestMachine                         machine  ("Apple2cPlus", ports, io);
        const std::vector<StartupFloppy>  & floppies = machine.GetRefs().startupFloppies;

        Assert::AreEqual<size_t> (2, floppies.size());

        Assert::AreEqual         (0, floppies[0].drive);
        Assert::AreEqual         (std::string ("internal"), floppies[0].portName);

        Assert::AreEqual         (2, floppies[1].drive);
        Assert::AreEqual<size_t> (1, floppies[1].port);
        Assert::AreEqual         (std::string ("disk"), floppies[1].portName);
    }


    //  A //C PLUS'S INTERNAL DRIVE STOPS after ROM 05 reads a disk that isn't
    //  bootable: ROM 05 disables the drive, and a disabled drive's motor
    //  stops. ROM 05 sends the motor-off command only before an eject.
    TEST_METHOD (Apple2cPlus_InternalDriveStopsAfterANonBootableDisk)
    {
        FakeDiskFileIo           io;
        std::vector<Byte>        blank    (kBlocks800K * BlockDeviceMedia::kBlockBytes, 0);
        std::vector<PortConfig>  ports    (1);
        bool                     wasOn    = false;



        io.files[kDiskPath]  = blank;
        io.stamps[kDiskPath] = FileStamp { blank.size(), 1 };

        ports[0].name   = "internal";
        ports[0].device = kpszApple35DriveDevice;
        ports[0].image  = kDiskPath;

        TestMachine            machine ("Apple2cPlus", ports, io);
        Apple2cPlusDiskPort  & port = *machine.GetRefs().apple2cPlusDiskPort;

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);

        GuestRun::RunUntil (machine, [&] ()
        {
            wasOn = wasOn || port.GetInternalDrive().IsMotorOn();

            return GuestRun::IsOnScreen (machine, kNoBootDisk);
        }, kBootCap, L"ROM 05 reports that the disk isn't bootable", GuestRun::kTextSliceCycles);

        Assert::IsTrue  (wasOn, L"the motor turned while ROM 05 read the disk");
        Assert::IsFalse (port.GetInternalDrive().IsMotorOn(), L"the internal drive's motor is stopped");
    }
};
