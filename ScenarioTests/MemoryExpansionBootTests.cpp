#include "Pch.h"

#include "AssetBootstrap.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple2/Common/StockDisk800K.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionGuest
//
//  A machine with a memory expansion card, and whether ProDOS lists its RAM
//  disk.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryExpansionGuest
{
public:

    static constexpr Word          kDevCount    = 0xBF31;
    static constexpr Word          kDevList     = 0xBF32;
    static constexpr size_t        kMaxDevices  = 14;
    static constexpr uint64_t      kBootCycles  = 60'000'000ULL;


    //  A card of `memoryKB` in `slot`.
    static std::function<void (MachineConfig &)> WithCard (int slot, int memoryKB)
    {
        return [slot, memoryKB] (MachineConfig & config)
        {
            SlotConfig  card;



            card.slot     = slot;
            card.device   = kpszMemoryExpansionDevice;
            card.memoryKB = memoryKB;

            std::erase_if (config.slots, [slot] (const SlotConfig & s) { return s.slot == slot; });
            config.slots.push_back (card);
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
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionStockDiskTests
//
//  ProDOS 2.4.3, the stock disk, boots to Bitsy Bye with the RAM disk among
//  its devices. ProDosGuestTests in MachineTests has ProDOS 1.1.1's use of it.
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
            spent += machine.RunCycles (kSlice);

            rows.clear();
            GuestSession::CollectRows (machine, rows);
            isBooted = GuestSession::AnyRowContains (rows, "BITSY");
        }

        MemoryExpansionGuest::AssertRow (rows, "BITSY");
        Assert::IsTrue (MemoryExpansionGuest::IsDeviceListed (machine, 4), L"ProDOS lists the RAM disk");
    }


    TEST_METHOD (Apple2eEnhanced_ProDos24ListsTheRamDisk)
    {
        TestMachine  machine ("Apple2eEnhanced", MemoryExpansionGuest::WithCard (4, 1024));



        AssertStockDiskListsTheRamDisk (machine);
    }
};
