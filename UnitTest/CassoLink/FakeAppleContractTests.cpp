#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkPacketText.h"
#include "FakeApple.h"
#include "ProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeAppleContractTests
//
//  The session's unit tests use FakeApple in place of the program, so its
//  replies have to be the program's. Each case runs the same host requests
//  against the program on an emulated //c and against FakeApple, with the
//  same disks, and compares the packets each sends back. A change to the
//  protocol on one side and not the other fails here, with the first packet
//  that differs.
//
//  Ready is left out of the comparison: the program sends it again each
//  second it is idle, so how many arrive depends on timing, not protocol.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FakeAppleContractTests)
{
public:

    static constexpr Byte  kFastControl = 0x10;     // 115,200 baud
    static constexpr Byte  kTrack       = 17;

    //  The host's end of a line, with a copy of every byte the Apple sends.
    struct RecordingStream : IByteStream
    {
        std::shared_ptr<IByteStream>  inner;
        std::vector<Byte>             received;

        explicit RecordingStream (std::shared_ptr<IByteStream> i) : inner (std::move (i)) {}

        HRESULT  Write            (const Byte * data, size_t count) override { return inner->Write (data, count); }
        size_t   GetReadableCount() override                                { return inner->GetReadableCount(); }
        bool     IsClosed         () const override                         { return inner->IsClosed(); }
        void     Close            () override                               { inner->Close(); }

        HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
        {
            HRESULT  hr = inner->Read (buffer, capacity, timeoutMs, outRead);



            if (SUCCEEDED (hr))
            {
                received.insert (received.end(), buffer, buffer + outRead);
            }

            return hr;
        }
    };

    //  One step of the host's: a name for failures, and the request.
    struct Step
    {
        const wchar_t *                           what;
        std::function<HRESULT (CassoLinkHost &)>  run;
    };

    //  The packets in `bytes`, Ready left out, each as its text, decoded
    //  after `pending`, the incomplete packet the step before ended with. The
    //  host reads every byte that has arrived, so a step can end partway into
    //  the program's next Ready; that packet is left in `pending` for the next
    //  step.
    static std::vector<std::string>  Packets (const std::vector<Byte> & bytes, std::vector<Byte> & pending)
    {
        std::vector<std::string>  packets;
        std::vector<Byte>         rest = pending;



        rest.insert (rest.end(), bytes.begin(), bytes.end());
        pending.clear();

        while (!rest.empty())
        {
            CassoLinkPacket  packet;
            size_t           consumed = 0;
            bool             complete = false;
            HRESULT          decoded  = CassoLinkCodec::Decode (rest, consumed, packet, complete);

            if (SUCCEEDED (decoded) && consumed == 0)
            {
                pending = rest;
                break;
            }

            if (FAILED (decoded))
            {
                packets.push_back (std::format ("undecoded byte ${:02X}", rest[0]));
                rest.erase (rest.begin());
                continue;
            }

            if (complete && packet.command != CassoLinkCodec::kReady)
            {
                packets.push_back (CassoLinkPacketText::Describe (packet.command, packet.payload) + " " + Hex (packet.payload));
            }

            rest.erase (rest.begin(), rest.begin() + (ptrdiff_t) consumed);
        }

        return packets;
    }

    static std::string  Hex (const std::vector<Byte> & bytes)
    {
        std::string  text;



        for (Byte b : bytes)
        {
            text += std::format ("{:02X}", b);
        }

        return text;
    }

    static std::vector<Byte>  Dos33()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }

    //  The packets each step brings back from the program, and from
    //  FakeApple, in order.
    static void  Compare (const std::vector<Step> & steps)
    {
        std::vector<Byte>  disk = Dos33();
        ProgramRig         rig (disk, disk);
        auto               real = std::make_shared<RecordingStream> (rig.stream);
        CassoLinkHost      realHost (real, rig.folder, [] () { return std::array<Byte, 4> {}; });

        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::shared_ptr<RecordingStream>      fake;
        InMemoryCassoLinkFolder               folder;



        InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
        apple.drives[0]   = disk;
        apple.drives[1]   = disk;
        apple.startAsShim = true;
        apple.Attach (appleEnd);

        fake = std::make_shared<RecordingStream> (pcEnd);

        {
            CassoLinkHost      fakeHost (fake, folder, [] () { return std::array<Byte, 4> {}; });
            std::vector<Byte>  programPending;
            std::vector<Byte>  fakePending;

            for (const Step & step : steps)
            {
                std::vector<std::string>  fromProgram;
                std::vector<std::string>  fromFake;

                real->received.clear();
                fake->received.clear();

                AssertSucceeded (step.run (realHost));
                AssertSucceeded (step.run (fakeHost));

                fromProgram = Packets (real->received, programPending);
                fromFake    = Packets (fake->received, fakePending);

                Assert::IsFalse (fromProgram.empty(), std::format (L"{}: the program's reply", step.what).c_str());

                for (size_t i = 0; i < std::max (fromProgram.size(), fromFake.size()); i++)
                {
                    std::string  p = i < fromProgram.size() ? fromProgram[i] : "(none)";
                    std::string  f = i < fromFake.size()    ? fromFake[i]    : "(none)";

                    Assert::AreEqual (p, f, std::format (L"{}: packet {}, the program's and FakeApple's", step.what, i).c_str());
                }
            }
        }

        apple.Detach();
    }



    TEST_METHOD (TheLoadAndASpeedChange_AreAnsweredAlike)
    {
        Compare ({ { L"Set speed, which loads the program", [] (CassoLinkHost & host) { return host.SetSpeed (kFastControl); } } });
    }



    TEST_METHOD (ReadsAndWrites_AreAnsweredAlike)
    {
        static std::vector<Byte>  s_sectors = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
        static std::vector<Byte>  s_one     = { 0 };
        static std::vector<Byte>  s_pattern (256, 0x3C);

        CassoLinkStatus  status;



        Compare ({ { L"Set speed",            [] (CassoLinkHost & host) { return host.SetSpeed (kFastControl); } },
                   { L"Read a whole track",   [&] (CassoLinkHost & host) { std::vector<Byte> data; return host.ReadSectors (1, kTrack, s_sectors, data, status); } },
                   { L"Write a sector",       [&] (CassoLinkHost & host) { return host.WriteSectors (2, 20, s_one, s_pattern, status); } },
                   { L"Read it back",         [&] (CassoLinkHost & host) { std::vector<Byte> data; return host.ReadSectors (2, 20, s_one, data, status); } },
                   { L"Read CRCs",            [&] (CassoLinkHost & host) { std::vector<Word> crcs; std::vector<bool> read; return host.ReadCrcs (1, kTrack, s_sectors, crcs, read, status); } } });
    }



    //  FakeApple alone with the stream rules, driven a byte at a time. The
    //  contract for these is the protocol's, in place of a program's replies.
    struct StreamLine
    {
        static constexpr DWORD  kReplyMs = 1000;
        static constexpr DWORD  kQuietMs = 5000;   // longer than an older program's timed Ready

        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::vector<Byte>                     received;

        StreamLine()
        {
            InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
            apple.streamRules = true;
            apple.drives[0].assign (143360, (Byte) 0x11);
            apple.Attach (appleEnd);
        }

        ~StreamLine()
        {
            apple.Detach();
        }

        void  SendRaw (const std::vector<Byte> & bytes)
        {
            AssertSucceeded (pcEnd->Write (bytes.data(), bytes.size()));
        }

        void  Send (Byte command, const std::vector<Byte> & payload)
        {
            std::vector<Byte>  plain;
            std::vector<Byte>  wire;



            AssertSucceeded (CassoLinkCodec::Encode (command, payload, plain));
            CassoLinkCodec::EscapeStream (plain, wire);
            SendRaw (wire);
        }

        //  The next packet's command, or 0 when none is whole in time.
        Byte  Receive (DWORD timeoutMs = kReplyMs)
        {
            CassoLinkPacket  packet;
            Byte             chunk[4096] = {};
            size_t           got         = 0;
            size_t           consumed    = 0;
            bool             complete    = false;
            uint64_t         until       = pcEnd->GetTickMs() + timeoutMs;



            while (!complete)
            {
                AssertSucceeded (CassoLinkCodec::Decode (received, consumed, packet, complete));
                received.erase (received.begin(), received.begin() + (ptrdiff_t) consumed);

                if (complete)
                {
                    return packet.command;
                }

                if (pcEnd->GetTickMs() >= until)
                {
                    break;
                }

                AssertSucceeded (pcEnd->Read (chunk, sizeof (chunk), (DWORD) (until - pcEnd->GetTickMs()), got));
                received.insert (received.end(), chunk, chunk + got);
            }

            return 0;
        }
    };



    TEST_METHOD (WithTheStreamRules_OneReadyFollowsEachCommand)
    {
        StreamLine  line;



        Assert::AreEqual ((Byte) 0, line.Receive (StreamLine::kQuietMs), L"a program already running sends nothing on a new line");

        line.Send (CassoLinkCodec::kHello, {});
        Assert::AreEqual (CassoLinkCodec::kReady, line.Receive(), L"after a Hello");
        Assert::AreEqual ((Byte) 0, line.Receive (StreamLine::kQuietMs), L"no second Ready");

        //  Its command and its text are escaped.
        line.Send (CassoLinkCodec::kLabel, { 0xDC, 0xDD, 0xDE, 0xDF });
        Assert::AreEqual (CassoLinkCodec::kReady, line.Receive(), L"after a Label");
        Assert::IsTrue (line.apple.WaitForLabel ("\xDC\xDD\xDE\xDF"));

        line.SendRaw ({ CassoLinkCodec::kStreamHeartbeat, CassoLinkCodec::kStreamCancel, CassoLinkCodec::kStreamHeartbeat });
        Assert::AreEqual ((Byte) 0, line.Receive (StreamLine::kQuietMs), L"no Ready after a heartbeat or a Cancel with no operation");
    }



    TEST_METHOD (WithTheStreamRules_AResyncDropsAPartialPacket)
    {
        StreamLine  line;



        line.SendRaw ({ CassoLinkCodec::kStart, 200, 0, CassoLinkCodec::kStreamEscape, CassoLinkCodec::kStreamResync });
        Assert::AreEqual (CassoLinkCodec::kReady, line.Receive());

        line.Send (CassoLinkCodec::kLabel, { 'A' });
        Assert::AreEqual (CassoLinkCodec::kReady, line.Receive());
        Assert::IsTrue (line.apple.WaitForLabel ("A"), L"the next packet is read whole");
    }



    //  A damaged packet has no reply, and a resync at the wait for a sector
    //  ends the write with a Ready and no Status, as a Cancel does.
    TEST_METHOD (WithTheStreamRules_AWriteEndsOnAResyncOrACancel)
    {
        for (Byte end : { CassoLinkCodec::kStreamResync, CassoLinkCodec::kStreamCancel })
        {
            StreamLine  line;

            line.SendRaw ({ CassoLinkCodec::kStart, 0, 0, CassoLinkCodec::kReadSectors, 0 });
            Assert::AreEqual ((Byte) 0, line.Receive (StreamLine::kQuietMs), L"after a damaged packet");

            line.Send (CassoLinkCodec::kWriteSectors, { 1, 5, 1, 0, 0, 0 });
            Assert::AreEqual (CassoLinkCodec::kAcknowledge, line.Receive());

            line.SendRaw ({ CassoLinkCodec::kStreamHeartbeat, end });
            Assert::AreEqual (CassoLinkCodec::kReady, line.Receive());
            Assert::AreEqual (0, line.apple.sectorsWritten.load());
        }
    }



    TEST_METHOD (WithoutTheStreamRules_TheReadyIsRepeated)
    {
        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        Byte                                  chunk[256] = {};
        size_t                                got        = 0;



        InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
        apple.streamRules = false;
        apple.Attach (appleEnd);

        for (int ready = 0; ready < 3; ready++)
        {
            AssertSucceeded (pcEnd->Read (chunk, sizeof (chunk), 5000, got));
            Assert::IsTrue (got > 0, L"a Ready with nothing sent");
        }

        apple.Detach();
    }
};
