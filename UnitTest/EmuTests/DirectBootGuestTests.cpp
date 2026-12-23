#include "Pch.h"

#include "DirectBootGuest.h"
#include "GuestSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DirectBootGuestTests
//
//  A //e boots a disk with a program and no operating system on it: the disk
//  controller's ROM jumps to the loader, the loader reads the payload's
//  sectors in the right order and steps the head, and then jumps to the entry
//  address.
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
};
