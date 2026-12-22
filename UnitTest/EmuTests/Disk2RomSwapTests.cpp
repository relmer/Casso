#include "Pch.h"

#include "../EhmTestHelper.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2RomSwapTests
//
//  The Disk II card's boot ROM follows the disk in drive 1: the 13-sector ROM
//  for a 13-sector disk, and the 16-sector ROM again for any other. A card in
//  another slot than 6 works as one in slot 6 does.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Disk2RomSwapTests)
{
public:

    TEST_METHOD (A13SectorDisk_SwapsInThe13SectorRom_OnEachMachine)
    {
        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine        machine (id);
            std::vector<Byte>  rom16   = ReadSlotRom (machine);
            std::vector<Byte>  woz;

            Make13SectorWoz (woz);
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, woz));
            Assert::IsTrue (ReadSlotRom (machine) != rom16, TextEncoding::NarrowToWide (id).c_str());

            machine.GetDiskStore().Eject (6, 0);
            Assert::IsTrue (ReadSlotRom (machine) == rom16, TextEncoding::NarrowToWide (id).c_str());
        }
    }



    TEST_METHOD (A13SectorDisk_SwapsTheBuiltInDrivesBootPage_OnIIc)
    {
        TestMachine        machine ("Apple2c");
        std::vector<Byte>  rom16   = ReadSlotRom (machine);
        std::vector<Byte>  woz;

        Make13SectorWoz (woz);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, woz));
        Assert::IsTrue (ReadSlotRom (machine) != rom16, L"the 13-sector page is at $C600");

        machine.GetDiskStore().Eject (6, 0);
        Assert::IsTrue (ReadSlotRom (machine) == rom16, L"the //c's page is back at $C600");
    }



    TEST_METHOD (AD13Image_SwapsInThe13SectorRom_OnEachMachine)
    {
        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced", "Apple2c" })
        {
            TestMachine        machine (id);
            std::vector<Byte>  rom16   = ReadSlotRom (machine);
            std::vector<Byte>  flat (ThirteenSectorCodec::kImageByteSize, 0x5A);

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::D13, flat));
            Assert::IsTrue (ReadSlotRom (machine) != rom16, TextEncoding::NarrowToWide (id).c_str());

            machine.GetDiskStore().Eject (6, 0);
            Assert::IsTrue (ReadSlotRom (machine) == rom16, TextEncoding::NarrowToWide (id).c_str());
        }
    }



    TEST_METHOD (A13SectorDiskInDrive2_LeavesThe16SectorRom)
    {
        TestMachine        machine ("Apple2eEnhanced");
        std::vector<Byte>  rom16   = ReadSlotRom (machine);
        std::vector<Byte>  woz;

        Make13SectorWoz (woz);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "", DiskFormat::Woz, woz));
        Assert::IsTrue (ReadSlotRom (machine) == rom16);
    }



    //  The boot track's answer is cached between checks, so a disk whose
    //  track 0 differs from the last one's must be checked again.
    TEST_METHOD (ADiskWithAnotherBootTrack_SwapsTheRomBack)
    {
        TestMachine        machine   ("Apple2eEnhanced");
        std::vector<Byte>  rom16     = ReadSlotRom (machine);
        std::vector<Byte>  thirteen;
        std::vector<Byte>  sixteen;
        std::vector<Byte>  rom13;

        Make13SectorWoz (thirteen);
        Make16SectorBootWoz (sixteen);

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, thirteen));
        rom13 = ReadSlotRom (machine);
        Assert::IsTrue (rom13 != rom16, L"13-sector disk");

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, sixteen));
        Assert::IsTrue (ReadSlotRom (machine) == rom16, L"16-sector boot track");

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, thirteen));
        Assert::IsTrue (ReadSlotRom (machine) == rom13, L"13-sector disk again");
    }



    TEST_METHOD (A13SectorDisk_SwapsTheRomOfACardInSlot5)
    {
        for (const char * id : { "Apple2Plus", "Apple2eEnhanced" })
        {
            TestMachine        machine (id, TestMachine::Slots::DiskOnly, MoveDiskIiToSlot5);
            std::vector<Byte>  rom16   = ReadSlotRom (machine, 5);
            std::vector<Byte>  woz;

            Make13SectorWoz (woz);
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, woz));
            Assert::IsTrue (ReadSlotRom (machine, 5) != rom16, TextEncoding::NarrowToWide (id).c_str());

            machine.GetDiskStore().Eject (6, 0);
            Assert::IsTrue (ReadSlotRom (machine, 5) == rom16, TextEncoding::NarrowToWide (id).c_str());
        }
    }



    //  The disk's boot sector stores the X register, which has the slot times
    //  16 when the card's ROM starts it, and loops.
    TEST_METHOD (ADisk_BootsFromACardInSlot5)
    {
        static constexpr Byte  kBootSector[] = { 0x01, 0x8E, 0x00, 0x03, 0x4C, 0x04, 0x08 };

        for (const char * id : { "Apple2Plus", "Apple2eEnhanced" })
        {
            TestMachine        machine (id, TestMachine::Slots::DiskOnly, MoveDiskIiToSlot5);
            std::vector<Byte>  disk    (143360, 0);

            std::copy (std::begin (kBootSector), std::end (kBootSector), disk.begin());
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Dsk, disk));

            machine.PowerCycle();
            machine.GetMemoryBus().WriteByte (0x0300, 0);
            machine.GetRunner().RunCycles (6'000'000);

            Assert::AreEqual (0x50, (int) machine.GetMemoryBus().ReadByte (0x0300), TextEncoding::NarrowToWide (id).c_str());
        }
    }



    //  With a card in slot 5 and another in slot 6, each one's drives have
    //  their disks, and each disk boots from its card.
    TEST_METHOD (TwoCards_EachBootsItsDisk)
    {
        static constexpr Byte  kBootSector[] = { 0x01, 0x8E, 0x00, 0x03, 0x4C, 0x04, 0x08 };

        for (const char * id : { "Apple2Plus", "Apple2eEnhanced" })
        {
            TestMachine        machine (id, TestMachine::Slots::DiskOnly, AddDiskIiInSlot5);
            std::wstring       where   = TextEncoding::NarrowToWide (id);
            std::vector<Byte>  disk    (143360, 0);

            std::copy (std::begin (kBootSector), std::end (kBootSector), disk.begin());

            for (int slot : { 5, 6 })
            {
                AssertSucceeded (machine.GetDiskStore().MountFromBytes (slot, 0, "", DiskFormat::Dsk, disk));
                Assert::IsNotNull (machine.GetStorage().FindDiskController (slot), where.c_str());
                Assert::AreEqual (slot, machine.GetStorage().FindDiskController (slot)->GetSlot(), where.c_str());
            }

            machine.PowerCycle();
            machine.GetMemoryBus().WriteByte (0x0300, 0);
            machine.GetRunner().RunCycles (6'000'000);
            Assert::AreEqual (0x60, (int) machine.GetMemoryBus().ReadByte (0x0300), where.c_str());

            machine.GetCpu()->SetPC (0xC500);
            machine.GetRunner().RunCycles (6'000'000);
            Assert::AreEqual (0x50, (int) machine.GetMemoryBus().ReadByte (0x0300), where.c_str());
        }
    }



    TEST_METHOD (TwoCards_A13SectorDiskSwapsOnlyItsCardsRom)
    {
        TestMachine        machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly, AddDiskIiInSlot5);
        std::vector<Byte>  slot5   = ReadSlotRom (machine, 5);
        std::vector<Byte>  slot6   = ReadSlotRom (machine, 6);
        std::vector<Byte>  woz;

        Make13SectorWoz (woz);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (5, 0, "", DiskFormat::Woz, woz));
        Assert::IsTrue (ReadSlotRom (machine, 5) != slot5, L"slot 5 has the 13-sector ROM");
        Assert::IsTrue (ReadSlotRom (machine, 6) == slot6, L"slot 6 has the 16-sector ROM");

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, woz));
        machine.GetDiskStore().Eject (5, 0);
        Assert::IsTrue (ReadSlotRom (machine, 5) == slot5, L"slot 5 has the 16-sector ROM");
        Assert::IsTrue (ReadSlotRom (machine, 6) != slot6, L"slot 6 has the 13-sector ROM");
    }

