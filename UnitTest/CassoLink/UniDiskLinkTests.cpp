#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BlockLinkRig.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/Floppy35/UniDisk35Drive.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Shell/MachineRefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UniDiskLinkTests
//
//  The block module on an emulated //c with a UniDisk 3.5 on its disk port:
//  the unit listed with its size and volume, its blocks read, written and
//  verified on the Apple, and its disk ejected and inserted. The disk is
//  UniDiskLinkRig's, a ProDOS volume with random bytes in its free blocks.
//  One test has nothing on the disk port, right after a floppy read.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UniDiskLinkTests)
{
public:

    static constexpr size_t        kBlock      = BlockLinkRig::kBlock;
    static constexpr uint32_t      kBlocks     = BlockLinkRig::kBlocks800K;
    static constexpr const char *  kVolume     = "LINKDISK";
    static constexpr Byte          kKind35Disk = 1;



    static std::vector<Byte>  MakeDisk() { return BlockLinkRig::MakeVolume (kVolume, true); }



    static Sony35Drive &  GetMechanism (UniDiskLinkRig & rig)
    {
        return rig.machine->GetRefs().apple2cSmartPort->GetPort().GetDrive (0).GetMechanism();
    }



    //  The disk ejected, and the machine run until the mechanism has no disk.
    static void  Eject (UniDiskLinkRig & rig, const CassoLinkBlockDevice & device)
    {
        CassoLinkStatus  status;



        AssertSucceeded (rig.host->EjectDisk (device, status));
        Assert::AreEqual ((Byte) 0, status.error);

        for (int i = 0; i < 100 && GetMechanism (rig).HasDisk(); i++)
        {
            rig.machine->GetRunner().RunCycles (SteppedByteStream::kStepCycles);
        }

        Assert::IsFalse (GetMechanism (rig).HasDisk(), L"The CONTROL call ejects the disk");
    }



    TEST_METHOD (TheUniDisk_IsListedWithItsSizeAndVolume)
    {
        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);



        Assert::AreEqual ((Byte) BlockLinkRig::kUniDiskSlot, device.slot);
        Assert::AreEqual ((Byte) 1, device.unit);
        Assert::IsTrue   (device.isSmartPort);
        Assert::AreEqual (kBlocks, device.blocks);
        Assert::AreEqual (kKind35Disk, device.kind);
        Assert::AreEqual (std::string (kVolume), device.volume);
        Assert::AreEqual ((Byte) 19, device.runBlocks);
    }



    TEST_METHOD (Eject_EjectsTheDisk_AndItsReadsFailWithNoDisk)
    {
        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>     data;
        CassoLinkStatus       status;



        Eject (rig, device);

        AssertSucceeded (rig.host->ReadBlocks (device, 0, 1, false, data, status));
        Assert::AreEqual (CassoLinkHost::kBlockOffline, status.error);
    }



    //  The first unit is one the SmartPort doesn't have, whose STATUS fails,
    //  and the second is the UniDisk, empty until its disk is inserted. A
    //  key is pressed if the disk isn't found, so that the wait ends.
    TEST_METHOD (WaitForADiskOrAKey_EndsWhenADiskIsInsertedInTheSecondUnit)
    {
        static constexpr int  kInsertStep = 5;
        static constexpr int  kKeyStep    = 2000;

        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);
        CassoLinkBlockDevice  absent = device;
        Byte                  key    = 0;
        Byte                  unit   = 0;
        int                   step   = 0;



        absent.unit = 2;
        Eject (rig, device);

        rig.stream->SetStepHook ([&rig, &step] ()
        {
            std::wstring  error;

            step++;

            if (step == kInsertStep)
            {
                AssertSucceeded (GetMechanism (rig).Insert (rig.io, BlockLinkRig::kDiskPath, {}, error));
            }

            if (step == kKeyStep)
            {
                rig.machine->GetRefs().iieKeyboard->PressKey (' ');
            }
        });

        AssertSucceeded (rig.host->WaitForDiskOrKey ({ absent, device }, { "Put in a disk" }, key, unit));

        Assert::AreEqual ((Byte) 2, unit);
        Assert::AreEqual (CassoLinkCodec::kKeyNone, key);
    }



    //  A request longer than the module's run is read in runs, and its blocks
    //  are the disk's, in order.
    static void  AssertSeveralRunsRead (bool isVerified)
    {
        static constexpr uint32_t  kFirst = 740;     // across the end of track 32
        static constexpr Byte      kCount = 21;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      data;
        CassoLinkStatus        status;



        Assert::IsTrue  (kCount > device.runBlocks, L"the request is longer than a run");
        AssertSucceeded (rig.host->ReadBlocks (device, kFirst, kCount, isVerified, data, status));

        Assert::AreEqual ((Byte) 0, status.error);
        Assert::AreEqual (kCount, status.done);
        Assert::IsTrue   (data.size() == kCount * kBlock && std::equal (data.begin(), data.end(), disk.begin() + (ptrdiff_t) (kFirst * kBlock)));
    }

    TEST_METHOD (ARequestOfSeveralRuns_IsReadAsTheDiskHasIt)           { AssertSeveralRunsRead (false); }
    TEST_METHOD (ARequestOfSeveralRuns_Verified_IsReadAsTheDiskHasIt)  { AssertSeveralRunsRead (true);  }

    //  A read past the disk's end fails at its first block past the end,
    //  after the blocks before it in the run are sent.
    TEST_METHOD (ABlockThatFailsInARun_EndsTheReadAfterTheBlocksBeforeIt)
    {
        static constexpr uint32_t  kFirst = kBlocks - 1;
        static constexpr Byte      kCount = 2;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      data;
        CassoLinkStatus        status;



        AssertSucceeded (rig.host->ReadBlocks (device, kFirst, kCount, false, data, status));

        Assert::AreNotEqual ((Byte) 0, status.error);
        Assert::AreEqual    ((Byte) 1, status.done);
        Assert::IsTrue      (data.size() == kBlock && std::equal (data.begin(), data.end(), disk.begin() + (ptrdiff_t) (kFirst * kBlock)));
    }



    //  A //c with no memory card, right after a floppy read, as a session
    //  lists its block devices: the list is empty, and the RAM disk firmware
    //  in slot 4 isn't called. The floppy's motor runs on after the read,
    //  and the SmartPort firmware in slot 5 loops until it stops. The RAM
    //  disk firmware's first call formats the RAM disk, and with no card the
    //  format loops on the card's registers, which read as the screen's
    //  bytes, so whether it ends depends on the cycle it starts on.
    TEST_METHOD (AfterAFloppyRead_TheBlockDevicesAreListed_AndTheRamDiskIsPassedOver)
    {
        static constexpr Byte  kSectors[]    = { 0 };
        static constexpr Byte  kVolumeNumber = 254;
        static constexpr Word  kRamReady     = 0x077C;
        static constexpr Byte  kSetUp        = 0xA5;

        UniDiskLinkRig                     rig;
        std::vector<Byte>                  floppy (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>                  data;
        std::vector<CassoLinkBlockDevice>  devices;
        CassoLinkStatus                    status;



        AssertSucceeded (Dos33Skeleton::Write (floppy, kVolumeNumber));
        AssertSucceeded (rig.machine->GetDiskStore().MountFromBytes (6, 0, "floppy.dsk", DiskFormat::Dsk, floppy));
        AssertSucceeded (rig.host->ReadSectors (1, 0, kSectors, data, status));
        Assert::AreEqual ((Byte) 0, status.error);

        devices = BlockLinkRig::ListDevices (*rig.host);

        Assert::AreEqual    ((size_t) 0, devices.size());
        Assert::AreNotEqual (kSetUp, rig.machine->GetCpu()->ReadByte (kRamReady), L"The RAM disk firmware was called");
    }



    //  Blocks written from kFirst and read back.
    static void  AssertRunsWritten (uint32_t first, Byte count, bool isVerified)
    {
        std::vector<Byte>      disk    = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device  = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      written (count * kBlock);
        std::vector<Byte>      read;
        CassoLinkStatus        status;
        Prng                   random (first);



        for (Byte & each : written)
        {
            each = random.NextByte();
        }

        AssertSucceeded (rig.host->WriteBlocks (device, first, written, isVerified, status));
        Assert::AreEqual ((Byte) 0, status.error, TextEncoding::NarrowToWide (CassoLinkHost::DescribeBlockError (status.error, first + status.done)).c_str());
        Assert::AreEqual (count, status.done);

        AssertSucceeded (rig.host->ReadBlocks (device, first, count, false, read, status));
        Assert::IsTrue  (read == written, L"The blocks read back are those written");
    }

    TEST_METHOD (ARunOnOneTrack_IsWrittenInItsOrder)                  { AssertRunsWritten (384, 11, false); }
    TEST_METHOD (ARunOnOneTrack_IsWrittenInItsOrder_AndVerified)      { AssertRunsWritten (384, 11, true);  }
    TEST_METHOD (ARequestOfSeveralRuns_IsWrittenAsItsBlocksAreSent)   { AssertRunsWritten (740, 21, false); }



    //  A write past the disk's end fails at its first block past the end, with
    //  the blocks before it in the run written.
    TEST_METHOD (ABlockThatFailsInARun_EndsTheWriteAfterTheBlocksBeforeIt)
    {
        static constexpr uint32_t  kFirst = kBlocks - 2;
        static constexpr Byte      kCount = 4;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      written (kCount * kBlock, 0x5A);
        std::vector<Byte>      read;
        CassoLinkStatus        status;



        AssertSucceeded (rig.host->WriteBlocks (device, kFirst, written, true, status));
        Assert::AreNotEqual ((Byte) 0, status.error);
        Assert::AreEqual    ((Byte) 2, status.done);

        AssertSucceeded (rig.host->ReadBlocks (device, kFirst, 2, false, read, status));
        Assert::IsTrue  (read == std::vector<Byte> (2 * kBlock, 0x5A), L"The blocks before the failure are written");
    }



    TEST_METHOD (Blocks_AreWrittenVerified_AndReadBack)
    {
        static constexpr uint32_t  kFirst = BlockLinkRig::kFirstFree;
        static constexpr size_t    kCount = 1;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      written (kCount * kBlock);
        std::vector<Byte>      read;
        CassoLinkStatus        status;



        for (size_t at = 0; at < written.size(); at++)
        {
            written[at] = (Byte) (0xA5 ^ at ^ (at >> 9));
        }

        AssertSucceeded (rig.host->WriteBlocks (device, kFirst, written, true, status));
        Assert::AreEqual ((Byte) 0, status.error, TextEncoding::NarrowToWide (CassoLinkHost::DescribeBlockError (status.error, kFirst + status.done)).c_str());
        Assert::AreEqual ((Byte) kCount, status.done);

        AssertSucceeded (rig.host->ReadBlocks (device, kFirst, (Byte) kCount, false, read, status));
        Assert::IsTrue  (read == written, L"The blocks read back are those written");
    }
};
