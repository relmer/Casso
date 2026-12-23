#include "Pch.h"

#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Floppy35BootTests
//
//  Real software on the machines with 3.5-inch drives: DOS 3.3 on a //c Plus's
//  external 5.25-inch drive, and a copy-protected 3.5-inch disk. The tests in
//  UnitTest boot small programs through the same firmware.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Floppy35BootTests)
{
public:

    static constexpr const char *  kDiskPath           = "C:\\disks\\800k.po";
    static constexpr const char *  kpszTrollSportsMath = "TrollSportsMath.woz";


    static bool RunUntilScreenShows (MachineHost & host, const std::string & needle, uint64_t cycleCap)
    {
        constexpr uint64_t  kSlice = 100'000ULL;

        std::vector<std::string>  rows;
        uint64_t                  spent    = 0;
        bool                      onScreen = false;



        while (!onScreen && spent < cycleCap)
        {
            spent += host.GetRunner().RunCycles (kSlice);

            rows.clear();
            GuestSession::CollectRows (host, rows);
            onScreen = GuestSession::AnyRowContains (rows, needle);
        }

        return onScreen;
    }


    static void Attach (FakeDiskFileIo & io, const std::vector<Byte> & image, std::vector<PortConfig> & ports)
    {
        io.files[kDiskPath]  = image;
        io.stamps[kDiskPath] = FileStamp { image.size(), 1 };

        ports.assign (2, PortConfig {});
        ports[0].device = kpszApple35DriveDevice;
        ports[0].image  = kDiskPath;
    }


    //  DOS 3.3 SAVES A PROGRAM to the //c Plus's external 5.25-inch drive and
    //  catalogs it: the accelerator runs the machine at 1 MHz around the
    //  slot 6 accesses, so the write's timing is the //c's.
    TEST_METHOD (Apple2cPlus_SavesToTheExternalFloppy)
    {
        FakeDiskFileIo             io;
        std::vector<PortConfig>    ports (2);
        std::vector<std::string>   rows;



        ports[0].name   = "internal";
        ports[0].device = kpszApple35DriveDevice;
        ports[1].name   = "disk";
        ports[1].chain.resize (1);
        ports[1].chain[0].device = kpszDiskIicDevice;

        TestMachine  machine ("Apple2cPlus", ports, io);

        GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());

        rows = GuestSession::TypeAndCollect (machine, "10 PRINT \"PLUS\"");
        rows = GuestSession::TypeAndCollect (machine, "SAVE CPLUS");

        Assert::IsFalse (GuestSession::AnyRowContains (rows, "ERROR"), L"DOS saves without an error");

        rows = GuestSession::TypeAndCollect (machine, "CATALOG");

        Assert::IsTrue (GuestSession::AnyRowContains (rows, "CPLUS"), L"the catalog lists the program DOS saved");
    }


    //  The hi-res page 1 bytes, hashed: the copy-protected disk draws its
    //  screens on the hi-res page, which the text scraper can't read.
    static uint32_t GetHiResHash (MachineHost & host)
    {
        constexpr Word      kHiResStart = 0x2000;
        constexpr Word      kHiResEnd   = 0x4000;
        constexpr uint32_t  kFnvBasis   = 2166136261u;
        constexpr uint32_t  kFnvPrime   = 16777619u;
        uint32_t            hash        = kFnvBasis;



        for (Word at = kHiResStart; at < kHiResEnd; at++)
        {
            hash = (hash ^ host.GetMemoryBus().ReadByte (at)) * kFnvPrime;
        }

        return hash;
    }


    static bool RunUntilHiResIs (MachineHost & host, uint32_t hash, uint64_t cycleCap)
    {
        constexpr uint64_t  kSlice  = 1'000'000ULL;
        uint64_t            spent   = 0;
        bool                isThere = false;



        while (!isThere && spent < cycleCap)
        {
            spent  += host.GetRunner().RunCycles (kSlice);
            isThere = GetHiResHash (host) == hash;
        }

        return isThere;
    }


    //  A COPY-PROTECTED 800K WOZ DISK, Troll Sports Math (1991), runs past
    //  its protection to the name prompt in the //c Plus's internal drive and
    //  in a UniDisk 3.5 on the //e's interface card. The disk runs only on
    //  those drives and a IIgs: on the 3.5 controller card it falls to the
    //  BASIC prompt with a screen of letters, as it does in MAME's
    //  `superdrive` card. The name prompt's hash is of the screen on MAME's
    //  //c Plus at the same point (validation.md).
    TEST_METHOD (TrollSportsMath_ProtectedWozRunsOnTheDrivesItSupports)
    {
        constexpr uint32_t  kNamePromptHash = 0x35B52330;
        constexpr uint64_t  kRunCap         = 60'000'000ULL;
        std::vector<Byte>   woz             = GuestSession::FindTestDisk (kpszTrollSportsMath);



        Assert::IsFalse (woz.empty(), L"TrollSportsMath.woz is REQUIRED. To get it, run scripts/FetchStockDisks.ps1, which RunTests.ps1 -Scenario also runs");

        {
            FakeDiskFileIo           io;
            std::vector<PortConfig>  ports;
            std::vector<PortConfig>  internal (1);



            Attach (io, woz, ports);
            internal[0].name   = "internal";
            internal[0].device = kpszApple35DriveDevice;
            internal[0].image  = kDiskPath;

            TestMachine  machine ("Apple2cPlus", internal, io);

            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            Assert::IsTrue (RunUntilHiResIs (machine, kNamePromptHash, kRunCap), L"the name prompt, from the //c Plus's internal drive");
        }

        {
            FakeDiskFileIo           io;
            std::vector<PortConfig>  ports;



            Attach (io, woz, ports);
            ports[0].device = kpszUniDisk35Device;

            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 5, kpszLironCardDevice, ports } }, io);

            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            Assert::IsTrue (RunUntilHiResIs (machine, kNamePromptHash, kRunCap), L"the name prompt, from a UniDisk 3.5 on the //e's card");
        }

        {
            FakeDiskFileIo           io;
            std::vector<PortConfig>  ports;



            Attach (io, woz, ports);

            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 5, kpszApple35CardDevice, ports } }, io);

            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            Assert::IsTrue (RunUntilScreenShows (machine, "]", kRunCap), L"on the 3.5 controller card the disk falls to BASIC, as in MAME");
            Assert::IsFalse (GetHiResHash (machine) == kNamePromptHash);
        }
    }
};
