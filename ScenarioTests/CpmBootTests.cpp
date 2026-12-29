#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "../UnitTest/EmuTests/GuestProgramRig.h"
#include "GuestWait.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/UnemulatedHardware.h"
#include "Machines/Apple2/Apple2c/ZRam.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CpmBootTests
//
//  The stock CP/M disks boot to the A> prompt on a machine with a Z80 card,
//  and a program on the disk runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CpmBootTests)
{
public:

    TEST_METHOD (SoftCard_OnATwoe_BootsAndListsTheDisk)
    {
        TestMachine  machine ("Apple2e", WithSoftCard);



        BootAndList (machine, kSoftCardDisk, "FORMAT   COM");
    }

    TEST_METHOD (SoftCard_OnATwoPlus_BootsAndListsTheDisk)
    {
        TestMachine  machine ("Apple2Plus", WithSoftCard);



        BootAndList (machine, kSoftCardDisk, "FORMAT   COM");
    }





    TEST_METHOD (ZRam_OnA2c_BootsAndListsTheDisk)
    {
        for (ZRam::Model model : { ZRam::Model::kUltra3, ZRam::Model::kZRam2 })
        {
            TestMachine  machine ("Apple2c", [model] (MachineConfig & config) { config.zramModel = (int) model; });



            BootAndList (machine, kZRamDisk, "SUBMIT   COM");
            Assert::AreEqual ((size_t) 80, TextScreenScraper::Scrape (machine)[0].size());
        }
    }

    TEST_METHOD (ZRamWithNoZ80_TheLoaderStops)
    {
        TestMachine  machine ("Apple2c", [] (MachineConfig & config) { config.zramModel = (int) ZRam::Model::kUltra2; });



        GuestSession::Mount (machine, GuestSession::RequireFetchedDisk (kZRamDisk));
        GuestWait::RunUntilText (machine, "NO A.E. Z-80 PLUS CARD", kBootCycles, L"the loader stops");
        Assert::IsFalse (GuestSession::AnyRowContains (TextScreenScraper::Scrape (machine), "A>"));
    }





    //  The disk that measures a real board. Each count is how many chunks of a
    //  known number of T-states the Z80 runs in 512 video frames, so on the
    //  emulated board it follows from the T-states per cycle.
    TEST_METHOD (MeasuringDisk_FindsThePageAndTheRate)
    {
        static constexpr int  kChunkTStates[] = { 8647, 8643, 8798 };
        static constexpr int  kFrameTStates   = 17030 * (int) ZRam::kTStatesPerCycle;

        TestMachine  machine ("Apple2c", TestMachine::Video::Timed, [] (MachineConfig & config) { config.zramModel = (int) ZRam::Model::kZRam2; });



        GuestSession::Mount (machine, GuestSession::RequireRepoImage (kMeasuringDisk));
        GuestWait::RunUntilText (machine, "DONE", kMeasuringCycles, L"the program ends");

        Assert::IsTrue (GuestSession::AnyRowContains (TextScreenScraper::Scrape (machine), std::format ("Z80 STARTS ON PAGE $C{}", ZRam::kControlSlot)));
        Assert::IsTrue (GuestSession::AnyRowContains (TextScreenScraper::Scrape (machine), "A READ STARTS IT: NO"));

        for (int loop = 0; loop < 3; loop++)
        {
            int  calculated = 512 * kFrameTStates / kChunkTStates[loop];
            int  count      = ReadCount (machine, std::format ("LOOP {}: ", (char) ('A' + loop)));



            Assert::IsTrue (std::abs (count - calculated) * 100 < calculated, std::format (L"loop {}: {}, calculated {}", loop, count, calculated).c_str());
        }
    }





    //  An enhanced //e with a SoftCard boots both disks. The Z-RAM's disk,
    //  captured from a //c, boots on a //c with a Z-RAM.
    TEST_METHOD (TheBootCheckBootsBothDisks)
    {
        struct Case
        {
            const char  * disk;
            const char  * capturedFrom;
            const char  * machine;
        };

        for (const auto & [disk, capturedFrom, machine] : { Case { kSoftCardDisk, "",                  "Apple2eEnhanced/z80" },
                                                            Case { kZRamDisk,     "",                  "Apple2eEnhanced/z80" },
                                                            Case { kZRamDisk,     "Apple //c (ROM 0)", "Apple2c/z80" } })
        {
            std::vector<Byte>         image = GuestSession::RequireFetchedDisk (disk);
            BootReport                report;
            std::string               ranOn;
            std::vector<std::string>  missing;



            Assert::IsTrue   (UnemulatedHardware::IsCpmDisk (image, DiskFormat::Dsk));
            AssertSucceeded  (BootCheck::Run (image, DiskFormat::Dsk, capturedFrom, BootProbe::Limits(), BuildFromFixtures, report, ranOn, missing));
            Assert::IsTrue   (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
            Assert::AreEqual (std::string (machine), ranOn);
            Assert::AreEqual (std::string ("CP/M started and is at its A> prompt."), report.reason);
        }
    }





    //  With no card, each disk's loader ends at a message that the boot check
    //  reads, so a disk whose sectors can't be read gets machines with a card.
    TEST_METHOD (TheBootCheckReadsTheLoadersMessage)
    {
        for (const char * disk : { kSoftCardDisk, kZRamDisk })
        {
            BootCheck::Built   built;
            BootReport         report;
            std::string        error;
            std::string        screen;
            std::vector<Byte>  image = GuestSession::RequireFetchedDisk (disk);



            AssertSucceeded  (BuildFromFixtures (BootCheck::kEnhanced, built, error));
            AssertSucceeded  (BootProbe::Probe (*built.host, *built.builder, image, DiskFormat::Dsk, BootProbe::Limits(), report));

            for (const std::string & row : report.rows)
            {
                screen += row + "\n";
            }

            Assert::IsTrue   (report.verdict == BootVerdict::NotTested, TextEncoding::NarrowToWide (report.reason + "\n" + screen).c_str());
            Assert::AreEqual (std::string (BootProbe::kpszNoZ80), report.reason);
        }
    }





    //  CP/M's 6502 loader looks for the card, and prints a message without one.
    TEST_METHOD (NoSoftCard_TheLoaderStops)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::DiskOnly);



        GuestSession::Mount (machine, GuestSession::RequireFetchedDisk (kSoftCardDisk));
        GuestWait::RunUntilText (machine, "CAN'T FIND STUPID CARD", kBootCycles, L"the loader stops");
        Assert::IsFalse (GuestSession::AnyRowContains (TextScreenScraper::Scrape (machine), "A>"));
    }

