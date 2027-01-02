#include "Pch.h"

#include "../EmuTests/BootMarker.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/TestMachine.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskMachineTests
//
//  Hard disk images of each size on the cards of a whole machine, and the
//  time the SCSI card takes at power-on before the Disk II in slot 6 starts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HardDiskMachineTests)
{
public:

    static constexpr const char *  kFloppyPath      = "C:\\disks\\140k.po";
    static constexpr const char *  k800KPath        = "C:\\disks\\800k.hdv";
    static constexpr const char *  kTinyPath        = "C:\\disks\\tiny.po";
    static constexpr const char *  kHighDensityPath = "C:\\disks\\1440k.po";
    static constexpr int           kScsiSlot        = 7;
    static constexpr int           kProFileSlot     = 5;
    static constexpr int           kScsiId          = 6;
    static constexpr int           kOtherScsiId     = 5;
    static constexpr size_t        kBlockBytes      = BlockDeviceMedia::kBlockBytes;
    static constexpr size_t        kBlocks800K      = 1600;
    static constexpr size_t        kBlocksTiny      = 64;
    static constexpr size_t        kBlocks1440K     = 2880;


    static void AddFile (FakeDiskFileIo & io, const std::string & path, size_t bytes)
    {
        io.files[path]  = std::vector<Byte> (bytes, 0);
        io.stamps[path] = FileStamp { bytes, 1 };
    }


    static std::vector<PortConfig> MakeScsiPorts (int id, const std::string & image)
    {
        std::vector<PortConfig>  ports (AppleScsiCard::kTargets);



        ports[(size_t) id].device = kpszHd20scDevice;
        ports[(size_t) id].image  = image;

        return ports;
    }


    //  A 140K OR 800K IMAGE DOESN'T MOUNT ON A HARD DISK, on the SCSI card or
    //  the ProFile: the drive is left empty, with the reason in the machine's
    //  media problems.
    TEST_METHOD (HardDisks_RefuseAFloppySizeImage)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  profile (1);
        bool                     saw140  = false;
        bool                     saw800  = false;



        AddFile (io, kFloppyPath, NibbleFormat::kImageByteSize);
        AddFile (io, k800KPath,   kBlocks800K * kBlockBytes);

        profile[0].device = kpszProFile5Device;
        profile[0].image  = k800KPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty,
                              { { kScsiSlot,    kpszAppleScsiCardDevice, MakeScsiPorts (kScsiId, kFloppyPath) },
                                { kProFileSlot, kpszProFileCardDevice,   profile } }, io);

        for (const BlockMediaProblem & problem : machine.GetStorage().GetBlockMediaProblems())
        {
            saw140 = saw140 || problem.text.find (L"SCSI ID 6: The image is a 140K floppy disk image") != std::wstring::npos;
            saw800 = saw800 || problem.text.find (L"ProFile: The image is a 800K floppy disk image") != std::wstring::npos;
        }

        Assert::AreEqual ((size_t) 2, machine.GetStorage().GetBlockMediaProblems().size());
        Assert::IsTrue   (saw140, L"a 140K image on the SCSI card is a media problem");
        Assert::IsTrue   (saw800, L"an 800K image on the ProFile is a media problem");
        Assert::IsFalse  (machine.GetRefs().scsiCards[0]->GetTarget (kScsiId).GetMedia().IsAttached());
        Assert::IsFalse  (machine.GetRefs().proFileCards[0]->GetDrive().GetMedia().IsAttached());
    }


    //  AN IMAGE OF ANY OTHER SIZE MOUNTS ON A HARD DISK: a 64-block volume
    //  and a 1.44 MB one, which no drive Casso models mounts as a floppy.
    TEST_METHOD (HardDisks_MountAnImageOfAnyOtherSize)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  ports = MakeScsiPorts (kScsiId, kTinyPath);



        AddFile (io, kTinyPath,        kBlocksTiny  * kBlockBytes);
        AddFile (io, kHighDensityPath, kBlocks1440K * kBlockBytes);

        ports[kOtherScsiId].device = kpszHd20scDevice;
        ports[kOtherScsiId].image  = kHighDensityPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { kScsiSlot, kpszAppleScsiCardDevice, ports } }, io);

        Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());
        Assert::IsTrue (machine.GetRefs().scsiCards[0]->GetTarget (kScsiId).GetMedia().IsAttached());
        Assert::IsTrue (machine.GetRefs().scsiCards[0]->GetTarget (kOtherScsiId).GetMedia().IsAttached());
    }


    //  Runs an enhanced //e from power-on to the Disk II ROM's first
    //  instruction, and returns the cycles that took.
    static uint64_t RunToTheFloppyRom (FakeDiskFileIo & io, const std::vector<TestMachine::BlockCard> & cards)
    {
        constexpr uint64_t  kCap         = 20'000'000ULL;
        constexpr Word      kDiskRomPage = 0xC600;
        constexpr Word      kPageMask    = 0xFF00;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly, cards, io);
        uint64_t     cycles  = 0;



        machine.PowerCycle();
        machine.GetCpu()->EnableTrace (0);
        GuestSession::StartFromPowerOn (machine);

        while (cycles < kCap && (machine.GetCpu()->GetPC() & kPageMask) != kDiskRomPage)
        {
            cycles += machine.GetRunner().StepOne();
        }

        Logger::WriteMessage (std::format ("{} cycles\n", cycles).c_str());
        Assert::IsTrue (cycles < kCap, L"the Disk II ROM runs");

        return cycles;
    }


    TEST_METHOD (NoCard_TheFloppyStarts)
    {
        FakeDiskFileIo  io;



        RunToTheFloppyRom (io, {});
    }


    TEST_METHOD (ScsiCard_WithNoImage_TheFloppyStarts)
    {
        FakeDiskFileIo  io;



        RunToTheFloppyRom (io, { { kScsiSlot, kpszAppleScsiCardDevice, MakeScsiPorts (kScsiId, "") } });
    }


    TEST_METHOD (ScsiCard_WithABlankHardDisk_TheFloppyStarts)
    {
        FakeDiskFileIo  io;



        AddFile (io, kTinyPath, kBlocksTiny * kBlockBytes);

        RunToTheFloppyRom (io, { { kScsiSlot, kpszAppleScsiCardDevice, MakeScsiPorts (kScsiId, kTinyPath) } });
    }
};
