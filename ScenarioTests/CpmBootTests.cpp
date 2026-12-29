#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "../UnitTest/EmuTests/GuestProgramRig.h"
#include "GuestWait.h"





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



        BootAndList (machine);
    }

    TEST_METHOD (SoftCard_OnATwoPlus_BootsAndListsTheDisk)
    {
        TestMachine  machine ("Apple2Plus", WithSoftCard);



        BootAndList (machine);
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

    static constexpr const char  * kSoftCardDisk  = "cpm-2.23-softcard.dsk";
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
    //  BootAndList
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void BootAndList (TestMachine & machine)
    {
        GuestSession::Mount (machine, GuestSession::RequireFetchedDisk (kSoftCardDisk));
        GuestWait::RunUntilText (machine, "A>", kBootCycles, L"CP/M boots");

        GuestProgramRig::Type (machine, "DIR\r");
        GuestWait::RunUntilText (machine, "FORMAT   COM", kCommandCycles, L"DIR lists the last file");
    }
};