private:

    //  The hexadecimal number after a label on the text screen, or 0.
    static int ReadCount (TestMachine & machine, const std::string & label)
    {
        int  count = 0;



        for (const std::string & row : TextScreenScraper::Scrape (machine))
        {
            size_t  at = row.find (label);



            if (at != std::string::npos)
            {
                count = (int) std::strtol (row.c_str() + at + label.size(), nullptr, 16);
            }
        }

        return count;
    }

    static constexpr const char  * kMeasuringDisk   = "Apple2/Demos/zram-test.dsk";
    static constexpr uint64_t      kMeasuringCycles = 60'000'000;
    static constexpr const char  * kZRamDisk        = "cpam-5.1.dsk";
    static constexpr const char  * kSoftCardDisk    = "cpm-2.23-softcard.dsk";
    static constexpr uint64_t      kCyclesPerSecond = 1'020'484;
    static constexpr uint64_t      kBootCycles      = 30 * kCyclesPerSecond;
    static constexpr uint64_t      kCommandCycles   = 30 * kCyclesPerSecond;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  WithSoftCard
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void WithSoftCard (MachineConfig & config)
    {
        SlotConfig  card;



        card.slot   = 4;
        card.device = kpszSoftCardDevice;

        std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.device != kpszDiskIiDevice; });
        config.slots.push_back (std::move (card));
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BuildFromFixtures
    //
    //  The machines the boot check builds, from the tests' ROMs: the disk
    //  cards alone in the slots, and a Z-80 card for an id that ends with it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static HRESULT BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::string                   baseId  = machineId.substr (0, machineId.find ('/'));
        bool                          hasCard = machineId.ends_with (BootCheck::kZ80Card);
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (baseId, [&baseId, hasCard] (MachineConfig & config)
        {
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.device != kpszDiskIiDevice; });

            if (hasCard)
            {
                BootMachine::AddZ80Card (baseId, config);
            }
        });



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BootAndList
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void BootAndList (TestMachine & machine, const char * disk, const std::string & lastFile)
    {
        GuestSession::Mount (machine, GuestSession::RequireFetchedDisk (disk));
        GuestWait::RunUntilText (machine, "A>", kBootCycles, L"CP/M boots");

        GuestProgramRig::Type (machine, "DIR\r");
        GuestWait::RunUntilText (machine, lastFile, kCommandCycles, L"DIR lists the last file");
    }
};
