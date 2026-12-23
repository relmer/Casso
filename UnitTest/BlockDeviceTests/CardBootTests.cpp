#include "Pch.h"

#include "CardBootRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CardBootTests
//
//  The SCSI card's and the ProFile card's firmware on whole machines: each one
//  loads block 0 and starts it, from the boot scan or from PR#n, and the scan
//  goes on to the Disk II with no disk to boot. The block a disk starts with is
//  a small program, so no operating system runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CardBootTests)
{
public:

    static constexpr int  kFloppySlot = 6;


    //  Casso's firmware on the SCSI card boots a disk with no SCSI command.
    TEST_METHOD (CassoFirmware_BootsAHardDisk)
    {
        FakeDiskFileIo  io;



        CardBootRig::AddDisk (io, CardBootRig::MakeMarkerDisk());

        {
            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeScsiCard (CardBootRig::kDiskPath, true) }, io);

            Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());
            Assert::IsTrue (machine.GetRefs().scsiCards[0]->IsCassoFirmware());

            CardBootRig::PowerOn (machine);
            BootMarker::RunUntilBooted (machine, CardBootRig::kBootCap, L"the hard disk boots");

            Assert::IsTrue (machine.GetRefs().scsiCards[0]->GetTarget (CardBootRig::kScsiId).GetCommandLog().empty(), L"no SCSI command ran");
        }
    }


    //  The 5 MB ProFile boots through the card's ROM in slot 5, and a block a
    //  program writes through the ROM's block driver is in the image.
    TEST_METHOD (ProFile_BootsAndWrites)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  disk = CardBootRig::MakeSelfCopyingDisk();
        std::vector<Byte>  zero;
        std::vector<Byte>  copy;



        CardBootRig::AddDisk (io, disk);

        {
            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeProFileCard (kpszProFile5Device) }, io);

            Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());
            Assert::IsTrue (machine.GetRefs().proFileCards[0]->HasFirmware(), L"the card's ROM is in the fixtures");

            CardBootRig::PowerOn (machine);
            GuestRun::RunUntilPc (machine, CardBootRig::kSelfCopyLoop, CardBootRig::kBootCap, L"the driver writes a block and returns with no error");
            Assert::AreEqual (BootMarker::kMarker, machine.GetMemoryBus().ReadByte (BootMarker::kMarkerAddress), L"the disk's program ran to its end");

            AssertSucceeded (machine.GetRefs().proFileCards[0]->GetDrive().GetMedia().Flush());
        }

        zero.assign (disk.begin(), disk.begin() + CardBootRig::kBlockBytes);
        copy.assign (io.files[CardBootRig::kDiskPath].begin() + CardBootRig::kCopyBlock * CardBootRig::kBlockBytes,
                     io.files[CardBootRig::kDiskPath].begin() + (CardBootRig::kCopyBlock + 1) * CardBootRig::kBlockBytes);

        Assert::IsTrue (copy == zero, L"the block the guest wrote is in the image");
        std::copy (zero.begin(), zero.end(), disk.begin() + CardBootRig::kCopyBlock * CardBootRig::kBlockBytes);
        Assert::IsTrue (io.files[CardBootRig::kDiskPath] == disk, L"and it is the only one that changed");
    }


    //  The 10 MB ProFile boots through its ROM, 341-0299-B, whose block count
    //  comes from the driver and not from a table.
    TEST_METHOD (ProFile10_Boots)
    {
        FakeDiskFileIo  io;



        CardBootRig::AddDisk (io, CardBootRig::MakeMarkerDisk());

        {
            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeProFileCard (kpszProFile10Device) }, io);

            Assert::AreEqual (19456u, machine.GetRefs().proFileCards[0]->GetDrive().GetCapacity());

            CardBootRig::PowerOn (machine);
            BootMarker::RunUntilBooted (machine, CardBootRig::kBootCap, L"the 10 MB ProFile boots");
        }
    }


    //  With real timing the ProFile isn't ready at power-on, so the scan goes
    //  on to BASIC, and PR#5 boots it once it is ready. The drive's clock runs
    //  slow here, so its 60 seconds pass in kReadyCycle cycles.
    TEST_METHOD (ProFile_RealTimingBootsWhenReady)
    {
        constexpr uint32_t  kReadySeconds = 60;
        constexpr uint32_t  kClockHz      = 60'000;
        constexpr uint64_t  kReadyCycle   = (uint64_t) kReadySeconds * kClockHz;
        FakeDiskFileIo      io;



        CardBootRig::AddDisk (io, CardBootRig::MakeMarkerDisk());

        {
            TestMachine     machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeProFileCard (kpszProFile5Device, true) }, io);
            ProFileDrive  & drive = machine.GetRefs().proFileCards[0]->GetDrive();

            Assert::IsTrue (drive.IsRealTiming(), L"the config's setting is on the drive");

            drive.SetRealTiming (true, kClockHz, 0);

            CardBootRig::PowerOn       (machine);
            CardBootRig::RunUntilBasic (machine, L"the scan passes over the drive that isn't ready");
            Logger::WriteMessage (std::format ("{} cycles\n", machine.GetCpu()->GetTotalCycles()).c_str());
            Assert::IsTrue (machine.GetCpu()->GetTotalCycles() < kReadyCycle, L"and it isn't ready yet");

            GuestRun::RunUntil (machine, [&machine] () { return machine.GetCpu()->GetTotalCycles() >= kReadyCycle; }, kReadyCycle, L"the drive is ready");
            CardBootRig::TypeBootCommand (machine, CardBootRig::kProFileSlot);
            BootMarker::RunUntilBooted (machine, CardBootRig::kBootCap, L"PR#5 boots the drive once it is ready");
        }
    }


    TEST_METHOD (ProFile_BootsOnTheIIPlus)
    {
        CardBootRig::AssertBootsFromBasic ("Apple2Plus", CardBootRig::MakeProFileCard (kpszProFile5Device));
    }


    TEST_METHOD (ProFile_BootsOnTheIIe)
    {
        CardBootRig::AssertBootsFromBasic ("Apple2e", CardBootRig::MakeProFileCard (kpszProFile5Device));
    }


    TEST_METHOD (ScsiCard_BootsOnTheIIPlus)
    {
        CardBootRig::AssertBootsFromBasic ("Apple2Plus", CardBootRig::MakeScsiCard());
    }


    TEST_METHOD (ScsiCard_BootsOnTheIIe)
    {
        CardBootRig::AssertBootsFromBasic ("Apple2e", CardBootRig::MakeScsiCard());
    }


    //  HardDiskMachineTests has the card with no disk.
    TEST_METHOD (ScsiCard_WithABlankDisk_PassesToTheFloppy)
    {
        FakeDiskFileIo  io;



        CardBootRig::AddDisk (io, std::vector<Byte> (CardBootRig::kDiskBlocks * CardBootRig::kBlockBytes, 0));

        {
            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly, { CardBootRig::MakeScsiCard() }, io);

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kFloppySlot, 0, "a.dsk", DiskFormat::Dsk, BootMarker::MakeDisk (NibbleFormat::kImageByteSize)));

            CardBootRig::PowerOn (machine);
            BootMarker::RunUntilBooted (machine, CardBootRig::kBootCap, L"the floppy boots");
        }
    }


    //  A //e as shipped has no SCSI card, and boots the floppy in slot 6.
    static void AssertBootsTheFloppyAsShipped (const char * modelId)
    {
        TestMachine  machine (modelId);



        Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());
        Assert::IsTrue (machine.GetRefs().scsiCards.empty());

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kFloppySlot, 0, "a.dsk", DiskFormat::Dsk, BootMarker::MakeDisk (NibbleFormat::kImageByteSize)));

        CardBootRig::PowerOn (machine);
        BootMarker::RunUntilBooted (machine, CardBootRig::kBootCap, L"the floppy boots");
    }


    TEST_METHOD (AsShipped_TheIIeBootsTheFloppyWithNoScsiCard)
    {
        AssertBootsTheFloppyAsShipped ("Apple2e");
    }


    TEST_METHOD (AsShipped_TheEnhancedIIeBootsTheFloppyWithNoScsiCard)
    {
        AssertBootsTheFloppyAsShipped ("Apple2eEnhanced");
    }
};



