#include "Pch.h"

#include "AssetBootstrap.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/StockDisk800K.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionGuest
//
//  The ProDOS Users Disk booted to BASIC with a memory expansion card in the
//  machine, and the checks each machine's tests make: ProDOS lists the RAM
//  disk, a program saved to it loads back and runs, and the program is on it
//  after a reset.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryExpansionGuest
{
public:

    static constexpr Word          kDevCount    = 0xBF31;
    static constexpr Word          kDevList     = 0xBF32;
    static constexpr size_t        kMaxDevices  = 14;
    static constexpr uint64_t      kBootCycles  = 60'000'000ULL;
    static constexpr uint64_t      kResetCycles = 10'000'000ULL;
    static constexpr const char *  kDiskPath    = "C:\\disks\\800k.po";


    //  A card of `memoryKB` in `slot`, and a language card on a ][+, which
    //  ProDOS needs.
    static std::function<void (MachineConfig &)> WithCard (const std::string & machineId, int slot, int memoryKB)
    {
        return [machineId, slot, memoryKB] (MachineConfig & config)
        {
            SlotConfig      card;
            InternalDevice  languageCard;



            card.slot     = slot;
            card.device   = kpszMemoryExpansionDevice;
            card.memoryKB = memoryKB;

            std::erase_if (config.slots, [slot] (const SlotConfig & s) { return s.slot == slot; });
            config.slots.push_back (card);

            if (machineId == "Apple2Plus")
            {
                languageCard.type = kpszLanguageCardDevice;
                config.internalDevices.push_back (languageCard);
            }
        };
    }


    static bool IsDeviceListed (TestMachine & machine, int slot)
    {
        std::vector<Byte>  count = GuestSession::GuestBytesAt (machine, kDevCount, 1);
        std::vector<Byte>  list  = GuestSession::GuestBytesAt (machine, kDevList, kMaxDevices);
        bool               found = false;



        for (size_t i = 0; i <= count[0] && i < list.size(); i++)
        {
            found = found || (list[i] & 0xF0) == slot * 16;
        }

        return found;
    }


    static void Log (const std::vector<std::string> & rows)
    {
        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }
    }


    static void AssertRow (const std::vector<std::string> & rows, const std::string & needle)
    {
        if (!GuestSession::AnyRowContains (rows, needle))
        {
            Log (rows);
        }

        Assert::IsTrue (GuestSession::AnyRowContains (rows, needle), TextEncoding::NarrowToWide (needle).c_str());
    }


    //  Boots the mounted disk to its menu, then to BASIC.
    static void BootToBasic (TestMachine & machine)
    {
        constexpr uint64_t        kSlice = 500'000ULL;
        std::vector<std::string>  rows;
        uint64_t                  spent  = 0;
        bool                      isMenu = false;



        GuestSession::StartFromPowerOn (machine);

        while (!isMenu && spent < kBootCycles)
        {
            spent += machine.GetRunner().RunCycles (kSlice);

            rows.clear();
            GuestSession::CollectRows (machine, rows);
            isMenu = GuestSession::AnyRowContains (rows, "B - APPLESOFT BASIC");
        }

        AssertRow (rows, "B - APPLESOFT BASIC");
        AssertSucceeded (KeystrokeInjector::InjectKey (machine, 'B'));

        rows.clear();
        Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"BASIC.SYSTEM's prompt");
    }


    static void BootFrom140K (TestMachine & machine)
    {
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "users.dsk", DiskFormat::Dsk, GuestSession::RequireProDosUsersDisk()));
        BootToBasic (machine);
    }


    //  At BASIC.SYSTEM's prompt: the volume, its size, and a program saved to
    //  it, before and after a reset.
    static void AssertRamDiskWorks (TestMachine & machine, int slot, int memoryKB)
    {
        std::string               volume = std::format ("/RAM{}", slot);
        std::vector<std::string>  rows;



        Assert::IsTrue (IsDeviceListed (machine, slot), L"ProDOS lists the RAM disk");

        rows = GuestSession::TypeAndCollect (machine, std::format ("CATALOG ,S{},D1", slot));
        AssertRow (rows, volume);
        AssertRow (rows, "BLOCKS FREE:");
        AssertRow (rows, std::format ("TOTAL BLOCKS:{:>5}", memoryKB * 2));

        GuestSession::TypeAndCollect (machine, "NEW");
        GuestSession::TypeAndCollect (machine, "10 PRINT 6*7000");
        GuestSession::TypeAndCollect (machine, "SAVE " + volume + "/FIRST");
        GuestSession::TypeAndCollect (machine, "NEW");

        rows = GuestSession::TypeAndCollect (machine, "RUN " + volume + "/FIRST");
        AssertRow (rows, "42000");

        machine.SoftReset();
        machine.GetRunner().RunCycles (kResetCycles);
        GuestSession::TypeAndCollect (machine, "HOME");
        GuestSession::TypeAndCollect (machine, "NEW");

        rows = GuestSession::TypeAndCollect (machine, "RUN " + volume + "/FIRST");
        AssertRow (rows, "42000");
    }


    static void AssertSlotCardWorks (const std::string & machineId, int slot, int memoryKB)
    {
        TestMachine  machine (machineId, WithCard (machineId, slot, memoryKB));



        BootFrom140K (machine);
        AssertRamDiskWorks (machine, slot, memoryKB);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionBootTests
//
//  Casso's firmware on a ][+ and a //e.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionBootTests)
{
public:

    TEST_METHOD (Apple2Plus_ProDosUsesTheRamDisk)
    {
        MemoryExpansionGuest::AssertSlotCardWorks ("Apple2Plus", 4, 1024);
    }


    TEST_METHOD (Apple2e_ProDosUsesTheRamDisk)
    {
        MemoryExpansionGuest::AssertSlotCardWorks ("Apple2e", 4, 1024);
    }


    //  Above the Disk ][, the boot ROM's scan starts the card first. With
    //  nothing on it to boot, the scan goes on to the disk.
    TEST_METHOD (Apple2eEnhanced_CardInSlot7DoesNotStopTheDiskBoot)
    {
        MemoryExpansionGuest::AssertSlotCardWorks ("Apple2eEnhanced", 7, 512);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionSizeBootTests
//
//  Casso's firmware at the smallest and the largest size.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionSizeBootTests)
{
public:

    TEST_METHOD (Apple2eEnhanced_ProDosUsesA256KRamDisk)
    {
        MemoryExpansionGuest::AssertSlotCardWorks ("Apple2eEnhanced", 5, 256);
    }


    TEST_METHOD (Apple2eEnhanced_ProDosUsesA8MBRamDisk)
    {
        MemoryExpansionGuest::AssertSlotCardWorks ("Apple2eEnhanced", 5, 8192);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionApple2cBootTests
//
//  The firmware in the //c's ROM 4, at each size and with no memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionApple2cBootTests)
{
public:

    static void AssertBuiltInWorks (int memoryKB)
    {
        TestMachine  machine ("Apple2c", TestMachine::Video::Timed, [memoryKB] (MachineConfig & config) { config.memoryExpansionKB = memoryKB; });



        MemoryExpansionGuest::BootFrom140K (machine);
        MemoryExpansionGuest::AssertRamDiskWorks (machine, MemoryExpansionCard::kApple2cSlot, memoryKB);
    }


    TEST_METHOD (Apple2c_ProDosUsesA256KRamDisk)
    {
        AssertBuiltInWorks (256);
    }


    TEST_METHOD (Apple2c_ProDosUsesA512KRamDisk)
    {
        AssertBuiltInWorks (512);
    }


    TEST_METHOD (Apple2c_ProDosUsesA768KRamDisk)
    {
        AssertBuiltInWorks (768);
    }


    TEST_METHOD (Apple2c_ProDosUsesA1024KRamDisk)
    {
        AssertBuiltInWorks (1024);
    }


    TEST_METHOD (Apple2c_WithoutTheMemoryHasNoRamDisk)
    {
        TestMachine               machine ("Apple2c", TestMachine::Video::Timed);
        std::vector<std::string>  rows;



        MemoryExpansionGuest::BootFrom140K (machine);

        rows = GuestSession::TypeAndCollect (machine, "CATALOG ,S4,D1");
        MemoryExpansionGuest::Log (rows);
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "/RAM4"));
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionApple2cPlusBootTests
//
//  The firmware in the //c Plus's ROM 5.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionApple2cPlusBootTests)
{
public:

    TEST_METHOD (Apple2cPlus_ProDosUsesTheRamDisk)
    {
        constexpr int             kMemoryKB = 1024;
        FakeDiskFileIo            io;
        std::vector<Byte>         users     = GuestSession::RequireProDosUsersDisk();
        std::vector<Byte>         proDosOrder (users.size());
        std::vector<Byte>         image;



        for (size_t i = 0; i < users.size(); i++)
        {
            proDosOrder[i] = users[ProDosSkeleton::GetBlockByteOffset ((int) (i / 512), i % 512)];
        }

        AssertSucceeded (StockDisk800K::Build (proDosOrder, image));

        io.files[MemoryExpansionGuest::kDiskPath]  = image;
        io.stamps[MemoryExpansionGuest::kDiskPath] = FileStamp { image.size(), 1 };

        TestMachine  machine ("Apple2cPlus", TestMachine::Slots::AsShipped, {}, io,
                              [] (MachineConfig & config, MachineBuildServices &)
                              {
                                  config.memoryExpansionKB = kMemoryKB;

                                  for (PortConfig & port : config.ports)
                                  {
                                      if (port.name == "internal")
                                      {
                                          port.device = kpszApple35DriveDevice;
                                          port.image  = MemoryExpansionGuest::kDiskPath;
                                      }
                                  }
                              });

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        MemoryExpansionGuest::BootToBasic (machine);
        MemoryExpansionGuest::AssertRamDiskWorks (machine, MemoryExpansionCard::kApple2cSlot, kMemoryKB);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionStockDiskTests
//
//  ProDOS 2.4.3, the stock disk, boots to Bitsy Bye with the RAM disk among
//  its devices.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionStockDiskTests)
{
public:

    static void AssertStockDiskListsTheRamDisk (TestMachine & machine)
    {
        constexpr uint64_t        kSlice   = 500'000ULL;
        std::wstring              path;
        std::string               error;
        std::ifstream             file;
        std::vector<Byte>         bytes;
        std::vector<Byte>         dosOrder;
        std::vector<std::string>  rows;
        uint64_t                  spent    = 0;
        bool                      isBooted = false;



        AssertSucceeded (AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::ProDos243Disk, path, error));

        file.open (std::filesystem::path (path), std::ios::binary);
        Assert::IsTrue (file.is_open(), L"ProDOS 2.4.3 is on this machine");
        bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
        StockDisk800K::ToDosOrder (bytes, dosOrder);

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "prodos.dsk", DiskFormat::Dsk, dosOrder));
        GuestSession::StartFromPowerOn (machine);

        while (!isBooted && spent < MemoryExpansionGuest::kBootCycles)
        {
            spent += machine.GetRunner().RunCycles (kSlice);

            rows.clear();
            GuestSession::CollectRows (machine, rows);
            isBooted = GuestSession::AnyRowContains (rows, "BITSY");
        }

        MemoryExpansionGuest::AssertRow (rows, "BITSY");
        Assert::IsTrue (MemoryExpansionGuest::IsDeviceListed (machine, 4), L"ProDOS lists the RAM disk");
    }


    TEST_METHOD (Apple2eEnhanced_ProDos24ListsTheRamDisk)
    {
        TestMachine  machine ("Apple2eEnhanced", MemoryExpansionGuest::WithCard ("Apple2eEnhanced", 4, 1024));



        AssertStockDiskListsTheRamDisk (machine);
    }


    TEST_METHOD (Apple2c_ProDos24ListsTheRamDisk)
    {
        TestMachine  machine ("Apple2c", [] (MachineConfig & config) { config.memoryExpansionKB = 1024; });



        AssertStockDiskListsTheRamDisk (machine);
    }
};
