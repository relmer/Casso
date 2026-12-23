#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/Floppy35/UniDisk35Drive.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "BlockLinkRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UniDiskLinkTests
//
//  The block module on an emulated //c with a UniDisk 3.5 on its disk port,
//  through the //c's ROM 4 SmartPort firmware, over the link on port 2. The
//  unit is listed with its size and volume, and its disk is ejected and
//  inserted. CassoLinkBlockScenarioTests has the block reads and writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UniDiskLinkTests)
{
public:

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
            rig.machine->RunCycles (SteppedByteStream::kStepCycles);
        }

        Assert::IsFalse (GetMechanism (rig).HasDisk(), L"The CONTROL call ejects the disk");
    }



    //  fn once the machine has run `steps` frames into the next request.
    static void  After (UniDiskLinkRig & rig, int steps, std::function<void()> fn)
    {
        auto  left = std::make_shared<int> (steps);



        rig.stream->SetStepHook ([left, fn] () { if (*left > 0 && --*left == 0) { fn(); } });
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
    //  and the second is the UniDisk, empty until its disk is inserted.
    TEST_METHOD (WaitForADiskOrAKey_EndsWhenADiskIsInsertedInTheSecondUnit)
    {
        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);
        CassoLinkBlockDevice  absent = device;
        Byte                  key    = 0;
        Byte                  unit   = 0;



        absent.unit = 2;
        Eject (rig, device);

        After (rig, 5, [&rig] ()
        {
            std::wstring  error;

            AssertSucceeded (GetMechanism (rig).Insert (rig.io, BlockLinkRig::kDiskPath, {}, error));
        });

        AssertSucceeded (rig.host->WaitForDiskOrKey ({ absent, device }, { "Put in a disk" }, key, unit));

        Assert::AreEqual ((Byte) 2, unit);
        Assert::AreEqual (CassoLinkCodec::kKeyNone, key);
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
        static constexpr Byte  kSectors[]    = { 0, 1, 2, 3 };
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
        AssertSucceeded (rig.host->ReadSectors (1, 17, kSectors, data, status));
        Assert::AreEqual ((Byte) 0, status.error);

        devices = BlockLinkRig::ListDevices (*rig.host);

        Assert::AreEqual    ((size_t) 0, devices.size());
        Assert::AreNotEqual (kSetUp, rig.machine->GetCpu()->ReadByte (kRamReady), L"The RAM disk firmware was called");
    }
};
