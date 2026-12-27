#include "Pch.h"

#include "../BlockDeviceTests/CardBootRig.h"
#include "DirectBootGuest.h"
#include "GuestProgramRig.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DirectBootGuestTests
//
//  A //e boots a disk with a program and no operating system on it: the disk
//  controller's ROM jumps to the loader, the loader reads the payload's
//  sectors in the right order and steps the head, and then jumps to the entry
//  address. The same program BRUN from a DOS 3.3 disk takes far longer. The
//  same disk in ProDOS block order boots from a block device.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DirectBootGuestTests)
{
public:

    static constexpr Word  kLoadAddress = DirectBootGuest::kLoadAddress;


    //  Enough pages to fill a track, so the loader steps the head and reads a
    //  second one. A payload in the wrong sector order has its pages in the
    //  wrong places in memory.
    TEST_METHOD (APayloadLongerThanOneTrack_RunsAndIsWholeInMemory)
    {
        constexpr size_t  kPages           = 20;
        constexpr size_t  kSectorsPerTrack = 16;

        std::vector<Byte>             payload = DirectBootGuest::MakeProgramPaddedToPages (kLoadAddress, kPages);
        std::vector<Byte>             image   = DirectBootGuest::BuildImage (payload, kLoadAddress, kLoadAddress);
        DirectBootGuest::BootOutcome  outcome = DirectBootGuest::Boot (image, DirectBootGuest::GetHangAddress (kLoadAddress), kLoadAddress, payload.size());



        static_assert (kPages > kSectorsPerTrack);

        Assert::IsTrue (outcome.reached,           L"the guest is at the program's last instruction");
        Assert::IsTrue (outcome.signature,         L"the program ran");
        Assert::IsTrue (outcome.loaded == payload, L"every page is in memory in order");
    }


    //  An odd number of pages, so half of the last block is past the payload.
    TEST_METHOD (TheSameDiskInBlockOrder_BootsFromABlockDevice_AndIsWholeInMemory)
    {
        constexpr size_t  kPages = 19;

        FakeDiskFileIo     io;
        std::vector<Byte>  payload = DirectBootGuest::MakeProgramPaddedToPages (kLoadAddress, kPages);
        std::vector<Byte>  image   = DirectBootGuest::BuildImage (payload, kLoadAddress, kLoadAddress);
        std::vector<Byte>  blocks;



        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Po, 0, false, 0, image, blocks));
        CardBootRig::AddDisk (io, blocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeScsiCard ("") }, io);

        CardBootRig::AttachToScsiDrive (machine, io);
        CardBootRig::PowerOn           (machine);

        GuestRun::RunUntilPc (machine, DirectBootGuest::GetHangAddress (kLoadAddress), CardBootRig::kBootCap, L"the program runs");

        Assert::IsTrue (GuestSession::GuestBytesAt (machine, kLoadAddress, payload.size()) == payload, L"every page is in memory in order");
    }


    TEST_METHOD (ADirectBootImage_RunsThePayloadWithNoOperatingSystem)
    {
        std::vector<Byte>             payload = DirectBootGuest::MakeProgram (kLoadAddress);
        std::vector<Byte>             image   = DirectBootGuest::BuildImage (payload, kLoadAddress, kLoadAddress);
        DirectBootGuest::BootOutcome  outcome = DirectBootGuest::Boot (image, DirectBootGuest::GetHangAddress (kLoadAddress), kLoadAddress, payload.size());



        Assert::IsTrue (outcome.reached,   L"the guest is at the program's last instruction");
        Assert::IsTrue (outcome.signature, L"the program ran");
        Assert::IsTrue (GuestSession::AnyRowIs (outcome.rows, DirectBootGuest::kBanner), L"its text is on the screen");
        Assert::IsTrue (outcome.loaded == payload, L"every byte is at its load address");
    }


    TEST_METHOD (AnEntryAwayFromTheLoadAddress_IsWhereTheGuestStarts)
    {
        std::vector<Byte>             payload = DirectBootGuest::MakeTrappedProgram (kLoadAddress);
        Word                          entry   = (Word) (kLoadAddress + DirectBootGuest::kTrapBytes);
        std::vector<Byte>             image   = DirectBootGuest::BuildImage (payload, kLoadAddress, entry);
        DirectBootGuest::BootOutcome  outcome = DirectBootGuest::Boot (image, DirectBootGuest::GetHangAddress (entry), 0, 0);



        Assert::IsTrue (outcome.reached,   L"a start three bytes past the load address runs the program");
        Assert::IsTrue (outcome.signature, L"the program ran");
    }


    //  The same payload started at its load address. Without this case, a
    //  loader that jumps to the load address whatever the entry address is
    //  would pass the one above.
    TEST_METHOD (TheSamePayloadStartedAtItsLoadAddress_StopsAtTheTrap)
    {
        std::vector<Byte>             payload = DirectBootGuest::MakeTrappedProgram (kLoadAddress);
        std::vector<Byte>             image   = DirectBootGuest::BuildImage (payload, kLoadAddress, kLoadAddress);
        DirectBootGuest::BootOutcome  outcome = DirectBootGuest::Boot (image, kLoadAddress, 0, 0);



        Assert::IsTrue  (outcome.reached,   L"the guest is at the trap");
        Assert::IsFalse (outcome.signature, L"the program didn't run");
        Assert::IsFalse (GuestSession::AnyRowIs (outcome.rows, DirectBootGuest::kBanner), L"its text isn't on the screen");
    }


    //  The controller's ROM takes the same time on both disks, to recalibrate
    //  the head and read the first sector. It is over a quarter of a whole DOS
    //  boot, so no disk could beat a quarter with it included. The limit is on
    //  the cycles after it. The program has several pages, so the loader's order
    //  of sectors counts too. The bare PRINT puts the cursor at the start of a
    //  line, where DOS looks for its command character.
    TEST_METHOD (ADirectBoot_TakesUnderAQuarterOfTheCyclesDos33Takes)
    {
        constexpr uint64_t  kTimesFaster = 4;
        constexpr size_t    kPages       = 8;

        std::vector<Byte>                program = DirectBootGuest::MakeProgramPaddedToPages (kLoadAddress, kPages);
        std::vector<Byte>                direct  = DirectBootGuest::BuildImage (program, kLoadAddress, kLoadAddress);
        std::vector<Byte>                viaDos  = GuestProgramRig::MakeDos33Disk();
        Word                             hangAt  = DirectBootGuest::GetHangAddress (kLoadAddress);
        CommandLineOptions::DiskOptions  binary;
        DirectBootGuest::BootOutcome     fast;
        DirectBootGuest::BootOutcome     slow;



        binary.path           = "PROG";
        binary.typeName       = "B";
        binary.loadAddress    = kLoadAddress;
        binary.hasLoadAddress = true;
        GuestProgramRig::Put             (viaDos, program, binary);
        GuestProgramRig::WriteDos33Basic (viaDos, "HELLO", "10 PRINT: PRINT CHR$(4)\"BRUN PROG\"\n");

        fast = DirectBootGuest::Boot (direct, hangAt, 0, 0);
        slow = DirectBootGuest::Boot (viaDos, hangAt, 0, 0);

        Assert::IsTrue   (fast.reached && fast.signature, L"the direct boot runs the program");
        Assert::IsTrue   (slow.reached && slow.signature, L"DOS 3.3 runs the same program");
        Assert::AreEqual (fast.handoff, slow.handoff,     L"the controller's ROM takes the same time on both disks");

        Assert::IsTrue ((fast.cycles - fast.handoff) * kTimesFaster < slow.cycles - slow.handoff,
                        std::format (L"after {} cycles in the ROM, the direct boot took {} and DOS 3.3 took {}",
                                     fast.handoff, fast.cycles - fast.handoff, slow.cycles - slow.handoff).c_str());
    }
};
