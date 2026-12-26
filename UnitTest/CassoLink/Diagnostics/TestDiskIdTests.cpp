#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "FakeDiskCheck.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/Diagnostics/TestDiskId.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskIdTests
//
//  The ID a run writes: the one on the disk, the last disk's after "Same
//  disk", or a new one. The prompt is a fake.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TestDiskIdTests)
{
public:

    static constexpr const char  * kLastId    = "A1B2C3D4E5F60718293A4B5C6D7E8F90";
    static constexpr const char  * kLastLabel = "Scratch disk 1";
    static constexpr Byte          kVerify    = CassoLinkCodec::kDriveTestVerify;


    struct Rig
    {
        std::vector<std::string>  log;
        FakeDiskCheckPrompt       prompt { log };
        std::vector<Byte>         request;


        Rig()
        {
            TrackVerifyTest::BuildRequest (1, 0, 34, 1, 0, 0, DiskId(), request);
        }


        //  The ID in the request, as text.
        std::string  GetRequestId() const
        {
            DiskId  id = {};



            std::copy_n (request.begin() + (ptrdiff_t) TrackVerifyTest::kRequestDiskId, id.size(), id.begin());
            return TestDiskId::ToText (id);
        }
    };


    static KnownDisk  MakeLast()
    {
        return { kLastId, kLastLabel };
    }


    static DiskCheckResult  MakeData (DiskCheckFormat format, bool isIdSectorRead)
    {
        DiskCheckResult  result;



        result.diskClass      = DiskCheckClass::Data;
        result.format         = format;
        result.isIdSectorRead = isIdSectorRead;
        return result;
    }


    TEST_METHOD (DiskWithAnId_IsWrittenWithTheSameId)
    {
        Rig              rig;
        TestDiskId       disk (MakeLast());
        DiskCheckResult  result = MakeData (DiskCheckFormat::Unknown, true);



        result.hasDiskId = true;
        result.diskId    = { 0x11, 0x22, 0x33 };

        Assert::IsTrue (disk.Choose (result, kVerify, rig.request, rig.prompt, nullptr), L"the run goes ahead");
        Assert::AreEqual (std::string ("11223300000000000000000000000000"), rig.GetRequestId(), L"the request's ID");
        Assert::AreEqual (rig.GetRequestId(), disk.GetText(), L"the run's ID");
        Assert::IsTrue (rig.log.empty(), L"no prompt");
    }


    TEST_METHOD (UnreadableId_SameDisk_HasTheLastDisksId)
    {
        Rig              rig;
        TestDiskId       disk (MakeLast());
        DiskCheckResult  blank;



        rig.prompt.sameDisk = SameDiskAnswer::Same;

        Assert::IsTrue (disk.Choose (blank, kVerify, rig.request, rig.prompt, nullptr), L"the run goes ahead");
        Assert::AreEqual (std::string (kLastId), rig.GetRequestId(), L"the request's ID");
        Assert::AreEqual (std::string ("Casso Explorer can't read the ID on this disk. Is it the same disk as \"Scratch disk 1\"?"), rig.prompt.lastText);
    }


    TEST_METHOD (LastDiskWithOnlyAName_IsAskedAboutForAnyDiskWithNoId)
    {
        Rig              rig;
        KnownDisk        last   = MakeLast();
        DiskCheckResult  result = MakeData (DiskCheckFormat::Dos33, true);



        rig.prompt.sameDisk = SameDiskAnswer::Same;

        Assert::IsTrue (TestDiskId (last).Choose (result, kVerify, rig.request, rig.prompt, nullptr));
        Assert::IsTrue (rig.log.empty(), L"a disk with an ID has it there");

        last.isByName = true;

        Assert::IsTrue (TestDiskId (last).Choose (result, kVerify, rig.request, rig.prompt, nullptr));
        Assert::AreEqual<size_t> (1, rig.log.size());
        Assert::AreEqual (std::string (kLastId), rig.GetRequestId(), L"the name's ID is written on the disk");
    }


    TEST_METHOD (UnreadableId_DifferentDisk_HasANewId)
    {
        Rig              rig;
        TestDiskId       disk (MakeLast());
        DiskCheckResult  result = MakeData (DiskCheckFormat::Unknown, false);



        rig.prompt.sameDisk = SameDiskAnswer::Different;

        Assert::IsTrue (disk.Choose (result, kVerify, rig.request, rig.prompt, nullptr), L"the run goes ahead");
        Assert::IsTrue (rig.log == std::vector<std::string> { "same disk" }, L"one prompt");
        Assert::AreNotEqual (std::string (kLastId), rig.GetRequestId(), L"another ID");
        Assert::AreEqual (rig.GetRequestId(), disk.GetText(), L"the run's ID");
    }


    TEST_METHOD (UnreadableId_Canceled_EndsTheRunWithNothingWritten)
    {
        std::vector<std::string>  log;
        FakeDiskCheckLink         link    (log);
        FakeDiskCheckPrompt       prompt  (log);
        TestDiskId                disk    (MakeLast());
        Rig                       rig;
        DiskCheckOutcome          outcome = DiskCheckOutcome::Go;
        CassoLinkStatus           status;



        DiskCheckGate  gate (link, prompt, [] (const DiskCheckReply &) { return DiskCheckResult(); },
                             [&disk, &prompt] (const DiskCheckResult & result, Byte command, std::vector<Byte> & ioRequest, const std::function<void()> & keepWaiting)
        {
            return disk.Choose (result, command, ioRequest, prompt, keepWaiting);
        });

        prompt.answer   = true;
        prompt.sameDisk = SameDiskAnswer::Canceled;

        AssertSucceeded (gate.Open (1, kVerify, rig.request, false, outcome, status));

        Assert::IsTrue (outcome == DiskCheckOutcome::Declined, L"the outcome");
        Assert::IsTrue (log == std::vector<std::string> { "check", "confirm", "keep", "same disk", "keep", "end" }, L"no go-ahead");
        Assert::IsTrue (disk.GetText().empty(), L"the run has no disk");
    }


    TEST_METHOD (GoAhead_HasTheChosenId)
    {
        std::vector<std::string>  log;
        FakeDiskCheckLink         link    (log);
        FakeDiskCheckPrompt       prompt  (log);
        TestDiskId                disk    (MakeLast());
        Rig                       rig;
        DiskCheckOutcome          outcome = DiskCheckOutcome::CheckFailed;
        CassoLinkStatus           status;



        DiskCheckGate  gate (link, prompt, [] (const DiskCheckReply &) { return DiskCheckResult(); },
                             [&disk, &prompt] (const DiskCheckResult & result, Byte command, std::vector<Byte> & ioRequest, const std::function<void()> & keepWaiting)
        {
            return disk.Choose (result, command, ioRequest, prompt, keepWaiting);
        });

        prompt.answer   = true;
        prompt.sameDisk = SameDiskAnswer::Same;

        AssertSucceeded (gate.Open (1, kVerify, rig.request, false, outcome, status));

        rig.request = link.goRequest;

        Assert::IsTrue (outcome == DiskCheckOutcome::Go, L"the outcome");
        Assert::AreEqual (std::string (kLastId), rig.GetRequestId(), L"the ID sent to the Apple");
    }


    //  A disk another program formatted, and a disk on a drive with no last
    //  disk, has a new ID with no prompt.
    TEST_METHOD (DiskThatCantBeTheLastOne_HasNoPrompt)
    {
        DiskCheckResult  results[] = { MakeData (DiskCheckFormat::Dos33, true), MakeData (DiskCheckFormat::Dos32, false), MakeData (DiskCheckFormat::Unknown, true) };



        for (const DiskCheckResult & result : results)
        {
            Rig         rig;
            TestDiskId  disk (MakeLast());



            Assert::IsTrue (disk.Choose (result, kVerify, rig.request, rig.prompt, nullptr), L"the run goes ahead");
            Assert::IsTrue (rig.log.empty(), L"no prompt");
            Assert::AreNotEqual (std::string (kLastId), rig.GetRequestId(), L"another ID");
        }

        Rig         rig;
        TestDiskId  first;



        Assert::IsTrue (first.Choose (DiskCheckResult(), kVerify, rig.request, rig.prompt, nullptr), L"the drive's first disk");
        Assert::IsTrue (rig.log.empty(), L"no prompt");
    }


    TEST_METHOD (LaterCheck_WritesTheRunsId_WithNoPrompt)
    {
        Rig              rig;
        TestDiskId       disk (MakeLast());
        DiskCheckResult  blank;



        rig.prompt.sameDisk = SameDiskAnswer::Same;

        disk.Choose (blank, kVerify, rig.request, rig.prompt, nullptr);

        TrackVerifyTest::BuildRequest (1, 0, 34, 2, 0, 0, DiskId(), rig.request);

        Assert::IsTrue (disk.Choose (blank, kVerify, rig.request, rig.prompt, nullptr), L"the later pass goes ahead");
        Assert::AreEqual (std::string (kLastId), rig.GetRequestId(), L"the same ID");
        Assert::IsTrue (rig.log == std::vector<std::string> { "same disk" }, L"one prompt in the run");
    }


    TEST_METHOD (StepperTestsRequest_IsNotChanged)
    {
        Rig                rig;
        TestDiskId         disk;
        std::vector<Byte>  before = rig.request;



        Assert::IsTrue (disk.Choose (DiskCheckResult(), CassoLinkCodec::kStepTestStep, rig.request, rig.prompt, nullptr), L"the run goes ahead");
        Assert::IsTrue (before == rig.request, L"the request");
        Assert::IsTrue (disk.IsChosen(), L"the ID is set for the format after it");
    }


    TEST_METHOD (Text_IsThirtyTwoHexDigits)
    {
        DiskId  id = TestDiskId::Make();
        DiskId  parsed;



        Assert::IsTrue (TestDiskId::TryParse (TestDiskId::ToText (id), parsed), L"the text parses");
        Assert::IsTrue (id == parsed, L"to the same ID");
        Assert::IsFalse (TestDiskId::TryParse ("", parsed), L"no text");
        Assert::IsFalse (TestDiskId::TryParse ("A1B2C3D4E5F60718293A4B5C6D7E8FXX", parsed), L"a digit that isn't hex");
        Assert::IsFalse (TestDiskId::TryParse ("A1B2", parsed), L"too short");
    }
};
