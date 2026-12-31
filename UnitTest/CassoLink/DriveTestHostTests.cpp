#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeApple.h"
#include "InMemoryCassoLinkFolder.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHostTests
//
//  The host's drive test requests against FakeApple: a test's request with
//  the module loaded first and its replies passed on, the results area read
//  page by page, and the hold on every other packet while a test runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestHostTests)
{
public:

    static constexpr DWORD  kWaitMs  = 10000;
    static constexpr DWORD  kPollMs  = 10;
    static constexpr DWORD  kQuietMs = 300;

    //  FakeApple at one end of a line, a host at the other.
    struct Rig
    {
        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;

        explicit Rig (bool isVirtual = true)
        {
            if (isVirtual)
            {
                InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
            }
            else
            {
                InProcessByteStream::CreatePair (appleEnd, pcEnd);
            }

            apple.Attach (appleEnd);
            host = std::make_unique<CassoLinkHost> (pcEnd, folder, [] () { return std::array<Byte, 4> {}; });
            AssertSucceeded (host->PromptReady());
        }

        ~Rig()
        {
            apple.Detach();
        }
    };

    static bool  WaitFor (const std::function<bool()> & isDone)
    {
        auto  deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (kWaitMs);
        bool  done     = isDone();

        while (!done && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));
            done = isDone();
        }

        return done;
    }

    static std::vector<Byte>  MakeTrack (Byte track)
    {
        std::vector<Byte>  payload (1 + 16, 0);

        payload[0] = track;
        return payload;
    }

    static std::vector<Byte>  MakeResults()
    {
        std::vector<Byte>  results (CassoLinkHost::kDriveTestResultsPages * CassoLinkCodec::kPageSize, 0);

        for (size_t i = 0; i < results.size(); i++)
        {
            results[i] = (Byte) ((i & 0xFF) ^ (i >> 8));
        }

        return results;
    }



    TEST_METHOD (RunDriveTest_LoadsTheModule_AndPassesEachTrackOn)
    {
        Rig                           rig;
        std::vector<CassoLinkPacket>  replies;
        CassoLinkStatus               status;
        const Byte                    request[] = { 1, 0, 1, 1, 0 };
        Byte                          id        = 0;
        Byte                          version   = 0;



        rig.apple.driveTestTracks = { MakeTrack (0), MakeTrack (1) };

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, [&replies] (const CassoLinkPacket & packet) { replies.push_back (packet); }, status));

        Assert::AreEqual<size_t> (2, replies.size(), L"a reply for each track");
        Assert::AreEqual<int> (CassoLinkCodec::kDriveTestTrack, replies[0].command);
        Assert::AreEqual<int> (0, replies[0].payload.at (0), L"track 0 first");
        Assert::AreEqual<int> (1, replies[1].payload.at (0), L"then track 1");
        Assert::AreEqual<int> (2, status.done, L"the Status after the tracks");
        Assert::IsFalse (rig.host->IsDriveTestRunning(), L"the run ended with its Status");

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual<int> (LinkProgram::kDriveTestModuleId,      id,      L"the drive test module was loaded");
        Assert::AreEqual<int> (LinkProgram::kDriveTestModuleVersion, version);
    }


    TEST_METHOD (RunDriveTest_AcknowledgesEachSpeedReading)
    {
        Rig                           rig;
        std::vector<CassoLinkPacket>  replies;
        CassoLinkStatus               status;
        const Byte                    request[] = { 1 };
        const std::vector<Byte>       reading   = { 4, 0x10, 0x74, 0x0C };



        rig.apple.driveTestSpeedReadings = { reading, reading, reading };

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&replies] (const CassoLinkPacket & packet) { replies.push_back (packet); }, status));

        Assert::AreEqual<size_t> (3, replies.size(),               L"each reading passed on");
        Assert::AreEqual<int> (CassoLinkCodec::kDriveTestSpeedReading, replies[0].command);
        Assert::AreEqual<int> (3, rig.apple.driveTestAcks.load(), L"a keepalive after each reading");
    }


    TEST_METHOD (RunDriveTest_AfterCancel_SendsNoKeepalive)
    {
        Rig                           rig;
        CassoLinkStatus               status;
        const Byte                    request[] = { 1 };
        const std::vector<Byte>       reading   = { 4, 0x10, 0x74, 0x0C };



        rig.apple.driveTestSpeedReadings = { reading, reading };

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&rig] (const CassoLinkPacket &) { rig.host->Cancel(); }, status));

        Assert::AreEqual<int> (1, rig.apple.driveTestAcks.load(), L"the first reading's keepalive went before the Cancel");
    }


    TEST_METHOD (ReadDriveTestResults_ReturnsEveryPage)
    {
        Rig                rig;
        std::vector<Byte>  results;
        CassoLinkStatus    status;



        rig.apple.driveTestResults = MakeResults();
        rig.apple.SetLoadedModule (LinkProgram::kDriveTestModuleId, LinkProgram::kDriveTestModuleVersion);

        AssertSucceeded (rig.host->ReadDriveTestResults (results, status));

        Assert::AreEqual<size_t> (CassoLinkHost::kDriveTestResultsPages * CassoLinkCodec::kPageSize, results.size());
        Assert::IsTrue (results == rig.apple.driveTestResults, L"the results area as the Apple has it");
        Assert::AreEqual<int> (0, status.error);
    }


    TEST_METHOD (ReadDriveTestResults_WithADamagedPage_FailsWithNoResults)
    {
        Rig                rig;
        std::vector<Byte>  results;
        CassoLinkStatus    status;
        HRESULT            hr = S_OK;



        rig.apple.driveTestResults = MakeResults();
        rig.apple.damagedPage      = 2;
        rig.apple.SetLoadedModule (LinkProgram::kDriveTestModuleId, LinkProgram::kDriveTestModuleVersion);

        hr = rig.host->ReadDriveTestResults (results, status);

        Assert::AreEqual<HRESULT> (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
        Assert::IsTrue (results.empty(), L"no results from a damaged read");
    }


    //  While the test runs, a history line from another thread is held
    //  until the Status, and only Cancel reaches the Apple.
    TEST_METHOD (WhileATestRuns_AnotherThreadsPackets_WaitForTheStatus_AndCancelIsSent)
    {
        Rig              rig (false);
        CassoLinkStatus  status;
        HRESULT          ran       = E_FAIL;
        HRESULT          logged    = E_FAIL;
        const Byte       request[] = { 1 };
        std::jthread     runner;   // joined after a failed assertion as well
        std::jthread     logger;
        bool             held      = false;
        bool             isLogged  = false;



        rig.apple.holdDriveTest = true;

        runner = std::jthread ([&] () { ran = rig.host->RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, nullptr, status); });

        held = WaitFor ([&rig] () { return rig.apple.driveTestHeld.load(); });
        Assert::IsTrue (held, L"the test is running on the Apple");

        logger = std::jthread ([&] () { logged = rig.host->PromptReady(); logged = SUCCEEDED (logged) ? rig.host->SendLog (1, 2, "HELLO") : logged; });

        std::this_thread::sleep_for (std::chrono::milliseconds (kQuietMs));

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            Assert::IsTrue (rig.apple.heardDuringTest.empty(), L"nothing reaches the Apple during the test");
            Assert::IsTrue (rig.apple.logs.empty(),            L"the history line waits");
        }

        AssertSucceeded (rig.host->Cancel());

        runner.join();
        logger.join();

        AssertSucceeded (ran);
        AssertSucceeded (logged);

        isLogged = WaitFor ([&rig] () { std::lock_guard<std::mutex>  guard (rig.apple.lock); return !rig.apple.logs.empty(); });
        Assert::IsTrue (isLogged, L"the history line is sent after the Status");

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            Assert::AreEqual<size_t> (1, rig.apple.heardDuringTest.size(), L"one command during the test");
            Assert::AreEqual<int> (CassoLinkCodec::kCancel, rig.apple.heardDuringTest[0], L"and it is Cancel");
            Assert::AreEqual (std::string ("HELLO"), rig.apple.logs[0]);
        }
    }
};
