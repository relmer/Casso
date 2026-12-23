#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Shell/MachineRefs.h"
#include "BlockLinkRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLinkTests
//
//  The block module on an emulated enhanced //e with a Sider card in slot 7,
//  over a 20 MB drive built in memory with one volume of each kind: the whole
//  drive listed, read and written through the card's ROM. An HD20SC in slot 7
//  has no whole-drive unit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderLinkTests)
{
public:

    static constexpr size_t    kBlock  = BlockLinkRig::kBlock;
    static constexpr uint32_t  kBlocks = BlockDeviceMedia::kSider20MbBlocks;



    //  Blocks of bytes that differ from block to block, so a read of the
    //  wrong one is seen.
    static void  Fill (std::vector<Byte> & drive, uint32_t first, uint32_t count)
    {
        for (size_t at = (size_t) first * kBlock; at < (size_t) (first + count) * kBlock; at++)
        {
            drive[at] = (Byte) (at * 7 + (at >> 9));
        }
    }



    TEST_METHOD (TheWholeDrive_IsListedAfterTheSlotsDrives_WithItsSize)
    {
        SiderLinkRig                  rig (SiderLinkRig::MakeDrive());
        const CassoLinkBlockDevice &  whole = rig.GetWholeDrive();



        Assert::IsTrue   (rig.devices.size() > 1, L"the slot has a ProDOS drive too");
        Assert::AreEqual ((Byte) BlockLinkRig::kCardSlot, whole.slot);
        Assert::AreEqual ((Byte) 0, whole.unit);
        Assert::IsTrue   (whole.isWholeDrive);
        Assert::AreEqual (kBlocks, whole.blocks);
        Assert::IsTrue   (&whole == &rig.devices.back(), L"the whole drive follows the slot's drives");
    }



    //  The first block, the first block of each partition, and the last.
    TEST_METHOD (BlocksOfTheWholeDrive_AreTheImagesBytes)
    {
        std::vector<Byte>       drive  = SiderLinkRig::MakeDrive();
        std::vector<Partition>  partitions;
        std::vector<uint32_t>   firsts { kBlocks - 1 };



        {
            MemoryBlockStore  store (drive);

            AssertSucceeded (SiderLayout::TryDetect (store, partitions));
        }

        Assert::AreEqual (SiderLinkRig::kPartitions, partitions.size(), L"one partition of each kind and size");

        for (const Partition & partition : partitions)
        {
            firsts.push_back (partition.firstBlock);
        }

        for (uint32_t first : firsts)
        {
            Fill (drive, first, 1);
        }

        firsts.push_back (0);

        SiderLinkRig  rig (drive);

        for (uint32_t first : firsts)
        {
            Assert::IsTrue (BlockLinkRig::IsImageAt (drive, first, rig.Read (first, 1)), std::format (L"block {}", first).c_str());
        }
    }



    //  A request of several runs, verified on the Apple.
    TEST_METHOD (ARequestOfSeveralRuns_IsReadVerified)
    {
        static constexpr uint32_t  kFirst = 600;
        static constexpr Byte      kCount = 45;

        std::vector<Byte>  drive = SiderLinkRig::MakeDrive();



        Fill (drive, kFirst, kCount);

        SiderLinkRig  rig (drive);

        Assert::IsTrue (kCount > 2 * rig.GetWholeDrive().runBlocks, L"the request is longer than two runs");
        Assert::IsTrue (BlockLinkRig::IsImageAt (drive, kFirst, rig.Read (kFirst, kCount, true)));
    }



    TEST_METHOD (BlocksWritten_ChangeExactlyThoseBytes)
    {
        static constexpr uint32_t  kFirst = 30000;
        static constexpr size_t    kCount = 3;

        std::vector<Byte>  drive = SiderLinkRig::MakeDrive();
        SiderLinkRig       rig (drive);
        std::vector<Byte>  written (kCount * kBlock);
        CassoLinkStatus    status;



        for (size_t at = 0; at < written.size(); at++)
        {
            written[at] = (Byte) (0x5A ^ at ^ (at >> 9));
        }

        AssertSucceeded (rig.host->WriteBlocks (rig.GetWholeDrive(), kFirst, written, true, status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::AreEqual ((Byte) kCount, status.done);

        std::copy (written.begin(), written.end(), drive.begin() + (ptrdiff_t) (kFirst * kBlock));
        Assert::IsTrue (rig.GetImage() == drive, L"only the blocks written differ");
    }



    TEST_METHOD (AReadPastTheEnd_FailsAfterTheBlocksBeforeIt)
    {
        SiderLinkRig       rig (SiderLinkRig::MakeDrive());
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->ReadBlocks (rig.GetWholeDrive(), kBlocks - 2, 4, false, data, status));
        Assert::AreNotEqual ((Byte) 0, status.error);
        Assert::AreEqual    ((Byte) 2, status.done);
    }



    TEST_METHOD (Eject_Fails)
    {
        SiderLinkRig     rig (SiderLinkRig::MakeDrive());
        CassoLinkStatus  status;



        AssertSucceeded (rig.host->EjectDisk (rig.GetWholeDrive(), status));
        Assert::AreNotEqual ((Byte) 0, status.error);
    }



    TEST_METHOD (AnHd20scInSlot7_HasNoWholeDriveUnit)
    {
        SiderLinkRig  rig (BlockLinkRig::MakeVolume ("HD20SC", false, BlockLinkRig::kBlocks20MB), kpszAppleScsiCardDevice, kpszHd20scDevice);



        Assert::IsFalse (rig.devices.empty(), L"the HD20SC is listed");

        for (const CassoLinkBlockDevice & device : rig.devices)
        {
            Assert::AreNotEqual (CassoLinkBlockDevice::kWholeDriveKind, device.kind);
        }
    }



    //  A wait for a disk in the HD20SC, ended by a key pressed a few frames
    //  into it.
    TEST_METHOD (WaitForADiskOrAKey_EndsOnAKey)
    {
        static constexpr int  kPressAt = 5;

        SiderLinkRig  rig (BlockLinkRig::MakeVolume ("HD20SC", false, BlockLinkRig::kBlocks20MB), kpszAppleScsiCardDevice, kpszHd20scDevice);
        int           frames = 0;
        Byte          key    = 0;
        Byte          unit   = 0;



        rig.stream->SetStepHook ([&rig, &frames] ()
        {
            if (++frames == kPressAt)
            {
                rig.machine->GetRefs().iieKeyboard->PressKey ('3');
            }
        });

        AssertSucceeded (rig.host->WaitForDiskOrKey (rig.devices, { "Put in a disk" }, key, unit));

        Assert::AreEqual ((Byte) 0xB3, key);
        Assert::AreEqual ((Byte) 0, unit);
    }


    //  A blank drive has no Sider table, so its whole drive has no blocks
    //  and no ProDOS drive is listed.
    TEST_METHOD (ABlankDrive_HasNoBlocks)
    {
        SiderLinkRig  rig (std::vector<Byte> ((size_t) kBlocks * kBlock, 0));



        Assert::AreEqual ((uint32_t) 0, rig.GetWholeDrive().blocks, L"the blank drive's blocks");
        Assert::AreEqual ((size_t) 1, rig.devices.size(), L"no ProDOS drive is listed for a blank drive");
    }
};
