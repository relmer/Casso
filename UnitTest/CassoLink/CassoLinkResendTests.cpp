#include "Pch.h"

#include "InMemoryCassoLinkFolder.h"
#include "ScriptedApple.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkResendTests
//
//  A reply from the Apple damaged or lost on the line: the host sends the
//  request again, and the read succeeds from the next reply. Apple is a
//  program before the stream rules, and ScriptedLine is one with them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkResendTests)
{
public:

    static constexpr Byte  kTrack = 12;

    struct Apple
    {
        std::shared_ptr<InProcessByteStream>  hostEnd;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;
        std::vector<Byte>                     buffer;
        std::vector<std::string>              activity;

        Apple()
        {
            InProcessByteStream::CreateVirtualPair (hostEnd, appleEnd);

            host = std::make_unique<CassoLinkHost> (hostEnd, folder, [] () { return std::array<Byte, 4> {}; });
            host->SetOperationTimeout (5000);
            host->SetStreamRulesVersion (LinkProgram::kProgramVersion + 1);
            host->SetActivitySink ([this] (const std::string & text) { activity.push_back (text); });
        }

        void  Send (std::span<const Byte> bytes)
        {
            Assert::AreEqual (S_OK, appleEnd->Write (bytes.data(), bytes.size()));
        }

        void  SendPacket (Byte command, std::vector<Byte> payload)
        {
            std::vector<Byte>  wire;

            Assert::AreEqual (S_OK, CassoLinkCodec::Encode (command, payload, wire));
            Send (wire);
        }

        void  SendReady()
        {
            SendPacket (CassoLinkCodec::kReady, { (Byte) (LinkProgram::kProgramVersion & 0xFF), (Byte) (LinkProgram::kProgramVersion >> 8), LinkProgram::kShimVersion, 0x03 });
        }

        //  The sector's packet, with one byte of its data flipped when damaged.
        void  SendSector (Byte sector, bool damaged)
        {
            std::vector<Byte>  wire;

            Assert::AreEqual (S_OK, CassoLinkCodec::EncodeSectorData (kTrack, sector, Pattern (sector), wire));

            if (damaged)
            {
                wire[wire.size() / 2] ^= 0xFF;
            }

            Send (wire);
        }

        void  SendStatus (Byte done)
        {
            SendPacket (CassoLinkCodec::kStatus, { 1, 2, kTrack, done, CassoLinkHost::kErrorNone });
        }

        CassoLinkPacket  ReceivePacket()
        {
            CassoLinkPacket  packet;
            size_t           consumed = 0;
            bool             complete = false;
            Byte             chunk[4096];
            size_t           got      = 0;
            auto             until    = std::chrono::steady_clock::now() + std::chrono::seconds (5);

            for (;;)
            {
                Assert::AreEqual (S_OK, CassoLinkCodec::Decode (buffer, consumed, packet, complete));

                if (complete)
                {
                    buffer.erase (buffer.begin(), buffer.begin() + (ptrdiff_t) consumed);
                    return packet;
                }

                Assert::IsTrue (std::chrono::steady_clock::now() < until, L"a packet from the host");
                Assert::AreEqual (S_OK, appleEnd->Read (chunk, sizeof (chunk), 50, got));
                buffer.insert (buffer.end(), chunk, chunk + got);
            }
        }

        //  The Apple's side of one Read sectors, from its Ready to its Status.
        void  ServeRead (std::span<const Byte> sectors, int damagedIndex)
        {
            CassoLinkPacket  request;

            SendReady();

            request = ReceivePacket();
            Assert::AreEqual<int> (CassoLinkCodec::kReadSectors, request.command);

            for (size_t i = 0; i < sectors.size(); i++)
            {
                SendSector (sectors[i], (int) i == damagedIndex);
            }

            SendStatus ((Byte) sectors.size());
        }
    };

    static std::vector<Byte>  Pattern (Byte sector)
    {
        std::vector<Byte>  bytes (CassoLinkHost::kSectorSize);

        for (size_t i = 0; i < bytes.size(); i++)
        {
            bytes[i] = (Byte) (sector * 31 + i * 7);
        }

        return bytes;
    }



    TEST_METHOD (ADamagedSector_IsReadAgain)
    {
        Apple              apple;
        const Byte         sectors[] = { 0, 1, 2, 3 };
        std::vector<Byte>  data;
        std::vector<Byte>  expected;
        CassoLinkStatus    status;
        auto               reading   = std::async (std::launch::async, [&] () { return apple.host->ReadSectors (2, kTrack, sectors, data, status); });



        apple.ServeRead (sectors, 2);
        apple.ServeRead (sectors, -1);

        Assert::AreEqual (S_OK, reading.get());

        for (Byte sector : sectors)
        {
            std::vector<Byte>  one = Pattern (sector);

            expected.insert (expected.end(), one.begin(), one.end());
        }

        Assert::IsTrue (data == expected, L"every sector, from the second reply");
        Assert::AreEqual ((size_t) 1, apple.activity.size());
        Assert::IsTrue (apple.activity[0].find ("damaged") != std::string::npos);
    }



    TEST_METHOD (DamageOnEveryReply_FailsAfterTheResends)
    {
        Apple              apple;
        const Byte         sectors[] = { 0, 1 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        auto               reading   = std::async (std::launch::async, [&] () { return apple.host->ReadSectors (2, kTrack, sectors, data, status); });



        for (int i = 0; i <= CassoLinkHost::kMaxResends; i++)
        {
            apple.ServeRead (sectors, 0);
        }

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), reading.get());
    }



    //  A krunch runs on the Apple once it has the request, so a damaged
    //  progress packet is dropped and the next one read; the request is not
    //  sent again.
    TEST_METHOD (AKrunchsDamagedProgress_IsDropped_AndTheRequestNotSentAgain)
    {
        Apple              apple;
        CassoLinkStatus    status;
        CassoLinkPacket    request;
        std::vector<Byte>  wire;
        std::vector<int>   reported;
        auto               krunching = std::async (std::launch::async, [&] () { return apple.host->Krunch (1, 0x1234, [&] (Byte percent, Byte) { reported.push_back (percent); }, status); });



        apple.SendReady();
        request = apple.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kKrunch, request.command);
        Assert::IsTrue (request.payload == std::vector<Byte> { 1, 0x34, 0x12 }, L"the drive and the CRC, low byte first");

        Assert::AreEqual (S_OK, CassoLinkCodec::Encode (CassoLinkCodec::kKrunchProgress, std::vector<Byte> { 10, 0 }, wire));
        wire.back() ^= 0xFF;
        apple.Send (wire);
        apple.SendPacket (CassoLinkCodec::kKrunchProgress, { 60, 1 });
        apple.SendStatus (1);

        Assert::AreEqual (S_OK, krunching.get());
        Assert::IsTrue (reported == std::vector<int> { 60 });
        Assert::AreEqual<int> (1, status.done);
        Assert::IsTrue (apple.activity.empty(), L"not sent again");
    }



    //  Two Readies with no progress are a request the Apple didn't take, which
    //  is sent again.
    TEST_METHOD (AKrunchNotTaken_IsSentAgain)
    {
        Apple            apple;
        CassoLinkStatus  status;
        auto             krunching = std::async (std::launch::async, [&] () { return apple.host->Krunch (1, 0x1234, nullptr, status); });



        apple.SendReady();
        Assert::AreEqual<int> (CassoLinkCodec::kKrunch, apple.ReceivePacket().command);
        apple.SendReady();
        apple.SendReady();

        Assert::AreEqual<int> (CassoLinkCodec::kKrunch, apple.ReceivePacket().command, L"sent again");
        apple.SendPacket (CassoLinkCodec::kKrunchProgress, { 0, 0 });
        apple.SendStatus (0);

        Assert::AreEqual (S_OK, krunching.get());
        Assert::AreEqual ((size_t) 1, apple.activity.size());
    }



    //  Readies sent while the host was busy wait in a row: the request goes
    //  out on the newest one, and the older ones are not read as the Apple
    //  idle with the request lost.
    TEST_METHOD (QueuedReadies_TheRequestIsSentOnce)
    {
        Apple                 apple;
        CassoLinkStatus       status;
        std::future<HRESULT>  krunching;



        apple.SendReady();
        apple.SendReady();
        apple.SendReady();

        krunching = std::async (std::launch::async, [&] () { return apple.host->Krunch (1, 0x1234, nullptr, status); });

        Assert::AreEqual<int> (CassoLinkCodec::kKrunch, apple.ReceivePacket().command);
        apple.SendPacket (CassoLinkCodec::kKrunchProgress, { 0, 0 });
        apple.SendStatus (0);

        Assert::AreEqual (S_OK, krunching.get());
        Assert::IsTrue (apple.activity.empty(), L"not sent again");
    }



    //  Two Readies after progress are a Status lost on the line: the Apple
    //  took the request, and a second krunch would run against a directory
    //  that has changed, so it is not sent again.
    TEST_METHOD (AKrunchsLostStatus_IsDamage_AndTheRequestNotSentAgain)
    {
        Apple            apple;
        CassoLinkStatus  status;
        auto             krunching = std::async (std::launch::async, [&] () { return apple.host->Krunch (1, 0x1234, nullptr, status); });



        apple.SendReady();
        Assert::AreEqual<int> (CassoLinkCodec::kKrunch, apple.ReceivePacket().command);
        apple.SendPacket (CassoLinkCodec::kKrunchProgress, { 0, 0 });
        apple.SendReady();
        apple.SendReady();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), krunching.get());
        Assert::IsTrue (apple.activity.empty(), L"not sent again");
    }


    //  The stream rules from here on: what the host does when a reply doesn't
    //  come.
    static constexpr Byte    kResync   = CassoLinkCodec::kStreamResync;
    static constexpr size_t  kPartSize = 6;

    TEST_METHOD (ALostRequest_IsSentAgain_AfterAResyncAndItsReady)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  reads;
        std::vector<ScriptedApple::Event>  resyncs;



        line.TakeReady();
        line.apple->onResync = [&line] () { line.apple->SendReady (400); };
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { if (line.apple->GetPackets (CassoLinkCodec::kReadSectors).size() == 2) { line.apple->SendStatus(); } };

        AssertSucceeded (line.ReadOne());

        reads   = line.apple->GetPackets (CassoLinkCodec::kReadSectors);
        resyncs = line.apple->GetControls (kResync);

        Assert::AreEqual ((size_t) 2, reads.size());
        Assert::AreEqual ((size_t) 1, resyncs.size());
        Assert::AreEqual (reads[0].ms + CassoLinkHost::kReplyMs, resyncs[0].ms, L"in real time from the request's last byte");
        Assert::AreEqual (resyncs[0].ms + 400, reads[1].ms, L"after the resync's Ready, and not before");
    }



    TEST_METHOD (ALateReply_IsUsed_AndTheRequestNotSentAgain)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendStatus (2700); };

        AssertSucceeded (line.ReadOne());

        Assert::AreEqual ((size_t) 1, line.apple->GetControls (kResync).size());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
        Assert::IsTrue   (line.activity.empty());
    }



    //  An emulated Apple can stop for seconds of real time in the middle of a
    //  reply, as when its PC is busy.
    TEST_METHOD (AReplyThatPausesPartway_IsUsed_AndTheRequestNotSentAgain)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.SendStart (CassoLinkCodec::kStatus, { 1, 1, 0, 1, 0 }, kPartSize, 3500); };

        AssertSucceeded (line.ReadOne());

        Assert::AreEqual ((size_t) 2, line.apple->GetControls (kResync).size());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
        Assert::IsTrue   (line.activity.empty());
    }



    TEST_METHOD (AReplyCutOff_IsDropped_AtTheResyncsReady)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  reads;
        std::vector<ScriptedApple::Event>  resyncs;



        line.TakeReady();
        line.apple->onResync = [&line] () { line.apple->SendReady (400); };

        line.apple->onPacket = [&line] (const CassoLinkPacket &)
        {
            if (line.apple->GetPackets (CassoLinkCodec::kReadSectors).size() == 1)
            {
                line.SendStart (CassoLinkCodec::kSectorData, std::vector<Byte> (CassoLinkCodec::kSectorSize + 4), kPartSize);
            }
            else
            {
                line.apple->SendStatus();
            }
        };

        AssertSucceeded (line.ReadOne());

        reads   = line.apple->GetPackets (CassoLinkCodec::kReadSectors);
        resyncs = line.apple->GetControls (kResync);

        Assert::AreEqual ((size_t) 2, reads.size());
        Assert::AreEqual ((size_t) 1, resyncs.size());
        Assert::AreEqual (resyncs[0].ms + 400 + CassoLinkHost::kResyncMs, reads[1].ms, L"once nothing follows the Ready");
    }



    //  A disk with CassoLink on it has a Ready's bytes in its blocks.
    TEST_METHOD (AReadysBytes_InsideAReplyThatPauses_AreData)
    {
        ScriptedLine           line;
        const Byte             sectors[] = { 5 };
        std::vector<Byte>      ready;
        std::vector<Byte>      payload (CassoLinkCodec::kSectorSize + 4, (Byte) 0x11);
        std::vector<Byte>      wire;
        std::vector<Byte>      data;
        CassoLinkStatus        status;
        std::span<const Byte>  sector;
        Word                   crc       = 0;



        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kReady, std::vector<Byte> { 0, 0, 0, 0 }, ready));
        std::copy (ready.begin(), ready.end(), payload.begin() + 100);

        payload[0] = 0;
        payload[1] = 5;
        sector     = std::span<const Byte> (payload).subspan (2, CassoLinkCodec::kSectorSize);
        crc        = CassoLinkCodec::ComputeCrc (sector);

        payload[CassoLinkCodec::kSectorSize + 2] = (Byte) (crc & 0xFF);
        payload[CassoLinkCodec::kSectorSize + 3] = (Byte) (crc >> 8);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kSectorData, payload, wire));

        line.TakeReady();

        line.apple->onPacket = [&line, &wire] (const CassoLinkPacket &)
        {
            for (size_t i = 0; i < wire.size(); i++)
            {
                line.apple->SendByte (wire[i], i < kPartSize ? 1 : 2500 + i);
            }

            line.apple->SendStatus (3000);
        };

        AssertSucceeded (line.host->ReadSectors (1, 0, sectors, data, status));

        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
        Assert::IsTrue   (std::ranges::equal (data, sector), L"the sector as sent");
    }



    TEST_METHOD (AResyncWithNoReply_IsSentAgainAfterASecond)
    {
        ScriptedLine                       line;
        std::vector<ScriptedApple::Event>  resyncs;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendStatus (4500); };

        AssertSucceeded (line.ReadOne());

        resyncs = line.apple->GetControls (kResync);
        Assert::AreEqual ((size_t) 3, resyncs.size());
        Assert::AreEqual ((uint64_t) CassoLinkHost::kResyncMs, resyncs[1].ms - resyncs[0].ms);
        Assert::AreEqual ((uint64_t) CassoLinkHost::kResyncMs, resyncs[2].ms - resyncs[1].ms);
    }



    //  A Ready with no resync sent is from before the request, or a second one
    //  after an earlier resync.
    TEST_METHOD (AReadyWithNoResync_IsPassedOver)
    {
        ScriptedLine  line;



        line.TakeReady();

        line.apple->onPacket = [&line] (const CassoLinkPacket &)
        {
            line.apple->SendReady  (10);
            line.apple->SendReady  (20);
            line.apple->SendStatus (300);
        };

        AssertSucceeded (line.ReadOne());

        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
        Assert::IsTrue   (line.apple->GetControls (kResync).empty());
    }



    TEST_METHOD (ALabelsReady_IsItsReply)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket & packet) { packet.command == CassoLinkCodec::kLabel ? line.apple->SendReady (50) : line.apple->SendStatus(); };

        AssertSucceeded (line.host->SendLabel ("READING"));
        AssertSucceeded (line.ReadOne());

        Assert::IsTrue   (line.apple->GetControls (kResync).empty());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kLabel).size());
    }



    TEST_METHOD (ALostLabel_IsSentAgain_BeforeTheNextRequest)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->onResync = [&line] () { line.apple->SendReady(); };

        line.apple->onPacket = [&line] (const CassoLinkPacket & packet)
        {
            if (packet.command != CassoLinkCodec::kLabel)
            {
                line.apple->SendStatus();
            }
            else if (line.apple->GetPackets (CassoLinkCodec::kLabel).size() == 2)
            {
                line.apple->SendReady();
            }
        };

        AssertSucceeded (line.host->SendLabel ("READING"));
        AssertSucceeded (line.ReadOne());

        Assert::AreEqual ((size_t) 2, line.apple->GetPackets (CassoLinkCodec::kLabel).size());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
    }



    TEST_METHOD (ARequestLostEachTime_FailsAfterTheResends)
    {
        ScriptedLine  line;
        HRESULT       hr   = S_OK;



        line.TakeReady();
        line.apple->onResync = [&line] () { line.apple->SendReady(); };
        hr = line.ReadOne();

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual ((size_t) CassoLinkHost::kMaxResends + 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
    }



    //  A drive command can go its longest time without a packet, so an Apple
    //  that is gone is a failure only after that.
    TEST_METHOD (AnAppleThatIsGone_TimesOut_AfterTheCommandsLongestTime)
    {
        ScriptedLine  line;
        uint64_t      sent = 0;



        line.TakeReady();
        sent = line.apple->GetTickMs();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_TIMEOUT), line.ReadOne());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
        Assert::IsTrue   (line.apple->GetControls (kResync).size() >= (size_t) CassoLinkHost::kMostResyncs);
        Assert::IsTrue   (line.apple->GetTickMs() - sent > 10000 && line.apple->GetTickMs() - sent < 30000);
    }



    TEST_METHOD (AKrunchThatStarted_IsNotSentAgain)
    {
        ScriptedLine     line;
        CassoLinkStatus  status;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendPacket (CassoLinkCodec::kKrunchProgress, { 0, 0 }); };
        line.apple->onResync = [&line] () { line.apple->SendReady(); };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), line.host->Krunch (1, 0x1234, nullptr, status));
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kKrunch).size());
    }



    //  A damaged packet can be the first progress, so the krunch counts as
    //  started.
    TEST_METHOD (AKrunchWhoseFirstProgressIsDamaged_IsNotSentAgain)
    {
        ScriptedLine     line;
        CassoLinkStatus  status;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendPacket (CassoLinkCodec::kKrunchProgress, { 0, 0 }, 1, true); };
        line.apple->onResync = [&line] () { line.apple->SendReady(); };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), line.host->Krunch (1, 0x1234, nullptr, status));
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kKrunch).size());
    }



    TEST_METHOD (AKrunchThatNeverStarted_IsSentAgain)
    {
        ScriptedLine     line;
        CassoLinkStatus  status;



        line.TakeReady();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { if (line.apple->GetPackets (CassoLinkCodec::kKrunch).size() == 2) { line.apple->SendStatus(); } };
        line.apple->onResync = [&line] () { line.apple->SendReady(); };

        AssertSucceeded (line.host->Krunch (1, 0x1234, nullptr, status));
        Assert::AreEqual ((size_t) 2, line.apple->GetPackets (CassoLinkCodec::kKrunch).size());
    }



    //  The Apple can be at the new speed, so neither a resync nor the request
    //  is sent at this one.
    TEST_METHOD (ASetSpeedWithNoReply_IsNotSentAgain)
    {
        ScriptedLine  line;



        line.TakeReady();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_TIMEOUT), line.host->SetSpeed (0x10));
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kSetSpeed).size());
        Assert::IsTrue   (line.apple->GetControls (kResync).empty());
    }



    TEST_METHOD (AnExit_IsSentOnce)
    {
        ScriptedLine  line;



        line.TakeReady();
        AssertSucceeded (line.host->Exit());

        Assert::AreEqual ((size_t) 1, line.apple->events.size());
        Assert::AreEqual<int> (CassoLinkCodec::kExit, line.apple->events[0].packet.command);
    }



    //  The current program's Ready with a wrong CRC: Load program returns the
    //  Apple to the shim, which has no resync or escapes, so it is sent once
    //  and the plain rules follow.
    TEST_METHOD (ALoadProgram_IsSentOnce_AndEndsTheStreamRules)
    {
        ScriptedLine  line;



        line.apple->SendPacket (CassoLinkCodec::kReady, { (Byte) (LinkProgram::kProgramVersion & 0xFF), (Byte) (LinkProgram::kProgramVersion >> 8), LinkProgram::kShimVersion, 0x03, 0, 0, 0, 0, 0, 0, 0 });
        AssertSucceeded (line.host->ServeOne (10));

        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kLoadProgram).size());
        Assert::IsFalse  (line.host->HasStreamRules());
    }



    //  A Cancel goes out at once as one byte, also during a write, and the
    //  Ready after it ends the operation.
    TEST_METHOD (ACancel_IsOneByteAtOnce)
    {
        for (bool isWrite : { false, true })
        {
            ScriptedLine       line;
            const Byte         sectors[] = { 5 };
            std::vector<Byte>  data (CassoLinkHost::kSectorSize, 0xE5);
            CassoLinkStatus    status;
            bool               isSent    = false;
            HRESULT            hr        = S_OK;



            line.TakeReady();

            line.apple->onRead = [&line, &isSent] ()
            {
                if (!isSent && !line.apple->events.empty())
                {
                    isSent = true;
                    AssertSucceeded (line.host->Cancel());
                    line.apple->SendReady (300);
                }
            };

            hr = isWrite ? line.host->WriteSectors (1, 0, sectors, data, status) : line.ReadOne();

            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), hr);
            Assert::AreEqual ((size_t) 2, line.apple->events.size());
            Assert::AreEqual<int> (CassoLinkCodec::kStreamCancel, line.apple->events[1].control);
        }
    }



    //  A Cancel at the time of an Acknowledge that requests a sector: the
    //  write ends on a Cancel byte in place of the sector.
    TEST_METHOD (ACancelBeforeASector_IsSentInItsPlace)
    {
        ScriptedLine       line;
        const Byte         sectors[] = { 5 };
        std::vector<Byte>  data (CassoLinkHost::kSectorSize, 0xE5);
        CassoLinkStatus    status;
        bool               isSent    = false;



        line.TakeReady();

        line.apple->onRead = [&line, &isSent] ()
        {
            if (!isSent && !line.apple->events.empty())
            {
                isSent = true;
                AssertSucceeded (line.host->Cancel());
                line.apple->SendPacket (CassoLinkCodec::kAcknowledge, { CassoLinkCodec::kAck, 5, 0 });
                line.apple->SendReady (100);
            }
        };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), line.host->WriteSectors (1, 0, sectors, data, status));
        Assert::AreEqual ((size_t) 0, line.apple->GetPackets (CassoLinkCodec::kSectorNibbles).size());
        Assert::AreEqual ((size_t) 2, line.apple->GetControls (CassoLinkCodec::kStreamCancel).size());
    }
};
