#include "Pch.h"

#include "AssetBootstrap.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "MachineIdle.h"
#include "TestMachine.h"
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
//  The stock ProDOS 2.4.3 disk, with CASSONSC.SYSTEM installed, boots to
//  BASIC. BASIC's CREATE command makes ProDOS read the clock: on a //e or //c
//  with the no-slot clock, the date and time in the ProDOS global page are the
//  clock's. Without the clock, MACHID indicates no clock and the date is zero.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NoSlotClockBootTests)
{
public:

    static constexpr int           kSlot6       = 6;
    static constexpr int           kDrive1      = 0;
    static constexpr uint64_t      kBootCycles  = 80'000'000ULL;
    static constexpr const char *  kpszBanner   = "PRODOS BASIC";
    static constexpr const char *  kpszCreate   = "CREATE CLOCKTEST";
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


    //  Boots the mounted disk, then types CREATE at BASIC's prompt.
    static void BootAndCreate (TestMachine & machine)
    {
        std::vector<std::string>  rows;
        uint64_t                  ran  = 0;



        GuestSession::StartFromPowerOn (machine);
        ran = MachineIdle::RunUntilIdle (machine, kBootCycles);
        IGNORE_RETURN_VALUE (ran, 0);

        GuestSession::CollectRows (machine, rows);

        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }

        Assert::IsTrue (GuestSession::AnyRowContains (rows, kpszBanner), L"CASSONSC.SYSTEM ran BASIC.SYSTEM");

        rows = GuestSession::TypeAndCollect (machine, kpszCreate);
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "ERROR"), L"BASIC created the file");
    }


    static void BootFrom140K (TestMachine & machine)
    {
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "prodos.dsk", DiskFormat::Dsk, Make140K()));
        BootAndCreate (machine);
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


    static void AssertDatedOn140K (const char * machineId)
    {
        TestMachine    machine (machineId);
        NoSlotClock  * clock = machine.GetMmu()->GetNoSlotClock();



        Assert::IsNotNull (clock, L"the machine has a no-slot clock");
        clock->SetTimeSource ([] () { return MakeFixedTime(); });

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


    TEST_METHOD (Apple2eWithClockOff_BootsToBasicWithoutAClock)
    {
        TestMachine  machine ("Apple2eEnhanced", [] (MachineConfig & config) { config.noSlotClock = false; });



        Assert::IsNull (machine.GetMmu()->GetNoSlotClock(), L"the machine has no clock");

        BootFrom140K (machine);
        AssertNoClock (machine);
    }
};
