#include "Pch.h"

#include "TestMachine.h"
#include "HResultAssert.h"
#include "Core/MachineConfig.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/KeyframeCodec.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "FakeDiskFileIo.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Shell/MachineStateStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateGoldenTests
//
//  The saved-state bytes of every shipped machine, and of an enhanced //e
//  with every storage card, a memory expansion card and a ThunderClock, at
//  fixed points of a fixed run: a power-on with a
//  pattern disk spinning, a reset and a power cycle. Each state's checksum is
//  compared with a constant, so a change to the layout of any part's state
//  fails here. A change that is meant to alter the layout updates the
//  constants and the state version in the same commit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineStateGoldenTests)
{
public:

    static constexpr uint64_t  kFrameCycles  = 17030;
    static constexpr uint64_t  kRunFrames    = 40;
    static constexpr int       kDiskSlot     = 6;
    static constexpr int       kDiskDrive    = 0;
    static constexpr size_t    kPatternStep  = 7;
    static constexpr int       kPoints       = 3;

    struct Golden
    {
        const char  * machineId     = nullptr;
        uint64_t      sums[kPoints] = {};
    };

    static constexpr Golden  kShipped[] =
    {
        { "Apple2",          { 0xBCFA481226E2252E, 0x43ECC2434DF247B2, 0xE6EDE0B5CBD1D069 } },
        { "Apple2Plus",      { 0xF102277AE1C4A921, 0x903476D88331FEEF, 0xA14917FE329AA0B9 } },
        { "Apple2e",         { 0x225ABE9509097C78, 0x7C4AAFABC6673068, 0xE9F5B3CF5070CB08 } },
        { "Apple2eEnhanced", { 0xE157EC4683AE20CF, 0x7708ED9347FAC206, 0x8173FE531356534F } },
        { "Apple2c",         { 0x776545F7D97E6627, 0x8337E1C425D6D8BD, 0x796144397383728E } },
        { "Apple2cPlus",     { 0x3CB69D396B0ABA68, 0x6E7E9DFDB138C157, 0x02CF5ABFFD5D2F84 } },
        { "Apple2eGs",       { 0x5B9FF26A247F4D2E, 0xEDAABAF90CBBCE71, 0xDE15B67E1A244458 } },
    };

    static constexpr uint64_t  kEveryCard[kPoints] = { 0xB6732EC0180F3AAA, 0xB51A5F6AC6FF138A, 0xEEC192684B137454 };


    TEST_METHOD (EachShippedMachineSavesTheSameBytes)
    {
        std::wstring  mismatches;



        for (const Golden & golden : kShipped)
        {
            TestMachine  machine (golden.machineId);



            MountPatternDisk (machine);
            mismatches += CheckRun (machine, golden.sums, TextEncoding::NarrowToWide (golden.machineId));
        }

        Assert::AreEqual (std::wstring(), mismatches);
    }


    //  With slot 0 empty, a ][+ is the machine it was before a Language Card
    //  was in its default setup, with the same bytes.
    TEST_METHOD (APlusWithAnEmptySlotZeroSavesTheSameBytes)
    {
        constexpr uint64_t  kSums[kPoints] = { 0x64654F8EB1999299, 0xC7CAF49BF89F16F1, 0x715ADE0DB2084C02 };
        TestMachine         machine ("Apple2Plus", TestMachine::Slots::AsShipped, [] (MachineConfig & config, MachineBuildServices &)
        {
            config.languageCard = false;
            std::erase_if (config.internalDevices, [] (const InternalDevice & device) { return device.type == kpszLanguageCardDevice; });
        });



        MountPatternDisk (machine);
        Assert::AreEqual (std::wstring(), CheckRun (machine, kSums, L"a ][+ with slot 0 empty"));
    }


    //  The ThunderClock's text is a fixed time, copied after the power on.
    TEST_METHOD (AMachineWithEveryStorageCardSavesTheSameBytes)
    {
        FakeDiskFileIo                       io;
        std::vector<TestMachine::BlockCard>  cards;
        std::vector<Byte>                    floppy (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0);
        std::wstring                         error;
        MountDiagnosis                       diagnosis;
        size_t                               i = 0;



        for (i = 0; i < floppy.size(); i++)
        {
            floppy[i] = static_cast<Byte> (i * kPatternStep);
        }

        io.files["unidisk.po"]  = floppy;
        io.stamps["unidisk.po"] = FileStamp { floppy.size(), 1 };
        io.files["apple35.po"]  = floppy;
        io.stamps["apple35.po"] = FileStamp { floppy.size(), 1 };

        cards.push_back ({ 7, kpszAppleScsiCardDevice, std::vector<PortConfig> (AppleScsiCard::kTargets) });
        cards.push_back ({ 5, kpszLironCardDevice,     std::vector<PortConfig> (1) });
        cards.push_back ({ 4, kpszApple35CardDevice,   std::vector<PortConfig> (1) });
        cards.push_back ({ 2, kpszProFileCardDevice,   std::vector<PortConfig> (1) });

        cards[1].ports[0].device = kpszUniDisk35Device;
        cards[2].ports[0].device = kpszApple35DriveDevice;
        cards[3].ports[0].device = kpszProFile5Device;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, cards, io, AddMemoryAndClock);

        machine.PowerCycle();

        Assert::AreEqual<size_t> (1, machine.GetRefs().thunderClocks.size());
        machine.GetRefs().thunderClocks[0]->SetTimeSource ([] { return HostTime(); });
        machine.GetMemoryBus().WriteByte (machine.GetRefs().thunderClocks[0]->GetStart(), 0);

        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 5, 0, "unidisk.po", diagnosis, error), L"the UniDisk 3.5's disk");
        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 4, 0, "apple35.po", diagnosis, error), L"the 3.5 drive's disk");

        Assert::AreEqual (std::wstring(), CheckRun (machine, kEveryCard, L"every storage card"));
    }


    static void AddMemoryAndClock (MachineConfig & config, MachineBuildServices &)
    {
        SlotConfig  memory;
        SlotConfig  clock;



        memory.slot     = 6;
        memory.device   = kpszMemoryExpansionDevice;
        memory.memoryKB = 256;
        clock.slot      = 1;
        clock.device    = kpszThunderClockDevice;

        config.slots.push_back (memory);
        config.slots.push_back (clock);
    }


    //  Saves the state after a run from power-on, after a reset and a run, and
    //  after a power cycle and a run, and returns a line for each checksum
    //  that differs from its constant. Every actual checksum is logged, so a
    //  deliberate layout change can copy them.
    static std::wstring CheckRun (TestMachine & machine, const uint64_t (&sums)[kPoints], const std::wstring & label)
    {
        uint64_t      actual[kPoints] = {};
        int           point           = 0;
        std::wstring  mismatches;



        machine.GetRunner().RunCycles (kRunFrames * kFrameCycles);
        actual[0] = SaveChecksum (machine);

        machine.SoftReset();
        machine.GetRunner().RunCycles (kRunFrames * kFrameCycles);
        actual[1] = SaveChecksum (machine);

        machine.PowerCycle();
        machine.GetRunner().RunCycles (kRunFrames * kFrameCycles);
        actual[2] = SaveChecksum (machine);

        Logger::WriteMessage (std::format (L"{}: 0x{:016X}, 0x{:016X}, 0x{:016X}\n", label, actual[0], actual[1], actual[2]).c_str());

        for (point = 0; point < kPoints; point++)
        {
            if (sums[point] != actual[point])
            {
                mismatches += std::format (L"{}, state {}: the checksum is 0x{:016X} and the constant is 0x{:016X}\n", label, point, actual[point], sums[point]);
            }
        }

        return mismatches;
    }


    static uint64_t SaveChecksum (const MachineHost & machine)
    {
        StateWriter        writer;
        std::vector<Byte>  bytes;
        HRESULT            hr = S_OK;



        hr = machine.GetStateStream().SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        bytes = writer.GetBytes();
        ClearMediaIds (bytes);

        return KeyframeCodec::ComputeChecksum (bytes.data(), bytes.size());
    }


    //  The header's media IDs come from a counter shared by every disk image
    //  the process creates, so they depend on which tests ran first. They are
    //  zeroed before the checksum.
    static void ClearMediaIds (std::vector<Byte> & bytes)
    {
        MachineStateStream::MediaIds  ids  = {};
        std::vector<Byte>             block;
        std::vector<Byte>::iterator   at;
        size_t                        i    = 0;
        HRESULT                       hr   = S_OK;



        hr = MachineStateStream::ReadSavedMedia (bytes, ids);
        AssertSucceeded (hr, L"ReadSavedMedia");

        for (uint64_t id : ids)
        {
            for (i = 0; i < sizeof (id); i++)
            {
                block.push_back (static_cast<Byte> (id >> (i * CHAR_BIT)));
            }
        }

        at = std::search (bytes.begin(), bytes.end(), block.begin(), block.end());
        Assert::IsTrue (at != bytes.end(), L"the media IDs are in the header");

        std::fill (at, at + block.size(), Byte { 0 });
    }


    //  A DOS-order image of a byte pattern in slot 6, drive 1, after a power
    //  on, when the machine has a Disk II there.
    static void MountPatternDisk (TestMachine & machine)
    {
        std::vector<Byte>  raw (NibbleFormat::kImageByteSize, 0);
        HRESULT            hr = S_OK;
        size_t             i  = 0;



        machine.PowerCycle();

        if (machine.GetRefs().diskController == nullptr)
        {
            return;
        }

        for (i = 0; i < raw.size(); i++)
        {
            raw[i] = static_cast<Byte> (i * kPatternStep);
        }

        hr = machine.GetDiskStore().MountFromBytes (kDiskSlot, kDiskDrive, "pattern.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        machine.GetRefs().diskController->SetExternalDisk (kDiskDrive, machine.GetDiskStore().GetImage (kDiskSlot, kDiskDrive));
    }
};
