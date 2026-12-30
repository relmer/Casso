#include "Pch.h"

#include "ScriptedApple.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHeartbeatTests
//
//  When the host sends a heartbeat: about every kHeartbeatMs while the next
//  packet is the PC's to send, and at no other time.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkHeartbeatTests)
{
public:

    static constexpr Byte  kBeat = CassoLinkCodec::kStreamHeartbeat;

    //  PC work that takes ms, with the heartbeats that the thread of a real
    //  port sends during it.
    static void  Work (ScriptedLine & line, DWORD ms)
    {
        static constexpr DWORD  kPollMs = 10;

        for (DWORD at = 0; at < ms; at += kPollMs)
        {
            line.apple->Advance (kPollMs);
            AssertSucceeded (line.host->SendDueHeartbeat());
        }
    }



    TEST_METHOD (AfterAReady_OneIsSentEachInterval)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  beats;



        line.TakeReady();
        AssertSucceeded (line.host->ServeOne (CassoLinkHost::kHeartbeatMs * 10));

        beats = line.apple->GetControls (kBeat);
        Assert::IsTrue (beats.size() >= 9 && beats.size() <= 10, L"one each interval");

        for (size_t i = 1; i < beats.size(); i++)
        {
            Assert::AreEqual ((uint64_t) CassoLinkHost::kHeartbeatMs, beats[i].ms - beats[i - 1].ms);
        }
    }



    //  A 6551 drops a byte that comes before the program reads the last one,
    //  so a Cancel is sent once the program has had time to read a heartbeat.
    TEST_METHOD (ACancel_IsNotSentDirectlyAfterAHeartbeat)
    {
        static constexpr uint64_t  kReadMs = 5;

        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  beats;
        std::vector<ScriptedApple::Event>  cancels;



        line.TakeReady();
        Work (line, CassoLinkHost::kHeartbeatMs);
        AssertSucceeded (line.host->Cancel());

        beats   = line.apple->GetControls (kBeat);
        cancels = line.apple->GetControls (CassoLinkCodec::kStreamCancel);
        Assert::AreEqual ((size_t) 1, beats.size());
        Assert::AreEqual ((size_t) 1, cancels.size());
        Assert::AreEqual (beats[0].ms + kReadMs, cancels[0].ms);
    }



    //  The Apple measures the time between two heartbeats, so a slow write of
    //  one isn't followed by the next at once.
    TEST_METHOD (AfterASlowWrite_TheNextIsAFullIntervalLater)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  beats;



        line.TakeReady();
        line.apple->stallMs = CassoLinkHost::kHeartbeatMs * 3;
        Work (line, 1000);

        beats = line.apple->GetControls (kBeat);
        Assert::IsTrue (beats.size() >= 10);

        for (size_t i = 1; i < beats.size(); i++)
        {
            Assert::IsTrue (beats[i].ms - beats[i - 1].ms >= CassoLinkHost::kHeartbeatMs, std::format (L"heartbeat {}", i).c_str());
        }
    }



    TEST_METHOD (DuringSlowPCWork_TheyGoOn)
    {
        ScriptedLine  line;



        line.TakeReady();
        Work (line, 5000);

        Assert::IsTrue (line.apple->GetControls (kBeat).size() >= 80);
    }



    TEST_METHOD (NoneIsSent_FromAPacketsFirstByteUntilTheReady)
    {
        ScriptedLine  line;



        line.TakeReady();
        AssertSucceeded (line.host->SendLabel ("READING"));
        Work (line, 1000);

        Assert::IsTrue (line.apple->GetControls (kBeat).empty(), L"a Ready is due");

        line.apple->SendReady();
        AssertSucceeded (line.host->ServeOne (10));
        Work (line, 200);

        Assert::IsFalse (line.apple->GetControls (kBeat).empty(), L"after the Ready");
    }



    TEST_METHOD (NoneIsSent_WhileAReplyIsDue)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendStatus (1500, 1); };
        AssertSucceeded (line.ReadOne());

        Assert::IsTrue (line.apple->GetControls (kBeat).empty());
    }



    //  In the middle of a write, the Acknowledge requests a sector, so the
    //  next packet is the PC's.
    TEST_METHOD (AfterAnAcknowledgeThatRequestsAPacket_TheyAreSent)
    {
        ScriptedLine       line;
        const Byte         sectors[] = { 5 };
        std::vector<Byte>  data (CassoLinkHost::kSectorSize, 0xE5);
        CassoLinkStatus    status;
        size_t             during    = 0;



        line.TakeReady();

        line.host->SetActivitySink ([&] (const std::string &)
        {
            Work (line, 1000);
            during = line.apple->GetControls (kBeat).size();
        });

        line.apple->onPacket = [&line] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kWriteSectors)
            {
                line.apple->SendPacket (CassoLinkCodec::kAcknowledge, { CassoLinkCodec::kNak, 5, 0 });
            }
            else
            {
                line.apple->SendStatus();
            }
        };

        AssertSucceeded (line.host->WriteSectors (1, 0, sectors, data, status));
        Assert::IsTrue (during >= 15, L"during the work before the sector");
        Assert::AreEqual (during, line.apple->GetControls (kBeat).size(), L"none after the sector's first byte");
    }



    TEST_METHOD (AfterAnAcknowledgeThatIsTheReply_NoneIsSent)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendPacket (CassoLinkCodec::kAcknowledge, { CassoLinkCodec::kAck, 0, 0 }); };
        AssertSucceeded (line.host->SetSpeed (0x10));
        Work (line, 1000);

        Assert::IsTrue (line.apple->GetControls (kBeat).empty(), L"a Ready is due after it");
    }



    //  ScriptedApple fails the test on a reserved byte inside a packet, so this
    //  checks that each packet is one write, and each heartbeat another.
    TEST_METHOD (APacketAfterHeartbeats_IsAWriteOfItsBytesAlone)
    {
        ScriptedLine  line;



        line.TakeReady();
        Work (line, 200);
        AssertSucceeded (line.host->Exit());

        Assert::AreEqual (line.apple->events.size(), line.apple->writeSizes.size());
        Assert::AreEqual<int> (CassoLinkCodec::kExit, line.apple->events.back().packet.command);
        Assert::IsTrue (std::all_of (line.apple->writeSizes.begin(), line.apple->writeSizes.end() - 1, [] (size_t size) { return size == 1; }));
    }



    TEST_METHOD (AProgramBeforeTheStreamRules_GetsNone)
    {
        ScriptedLine  line;



        line.host->SetStreamRulesVersion (LinkProgram::kProgramVersion + 1);
        line.apple->SendReady();
        AssertSucceeded (line.host->ServeOne (10));
        Work (line, 1000);

        Assert::IsTrue (line.apple->GetControls (kBeat).empty());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kIdle).size(), L"an Idle after its Ready");
    }



    //  A key arrives while the PC's turn lasts, among the heartbeats.
    TEST_METHOD (AKeyDuringHeartbeats_IsRead)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->SendPacket (CassoLinkCodec::kWaitForKey, { CassoLinkCodec::kKeyQuit }, 300);
        AssertSucceeded (line.host->AnswerBusy (1000));
        line.apple->SendReady();
        AssertSucceeded (line.host->AnswerBusy (1000));
        AssertSucceeded (line.host->AnswerBusy (1000));

        Assert::IsTrue (line.host->TakeQuit());
    }



    //  One Idle with a payload byte for a stretch of the PC's work, then
    //  heartbeats, and one without for the end of the user's operation.
    TEST_METHOD (AStretchOfWork_IsOneIdleAndThenHeartbeats)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  idles;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendReady(); };

        for (int i = 0; i < 20; i++)
        {
            AssertSucceeded (line.host->AnswerBusy (100));
        }

        idles = line.apple->GetPackets (CassoLinkCodec::kIdle);
        Assert::AreEqual ((size_t) 1, idles.size(), L"none after each Ready");
        Assert::AreEqual ((size_t) 1, idles[0].packet.payload.size());
        Assert::IsTrue   (line.apple->GetControls (kBeat).size() >= 30);

        AssertSucceeded (line.host->FinishOperation());

        idles = line.apple->GetPackets (CassoLinkCodec::kIdle);
        Assert::AreEqual ((size_t) 2, idles.size());
        Assert::IsTrue   (idles[1].packet.payload.empty());
    }



    //  An idle link's heartbeats aren't packets from the Apple, so an Apple
    //  that is off is detected in the time of kMostResyncs resyncs.
    TEST_METHOD (AnIdleLinksSilence_IsResyncsThenALostLink)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  resyncs;
        uint64_t                           ready  = 0;
        bool                               isLost = false;



        line.TakeReady();
        ready = line.apple->GetTickMs();

        while (!isLost && line.apple->GetTickMs() < ready + 60000)
        {
            AssertSucceeded (line.host->ServeOne (100));
            AssertSucceeded (line.host->CheckIdleLink (isLost));
        }

        resyncs = line.apple->GetControls (CassoLinkCodec::kStreamResync);

        Assert::IsTrue   (isLost);
        Assert::AreEqual ((size_t) CassoLinkHost::kMostResyncs, resyncs.size());
        Assert::IsTrue   (resyncs[0].ms - ready >= CassoLinkHost::kReplyMs && resyncs[0].ms - ready < CassoLinkHost::kReplyMs + 200);
        Assert::IsTrue   (resyncs[1].ms - resyncs[0].ms >= CassoLinkHost::kResyncMs);
        Assert::IsFalse  (line.apple->GetControls (kBeat).empty());
    }



    TEST_METHOD (AnIdleLinkWithAReadyAfterEachResync_GoesOn)
    {
        ScriptedLine  line;
        bool          isLost = false;



        line.TakeReady();
        line.apple->onResync = [&line] () { line.apple->SendReady(); };

        for (int i = 0; i < 600 && !isLost; i++)
        {
            AssertSucceeded (line.host->ServeOne (100));
            AssertSucceeded (line.host->CheckIdleLink (isLost));
        }

        Assert::IsFalse (isLost);
        Assert::IsTrue  (line.apple->GetControls (CassoLinkCodec::kStreamResync).size() >= 15);
    }
};
