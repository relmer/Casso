#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "FakeDiskCheck.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGateTests
//
//  The decision at a writing test's start, with the link, the user and the
//  classifier faked: the go-ahead is sent only for a disk the user confirmed
//  or a disk the test wrote, and never before the answer.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCheckGateTests)
{
public:

    static constexpr Byte  kDrive   = 1;
    static constexpr Byte  kCommand = CassoLinkCodec::kDriveTestVerify;

    static constexpr std::array<Byte, 5>  kRequest = { kDrive, 0, 34, 1, 0 };


    struct Rig
    {
        std::vector<std::string>  log;
        FakeDiskCheckLink         link    { log };
        FakeDiskCheckPrompt       prompt  { log };
        DiskCheckResult           result;
        DiskCheckOutcome          outcome = DiskCheckOutcome::Go;
        CassoLinkStatus           status;

        HRESULT  Open (bool isConfirmedRun = false)
        {
            DiskCheckGate  gate (link, prompt, [this] (const DiskCheckReply &) { return result; });



            return gate.Open (kDrive, kCommand, kRequest, isConfirmedRun, outcome, status);
        }

        bool  HasSentGo() const
        {
            return std::find (log.begin(), log.end(), "go") != log.end();
        }
    };


    static DiskCheckResult  MakeData (DiskCheckFormat format)
    {
        DiskCheckResult  result;



        result.diskClass = DiskCheckClass::Data;
        result.format    = format;
        return result;
    }


    TEST_METHOD (Blocked_NeverSendsGo_AndShowsTheBlockedMessage)
    {
        Rig  rig;



        rig.result.diskClass   = DiskCheckClass::Blocked;
        rig.result.blockedDisk = DiskCheckBlocked::Dos33SystemMaster;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Blocked, L"the outcome");
        Assert::IsFalse (rig.HasSentGo(), L"no go-ahead");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "end", "blocked" }, L"the check, Cancel, then the message, with no confirmation");
        Assert::AreEqual (DiskCheck::GetBlockedMessage (DiskCheckBlocked::Dos33SystemMaster), rig.prompt.lastText);
    }


    TEST_METHOD (BlockedAndWriteProtected_ShowsTheBlockedMessage)
    {
        Rig  rig;



        rig.result.diskClass        = DiskCheckClass::Blocked;
        rig.result.blockedDisk      = DiskCheckBlocked::CassoLink;
        rig.result.isWriteProtected = true;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Blocked, L"the outcome");
        Assert::IsFalse (rig.HasSentGo(), L"no go-ahead");
    }


    TEST_METHOD (Declined_NeverSendsGo)
    {
        Rig  rig;



        rig.result        = MakeData (DiskCheckFormat::ProDos);
        rig.prompt.answer = false;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Declined, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "end" }, L"the confirmation, then Cancel");
        Assert::AreEqual (DiskCheck::GetConfirmationText (rig.result), rig.prompt.lastText);
    }


    TEST_METHOD (FailedCheck_NeverSendsGo_OrPrompts)
    {
        Rig  rig;



        rig.result            = MakeData (DiskCheckFormat::Dos33);
        rig.prompt.answer     = true;
        rig.link.checkResult  = HRESULT_FROM_WIN32 (ERROR_TIMEOUT);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_TIMEOUT), rig.Open(), L"the link's failure");

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::CheckFailed, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check" }, L"nothing after the check");
    }


    TEST_METHOD (CheckEndedByTheApple_NeverSendsGo)
    {
        Rig  rig;



        rig.result                  = MakeData (DiskCheckFormat::Dos33);
        rig.prompt.answer           = true;
        rig.link.isWaiting          = false;
        rig.link.checkStatus.error  = CassoLinkHost::kErrorDrive;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::CheckFailed, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check" }, L"nothing after the check");
        Assert::AreEqual<int> (CassoLinkHost::kErrorDrive, rig.status.error, L"the Apple's Status");
    }


    TEST_METHOD (WriteProtected_NeverSendsGo_AndShowsItsMessage)
    {
        Rig  rig;



        rig.result                  = MakeData (DiskCheckFormat::Dos33);
        rig.result.isWriteProtected = true;
        rig.prompt.answer           = true;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::WriteProtected, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "end", "protected" }, L"Cancel, then the message, with no confirmation");
    }


    TEST_METHOD (Unreadable_Declined_NeverSendsGo)
    {
        Rig  rig;



        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Declined, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "end" }, L"the confirmation, then Cancel");
        Assert::AreEqual (std::string ("Casso Explorer can't read this disk. It may be unformatted or copy-protected. Erase the disk and continue?"), rig.prompt.lastText);
        Assert::AreEqual<int> (kDrive, rig.link.checkedDrive, L"the drive checked");
    }


    TEST_METHOD (Unreadable_Confirmed_SendsGoAfterTheAnswer)
    {
        Rig  rig;



        rig.prompt.answer = true;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Go, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "go" }, L"the go-ahead only after the confirmation");
    }


    TEST_METHOD (LaterPass_OfAnUnreadableDisk_SendsGoWithoutAPrompt)
    {
        Rig  rig;



        AssertSucceeded (rig.Open (true));

        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "go" }, L"no second prompt in one run");
    }


    TEST_METHOD (Confirmed_SendsGoAfterTheAnswer_WithTheWritingCommand)
    {
        Rig  rig;



        rig.result        = MakeData (DiskCheckFormat::Pascal);
        rig.prompt.answer = true;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Go, L"the outcome");
        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "go" }, L"the go-ahead only after the confirmation");
        Assert::AreEqual<int> (kCommand, rig.link.goCommand, L"the writing command");
        Assert::IsTrue (rig.link.goRequest == std::vector<Byte> (kRequest.begin(), kRequest.end()), L"its request");
    }


    TEST_METHOD (ThirteenSectorData_IsConfirmed)
    {
        Rig  rig;



        rig.result        = MakeData (DiskCheckFormat::Dos32);
        rig.prompt.answer = false;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.outcome == DiskCheckOutcome::Declined, L"the outcome");
        Assert::IsFalse (rig.HasSentGo(), L"no go-ahead");
    }


    TEST_METHOD (LaterPass_OfTheRunsPattern_SendsGoWithoutAPrompt)
    {
        Rig  rig;



        rig.result = MakeData (DiskCheckFormat::Unknown);

        AssertSucceeded (rig.Open (true));

        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "go" }, L"no prompt");
    }


    TEST_METHOD (LaterPass_OfARecognizedFormat_IsConfirmedAgain)
    {
        Rig  rig;



        rig.result        = MakeData (DiskCheckFormat::Dos33);
        rig.prompt.answer = false;

        AssertSucceeded (rig.Open (true));

        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "end" }, L"confirmed again, and declined");
    }


    TEST_METHOD (TestDisk_WithItsPatternOrAnEmptyVolume_SendsGoWithoutAPrompt)
    {
        for (DiskCheckFormat format : { DiskCheckFormat::Unknown, DiskCheckFormat::Dos33, DiskCheckFormat::ProDos })
        {
            Rig  rig;



            rig.result           = MakeData (format);
            rig.result.hasDiskId = true;

            AssertSucceeded (rig.Open());

            Assert::IsTrue (rig.log == std::vector<std::string> { "check", "go" }, L"a disk the test wrote isn't confirmed");
        }
    }


    TEST_METHOD (TestDisk_WithFiles_IsConfirmed)
    {
        Rig  rig;



        rig.result           = MakeData (DiskCheckFormat::ProDos);
        rig.result.hasDiskId = true;
        rig.result.hasFiles  = true;
        rig.prompt.answer    = false;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "end" }, L"a tested disk used since is confirmed");
    }


    TEST_METHOD (FirstPass_OfAnUnknownFormat_IsConfirmed)
    {
        Rig  rig;



        rig.result        = MakeData (DiskCheckFormat::Unknown);
        rig.prompt.answer = false;

        AssertSucceeded (rig.Open());

        Assert::IsTrue (rig.log == std::vector<std::string> { "check", "confirm", "keep", "end" }, L"confirmed");
    }


    //  The Apple's pages and counts decoded into a reply: each page's place
    //  and sector, its bytes, and the read mask.
    TEST_METHOD (Pages_AndCounts_DecodeIntoTheReply)
    {
        static constexpr int  kPlace  = 4;
        static constexpr int  kSector = 9;

        DiskCheckReply     reply;
        std::vector<Byte>  page   (DiskCheckGate::kPageBytes, 0);
        std::vector<Byte>  counts (DiskCheckGate::kCountsBytes, 0);
        Word               crc    = 0;



        page[0] = (Byte) ((kPlace << DiskCheckGate::kSectorBits) | kSector);

        for (int i = 0; i < DiskCheckReply::kSectorBytes; i++)
        {
            page[(size_t) (1 + i)] = (Byte) i;
        }

        crc = CassoLinkCodec::ComputeCrc (std::span<const Byte> (page).subspan (1, DiskCheckReply::kSectorBytes));
        page[DiskCheckGate::kPageBytes - 2] = (Byte) (crc & 0xFF);
        page[DiskCheckGate::kPageBytes - 1] = (Byte) (crc >> 8);

        AssertSucceeded (DiskCheckGate::AddSectorPage (page, reply));

        Assert::AreEqual<size_t> (1, reply.sectorTracks.size(), L"one track");
        Assert::AreEqual (17, reply.sectorTracks[0].track, L"place 4 is track 17");
        Assert::AreEqual<int> (1 << kSector, reply.sectorTracks[0].readMask, L"the read mask");
        Assert::AreEqual<int> (0x7F, reply.sectorTracks[0].bytes[(size_t) (kSector * DiskCheckReply::kSectorBytes + 0x7F)], L"the sector's bytes at its physical place");

        page[DiskCheckGate::kPageBytes - 1] ^= 0xFF;
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DiskCheckGate::AddSectorPage (page, reply), L"a bad CRC");

        counts[0] = DiskCheckGate::kWriteProtectedFlag;
        counts[1] = 16;
        counts[2 * 34 + 2] = 13;

        AssertSucceeded (DiskCheckGate::ApplyCounts (counts, reply));

        Assert::IsTrue (reply.isWriteProtected, L"the flag");
        Assert::AreEqual (16, reply.fields16[0], L"track 0's 16-sector fields");
        Assert::AreEqual (13, reply.fields13[34], L"track 34's 13-sector fields");
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), DiskCheckGate::ApplyCounts (std::span<const Byte> (counts).first (10), reply), L"a short reply");
    }
};





