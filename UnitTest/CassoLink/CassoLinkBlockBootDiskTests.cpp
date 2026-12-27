#include "Pch.h"

#include "../BlockDeviceTests/CardBootRig.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockBootDiskTests
//
//  The universal boot disk for a 3.5-inch drive, booted: on a //c Plus from
//  its internal drive, and on an enhanced //e from a UniDisk on its UniDisk
//  3.5 card. Block 0 loads the universal stage through the slot's block
//  driver, and the stage's title is on the screen. The 140K disk, in ProDOS
//  block order, boots on an enhanced //e from a SCSI card.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkBlockBootDiskTests)
{
public:

    static constexpr uint64_t      kBootCycles   = 60'000'000;     // the most a boot can take
    static constexpr uint64_t      kSliceCycles  = 500'000;
    static constexpr uint64_t      kSettleCycles = 2'000'000;
    static constexpr const char *  kDiskPath     = "link.po";

    static std::vector<Byte>  MakeDisk()
    {
        std::vector<Byte>  disk;
        LinkShimOptions    options;



        AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk));

        return disk;
    }

    static void  AddFile (FakeDiskFileIo & io, const std::vector<Byte> & image)
    {
        io.files[kDiskPath]  = image;
        io.stamps[kDiskPath] = FileStamp { image.size(), 1 };
    }

    static std::string  GetTitle()
    {
        return std::format ("CASSOLINK LOADER V1.{:02}", LinkProgram::kShimVersion);
    }

    static std::string  ReadTopRow (TestMachine & machine)
    {
        std::string  text = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400)[0];



        return text.substr (0, text.find_last_not_of (' ') + 1);
    }

    //  The machine run until the title is on its top row, or for kBootCycles,
    //  and the row kSettleCycles later. A title that is drawn and then erased
    //  isn't a boot.
    static std::string  BootAndReadTopRow (TestMachine & machine)
    {
        uint64_t  cycles = 0;



        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);

        while (cycles < kBootCycles && !ReadTopRow (machine).starts_with (GetTitle()))
        {
            machine.RunCycles (kSliceCycles);
            cycles += kSliceCycles;
        }

        machine.RunCycles (kSettleCycles);

        return ReadTopRow (machine);
    }



    TEST_METHOD (TheBlockDisk_BootsTheUniversalStage_OnAnApple2cPlus)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  ports (1);
        std::string              title;



        AddFile (io, MakeDisk());

        ports[0].name   = "internal";
        ports[0].device = kpszApple35DriveDevice;
        ports[0].image  = kDiskPath;

        TestMachine  machine ("Apple2cPlus", ports, io);

        title = BootAndReadTopRow (machine);
        Assert::IsTrue (title.starts_with (GetTitle()), TextEncoding::NarrowToWide (title).c_str());
    }



    TEST_METHOD (TheBlockDisk_BootsTheUniversalStage_FromAUniDisk)
    {
        FakeDiskFileIo          io;
        TestMachine::BlockCard  card;
        std::string             title;



        AddFile (io, MakeDisk());

        card.slot   = 5;
        card.device = kpszLironCardDevice;
        card.ports.assign (1, PortConfig {});
        card.ports[0].device = kpszUniDisk35Device;
        card.ports[0].image  = kDiskPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);

        title = BootAndReadTopRow (machine);
        Assert::IsTrue (title.starts_with (GetTitle()), TextEncoding::NarrowToWide (title).c_str());
    }



    //  The disk that boots from a Disk II, in a .po file on a block device.
    TEST_METHOD (The140KDisk_InBlockOrder_BootsTheUniversalStage_FromAScsiCard)
    {
        FakeDiskFileIo     io;
        LinkShimOptions    options;
        std::vector<Byte>  disk;
        std::vector<Byte>  blocks;
        std::string        title;



        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Po, 0, false, 0, disk, blocks));
        CardBootRig::AddDisk (io, blocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeScsiCard ("") }, io);

        CardBootRig::AttachToScsiDrive (machine, io);

        title = BootAndReadTopRow (machine);
        Assert::IsTrue (title.starts_with (GetTitle()), TextEncoding::NarrowToWide (title).c_str());
    }
};