private:

    static void AddDiskIiInSlot5 (MachineConfig & config, MachineBuildServices &)
    {
        for (const SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszDiskIiDevice)
            {
                SlotConfig  second = slot;

                second.slot = 5;
                config.slots.insert (config.slots.begin(), second);
                break;
            }
        }
    }

    static void MoveDiskIiToSlot5 (MachineConfig & config, MachineBuildServices &)
    {
        for (SlotConfig & slot : config.slots)
        {
            slot.slot = (slot.device == kpszDiskIiDevice) ? 5 : slot.slot;
        }
    }

    static std::vector<Byte> ReadSlotRom (TestMachine & machine, int slot = 6)
    {
        std::vector<Byte>  rom (256);

        for (Word i = 0; i < 256; i++)
        {
            rom[i] = machine.GetMemoryBus().ReadByte ((Word) (0xC000 + slot * 0x100 + i));
        }

        return rom;
    }

    static void Make13SectorWoz (std::vector<Byte> & outWoz)
    {
        std::vector<Byte>  flat (ThirteenSectorCodec::kImageByteSize, 0x5A);
        DiskImage          image;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (flat, 254, image));
        AssertSucceeded (WozLoader::Serialize (image, outWoz));
    }

    //  A 13-sector disk with a 16-sector track 0, as VisiCalc 2.08 has.
    static void Make16SectorBootWoz (std::vector<Byte> & outWoz)
    {
        std::vector<Byte>  flat    (ThirteenSectorCodec::kImageByteSize, 0x5A);
        DiskImage          image;
        DiskImage          sixteen;
        int                slot    = 0;
        int                from    = 0;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (flat, 254, image));
        sixteen.LoadFromBytes (DiskFormat::Dsk, std::vector<Byte> (143360, 0), "boot.dsk");

        slot = image.ResolveWholeTrack (0);
        from = sixteen.ResolveWholeTrack (0);

        image.GetTrackBitsForWrite (slot) = sixteen.GetTrackBits (from);
        image.SetTrackBitCount (slot, sixteen.GetTrackBitCount (from));

        AssertSucceeded (WozLoader::Serialize (image, outWoz));
    }
};
