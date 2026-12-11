#include "Pch.h"

#include "AssetBootstrap.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Machines/Apple2/Common/StockDisk800K.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NoSlotClockBootTests
//
//  The stock ProDOS 2.4.3 disk, with CASSONSC.SYSTEM installed, boots to Bitsy
//  Bye, the program it boots to without the driver. ProDOS reads the clock on
//  each MLI call, so on a //e or //c with the no-slot clock, the date and time
//  in the ProDOS global page are the clock's. Without the clock, MACHID doesn't indicate a clock and the date is zero.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NoSlotClockBootTests)
{
public:

    static constexpr int           kSlot6       = 6;
    static constexpr int           kDrive1      = 0;
    static constexpr uint64_t      kBootCycles  = 80'000'000ULL;
    static constexpr const char *  kpszDiskPath = "C:\\disks\\800k.po";
    static constexpr const char *  kpszBanner   = "BITSY";
    static constexpr Word          kDateTime    = 0xBF90;
    static constexpr Word          kMachId      = 0xBF98;
    static constexpr int           kClockBit    = 0x01;

    //  2026-12-09 14:37 as ProDOS stores it: (year << 9) | (month << 5) | day,
    //  then the minute and the hour.
    static constexpr int           kDateLo      = 0x89;
    static constexpr int           kDateHi      = 0x35;
    static constexpr int           kTimeLo      = 37;
    static constexpr int           kTimeHi      = 14;


    static HostTime MakeFixedTime()
    {
        HostTime  time;



        time.year   = 2026;
        time.month  = 12;
        time.day    = 9;
        time.hour   = 14;
        time.minute = 37;
        time.second = 5;

        return time;
    }


    //  The stock disk's file, which is in ProDOS sector order.
    static std::vector<Byte> LoadStockDisk()
    {
        std::wstring       path;
        std::string        error;
        std::ifstream      file;
        std::vector<Byte>  bytes;



        AssertSucceeded (AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::ProDos243Disk, path, error));

        file.open (std::filesystem::path (path), std::ios::binary);
        Assert::IsTrue (file.is_open(), L"ProDOS 2.4.3 is on this machine");
        bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());

        return bytes;
    }


    //  The 140K stock disk with the driver, in DOS sector order.
    static std::vector<Byte> Make140K()
    {
        std::vector<Byte>  image;



        StockDisk800K::ToDosOrder (LoadStockDisk(), image);
        AssertSucceeded (CassoNscInstaller::Install (image));

        return image;
    }


    //  The 800K stock disk with the driver, for the //c Plus's internal drive.
    static std::vector<Byte> Make800K()
    {
        std::vector<Byte>  image;



        AssertSucceeded (StockDisk800K::Build (LoadStockDisk(), image));
        AssertSucceeded (CassoNscInstaller::Install (image));

        return image;
    }


    //  Boots the mounted disk to Bitsy Bye. The video
    //  timing makes an unmapped I/O read return the scanned screen byte, as
    //  on hardware: ProDOS's probe for a //c memory card waits on one.
    static void BootToMenu (TestMachine & machine)
    {
        std::vector<std::string>  rows;
        uint64_t                  ran  = 0;



        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());

        GuestSession::StartFromPowerOn (machine);
        ran = MachineIdle::RunUntilIdle (machine, kBootCycles);
        IGNORE_RETURN_VALUE (ran, 0);

        GuestSession::CollectRows (machine, rows);

        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }

        Assert::IsTrue (GuestSession::AnyRowContains (rows, kpszBanner), L"CASSONSC.SYSTEM ran the next system file");
    }


    static void BootFrom140K (TestMachine & machine)
    {
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "prodos.dsk", DiskFormat::Dsk, Make140K()));
        BootToMenu (machine);
    }


    static void AssertClockDate (TestMachine & machine)
    {
        std::vector<Byte>  date   = GuestSession::GuestBytesAt (machine, kDateTime, 4);
        std::vector<Byte>  machId = GuestSession::GuestBytesAt (machine, kMachId, 1);



        Assert::AreEqual (kClockBit, machId[0] & kClockBit, L"MACHID indicates a clock");
        Assert::AreEqual (kDateLo,   (int) date[0],         L"DATELO is the clock's");
        Assert::AreEqual (kDateHi,   (int) date[1],         L"DATEHI is the clock's");
        Assert::AreEqual (kTimeLo,   (int) date[2],         L"TIMELO is the clock's minute");
        Assert::AreEqual (kTimeHi,   (int) date[3],         L"TIMEHI is the clock's hour");
    }


    static void AssertNoClock (TestMachine & machine)
    {
        std::vector<Byte>  date   = GuestSession::GuestBytesAt (machine, kDateTime, 4);
        std::vector<Byte>  machId = GuestSession::GuestBytesAt (machine, kMachId, 1);



        Assert::AreEqual (0, machId[0] & kClockBit,         L"MACHID indicates no clock");
        Assert::AreEqual (0, (int) date[0] | (int) date[1], L"the date is zero");
    }


    static void SetFixedTime (TestMachine & machine)
    {
        NoSlotClock  * clock = machine.GetMmu()->GetNoSlotClock();



        Assert::IsNotNull (clock, L"the machine has a no-slot clock");
        clock->SetTimeSource ([] () { return MakeFixedTime(); });
    }


    static void AssertDatedOn140K (const char * machineId)
    {
        TestMachine  machine (machineId);



        SetFixedTime (machine);
        BootFrom140K (machine);
        AssertClockDate (machine);
    }


    TEST_METHOD (Apple2e_ProDosReadsTheClock)
    {
        AssertDatedOn140K ("Apple2e");
    }


    TEST_METHOD (Apple2eEnhanced_ProDosReadsTheClock)
    {
        AssertDatedOn140K ("Apple2eEnhanced");
    }


    TEST_METHOD (Apple2c_ProDosReadsTheClock)
    {
        AssertDatedOn140K ("Apple2c");
    }


    TEST_METHOD (Apple2cPlus_ProDosReadsTheClock)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  internal (1);
        std::vector<Byte>        image = Make800K();



        io.files[kpszDiskPath]  = image;
        io.stamps[kpszDiskPath] = FileStamp { image.size(), 1 };

        internal[0].name   = "internal";
        internal[0].device = kpszApple35DriveDevice;
        internal[0].image  = kpszDiskPath;

        {
            TestMachine  machine ("Apple2cPlus", internal, io);



            SetFixedTime (machine);
            machine.PowerCycle();
            BootToMenu (machine);
            AssertClockDate (machine);
        }
    }


    //  The ProDOS 1.0.1 User's Disk with the driver boots to its STARTUP menu.
    //  ProDOS calls the clock driver on each MLI call, so the menu's file
    //  calls put the clock's date in the global page.
    static void AssertUsersDiskDated (const char * machineId)
    {
        TestMachine        machine (machineId);
        std::vector<Byte>  image   = GuestSession::RequireProDosUsersDisk();
        uint64_t           ran     = 0;



        AssertSucceeded (CassoNscInstaller::Install (image));

        SetFixedTime (machine);
        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "users.dsk", DiskFormat::Dsk, image));

        GuestSession::StartFromPowerOn (machine);
        ran = MachineIdle::RunUntilIdle (machine, kBootCycles);
        IGNORE_RETURN_VALUE (ran, 0);

        AssertClockDate (machine);
    }


    TEST_METHOD (Apple2e_UsersDisk_ProDosReadsTheClock)
    {
        AssertUsersDiskDated ("Apple2eEnhanced");
    }


    TEST_METHOD (Apple2c_UsersDisk_ProDosReadsTheClock)
    {
        AssertUsersDiskDated ("Apple2c");
    }


    TEST_METHOD (Apple2PlusWithLanguageCard_BootsWithoutAClock)
    {
        TestMachine  machine ("Apple2Plus", [] (MachineConfig & config)
                              {
                                  InternalDevice  lc;

                                  lc.type = kpszLanguageCardDevice;
                                  config.internalDevices.push_back (lc);
                              });



        BootFrom140K (machine);
        AssertNoClock (machine);
    }


    TEST_METHOD (Apple2eWithClockOff_BootsWithoutAClock)
    {
        TestMachine  machine ("Apple2eEnhanced", [] (MachineConfig & config) { config.noSlotClock = false; });



        Assert::IsNull (machine.GetMmu()->GetNoSlotClock(), L"the machine has no clock");

        BootFrom140K (machine);
        AssertNoClock (machine);
    }
};