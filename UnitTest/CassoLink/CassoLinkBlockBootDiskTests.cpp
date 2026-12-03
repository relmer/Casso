#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockBootDiskTests
//
//  The universal boot disk for a 3.5-inch drive, booted: on a //c Plus from
//  its internal drive, and on an enhanced //e from a UniDisk on its UniDisk
//  3.5 card. Block 0 loads the universal stage through the slot's block
//  driver, and the stage's title is on the screen.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkBlockBootDiskTests)
{
public:

    static constexpr uint64_t      kBootCycles = 60'000'000;
    static constexpr const char *  kDiskPath   = "link.po";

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

    //  The machine run until it boots, and its title row.
    static std::string  BootAndReadTitle (TestMachine & machine)
    {
        std::string  text;



        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (kBootCycles);

        text = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400)[0];

        return text.substr (0, text.find_last_not_of (' ') + 1);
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

        title = BootAndReadTitle (machine);
        Assert::IsTrue (title.starts_with (std::format ("CASSOLINK LOADER V1.{:02}", LinkProgram::kShimVersion)), TextEncoding::NarrowToWide (title).c_str());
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

        title = BootAndReadTitle (machine);
        Assert::IsTrue (title.starts_with (std::format ("CASSOLINK LOADER V1.{:02}", LinkProgram::kShimVersion)), TextEncoding::NarrowToWide (title).c_str());
    }
};
