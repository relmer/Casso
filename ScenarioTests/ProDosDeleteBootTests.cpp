#include "Pch.h"

#include "AssetBootstrap.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/StockDisk800K.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosDeleteBootTests
//
//  The stock ProDOS 2.4.3 disk boots after a file is deleted from its volume
//  directory. QUIT.SYSTEM starts Bitsy Bye, so without it ProDOS runs the next
//  system file, BASIC.SYSTEM.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProDosDeleteBootTests)
{
public:

    static constexpr int           kSlot6      = 6;
    static constexpr int           kDrive1     = 0;
    static constexpr uint64_t      kBootCycles = 80'000'000ULL;
    static constexpr const char *  kpszBanner  = "PRODOS BASIC";


    //  The stock disk in DOS sector order.
    static std::vector<Byte> LoadStockDisk()
    {
        std::wstring       path;
        std::string        error;
        std::ifstream      file;
        std::vector<Byte>  bytes;
        std::vector<Byte>  image;



        AssertSucceeded (AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::ProDos243Disk, path, error));

        file.open (std::filesystem::path (path), std::ios::binary);
        Assert::IsTrue (file.is_open(), L"ProDOS 2.4.3 is on this machine");
        bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());

        StockDisk800K::ToDosOrder (bytes, image);

        return image;
    }


    static void AssertBootsToBasic (const std::vector<Byte> & image)
    {
        TestMachine               machine ("Apple2eEnhanced");
        std::vector<std::string>  rows;
        uint64_t                  ran      = 0;
        bool                      isBooted = false;



        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "prodos.dsk", DiskFormat::Dsk, image));

        GuestSession::StartFromPowerOn (machine);
        ran = MachineIdle::RunUntilIdle (machine, kBootCycles);
        IGNORE_RETURN_VALUE (ran, 0);

        GuestSession::CollectRows (machine, rows);

        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }

        isBooted = GuestSession::AnyRowContains (rows, kpszBanner);
        Assert::IsTrue (isBooted, L"the disk boots to BASIC.SYSTEM");
    }


    TEST_METHOD (StockDisk_BootsAfterQuitSystemIsDeleted)
    {
        std::vector<Byte>  image  = LoadStockDisk();
        std::vector<Byte>  result;



        AssertSucceeded (ProDosVolume (image).Delete (FilePath::Parse ("QUIT.SYSTEM"), result));
        AssertBootsToBasic (result);
    }
};
