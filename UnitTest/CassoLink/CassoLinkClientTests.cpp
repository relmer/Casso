#include "Pch.h"

#include "InMemoryCassoLinkFolder.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CaptureTurn.h"
#include "Seams/InProcessByteStream.h"
#include "CaptureModuleModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkClientTests
//
//  The host against a scripted Casso client: the test sends and checks the
//  Apple's end of the line packet by packet, while the host's operation runs
//  on another thread. The client is a program before the stream rules.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkClientTests)
{
public:

    struct Client
    {
        std::shared_ptr<InProcessByteStream>  hostEnd;
        std::shared_ptr<InProcessByteStream>  clientEnd;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;
        std::vector<Byte>                     buffer;

        explicit Client (bool isOneThread = false)
        {
            InProcessByteStream::CreateVirtualPair (hostEnd, clientEnd, isOneThread);

            host = std::make_unique<CassoLinkHost> (hostEnd, folder, [] () { return std::array<Byte, 4> {}; });
            host->SetOperationTimeout (5000);
            host->SetStreamRulesVersion (LinkProgram::kProgramVersion + 1);
        }

        void  Send (std::span<const Byte> bytes)
        {
            Assert::AreEqual (S_OK, clientEnd->Write (bytes.data(), bytes.size()));
        }

        void  SendPacket (Byte command, std::vector<Byte> payload)
        {
            std::vector<Byte>  wire;

            Assert::AreEqual (S_OK, CassoLinkCodec::Encode (command, payload, wire));
            Send (wire);
        }

        void  SendReady (Word version)
        {
            SendPacket (CassoLinkCodec::kReady, { (Byte) (version & 0xFF), (Byte) (version >> 8), LinkProgram::kShimVersion, 0x03 });
        }

        void  SendSector (Byte track, Byte sector, std::span<const Byte> data)
        {
            std::vector<Byte>  wire;

            Assert::AreEqual (S_OK, CassoLinkCodec::EncodeSectorData (track, sector, data, wire));
            Send (wire);
        }

        void  SendStatus (Byte operation, Byte drive, Byte track, Byte done, Byte error)
        {
            SendPacket (CassoLinkCodec::kStatus, { operation, drive, track, done, error });
        }

        void  SendAcknowledge (Byte kind, Byte sector, Byte track)
        {
            SendPacket (CassoLinkCodec::kAcknowledge, { kind, sector, track });
        }

        bool  Fill (size_t count)
        {
            Byte      chunk[4096];
            size_t    got         = 0;
            uint64_t  until       = clientEnd->GetTickMs() + 5000;

            while (buffer.size() < count && clientEnd->GetTickMs() < until && !clientEnd->IsClosed())
            {
                Assert::AreEqual (S_OK, clientEnd->Read (chunk, sizeof (chunk), 50, got));
                buffer.insert (buffer.end(), chunk, chunk + got);
            }

            return buffer.size() >= count;
        }

        Byte  ReceiveByte()
        {
            Byte  value = 0;

            Assert::IsTrue (Fill (1), L"a byte from the host");

            value = buffer[0];
            buffer.erase (buffer.begin());
            return value;
        }

        CassoLinkPacket  ReceivePacket()
        {
            CassoLinkPacket  packet;
            size_t           consumed = 0;
            bool             complete = false;

            for (;;)
            {
                Assert::AreEqual (S_OK, CassoLinkCodec::Decode (buffer, consumed, packet, complete));

                if (complete)
                {
                    buffer.erase (buffer.begin(), buffer.begin() + (ptrdiff_t) consumed);
                    return packet;
                }

                Assert::IsTrue (Fill (buffer.size() + 1), L"a packet from the host");
            }
        }

        //  The result of a host call on another thread. While it runs, the
        //  time moves forward a second whenever the host waits on the line,
        //  so a call that ends on a timeout ends at once.
        HRESULT  Finish (std::future<HRESULT> & call)
        {
            while (call.wait_for (std::chrono::milliseconds (0)) != std::future_status::ready)
            {
                if (clientEnd->IsFarBlocked())
                {
                    clientEnd->Advance (1000);
                }

                std::this_thread::yield();
            }

            return call.get();
        }

        bool  IsQuiet()
        {
            return buffer.empty() && clientEnd->GetReadableCount() == 0;
        }
    };

    static std::vector<Byte>  Pattern (size_t size, Byte seed)
    {
        std::vector<Byte>  bytes (size);

        for (size_t i = 0; i < size; i++)
        {
            bytes[i] = (Byte) (seed + i * 7);
        }

        return bytes;
    }

    static std::vector<Byte>  Program()
    {
        std::vector<Byte>  bytes;
        std::string        errors;

        Assert::AreEqual (S_OK, LinkProgram::AssembleProgram (bytes, errors));
        return bytes;
    }




    TEST_METHOD (Ready_FromTheCurrentProgram_HasIdleInReply)
    {
        Client           client;
        CassoLinkPacket  reply;

        client.SendReady (LinkProgram::kProgramVersion);
        Assert::AreEqual (S_OK, client.host->ServeOne (1000));

        reply = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kIdle, reply.command);
        Assert::IsTrue (client.host->HasClient());
        Assert::AreEqual<int> (0x03, client.host->GetClient().driveMap);
    }




    //  A Ready with the free language card's bit: the drive map without it,
    //  and the capture module's build for a card; with no bit, as from a
    //  machine with no card or ProDOS in it, or an earlier program, version
    //  15. With the free card ignored, as --link-ignore-card does, a Ready
    //  with the bit gets version 15, and a capture's request has no stored
    //  turn bits.
    TEST_METHOD (Ready_WithAFreeCard_SelectsTheCardsCaptureModule)
    {
        struct Case
        {
            Byte  map;
            bool  ignored;
        };

        const Case  cases[] = { { (Byte) (0x03 | LinkProgram::kReadyFreeCard), false },
                                { (Byte) 0x03,                                 false },
                                { (Byte) (0x03 | LinkProgram::kReadyFreeCard), true  } };

        for (const Case & each : cases)
        {
            Client             client;
            std::vector<Byte>  module;
            std::vector<Byte>  bytes;
            CassoLinkStatus    status;
            CaptureTiming      timing;
            CaptureTurn        turn;
            CassoLinkPacket    request;
            bool               card = (each.map & LinkProgram::kReadyFreeCard) != 0 && !each.ignored;

            client.host->SetFreeCardIgnored (each.ignored);
            client.SendPacket (CassoLinkCodec::kReady, { (Byte) (LinkProgram::kProgramVersion & 0xFF), (Byte) (LinkProgram::kProgramVersion >> 8), LinkProgram::kShimVersion, each.map });
            Assert::AreEqual (S_OK, client.host->ServeOne (1000));
            Assert::AreEqual<int> (CassoLinkCodec::kIdle, client.ReceivePacket().command);

            Assert::AreEqual<int> (0x03, client.host->GetClient().driveMap, L"the drives alone");
            Assert::AreEqual (card, client.host->GetClient().hasFreeCard);
            Assert::AreEqual (S_OK, client.host->BuildCaptureModule (module));
            Assert::AreEqual (card ? LinkProgram::kCaptureCardVersion : LinkProgram::kCaptureModuleVersion, module[3], L"the capture module's version");

            auto  ensuring = std::async (std::launch::async, [&] () { return client.host->EnsureModule (module); });

            client.SendReady (LinkProgram::kProgramVersion);
            Assert::AreEqual<int> (CassoLinkCodec::kLoadModule, client.ReceivePacket().command);
            client.SendPacket (CassoLinkCodec::kLoadModule, { LinkProgram::kCaptureModuleId, module[3] });
            Assert::AreEqual (S_OK, client.Finish (ensuring));

            auto  capturing = std::async (std::launch::async, [&] () { return client.host->CaptureQuarterTrack (1, 8, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing, &turn); });

            client.SendReady (LinkProgram::kProgramVersion);
            request = client.ReceivePacket();
            Assert::AreEqual<int> (CassoLinkCodec::kCapture, request.command);
            Assert::AreEqual<int> (card ? CassoLinkCodec::kStoreTurn : 0, request.payload[4] & (CassoLinkCodec::kStoreTurn | CassoLinkCodec::kCompareTurn), L"the request's stored turn bits");

            client.SendStatus (0, 1, 2, 0, CassoLinkHost::kErrorNotFound);
            client.Finish (capturing);
        }
    }




    //  A Status for another track is the reply to a request damaged on the
    //  line, whether the Apple read that track or it has no such track.
    TEST_METHOD (Capture_WithAnotherTracksStatus_Fails)
    {
        static constexpr Byte  kPosition = 88;

        for (Byte error : { CassoLinkHost::kErrorNone, CassoLinkHost::kErrorDrive })
        {
            Client             client;
            std::vector<Byte>  bytes;
            CassoLinkStatus    status;
            CaptureTiming      timing;



            auto  capturing = std::async (std::launch::async, [&] () { return client.host->CaptureQuarterTrack (2, kPosition, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing); });

            client.SendReady (LinkProgram::kProgramVersion);
            Assert::AreEqual<int> (CassoLinkCodec::kCapture, client.ReceivePacket().command);
            client.SendStatus (0, 2, (kPosition | 0x80) / 4, 0, error);

            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CRC), client.Finish (capturing));
        }
    }




    //  A capture through the card's build: the first read of a position is
    //  stored; the read after a reply with no place is stored again, and
    //  compared with the stored turn; a read after one with a place is only
    //  compared. After a reply that fails, the stored turn is cleared, and
    //  the next read is stored.
    TEST_METHOD (Capture_ThroughTheCardsModule_KeepsTheStoredTurn)
    {
        static constexpr Byte  kPosition = 8;
        static constexpr Byte  kCompare  = CassoLinkCodec::kCompareTurn;
        static constexpr Byte  kStore    = CassoLinkCodec::kStoreTurn;

        struct Read
        {
            size_t  first;
            Byte    request;
            bool    isDamaged;
        };

        const Read         reads[] = { { 0, kStore, false }, { 1500, kStore | kCompare, false }, { 700, kCompare, false }, { 300, kCompare, true }, { 900, kStore, false } };
        Client             client;
        std::vector<Byte>  module;
        CaptureTurn        turn;
        std::vector<Byte>  stored;
        CassoLinkPacket    request;



        Assert::AreEqual (S_OK, LinkProgram::BuildCaptureModule (module, LinkChip::Acia, false, true));

        auto  ensuring = std::async (std::launch::async, [&] () { return client.host->EnsureModule (module); });

        client.SendReady (LinkProgram::kProgramVersion);
        request = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kLoadModule, request.command);
        client.SendPacket (CassoLinkCodec::kLoadModule, { LinkProgram::kCaptureModuleId, LinkProgram::kCaptureCardVersion });
        Assert::AreEqual (S_OK, client.Finish (ensuring));

        for (const Read & each : reads)
        {
            std::vector<Byte>  read     = CaptureModuleModel::MakeRead (each.first, 500, 3, CaptureModuleModel::kCardBytes);
            bool               compare  = (each.request & kCompare) != 0;
            std::vector<Byte>  encoded  = CaptureModuleModel::EncodeValues (read, CaptureModuleModel::kCardBuild, stored, compare);
            std::vector<Byte>  wire;
            std::vector<Byte>  bytes;
            CassoLinkStatus    status;
            CaptureTiming      timing;
            std::wstring       label    = std::format (L"the read from {}", each.first);

            CaptureModuleModel::AppendMarks (read, 0, encoded, CaptureModuleModel::kCardRoom);
            wire = CaptureModuleModel::BuildPackets (encoded);

            if (each.isDamaged)
            {
                wire[kDamagedByte] ^= 0x01;
            }

            auto  capturing = std::async (std::launch::async, [&] () { return client.host->CaptureQuarterTrack (1, kPosition, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing, &turn); });

            client.SendReady (LinkProgram::kProgramVersion);
            request = client.ReceivePacket();
            Assert::AreEqual<int> (CassoLinkCodec::kCapture, request.command, label.c_str());
            Assert::AreEqual (each.request, request.payload[4], (label + L": the request's bits").c_str());

            client.Send (wire);
            client.SendStatus (0, 1, kPosition / 4, 0, CassoLinkHost::kErrorNone);

            if (each.isDamaged)
            {
                Assert::AreNotEqual (S_OK, client.Finish (capturing), label.c_str());
                Assert::IsTrue (turn.GetStored().empty(), (label + L": the stored turn forgotten").c_str());
                stored.clear();
                client.buffer.clear();
                continue;
            }

            Assert::AreEqual (S_OK, client.Finish (capturing), label.c_str());
            Assert::IsTrue (bytes == read, (label + L": decoded").c_str());

            if ((each.request & kStore) != 0)
            {
                stored = CaptureModuleModel::MakeStoredTurn (read);
            }

            Assert::IsTrue (turn.GetStored() == stored, (label + L": the stored turn").c_str());
        }
    }

    //  A byte of the first packet's 256, past its header.
    static constexpr size_t  kDamagedByte = 20;




    static bool  IsEmpty (const std::vector<bool> & events, std::mutex & lock)
    {
        std::lock_guard<std::mutex>  guard (lock);

        return events.empty();
    }




    //  A wait for Ready that lasts the notice time is reported, and then its
    //  end; a Ready within the notice time isn't.
    TEST_METHOD (ALongWaitForReady_IsReportedToTheWaitObserver)
    {
        Client                   client;
        std::vector<bool>        events;
        std::mutex               lock;
        std::condition_variable  changed;

        client.host->SetWaitObserver ([&] (bool waiting) { std::lock_guard guard (lock); events.push_back (waiting); changed.notify_all(); }, 100);

        client.SendReady (LinkProgram::kProgramVersion);
        Assert::AreEqual (S_OK, client.host->SendLabel ("QUICK"));
        Assert::IsTrue (events.empty(), L"A Ready in time isn't a wait");

        auto  sending = std::async (std::launch::async, [&] () { return client.host->SendLabel ("SLOW"); });

        //  The host may block in another read before it waits for Ready, so
        //  the time moves in steps until the wait is reported, well short of
        //  the operation's timeout. Each step waits for the host's thread to run:
        //  its read is marked blocked until that thread runs, and a step taken
        //  before then moves the time past the notice time.
        for (int step = 0; step < 100 && IsEmpty (events, lock); step++)
        {
            client.clientEnd->AdvanceWhenBlocked (50);

            std::unique_lock  guard (lock);

            changed.wait_for (guard, std::chrono::milliseconds (200), [&events] () { return !events.empty(); });
        }

        client.SendReady (LinkProgram::kProgramVersion);

        Assert::AreEqual (S_OK, sending.get());
        Assert::IsTrue (events == std::vector<bool> ({ true, false }));
    }




    TEST_METHOD (Ready_FromTheShim_LoadsTheProgram_ResendingANakedPage)
    {
        Client             client;
        std::vector<Byte>  program = Program();
        std::vector<Byte>  loaded;
        CassoLinkPacket    packet;
        Byte               track   = 0;
        Byte               sector  = 0;
        std::vector<Byte>  page (256);
        size_t             pages   = (program.size() + 255) / 256;
        auto               serving = std::async (std::launch::async, [&] () { return client.host->ServeOne (1000); });

        client.SendReady (0);

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kLoadProgram, packet.command);
        Assert::AreEqual (pages, (size_t) packet.payload.at (0));

        for (size_t i = 0; i < pages; i++)
        {
            packet = client.ReceivePacket();
            Assert::AreEqual (S_OK, CassoLinkCodec::ParseSectorData (packet, track, sector, page));
            Assert::AreEqual (i, (size_t) track);

            if (i == 1)
            {
                client.Send (std::vector<Byte> { CassoLinkCodec::kNak });
                packet = client.ReceivePacket();
                Assert::AreEqual (S_OK, CassoLinkCodec::ParseSectorData (packet, track, sector, page));
                Assert::AreEqual (i, (size_t) track, L"the same page again");
            }

            loaded.insert (loaded.end(), page.begin(), page.end());
            client.Send (std::vector<Byte> { CassoLinkCodec::kAck });
        }

        Assert::AreEqual (S_OK, serving.get());

        loaded.resize (program.size());
        Assert::IsTrue (loaded == program);
        Assert::IsTrue (client.IsQuiet());
    }




    //  An older 6551 shim, from a boot disk written before the shim changed,
    //  is sent the current shim in place of the program.
    TEST_METHOD (Ready_FromAnOlderShim_IsSentTheCurrentShim)
    {
        Client             client;
        std::vector<Byte>  update;
        CassoLinkPacket    packet;
        auto               serving = std::async (std::launch::async, [&] () { return client.host->ServeOne (1000); });



        AssertSucceeded (LinkProgram::BuildShimUpdate (update));

        client.SendPacket (CassoLinkCodec::kReady, { 0, 0, (Byte) (LinkProgram::kShimVersion - 1), 0x03 });

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kLoadProgram, packet.command);
        Assert::AreEqual ((update.size() + 255) / 256, (size_t) packet.payload.at (0), L"the updater's pages, not the program's");

        client.hostEnd->Close();
        serving.wait();
    }


    TEST_METHOD (Ready_FromAnotherProgram_ReturnsItToTheShim)
    {
        Client           client;
        CassoLinkPacket  packet;

        client.SendReady (LinkProgram::kProgramVersion + 1);
        Assert::AreEqual (S_OK, client.host->ServeOne (1000));

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kLoadProgram, packet.command);
        Assert::IsTrue (client.IsQuiet(), L"no pages before the shim's Ready");
    }




    TEST_METHOD (ReadSectors_ReturnsTheClientsData)
    {
        Client             client;
        std::vector<Byte>  first     = Pattern (256, 1);
        std::vector<Byte>  second    = Pattern (256, 99);
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        CassoLinkPacket    request;
        const Byte         sectors[] = { 5, 9 };
        auto               reading = std::async (std::launch::async, [&] () { return client.host->ReadSectors (1, 17, sectors, data, status); });

        client.SendReady (LinkProgram::kProgramVersion);
        client.SendReady (LinkProgram::kProgramVersion);

        request = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kReadSectors, request.command);
        Assert::IsTrue (request.payload == std::vector<Byte> { 1, 17, 2, 5, 9, 0, 0 });

        client.SendSector (17, 5, first);
        client.SendSector (17, 9, second);
        client.SendStatus (1, 1, 17, 2, CassoLinkHost::kErrorNone);

        Assert::AreEqual (S_OK, reading.get());
        Assert::IsTrue (std::equal (first.begin(), first.end(), data.begin()));
        Assert::IsTrue (std::equal (second.begin(), second.end(), data.begin() + 256));
        Assert::AreEqual<int> (2, status.done);
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error);
    }




    TEST_METHOD (ReadSectors_ADamagedSectorFails)
    {
        Client             client;
        std::vector<Byte>  wire;
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        const Byte         sectors[] = { 0 };
        auto               reading = std::async (std::launch::async, [&] () { return client.host->ReadSectors (1, 0, sectors, data, status); });

        client.SendReady (LinkProgram::kProgramVersion);
        client.ReceivePacket();

        Assert::AreEqual (S_OK, CassoLinkCodec::EncodeSectorData (0, 0, Pattern (256, 3), wire));
        wire[wire.size() - 3] ^= 0xFF;
        client.Send (wire);

        HRESULT  hr = client.Finish (reading);

        Assert::IsTrue (FAILED (hr));
    }




    TEST_METHOD (ReadSectors_AnUnreadableSectorEndsWithItsStatus)
    {
        Client             client;
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        const Byte         sectors[] = { 3, 4 };
        auto               reading = std::async (std::launch::async, [&] () { return client.host->ReadSectors (2, 30, sectors, data, status); });

        client.SendReady (LinkProgram::kProgramVersion);
        client.ReceivePacket();
        client.SendStatus (1, 2, 30, 0, CassoLinkHost::kErrorNotFound);

        Assert::AreEqual (S_OK, reading.get());
        Assert::AreEqual<int> (CassoLinkHost::kErrorNotFound, status.error);
    }




    TEST_METHOD (WriteSectors_SendsEachAcknowledgedSector_AgainAfterANak)
    {
        Client             client;
        std::vector<Byte>  data    = Pattern (512, 40);
        std::vector<Byte>  got (256);
        CassoLinkStatus  status;
        CassoLinkPacket  packet;
        Byte             track     = 0;
        Byte             sector    = 0;
        const Byte       sectors[] = { 2, 7 };
        auto               writing = std::async (std::launch::async, [&] () { return client.host->WriteSectors (1, 3, sectors, data, status); });

        client.SendReady (LinkProgram::kProgramVersion);

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kWriteSectors, packet.command);
        Assert::IsTrue (packet.payload == std::vector<Byte> { 1, 3, 2, 2, 7, 0, 0 });
        Assert::IsTrue (client.IsQuiet(), L"no data before the client's Acknowledge");

        client.SendAcknowledge (CassoLinkCodec::kAck, 2, 3);
        packet = client.ReceivePacket();
        Assert::AreEqual (S_OK, CassoLinkCodec::ParseSectorNibbles (packet, track, sector, got));
        Assert::AreEqual<int> (2, sector);
        Assert::IsTrue (std::equal (got.begin(), got.end(), data.begin()));

        client.SendAcknowledge (CassoLinkCodec::kNak, 2, 3);
        packet = client.ReceivePacket();
        Assert::AreEqual (S_OK, CassoLinkCodec::ParseSectorNibbles (packet, track, sector, got));
        Assert::AreEqual<int> (2, sector);

        client.SendAcknowledge (CassoLinkCodec::kAck, 7, 3);
        packet = client.ReceivePacket();
        Assert::AreEqual (S_OK, CassoLinkCodec::ParseSectorNibbles (packet, track, sector, got));
        Assert::AreEqual<int> (7, sector);
        Assert::IsTrue (std::equal (got.begin(), got.end(), data.begin() + 256));

        client.SendStatus (2, 1, 3, 2, CassoLinkHost::kErrorNone);

        Assert::AreEqual (S_OK, writing.get());
        Assert::AreEqual<int> (2, status.done);
    }




    TEST_METHOD (WriteSectors_WriteProtected_ReturnsTheStatusError)
    {
        Client             client;
        std::vector<Byte>  data      = Pattern (256, 0);
        CassoLinkStatus    status;
        const Byte         sectors[] = { 0 };
        auto               writing = std::async (std::launch::async, [&] () { return client.host->WriteSectors (1, 0, sectors, data, status); });

        client.SendReady (LinkProgram::kProgramVersion);
        client.ReceivePacket();
        client.SendStatus (2, 1, 0, 0, CassoLinkHost::kErrorWriteProtected);

        Assert::AreEqual (S_OK, writing.get());
        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, status.error);
        Assert::IsTrue (client.IsQuiet(), L"and no data sent");
    }




    TEST_METHOD (ModelName_ComesFromTheRomsIdBytes)
    {
        CassoLinkClient  client;

        Assert::IsTrue (client.GetModelName().empty(), L"the shim's Ready has no ROM identification");

        client.hasRomId = true;
        client.romId    = { 0x38, 0x60, 0x2F, 0xAD, 0 };
        Assert::AreEqual (std::wstring (L"Apple ]["),           client.GetModelName());
        client.romId    = { 0xEA, 0xEA, 0xEA, 0xAD, 0 };
        Assert::AreEqual (std::wstring (L"Apple ][+"),          client.GetModelName());
        client.romId    = { 0x06, 0xEA, 0x00, 0x00, 0 };
        Assert::AreEqual (std::wstring (L"Apple //e"),          client.GetModelName());
        client.romId    = { 0x06, 0xE0, 0x00, 0x00, 0 };
        Assert::AreEqual (std::wstring (L"Apple //e enhanced"), client.GetModelName());
        client.romId    = { 0x06, 0xE0, 0x00, 0x00, 1 };
        Assert::AreEqual (std::wstring (L"Apple IIgs"),         client.GetModelName());
        client.romId    = { 0x06, 0x00, 0x04, 0x00, 0 };
        Assert::AreEqual (std::wstring (L"Apple //c (ROM 4)"),  client.GetModelName());
        client.romId    = { 0x06, 0x00, 0x05, 0x00, 0 };
        Assert::AreEqual (std::wstring (L"Apple //c Plus"),     client.GetModelName());

        //  The SOS program sends zeros for the bytes.
        client.isSos    = true;
        client.romId    = { 0, 0, 0, 0, 0 };
        Assert::AreEqual (std::wstring (L"Apple ///"),          client.GetModelName());
        Assert::IsTrue (client.HasLowercase(), L"the Apple ///'s console has small letters");
    }




    TEST_METHOD (SlotCards_ComeFromEachSlotsFirmwareBytes)
    {
        CassoLinkClient            client;
        const std::array<Byte, 4>  diskII     = { 0x20, 0x00, 0x03, 0x3C };
        const std::array<Byte, 4>  smartPort  = { 0x20, 0x00, 0x03, 0x00 };
        const std::array<Byte, 4>  pascalCard = { 0x00, 0x00, 0x38, 0x18 };

        Assert::IsTrue (client.GetSlotCards().empty(), L"an earlier program's Ready has no slot bytes");

        client.hasSlotIds = true;
        client.slotIds.fill (0xFF);

        std::copy (diskII.begin(),     diskII.end(),     client.slotIds.begin() + 5 * 4);
        std::copy (smartPort.begin(),  smartPort.end(),  client.slotIds.begin() + 4 * 4);
        std::copy (pascalCard.begin(), pascalCard.end(), client.slotIds.begin() + 1 * 4);

        Assert::AreEqual (std::string ("2: Pascal firmware card, 5: SmartPort, 6: Disk II"), client.GetSlotCards());
    }



    //  Small letters for a //e, //c or IIgs; capitals for a ][ or ][+, and
    //  for the shim, whose Ready has no ROM bytes.
    TEST_METHOD (Lowercase_IsForTheModelsWhoseScreenHasIt)
    {
        CassoLinkClient  client;

        Assert::IsFalse (client.HasLowercase());

        client.hasRomId = true;
        client.romId    = { 0x38, 0x60, 0x2F, 0xAD, 0 };
        Assert::IsFalse (client.HasLowercase(), L"Apple ][");
        client.romId    = { 0xEA, 0xEA, 0xEA, 0xAD, 0 };
        Assert::IsFalse (client.HasLowercase(), L"Apple ][+");
        client.romId    = { 0x06, 0xEA, 0x00, 0x00, 0 };
        Assert::IsTrue  (client.HasLowercase(), L"Apple //e");
        client.romId    = { 0x06, 0x00, 0x04, 0x00, 0 };
        Assert::IsTrue  (client.HasLowercase(), L"Apple //c");
    }



    TEST_METHOD (FormatTrack_SendsDriveTrackAndVolume)
    {
        Client           client;
        CassoLinkStatus  status;
        CassoLinkPacket  packet;
        auto             formatting = std::async (std::launch::async, [&] () { return client.host->FormatTrack (2, 34, 254, status); });

        client.SendReady (LinkProgram::kProgramVersion);

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kFormatTrack, packet.command);
        Assert::IsTrue (packet.payload == std::vector<Byte> { 2, 34, 254, 0, 0, 0 }, L"no share of a bar, then the gap byte, 0 for the program's default");

        client.SendStatus (3, 2, 34, 1, CassoLinkHost::kErrorNone);

        Assert::AreEqual (S_OK, formatting.get());
        Assert::AreEqual<int> (34, status.track);
    }




    TEST_METHOD (SetSpeed_ReturnsAfterTheAcknowledge)
    {
        Client           client;
        CassoLinkPacket  packet;
        auto             setting = std::async (std::launch::async, [&] () { return client.host->SetSpeed (0x10); });

        client.SendReady (LinkProgram::kProgramVersion);

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kSetSpeed, packet.command);
        Assert::IsTrue (packet.payload == std::vector<Byte> { 0x10 });

        client.SendAcknowledge (CassoLinkCodec::kAck, 0, 0);

        Assert::AreEqual (S_OK, setting.get());
    }




    TEST_METHOD (Cancel_SendsCancel)
    {
        Client           client;
        CassoLinkPacket  packet;

        Assert::AreEqual (S_OK, client.host->Cancel());

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kCancel, packet.command);
        Assert::IsTrue (packet.payload.empty());
    }




    TEST_METHOD (Cancel_EndsTheOperationOnTheClientsReady_UsedByTheNextOne)
    {
        Client             client;
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        CassoLinkPacket    packet;
        const Byte         sectors[] = { 0, 1, 2 };
        auto               reading = std::async (std::launch::async, [&] () { return client.host->ReadSectors (1, 4, sectors, data, status); });

        client.SendReady (LinkProgram::kProgramVersion);
        client.ReceivePacket();
        client.SendSector (4, 0, Pattern (256, 2));

        Assert::AreEqual (S_OK, client.host->Cancel());
        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kCancel, packet.command);

        client.SendReady (LinkProgram::kProgramVersion);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), reading.get());

        auto  formatting = std::async (std::launch::async, [&] () { return client.host->FormatTrack (1, 4, 254, status); });

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kFormatTrack, packet.command, L"sent in reply to the Ready that ended the read");

        client.SendStatus (3, 1, 4, 1, CassoLinkHost::kErrorNone);
        Assert::AreEqual (S_OK, formatting.get());
    }




    TEST_METHOD (AnOperation_LoadsTheProgramFirst_ForTheShim)
    {
        Client             client;
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        CassoLinkPacket    packet;
        size_t             pages     = (Program().size() + 255) / 256;
        const Byte         sectors[] = { 0 };
        auto               reading = std::async (std::launch::async, [&] () { return client.host->ReadSectors (1, 0, sectors, data, status); });

        client.SendReady (0);

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kLoadProgram, packet.command);

        for (size_t i = 0; i < pages; i++)
        {
            client.ReceivePacket();
            client.Send (std::vector<Byte> { CassoLinkCodec::kAck });
        }

        client.SendReady (LinkProgram::kProgramVersion);

        packet = client.ReceivePacket();
        Assert::AreEqual<int> (CassoLinkCodec::kReadSectors, packet.command);

        client.SendSector (0, 0, Pattern (256, 8));
        client.SendStatus (1, 1, 0, 1, CassoLinkHost::kErrorNone);

        Assert::AreEqual (S_OK, reading.get());
    }
};
