#include "Pch.h"

#include "CassoLinkCaptures.h"
#include "InMemoryCassoLinkFolder.h"
#include "ScriptedApple.h"
#include "InvalidAfterCloseByteStream.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FixtureProvider.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoLink/CassoLinkFolder.h"
#include "Core/TextEncoding.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkOfferFolder.h"
#include "CassoLink/Host/CassoLinkVirtualDrives.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHostTests
//
//  The host against ADTPro's own client: each capture's client side is sent
//  to the host, and every reply must be the bytes ADTPro's server sent. The
//  folder has the files ADTPro's had -- the image a receive pulled is rebuilt
//  from the capture itself -- so the replies can match exactly.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkHostTests)
{
public:

    //  The host on a separate thread, serving until the test is done, over a
    //  pair on virtual time: a wait for the host costs nothing once the host
    //  is waiting too.
    struct Session
    {
        std::shared_ptr<InProcessByteStream>  hostEnd;
        std::shared_ptr<InProcessByteStream>  clientEnd;
        std::unique_ptr<CassoLinkHost>        host;
        std::jthread                          thread;
        std::atomic<HRESULT>                  lastFailure { S_OK };

        Session (ICassoLinkFolder & folder, CassoLinkHost::ClockFn clock = nullptr)
        {
            InProcessByteStream::CreateVirtualPair (hostEnd, clientEnd);

            host   = std::make_unique<CassoLinkHost> (hostEnd, folder, clock ? clock : [] () { return std::array<Byte, 4> {}; });
            thread = std::jthread ([this] (std::stop_token stop)
            {
                while (!stop.stop_requested())
                {
                    HRESULT  hr = host->ServeOne (20);

                    if (FAILED (hr))
                    {
                        lastFailure = hr;
                        break;
                    }
                }
            });
        }

        ~Session()
        {
            thread.request_stop();
            hostEnd->Close();
            thread.join();
        }

        void  Send (std::span<const Byte> bytes)
        {
            Assert::AreEqual (S_OK, clientEnd->Write (bytes.data(), bytes.size()));
        }

        std::vector<Byte>  Receive (size_t count, DWORD timeoutMs = 5000)
        {
            std::vector<Byte>  bytes;
            Byte               chunk[4096];
            size_t             got   = 0;
            uint64_t           until = clientEnd->GetTickMs() + timeoutMs;

            while (bytes.size() < count && clientEnd->GetTickMs() < until && !clientEnd->IsClosed())
            {
                Assert::AreEqual (S_OK, clientEnd->Read (chunk, std::min (sizeof (chunk), count - bytes.size()), (DWORD) (until - clientEnd->GetTickMs()), got));
                bytes.insert (bytes.end(), chunk, chunk + got);
            }

            return bytes;
        }

        //  Nothing more from the host within the wait, in virtual time.
        bool  IsQuiet (DWORD waitMs = 200)
        {
            size_t  got = 0;

            Assert::AreEqual (S_OK, clientEnd->Read (nullptr, 0, waitMs, got));
            return clientEnd->GetReadableCount() == 0;
        }
    };

    static void  Replay (const std::string & fixture, ICassoLinkFolder & folder, CassoLinkHost::ClockFn clock = nullptr)
    {
        Session  session (folder, clock);



        ReplayInto (session, fixture);
    }

    //  A capture that ends while the host waits for the client: the host's
    //  operation timeout is short, so its wait ends soon after the capture
    //  does.
    static void  ReplayCut (const std::string & fixture, ICassoLinkFolder & folder)
    {
        static constexpr DWORD  kShortTimeoutMs = 200;

        Session  session (folder);



        session.host->SetOperationTimeout (kShortTimeoutMs);
        ReplayInto (session, fixture);
    }

    //  A capture's client bytes sent to `session`, and each of its host's
    //  replies compared with the capture's.
    static void  ReplayInto (Session & session, const std::string & fixture)
    {
        size_t  index = 0;



        for (const CassoLinkRun & run : CassoLinkCaptures::LoadRuns (fixture))
        {
            if (run.direction == '>')
            {
                session.Send (run.bytes);
            }
            else
            {
                std::vector<Byte>  got = session.Receive (run.bytes.size());

                Assert::IsTrue (got == run.bytes, std::format (L"{}: the host's reply in run {} differs", TextEncoding::NarrowToWide (fixture), index).c_str());
            }

            index++;
        }

        Assert::IsTrue (session.IsQuiet(), L"and nothing more");
    }

    static std::vector<Byte>  Packet (Byte command, std::initializer_list<Byte> payload)
    {
        std::vector<Byte>  wire;

        AssertSucceeded (CassoLinkCodec::Encode (command, std::vector<Byte> (payload), wire));
        return wire;
    }

    static std::vector<Byte>  Name (const std::string & name)
    {
        std::vector<Byte>  bytes;

        for (char c : name) { bytes.push_back ((Byte) (c | 0x80)); }
        bytes.push_back (0);
        return bytes;
    }


    TEST_METHOD (DirectoryMatchesAdtProsServer)
    {
        InMemoryCassoLinkFolder  folder;

        folder.path = "C:\\Users\\relmer\\Downloads\\ADTPro-2.1.0\\disks\\";

        for (const char * name : { "ADTPRO-2.1.0.DSK", "ADTPRO-2.1.0.PO", "ADTPROSOS-2.1.0.DSK", "D2.dsk", "VDRIVE-2.1.0.DSK", "Virtual.po", "Virtual2.po" })
        {
            folder.files[name] = std::vector<Byte> (512, 0);
        }

        Replay ("adtpro-directory.txt", folder);
    }


    //  The client sends a whole disk; the host's replies are ADTPro's, and it
    //  writes the image once, after the summary.
    TEST_METHOD (SendMatchesAdtProsServerAndWritesTheImage)
    {
        InMemoryCassoLinkFolder  folder;

        Replay ("adtpro-send-disk.txt", folder);

        Assert::AreEqual (1, folder.writes);
        std::vector<Byte>  dosOrder;

        CassoLinkAdtProServer::ToFileOrder ("CASSOCAP.DSK", CassoLinkCaptures::RebuildImage ("adtpro-send-disk.txt", '>', 280), dosOrder);
        Assert::IsTrue (folder.files["CASSOCAP.DSK"] == dosOrder, L"the .dsk is written in DOS 3.3 order");
    }


    TEST_METHOD (ReceiveMatchesAdtProsServer)
    {
        InMemoryCassoLinkFolder  folder;

        CassoLinkAdtProServer::ToFileOrder ("VDRIVE-2.1.0.DSK", CassoLinkCaptures::RebuildImage ("adtpro-receive-disk.txt", '<', 280), folder.files["VDRIVE-2.1.0.DSK"]);

        Replay ("adtpro-receive-disk.txt", folder);

        Assert::AreEqual (0, folder.writes);
    }



    //  The captures below are of ADTPro's client against this host, in an
    //  emulated //c, each in a state its client accepted. A host change that
    //  sends other replies fails here; make a new capture with the client
    //  for it.

    //  DIR, then Z for the second page.
    TEST_METHOD (ADirectorysSecondPage_MatchesTheClientsCapture)
    {
        InMemoryCassoLinkFolder  folder;



        folder.path = "C:\\DISKS\\";

        for (int i = 0; i < 20; i++)
        {
            folder.files[std::format ("A{:02}.DSK", i)] = std::vector<Byte> (512, 0);
        }

        Replay ("adtpro-directory-pages.txt", folder);
    }



    //  DIR with *.PO typed as its filespec.
    TEST_METHOD (ADirectorysFilespec_MatchesTheClientsCapture)
    {
        InMemoryCassoLinkFolder  folder;



        folder.files["A.DSK"] = std::vector<Byte> (512, 0);
        folder.files["B.PO"]  = std::vector<Byte> (512, 0);
        folder.files["C.PO"]  = std::vector<Byte> (512, 0);

        Replay ("adtpro-filespec.txt", folder);
    }



    //  Receive with the chooser: Return on the fourth row of the second page
    //  sends that page and row, and the host sends that file. The capture ends
    //  partway through the file.
    TEST_METHOD (TheChoosersPageAndRow_MatchTheClientsCapture)
    {
        InMemoryCassoLinkFolder  folder;



        for (int i = 0; i < 19; i++)
        {
            folder.files[std::format ("A{:02}.DSK", i)] = std::vector<Byte> (512, 0);
        }

        CassoLinkAdtProServer::ToFileOrder ("VDRIVE-2.1.0.DSK", CassoLinkCaptures::RebuildImage ("adtpro-receive-disk.txt", '<', 280), folder.files["VDRIVE-2.1.0.DSK"]);

        ReplayCut ("adtpro-receive-chooser.txt", folder);
    }



    //  A nibble send of drive 1, from the client's first packets. The capture
    //  ends partway through the disk.
    TEST_METHOD (ANibbleSend_MatchesTheClientsCapture)
    {
        InMemoryCassoLinkFolder  folder;



        ReplayCut ("adtpro-nibble-send.txt", folder);
    }



    //  A batch with the prefix DISK, where DISK0001.dsk is taken: the client's
    //  disk is written as DISK0002.dsk.
    TEST_METHOD (ABatchSend_MatchesTheClientsCapture_AndTakesTheNextNumber)
    {
        InMemoryCassoLinkFolder  folder;
        FixtureProvider          fixtures;
        std::vector<uint8_t>     source;



        AssertSucceeded (fixtures.OpenFixture ("CassoLink/ADTPRO-2.1.0.DSK", source));
        folder.files["DISK0001.dsk"] = std::vector<Byte> (512, 0);

        ReplayCut ("adtpro-batch-send.txt", folder);

        Assert::IsTrue (folder.files["DISK0002.dsk"] == std::vector<Byte> (source.begin(), source.end()), L"DISK0001 is taken, so DISK0002");
    }



    //  A send that fails with no folder open, the client's Home, and its next
    //  request, a DIR, served once the folder is open.
    TEST_METHOD (AFailedSendsHome_LeavesTheNextRequestServed)
    {
        InMemoryCassoLinkFolder  folder;



        folder.files["A.DSK"] = std::vector<Byte> (512, 0);
        folder.open           = false;

        {
            Session  session (folder);

            ReplayInto (session, "adtpro-home-closed.txt");
            folder.open = true;
            ReplayInto (session, "adtpro-home-open.txt");
        }
    }


    //  The virtual drive: Read3 with the server's clock, and writes. The
    //  image starts as the blocks the server sent and the clock replays the
    //  times it sent with them.
    TEST_METHOD (VirtualDriveMatchesAdtProsServer)
    {
        InMemoryCassoLinkFolder              folder;
        std::vector<Byte>                    host   = CassoLinkCaptures::LoadDirection ("adtpro-vsdrive.txt", '<');
        std::vector<Byte>                    image (1600 * 512, 0);
        std::set<size_t>                     seen;
        std::deque<std::array<Byte, 4>>      stamps;
        size_t                               pos    = 0;

        while (pos + 9 + 513 <= host.size())
        {
            bool  read3 = host[pos] == 0xC5 && host[pos + 1] == 0x03 && CassoLinkCodec::ComputeEor (std::span<const Byte> (host).subspan (pos, 8)) == host[pos + 8];

            if (!read3)
            {
                pos += host[pos] == 0xC5 && host[pos + 1] == 0x02 ? 5 : 1;
                continue;
            }

            size_t  block = (size_t) host[pos + 2] | ((size_t) host[pos + 3] << 8);

            stamps.push_back ({ host[pos + 4], host[pos + 5], host[pos + 6], host[pos + 7] });

            if (seen.insert (block).second)
            {
                std::copy (host.begin() + (ptrdiff_t) (pos + 9), host.begin() + (ptrdiff_t) (pos + 9 + 512), image.begin() + (ptrdiff_t) (block * 512));
            }

            pos += 9 + 513;
        }

        folder.files["Virtual.po"] = image;

        Replay ("adtpro-vsdrive.txt", folder, [&stamps] ()
        {
            std::array<Byte, 4>  stamp = stamps.front();

            stamps.pop_front();
            return stamp;
        });

        Assert::AreEqual (10, folder.blockWrites, L"each block write is saved in place");
        Assert::AreEqual (0,  folder.writes,      L"and the image is not written again whole");
    }


    //  A block written to a DOS-order image goes in place as its two
    //  sectors, each at its place in the image file.
    TEST_METHOD (AVirtualDriveBlockIsWrittenWhereADosOrderImageHasIt)
    {
        constexpr size_t  kBlock = 0x13;

        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        data (512);
        std::vector<Byte>        request = { CassoLinkCodec::kVirtualDrive, CassoLinkHost::kDriveWrite1, (Byte) kBlock, 0x00 };
        std::vector<Byte>        blocks;

        for (size_t i = 0; i < data.size(); i++)
        {
            data[i] = (Byte) (i * 7 + 1);
        }

        folder.files["Virtual.dsk"] = std::vector<Byte> (143360, 0);

        request.push_back (CassoLinkCodec::ComputeEor (request));
        request.insert (request.end(), data.begin(), data.end());
        request.push_back (CassoLinkCodec::ComputeEor (data));

        {
            Session  session (folder);

            session.host->SetVirtualDrive (1, "Virtual.dsk");
            session.Send (request);
            Assert::AreEqual ((size_t) 5, session.Receive (5).size(), L"the write is acknowledged");
        }

        CassoLinkAdtProServer::ToBlockOrder ("Virtual.dsk", folder.files["Virtual.dsk"], blocks);

        Assert::IsTrue   (std::equal (data.begin(), data.end(), blocks.begin() + (ptrdiff_t) (kBlock * 512)));
        Assert::AreEqual (2, folder.blockWrites, L"one write for each sector");
        Assert::AreEqual (0, folder.writes);
    }


    //  The CassoLink ProDOS disk's driver writes a block and reads it back:
    //  each reply has ProDOS's error first, and the read has the block.
    TEST_METHOD (ACassoLinkVirtualBlock_IsWrittenToTheImage_AndReadBack)
    {
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           io;
        CassoLinkVirtualDrives   drives (io);
        std::vector<Byte>        data (CassoLinkVirtualDrives::kBlockSize);
        std::vector<Byte>        payload = { 1, CassoLinkCodec::kVirtualWrite, 0x07, 0x00 };
        std::vector<Byte>        wire;
        std::vector<Byte>        reply;
        Word                     crc     = 0;

        for (size_t i = 0; i < data.size(); i++)
        {
            data[i] = (Byte) (i * 5 + 3);
        }

        crc = CassoLinkCodec::ComputeCrc (data);
        payload.insert (payload.end(), data.begin(), data.end());
        payload.push_back ((Byte) (crc & 0xFF));
        payload.push_back ((Byte) (crc >> 8));

        io.files["C:\\Disks\\Drive1.po"]  = std::vector<Byte> (280 * 512, 0);
        io.stamps["C:\\Disks\\Drive1.po"] = FileStamp { 280 * 512, 1 };
        drives.SetImage (1, "C:\\Disks\\Drive1.po");

        Session  session (folder);

        session.host->SetVirtualDrives (&drives);

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kVirtualBlock, payload, wire));
        session.Send (wire);
        reply = session.Receive (7);
        Assert::AreEqual ((size_t) 7, reply.size(), L"the write has a reply");
        Assert::AreEqual (CassoLinkVirtualDrives::kNoError, reply[5]);
        Assert::IsTrue (std::equal (data.begin(), data.end(), io.files["C:\\Disks\\Drive1.po"].begin() + 7 * 512), L"the block is in the image");

        wire.clear();
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kVirtualBlock, std::vector<Byte> { 1, CassoLinkCodec::kVirtualRead, 0x07, 0x00 }, wire));
        session.Send (wire);
        reply = session.Receive (5 + 1 + 512 + 2 + 1);
        Assert::AreEqual ((size_t) 521, reply.size(), L"the read has a reply");
        Assert::AreEqual (CassoLinkVirtualDrives::kNoError, reply[5]);
        Assert::IsTrue (std::equal (data.begin(), data.end(), reply.begin() + 6), L"the read has the block");
    }


    //  The installer's status request has the ROM's identification bytes
    //  after the block, and the virtual sink gets the model they identify.
    //  The host calls the sink after it sends the reply, so the test waits
    //  for it.
    TEST_METHOD (TheInstallersVirtualStatus_IdentifiesTheModel)
    {
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           io;
        CassoLinkVirtualDrives   drives (io);
        std::vector<Byte>        wire;
        std::vector<Byte>        reply;
        std::wstring             model;
        bool                     served = false;
        std::mutex               lock;
        std::condition_variable  changed;

        Session  session (folder);

        session.host->SetVirtualDrives (&drives);
        session.host->SetVirtualSink   ([&] (const std::wstring & identified)
        {
            std::lock_guard  guard (lock);

            model  = identified;
            served = true;
            changed.notify_all();
        });

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kVirtualBlock, std::vector<Byte> { 1, CassoLinkCodec::kVirtualStatus, 0, 0, 0x06, 0x00, 0x05, 0x00, 0 }, wire));
        session.Send (wire);
        reply = session.Receive (5 + 3 + 1);

        Assert::AreEqual ((size_t) 9, reply.size(), L"the status has a reply");

        std::unique_lock  guard (lock);

        Assert::IsTrue   (changed.wait_for (guard, std::chrono::seconds (5), [&served] () { return served; }), L"the sink is called");
        Assert::AreEqual (std::wstring (L"Apple //c Plus"), model);
    }


    TEST_METHOD (SizeReportsMissingAndNonImageFiles)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        name;

        folder.files["ODD.BIN"] = std::vector<Byte> (700, 1);
        Session  session (folder);

        session.Send (Packet (CassoLinkCodec::kSize, {}));
        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x00, 0x00, CassoLinkHost::kReplyNotFound }));

        name = Name ("ODD.BIN");
        {
            std::vector<Byte>  wire;

            AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kSize, name, wire));
            session.Send (wire);
        }

        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x01, 0x00, CassoLinkHost::kReplyNotAnImage }));
    }


    //  The clients a CassoLink session on a serial line sets (Casso) leave
    //  ADTPro's request for the offered disk without a reply; the clients an
    //  ADTPro-compatible server sets serve it.
    TEST_METHOD (AnOfferedDisk_IsServedToAdtProOnlyWhenTheClientsAreAdtPro)
    {
        InMemoryCassoLinkFolder  inner;
        CassoLinkOfferFolder     offer (inner);
        std::vector<Byte>        wire;

        inner.open = false;
        offer.Offer ("CASSOLINK.DSK", std::vector<Byte> (CassoLinkHost::kDosImageSize, 0));
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kSize, Name ("CASSOLINK.DSK"), wire));

        {
            Session  session (offer);

            session.host->SetClients (CassoLinkHost::Clients::Casso);
            session.Send (wire);
            Assert::IsTrue (session.IsQuiet(), L"no reply for Casso's clients");
        }

        {
            Session  session (offer);

            session.host->SetClients (CassoLinkHost::Clients::AdtPro);
            session.Send (wire);
            Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x18, 0x01, CassoLinkHost::kReplyOk }), L"the size of the offered disk");
        }
    }


    TEST_METHOD (WithNoFolderOpenRequestsAreRefused)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        put = Name ("NEW.PO");
        std::vector<Byte>        wire;

        folder.open = false;
        Session  session (folder);

        put.push_back (0x18);
        put.push_back (0x01);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, put, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyNotFound }));

        wire.clear();
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kCd, Name ("GAMES"), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyUnableToCd }));
    }


    TEST_METHOD (ChangeDirectoryReportsTheFolderResult)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        wire;
        Session                  session (folder);

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kCd, Name ("GAMES"), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        wire.clear();
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kCd, Name ("MISSING"), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyUnableToCd }));

        Assert::IsTrue (folder.changes == std::vector<std::string> ({ "GAMES" }));
    }


    //  ADTPro's Nibble send: each track's capture, an ACK for each packet and
    //  one for the track, then the Summary; the image is a .nib of one
    //  revolution per track, from its first address field.
    TEST_METHOD (ANibbleSend_IsWrittenAsANibImage)
    {
        InMemoryCassoLinkFolder  folder;
        Session                  session (folder);
        std::vector<Byte>        capture (CassoLinkHost::kNibbleCapture, 0xFF);
        std::vector<Byte>        wire;
        static constexpr size_t  s_kPeriod = 6400;

        //  A revolution of 6,400 nibbles, its address field 100 nibbles in,
        //  captured twice over.
        for (size_t i = 0; i < capture.size(); i++)
        {
            capture[i] = (Byte) (0x96 + (i % s_kPeriod) % 0x60);
        }

        for (size_t start = 100; start < capture.size(); start += s_kPeriod)
        {
            capture[start] = 0xD5; capture[start + 1] = 0xAA; capture[start + 2] = 0x96;
        }

        session.Send (Packet (CassoLinkCodec::kNibble, { 0xC7, 0xC1, 0xCD, 0xC5, 0x00, 0x00, 0x00 }));
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (size_t track = 0; track < CassoLinkHost::kNibbleTracks; track++)
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeImageData (0, capture, wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (2) == std::vector<Byte> ({ CassoLinkCodec::kAck, CassoLinkCodec::kAck }), L"the packet's, then the track's");
        }

        session.Send (Packet (CassoLinkCodec::kSummary, { 0x00 }));
        Assert::IsTrue (session.IsQuiet (500));

        Assert::AreEqual ((size_t) CassoLinkHost::kNibbleTracks * CassoLinkHost::kNibbleTrackSize, folder.files["GAME.nib"].size());
        Assert::IsTrue (std::equal (capture.begin() + 100, capture.begin() + 100 + s_kPeriod, folder.files["GAME.nib"].begin()), L"one revolution from the address field");
        Assert::AreEqual<Byte> (0xFF, folder.files["GAME.nib"][s_kPeriod], L"then sync bytes to the track's length");
    }



    TEST_METHOD (Home_HasNoReply)
    {
        InMemoryCassoLinkFolder  folder;
        Session                  session (folder);

        session.Send (Packet (CassoLinkCodec::kHome, {}));
        Assert::IsTrue (session.IsQuiet (500), L"ADTPro's server sends nothing back");
    }


    TEST_METHOD (DirectoryPagesHoldEighteenNames_AndFlagTheNextAfterTheText)
    {
        std::vector<std::string>  names;

        for (int i = 0; i < 20; i++) { names.push_back (std::format ("DISK{:02}.DSK", i)); }

        std::vector<Byte>  first   = CassoLinkAdtProServer::BuildDirectoryPage ("C:\\X\\", names, 0);
        std::vector<Byte>  second  = CassoLinkAdtProServer::BuildDirectoryPage ("C:\\X\\", names, 1);
        std::string        text    (first.begin(), std::find (first.begin(), first.end(), (Byte) 0));
        std::string        later   (second.begin(), std::find (second.begin(), second.end(), (Byte) 0));

        Assert::IsTrue (text.starts_with ("DIRECTORY OF: C:\\X\\\r\r" + std::string (40, '-')), L"a one-line header has a second return, so the names start on row 3");
        Assert::IsTrue (text.find ("DISK17.DSK") != std::string::npos && text.find ("DISK18.DSK") == std::string::npos);
        Assert::AreEqual<Byte> (1, first[text.size() + 1], L"another page follows, in the byte after the text's 0");
        Assert::IsTrue (later.find ("DISK18.DSK") != std::string::npos);
        Assert::AreEqual<Byte> (0, second[later.size() + 1]);
    }



    TEST_METHOD (DirectoryPages_ShortenLongNames_AndListNoFiles)
    {
        std::string        longName (45, 'A');
        std::vector<Byte>  page  = CassoLinkAdtProServer::BuildDirectoryPage ("C:\\X\\", { longName }, 0);
        std::vector<Byte>  empty = CassoLinkAdtProServer::BuildDirectoryPage ("C:\\X\\", {}, 0);
        std::string        text  (page.begin(), std::find (page.begin(), page.end(), (Byte) 0));
        std::string        none  (empty.begin(), std::find (empty.begin(), empty.end(), (Byte) 0));

        Assert::IsTrue (text.ends_with (std::string (38, 'A') + ".."), L"cut to fill its line, so no return follows");
        Assert::IsTrue (none.ends_with ("NO FILES"));
    }



    TEST_METHOD (Filespec_MatchesStarAndQuestionMarkWithoutCase)
    {
        Assert::IsTrue  (CassoLinkAdtProServer::MatchesFilespec ("GAMES.DSK", ""));
        Assert::IsTrue  (CassoLinkAdtProServer::MatchesFilespec ("GAMES.DSK", "*.dsk"));
        Assert::IsTrue  (CassoLinkAdtProServer::MatchesFilespec ("GAMES.DSK", "G?MES*"));
        Assert::IsFalse (CassoLinkAdtProServer::MatchesFilespec ("GAMES.PO",  "*.DSK"));
        Assert::IsTrue  (CassoLinkAdtProServer::MatchesFilespec ("GAMES.DSK", "*A*.D*K"));
        Assert::IsTrue  (CassoLinkAdtProServer::MatchesFilespec ("GAMES.DSK", "**"));
        Assert::IsFalse (CassoLinkAdtProServer::MatchesFilespec ("GAMES.DSK", "*S"));
        Assert::IsFalse (CassoLinkAdtProServer::MatchesFilespec ("GAMES",     "GAMES?"));
    }



    //  A filespec of many stars that cannot match ends at once: a match that
    //  backtracked through every star would stall the link.
    TEST_METHOD (Filespec_OfManyStarsIsMatchedInLinearTime)
    {
        std::string  name     (40, 'A');
        std::string  filespec;

        for (int i = 0; i < 30; i++)
        {
            filespec += "*A";
        }

        filespec += "B";

        Assert::IsFalse (CassoLinkAdtProServer::MatchesFilespec (name, filespec));
    }



    //  Receive's file list: Return on a name sends its page and row in place
    //  of the name, from the last listing, which a DIR's filespec narrowed.
    TEST_METHOD (TheFileChoosersToken_PicksFromTheLastListing)
    {
        InMemoryCassoLinkFolder  folder;
        Session                  session (folder);

        folder.path = "C:\\Disks\\";
        folder.files["A.DSK"]  = std::vector<Byte> (512, 0);
        folder.files["B.PO"]   = std::vector<Byte> (1024, 0);
        folder.files["C.PO"]   = std::vector<Byte> (2048, 0);

        //  DIR *.PO, page 0: B.PO on row 3, C.PO on row 4.
        session.Send (Packet (CassoLinkCodec::kDirectory, { 0xAA, 0xAE, 0xD0, 0xCF, 0x00, 0x00 }));
        Assert::IsFalse (session.Receive (2000, 1000).empty());

        session.Send (Packet (CassoLinkCodec::kSize, { 0x01, 0x01, 0x04, 0x00 }));
        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x04, 0x00, CassoLinkHost::kReplyOk }), L"C.PO's 4 blocks");
    }



    TEST_METHOD (Batch_NamesCountOnFromThePrefix_WithTheImagesKind)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        image (CassoLinkHost::kDosImageSize, 0);
        std::vector<Byte>        wire;
        Session                  session (folder);

        folder.files["DISK0001.dsk"] = image;

        session.Send (Packet (CassoLinkCodec::kBatch, { 0xC4, 0xC9, 0xD3, 0xCB, 0x00, 0x18, 0x01 }));
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (size_t block = 0; block < image.size() / 512; block += 2)
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeImageData ((Word) block, std::span<const Byte> (image).subspan (block * 512, 1024), wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));
        }

        session.Send (Packet (CassoLinkCodec::kSummary, { 0x00 }));
        Assert::IsTrue (session.IsQuiet (500));
        Assert::IsTrue (folder.files.contains ("DISK0002.dsk"), L"the next free number, then .dsk for a 140 KB disk");
    }


    TEST_METHOD (ProDosDateTimeIsMinuteHourThenDate)
    {
        SYSTEMTIME  time = {};

        time.wYear   = 2026;
        time.wMonth  = 10;
        time.wDay    = 15;
        time.wHour   = 19;
        time.wMinute = 46;

        //  As ADTPro's server sent it in the virtual-drive capture.
        Assert::IsTrue (CassoLinkAdtProServer::GetProDosDateTime (time) == std::array<Byte, 4> { 0x2E, 0x13, 0x4F, 0x35 });
    }


    //  Put a whole image: the command, its packets two blocks at a time, and
    //  the summary, with the host's replies.
    static void  PutImage (Session & session, const std::string & name, const std::vector<Byte> & image)
    {
        std::vector<Byte>  payload = Name (name);
        std::vector<Byte>  wire;
        size_t             blocks  = image.size() / 512;

        payload.push_back ((Byte) (blocks & 0xFF));
        payload.push_back ((Byte) (blocks >> 8));
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (size_t block = 0; block < blocks; block += 2)
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeImageData ((Word) block, std::span<const Byte> (image).subspan (block * 512, std::min<size_t> (2, blocks - block) * 512), wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));
        }

        session.Send (Packet (CassoLinkCodec::kSummary, { 0x00 }));
    }

    static std::vector<Byte>  TestImage (size_t blocks)
    {
        std::vector<Byte>  image (blocks * 512);

        for (size_t i = 0; i < image.size(); i++) { image[i] = (Byte) (i * 31 + i / 512); }
        return image;
    }


    TEST_METHOD (TheFolderFollowsTheTab)
    {
        Assert::AreEqual (std::wstring (L"C:\\Disks"), CassoLinkFolder::GetFolderFor (Location::MakeHostFolder (L"C:\\Disks")));
        Assert::AreEqual (std::wstring (L"C:\\Disks"), CassoLinkFolder::GetFolderFor (Location::MakeDiskImage (L"C:\\Disks\\Game.dsk")));
        Assert::AreEqual (std::wstring (L"C:\\Disks"), CassoLinkFolder::GetFolderFor (Location::MakeDiskDirectory (L"C:\\Disks\\Work.po", "SUB")));
        Assert::IsTrue (CassoLinkFolder::GetFolderFor (Location::MakeRoot (L"thispc")).empty(), L"This PC has no folder");
        Assert::IsTrue (CassoLinkFolder::GetFolderFor (Location::MakeRecycleBin()).empty());
        Assert::IsTrue (CassoLinkFolder::GetFolderFor (Location::MakeShellFolder (L"::{GALLERY}", L"Gallery")).empty());
    }


    TEST_METHOD (WithThisPcInTheTabTheHostIsUnable)
    {
        InMemoryFileSystem  fileSystem;
        FakeDiskFileIo      fileIo;
        CassoLinkFolder     folder (fileSystem, fileIo);
        std::vector<Byte>   wire;

        folder.SetLocation (Location::MakeRoot (L"thispc"));
        Session  session (folder);

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kGet, Name ("GAME.DSK"), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyNotFound }));
    }


    //  A tab inside a disk image serves the folder the image is in.
    TEST_METHOD (ATabInsideAnImageServesTheImagesFolder)
    {
        InMemoryFileSystem  fileSystem;
        FakeDiskFileIo      fileIo;
        CassoLinkFolder     folder (fileSystem, fileIo);
        std::vector<Byte>   wire;

        fileIo.files["C:\\Disks\\GAME.DSK"] = std::vector<Byte> (143360, 0);
        AssertSucceeded (fileSystem.WriteAllText (L"C:\\Disks\\GAME.DSK", ""));
        folder.SetLocation (Location::MakeDiskDirectory (L"C:\\Disks\\Work.po", "SUB"));
        Session  session (folder);

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kSize, Name ("GAME.DSK"), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x18, 0x01, CassoLinkHost::kReplyOk }));

        Assert::AreEqual (std::string ("C:\\Disks\\"), folder.GetPath());
    }


    //  ADTPro's CD moves within the folder served, and a CD or a file
    //  request for a path outside it, by "..", a separator or a junction, fails.
    TEST_METHOD (TheServedFolderConfinesCdAndFiles)
    {
        InMemoryFileSystem  fileSystem;
        FakeDiskFileIo      fileIo;
        CassoLinkFolder     folder (fileSystem, fileIo);
        std::vector<Byte>   wire;
        HRESULT             hr = S_OK;

        for (const wchar_t * path : { L"C:\\Disks", L"C:\\Disks\\Sub", L"C:\\Disks\\Out", L"C:\\Secret" })
        {
            AssertSucceeded (fileSystem.MakeDirectory (path));
        }

        fileSystem.AddLink (L"C:\\Disks\\Out", L"C:\\Secret");
        fileIo.files["C:\\Disks\\Out\\KEY.DSK"] = std::vector<Byte> (143360, 0);
        folder.SetFolder (L"C:\\Disks");

        AssertSucceeded (folder.ChangeDirectory ("Sub"));
        AssertSucceeded (folder.ChangeDirectory (".."));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED), folder.ChangeDirectory (".."),  L"the folder's parent");
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED), folder.ChangeDirectory ("Out"), L"a junction out of the folder");
        hr = folder.ChangeDirectory ("C:\\Secret");
        Assert::IsTrue   (FAILED (hr), L"a path");
        Assert::AreEqual (std::string ("C:\\Disks\\"), folder.GetPath());

        {
            Session  session (folder);

            AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kCd, Name (".."), wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyUnableToCd }), L"ADTPro's CD out of the folder fails");
        }
    }


    //  Nothing is opened for a name Windows reads as a device: reading COM1
    //  would open a serial port, and reading CON would wait on a console.
    TEST_METHOD (TheServedFolderOpensNoDevice)
    {
        InMemoryFileSystem  fileSystem;
        FakeDiskFileIo      fileIo;
        CassoLinkFolder     folder (fileSystem, fileIo);
        std::vector<Byte>   bytes;

        AssertSucceeded (fileSystem.MakeDirectory (L"C:\\Disks"));
        folder.SetFolder (L"C:\\Disks");

        for (const char * name : { "COM1", "con", "NUL.DSK", "LPT1", "disk." })
        {
            HRESULT  hrRead  = folder.Read (name, bytes);
            HRESULT  hrWrite = folder.Write (name, { 1, 2, 3 });
            HRESULT  hrCd    = folder.ChangeDirectory (name);

            Assert::IsTrue (FAILED (hrRead),  L"a device or an invalid name is not read");
            Assert::IsTrue (FAILED (hrWrite), L"or written");
            Assert::IsTrue (FAILED (hrCd),    L"or changed into");
        }

        Assert::IsTrue (fileIo.files.empty(), L"nothing was written");
    }


    //  The image lands in one step, with no temporary file left beside it.
    TEST_METHOD (APutImageIsWrittenDurably)
    {
        InMemoryFileSystem  fileSystem;
        FakeDiskFileIo      fileIo;
        CassoLinkFolder     folder (fileSystem, fileIo);
        std::vector<Byte>   image = TestImage (8);

        folder.SetLocation (Location::MakeHostFolder (L"C:\\Disks"));

        {
            Session  session (folder);

            PutImage (session, "NEW.PO", image);
            Assert::IsTrue (session.IsQuiet());
        }

        Assert::IsTrue (fileIo.files["C:\\Disks\\NEW.PO"] == image);
        Assert::AreEqual<size_t> (1, fileIo.files.size(), L"no temporary left behind");
    }


    TEST_METHOD (ADamagedPacketIsNakedAndItsResendAccepted)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        image   = TestImage (2);
        std::vector<Byte>        payload = Name ("NEW.PO");
        std::vector<Byte>        wire;
        Session                  session (folder);

        payload.push_back (2);
        payload.push_back (0);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, image, wire));
        wire[wire.size() - 1] ^= 0xFF;
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kNak }), L"a bad CRC is NAKed");

        wire[wire.size() - 1] ^= 0xFF;
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));

        session.Send (Packet (CassoLinkCodec::kSummary, { 0x00 }));
        Assert::IsTrue (session.IsQuiet());
        Assert::IsTrue (folder.files["NEW.PO"] == image);
    }


    //  A data packet with no blocks is NAKed, even one that starts just past
    //  the image's last block.
    TEST_METHOD (AnEmptyDataPacketIsNaked)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        payload = Name ("NEW.PO");
        std::vector<Byte>        wire;
        Session                  session (folder);

        payload.push_back (2);
        payload.push_back (0);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (Word start : { (Word) 0, (Word) 2 })
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeImageData (start, {}, wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kNak }));
        }
    }


    //  The client NAKs block 0 past the limit: the packet is sent once and
    //  resent kMaxResends times, then the host sends Home and ends the transfer.
    TEST_METHOD (GetGivesUpAfterTheRetryLimitWithHome)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        payload = Name ("GAME.DSK");
        std::vector<Byte>        wire;
        std::vector<Byte>        packet;
        Session                  session (folder);

        folder.files["GAME.DSK"] = TestImage (4);
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (folder.files["GAME.DSK"]).first (1024), packet));

        payload.push_back (2);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kGet, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (int attempt = 0; attempt <= CassoLinkHost::kMaxResends; attempt++)
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeAcknowledge (attempt == 0 ? CassoLinkCodec::kAck : CassoLinkCodec::kNak, 0, wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (packet.size()) == packet, L"block 0 again");
        }

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeAcknowledge (CassoLinkCodec::kNak, 0, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (5) == std::vector<Byte> ({ 0xC1, 0x00, 0x00, 0xD8, 0x19 }));
        Assert::IsTrue (session.IsQuiet());
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_RETRY), session.host->GetLastResult());
    }


    //  The line closes during a Get, and the read fails with something other
    //  than a damaged packet: the transfer ends with that failure at once
    //  rather than reading the closed line again.
    TEST_METHOD (AGet_EndsWithTheReadsFailure_WhenTheLineCloses)
    {
        InMemoryCassoLinkFolder                       folder;
        std::shared_ptr<InProcessByteStream>          hostEnd;
        std::shared_ptr<InProcessByteStream>          clientEnd;
        std::shared_ptr<InvalidAfterCloseByteStream>  stream;
        std::unique_ptr<CassoLinkHost>                host;
        std::vector<Byte>                             payload = Name ("GAME.DSK");
        std::vector<Byte>                             wire;
        std::vector<Byte>                             packet;
        std::vector<Byte>                             received;
        Byte                                          chunk[4096];
        size_t                                        got     = 0;
        std::future<HRESULT>                          served;



        InProcessByteStream::CreatePair (hostEnd, clientEnd);
        stream = std::make_shared<InvalidAfterCloseByteStream> (hostEnd);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });

        folder.files["GAME.DSK"] = TestImage (4);
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (folder.files["GAME.DSK"]).first (1024), packet));

        payload.push_back (2);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kGet, payload, wire));
        Assert::AreEqual (S_OK, clientEnd->Write (wire.data(), wire.size()));

        served = std::async (std::launch::async, [&host] () { return host->ServeOne (1000); });

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeAcknowledge (CassoLinkCodec::kAck, 0, wire));
        Assert::AreEqual (S_OK, clientEnd->Write (wire.data(), wire.size()));

        while (received.size() < 1 + packet.size())
        {
            Assert::AreEqual (S_OK, clientEnd->Read (chunk, sizeof (chunk), 5000, got));
            Assert::AreNotEqual ((size_t) 0, got, L"the host replies and sends block 0");
            received.insert (received.end(), chunk, chunk + got);
        }

        stream->Close();

        Assert::IsTrue (served.wait_for (std::chrono::seconds (10)) == std::future_status::ready, L"ServeOne returns after the close");
        Assert::AreEqual (1, stream->GetFailedReads(), L"the closed line is read once");
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_HANDLE), host->GetLastResult());
    }


    //  ADTPro's client writes each 40 blocks to its disk before it requests
    //  the next, which at the Apple's own speed takes longer than a reply's
    //  timeout; the transfer waits for it.
    TEST_METHOD (AGetWaitsForTheClientBetweenChunks)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        payload = Name ("GAME.PO");
        std::vector<Byte>        wire;
        std::vector<Byte>        first;
        std::vector<Byte>        second;
        Session                  session (folder);

        session.host->SetReplyTimeout (100);
        folder.files["GAME.PO"] = TestImage (4);
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (folder.files["GAME.PO"]).first (1024), first));
        AssertSucceeded (CassoLinkCodec::EncodeImageData (2, std::span<const Byte> (folder.files["GAME.PO"]).subspan (1024, 1024), second));

        payload.push_back (2);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kGet, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeAcknowledge (CassoLinkCodec::kAck, 0, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (first.size()) == first);
        Assert::IsTrue (session.IsQuiet (500), L"the host waits through the pause");

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeAcknowledge (CassoLinkCodec::kAck, 2, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (second.size()) == second, L"blocks 2 and 3, after the pause");
    }


    //  The client stops partway through a send: after the timeout nothing is
    //  written, and the next send, with neither end restarted, succeeds.
    TEST_METHOD (AStalledTransferWritesNothingAndTheNextSucceeds)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        image   = TestImage (8);
        std::vector<Byte>        payload = Name ("FIRST.PO");
        std::vector<Byte>        wire;
        Session                  session (folder);

        session.host->SetOperationTimeout (200);

        payload.push_back (8);
        payload.push_back (0);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (image).first (1024), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));
        Assert::IsTrue (session.IsQuiet (500), L"the host stops waiting for the stalled client");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_TIMEOUT), session.host->GetLastResult());
        Assert::AreEqual (0, folder.writes, L"a failed transfer writes nothing");

        PutImage (session, "SECOND.PO", image);
        Assert::IsTrue (session.IsQuiet());
        Assert::IsTrue (folder.files["SECOND.PO"] == image);
        Assert::IsFalse (folder.files.contains ("FIRST.PO"));
    }


    TEST_METHOD (ASummaryBeforeEveryBlockWritesNothing)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        image   = TestImage (4);
        std::vector<Byte>        payload = Name ("PART.DSK");
        std::vector<Byte>        wire;
        Session                  session (folder);

        payload.push_back (4);
        payload.push_back (0);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (image).first (1024), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));

        session.Send (Packet (CassoLinkCodec::kSummary, { 0x00 }));
        Assert::IsTrue (session.IsQuiet());
        Assert::AreEqual (0, folder.writes);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), session.host->GetLastResult());
    }


    //  A resend under a block already received is acknowledged and its data
    //  dropped, as ADTPro's client sends one when an ACK is dropped.
    TEST_METHOD (APacketForBlocksAlreadyReceivedIsAcknowledgedAndDropped)
    {
        InMemoryCassoLinkFolder  folder;
        std::vector<Byte>        image   = TestImage (4);
        std::vector<Byte>        wrong (1024, 0xEE);
        std::vector<Byte>        payload = Name ("DUP.PO");
        std::vector<Byte>        wire;
        Session                  session (folder);

        payload.push_back (4);
        payload.push_back (0);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kPut, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (const std::vector<Byte> * data : { &image, &wrong })
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (*data).first (1024), wire));
            session.Send (wire);
            Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));
        }

        wire.clear();
        AssertSucceeded (CassoLinkCodec::EncodeImageData (2, std::span<const Byte> (image).subspan (1024), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkCodec::kAck }));

        session.Send (Packet (CassoLinkCodec::kSummary, { 0x00 }));
        Assert::IsTrue (session.IsQuiet());
        Assert::IsTrue (folder.files["DUP.PO"] == image);
    }


    //  Block 0 of a .dsk is DOS 3.3 sectors 0 and 14 of track 0; block 1 is 13
    //  and 12. A .po is in block order already, and so is a .dsk of another size.
    TEST_METHOD (ADskIsServedInBlockOrder)
    {
        std::vector<Byte>  file (143360);
        std::vector<Byte>  blocks;
        std::vector<Byte>  back;

        for (size_t i = 0; i < file.size(); i++) { file[i] = (Byte) (i / 256); }

        CassoLinkAdtProServer::ToBlockOrder ("GAME.DSK", file, blocks);
        Assert::AreEqual<Byte> (0,  blocks[0]);
        Assert::AreEqual<Byte> (14, blocks[256]);
        Assert::AreEqual<Byte> (13, blocks[512]);
        Assert::AreEqual<Byte> (12, blocks[768]);
        Assert::AreEqual<Byte> (16 + 15, blocks[(8 * 2 - 1) * 256 + 16 * 256], L"track 1's last block ends with its sector 15");

        CassoLinkAdtProServer::ToFileOrder ("GAME.DSK", blocks, back);
        Assert::IsTrue (back == file);

        CassoLinkAdtProServer::ToBlockOrder ("GAME.PO", file, blocks);
        Assert::IsTrue (blocks == file);
        Assert::IsFalse (CassoLinkAdtProServer::IsDosOrder ("BIG.DSK", 819200));
    }


    //  A program that does not assemble is reported with its first error, or
    //  as too large when there is no error text.
    TEST_METHOD (AnAssemblyFailureIsDescribedByItsFirstError)
    {
        Assert::AreEqual (std::string ("Casso's Apple program did not assemble: Program.s(12): branch out of range"),
                          CassoLinkHost::DescribeAssemblyFailure ("Program.s(12): branch out of range\nProgram.s(40): undefined label"));
        Assert::AreEqual (std::string ("Casso's Apple program does not fit below the shim"),
                          CassoLinkHost::DescribeAssemblyFailure (""));
    }


    //  The gap after each sector is as long as fits 16 sectors in the
    //  drive's revolution with a margin: longer on a slow drive, shorter on a
    //  fast one, and never outside 4 to 40.
    TEST_METHOD (FormatGap_FitsTheDrivesRevolution)
    {
        Assert::AreEqual ((Byte) 27, CassoLinkHost::ComputeFormatGap (204.68), L"the owner's //c at 293.1 rpm");
        Assert::AreEqual ((Byte) 19, CassoLinkHost::ComputeFormatGap (200.0),  L"300 rpm");
        Assert::AreEqual ((Byte) 6,  CassoLinkHost::ComputeFormatGap (192.0),  L"312.5 rpm");
        Assert::AreEqual ((Byte) 4,  CassoLinkHost::ComputeFormatGap (180.0),  L"too fast for any gap: the least");
        Assert::AreEqual ((Byte) 40, CassoLinkHost::ComputeFormatGap (250.0),  L"very slow: the most");
    }


    //  A disk image offered from memory lists first on the directory's first
    //  page, ahead of the folder's sorted names.
    TEST_METHOD (AnOfferedImage_ListsFirst_OnTheFirstDirectoryPage)
    {
        InMemoryCassoLinkFolder  folder;
        CassoLinkOfferFolder     offer    { folder };
        std::vector<Byte>        expected;
        Session                  session  (offer);

        folder.path = "C:\\Disks\\";
        folder.files["A.DSK"] = std::vector<Byte> (512, 0);
        folder.files["B.PO"]  = std::vector<Byte> (512, 0);
        offer.Offer ("CASSOLINK.PO", TestImage (4));

        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, CassoLinkAdtProServer::BuildDirectoryPage ("C:\\Disks\\", { "CASSOLINK.PO", "A.DSK", "B.PO" }, 0), expected));

        session.Send (Packet (CassoLinkCodec::kDirectory, { 0x00 }));
        Assert::IsTrue (session.Receive (expected.size()) == expected, L"the offered image, then the sorted names");
    }


    //  The pinned name moves to the front of a sorted listing without regard
    //  to case; a listing without it is left in its order.
    TEST_METHOD (PutPinnedFirst_MovesOnlyThePinnedName)
    {
        std::vector<std::string>  names   = { "A.DSK", "B.PO", "cassolink.po", "D.PO" };
        std::vector<std::string>  without = { "A.DSK", "B.PO" };

        CassoLinkAdtProServer::PutPinnedFirst ("CASSOLINK.PO", names);
        CassoLinkAdtProServer::PutPinnedFirst ("CASSOLINK.PO", without);

        Assert::IsTrue (names   == std::vector<std::string> ({ "cassolink.po", "A.DSK", "B.PO", "D.PO" }));
        Assert::IsTrue (without == std::vector<std::string> ({ "A.DSK", "B.PO" }));
    }


    //  A Get of the offered image reports each run of blocks sent, up to the
    //  last block, then reports completion once the client acknowledges the
    //  block past the end. The image is read from memory: the folder gets no
    //  write.
    TEST_METHOD (AGetOfTheOfferedImage_ReportsProgressToTheLastBlock)
    {
        InMemoryCassoLinkFolder                  folder;
        CassoLinkOfferFolder                     offer    { folder };
        std::vector<Byte>                        image    = TestImage (4);
        std::vector<Byte>                        payload  = Name ("CASSOLINK.PO");
        std::vector<Byte>                        wire;
        std::vector<Byte>                        first;
        std::vector<Byte>                        second;
        std::mutex                               lock;
        std::vector<std::tuple<int, int, bool>>  reports;
        std::string                              reported;
        Session                                  session  (offer);

        offer.Offer ("CASSOLINK.PO", image);
        session.host->SetSendProgressSink ([&] (const std::string & fileName, int blocksSent, int totalBlocks, bool isComplete)
        {
            std::lock_guard<std::mutex>  guard (lock);

            reported = fileName;
            reports.push_back ({ blocksSent, totalBlocks, isComplete });
        });

        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::span<const Byte> (image).first (1024), first));
        AssertSucceeded (CassoLinkCodec::EncodeImageData (2, std::span<const Byte> (image).subspan (1024, 1024), second));

        payload.push_back (2);
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kGet, payload, wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (1) == std::vector<Byte> ({ CassoLinkHost::kReplyOk }));

        for (Word block : { (Word) 0, (Word) 2, (Word) 4 })
        {
            wire.clear();
            AssertSucceeded (CassoLinkCodec::EncodeAcknowledge (CassoLinkCodec::kAck, block, wire));
            session.Send (wire);

            if (block == 0) { Assert::IsTrue (session.Receive (first.size())  == first,  L"blocks 0 and 1"); }
            if (block == 2) { Assert::IsTrue (session.Receive (second.size()) == second, L"blocks 2 and 3"); }
        }

        //  A Size after the Get ends is served once the host has made every
        //  report of the Get.
        wire.clear();
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kSize, Name ("CASSOLINK.PO"), wire));
        session.Send (wire);
        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x04, 0x00, CassoLinkHost::kReplyOk }), L"the offered image's 4 blocks");

        {
            std::lock_guard<std::mutex>  guard (lock);

            Assert::AreEqual (std::string ("CASSOLINK.PO"), reported);
            Assert::IsTrue (reports == std::vector<std::tuple<int, int, bool>> ({ { 2, 4, false }, { 4, 4, false }, { 4, 4, true } }), L"each run sent, to the last block, then the final acknowledgement");
        }

        Assert::AreEqual (0, folder.writes);
        Assert::IsFalse (folder.files.contains ("CASSOLINK.PO"), L"the offered image isn't in the folder");
    }


    //  A put of the offered image's name fails instead of writing it to the
    //  folder; any other name is written there.
    TEST_METHOD (TheOfferedImage_IsNeverWrittenToTheFolder)
    {
        InMemoryCassoLinkFolder  folder;
        CassoLinkOfferFolder     offer  { folder };
        std::vector<Byte>        image  = TestImage (2);
        std::vector<Byte>        read;

        offer.Offer ("CASSOLINK.PO", image);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED), offer.Write ("cassolink.po", image));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED), offer.WriteAt ("CASSOLINK.PO", 0, image));
        Assert::AreEqual (0, folder.writes);
        Assert::AreEqual (0, folder.blockWrites);

        AssertSucceeded (offer.Read ("CASSOLINK.PO", read));
        Assert::IsTrue (read == image);

        AssertSucceeded (offer.Write ("OTHER.PO", image));
        Assert::AreEqual (1, folder.writes);

        offer.Withdraw();
        Assert::IsFalse (offer.Exists ("CASSOLINK.PO"));
        Assert::AreEqual (std::string(), offer.GetPinnedName());
    }


    //  Every byte read is counted, and each ADTPro request decoded. Bytes
    //  that decode to nothing are listed in hex in one activity line, the
    //  first kNoiseBytesListed of them, and no more lines follow for later
    //  noise on the same line.
    TEST_METHOD (TheBytesAndRequestsFromTheApple_AreCounted_AndNoiseListedOnce)
    {
        static constexpr Byte  kNoise      = 0x55;
        static constexpr int   kNoiseCount = 20;

        InMemoryCassoLinkFolder   folder;
        std::vector<Byte>         noise (kNoiseCount, kNoise);
        std::vector<Byte>         wire;
        std::mutex                lock;
        size_t                    bytes    = 0;
        size_t                    requests = 0;
        std::vector<std::string>  lines;
        std::string               expected = "Received bytes that aren't CassoLink's or ADTPro's:";
        Session                   session (folder);

        session.host->SetReceiveSink ([&] (size_t received, size_t decoded)
        {
            std::lock_guard<std::mutex>  guard (lock);

            bytes    += received;
            requests += decoded;
        });

        session.host->SetActivitySink ([&] (const std::string & text)
        {
            std::lock_guard<std::mutex>  guard (lock);

            lines.push_back (text);
        });

        for (size_t i = 0; i < CassoLinkHostTypes::kNoiseBytesListed; i++)
        {
            expected += " 55";
        }

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kSize, Name ("NONE.PO"), wire));

        session.Send (noise);
        session.Send (wire);
        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x00, 0x00, CassoLinkHost::kReplyNotFound }));

        session.Send (noise);
        session.Send (wire);
        Assert::IsTrue (session.Receive (3) == std::vector<Byte> ({ 0x00, 0x00, CassoLinkHost::kReplyNotFound }));

        {
            std::lock_guard<std::mutex>  guard (lock);

            Assert::AreEqual ((noise.size() + wire.size()) * 2, bytes, L"every byte read");
            Assert::AreEqual ((size_t) 2, requests, L"both Size requests");
            Assert::AreEqual ((size_t) 1, (size_t) std::count (lines.begin(), lines.end(), expected), L"one line listing the noise");
            Assert::AreEqual ((size_t) 1, (size_t) std::count_if (lines.begin(), lines.end(), [] (const std::string & line) { return line.starts_with ("Received bytes"); }), L"no second noise line");
        }
    }



    //  The host's end of a line, with each write it makes in `writes`.
    struct WriteRecorder : IByteStream
    {
        std::shared_ptr<IByteStream>    inner;
        std::vector<std::vector<Byte>>  writes;

        explicit WriteRecorder (std::shared_ptr<IByteStream> i) : inner (std::move (i)) {}

        HRESULT   Write            (const Byte * data, size_t count) override                                    { writes.emplace_back (data, data + count); return inner->Write (data, count); }
        HRESULT   Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override  { return inner->Read (buffer, capacity, timeoutMs, outRead); }
        size_t    GetReadableCount() override                                                                    { return inner->GetReadableCount(); }
        bool      IsClosed         () const override                                                             { return inner->IsClosed(); }
        void      Close            () override                                                                   { inner->Close(); }
        uint64_t  GetTickMs        () override                                                                   { return inner->GetTickMs(); }
    };

    //  A host on the test's thread, and the Apple's end of its line.
    struct StreamLine
    {
        std::shared_ptr<InProcessByteStream>  hostEnd;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<WriteRecorder>        recorder;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;

        StreamLine()
        {
            InProcessByteStream::CreateVirtualPair (hostEnd, appleEnd, true);

            recorder = std::make_shared<WriteRecorder> (hostEnd);
            host     = std::make_unique<CassoLinkHost> (recorder, folder, [] () { return std::array<Byte, 4> {}; });
            host->SetStreamRulesVersion (LinkProgram::kProgramVersion);
        }

        void  Send (Byte command, const std::vector<Byte> & payload)
        {
            std::vector<Byte>  wire;



            AssertSucceeded (CassoLinkCodec::Encode (command, payload, wire));
            AssertSucceeded (appleEnd->Write (wire.data(), wire.size()));
        }

        void  SendReady (Word version, Byte flags = 0)
        {
            Send (CassoLinkCodec::kReady, { (Byte) (version & 0xFF), (Byte) (version >> 8), (Byte) (LinkProgram::kShimVersion | flags), 0x03 });
        }

        //  Whether the next packet, Exit, whose command is a reserved value, is
        //  sent escaped.
        bool  IsNextPacketEscaped()
        {
            std::vector<Byte>  plain;
            std::vector<Byte>  escaped;



            AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kExit, {}, plain));
            CassoLinkCodec::EscapeStream (plain, escaped);

            recorder->writes.clear();
            AssertSucceeded (host->Exit());

            Assert::AreEqual ((size_t) 1, recorder->writes.size(), L"one write for the packet");
            Assert::IsTrue (recorder->writes[0] == plain || recorder->writes[0] == escaped, L"the packet, whole");
            return recorder->writes[0] == escaped;
        }
    };



    TEST_METHOD (APacketToTheProgramWithTheStreamRules_IsOneEscapedWrite)
    {
        StreamLine  line;



        line.SendReady (LinkProgram::kProgramVersion);

        Assert::IsTrue (line.IsNextPacketEscaped());
        Assert::IsTrue (line.host->HasStreamRules());
    }



    TEST_METHOD (APacketToAProgramBeforeTheStreamRules_IsPlain)
    {
        StreamLine  line;



        line.host->SetStreamRulesVersion (LinkProgram::kProgramVersion + 1);
        line.SendReady (LinkProgram::kProgramVersion);

        Assert::IsFalse (line.IsNextPacketEscaped());
        Assert::IsFalse (line.host->HasStreamRules());
    }



    TEST_METHOD (APacketToTheCassetteLinksProgram_IsPlain)
    {
        StreamLine  line;



        line.SendReady (LinkProgram::kProgramVersion, LinkProgram::kCassetteReadyFlag);

        Assert::IsFalse (line.IsNextPacketEscaped());
        Assert::IsFalse (line.host->HasStreamRules());
    }



    //  A Ready from the program turns the stream rules on, and a packet from
    //  each other receiver turns them off, so its reply is plain.
    TEST_METHOD (AnotherReceiversPacket_EndsTheStreamRules)
    {
        struct Case
        {
            const wchar_t      * what;
            Byte                 command;
            std::vector<Byte>    payload;
        };

        auto        isReserved = [] (Byte b) { return b >= CassoLinkCodec::kStreamEscape && b <= CassoLinkCodec::kStreamCancel; };
        const Case  cases[]    = { { L"the shim",                CassoLinkCodec::kReady,        { 0, 0, LinkProgram::kShimVersion, 0x03 } },
                                   { L"another program version", CassoLinkCodec::kReady,        { 1, 0, LinkProgram::kShimVersion, 0x03 } },
                                   { L"the virtual drive driver", CassoLinkCodec::kVirtualBlock, { 1, CassoLinkCodec::kVirtualStatus, 0, 0 } },
                                   { L"ADTPro's client",         CassoLinkCodec::kSize,         Name ("NONE.PO") } };

        for (const Case & each : cases)
        {
            StreamLine  line;

            line.SendReady (LinkProgram::kProgramVersion);
            AssertSucceeded (line.host->ServeOne (1000));
            Assert::IsTrue (line.host->HasStreamRules(), each.what);

            line.recorder->writes.clear();
            line.Send (each.command, each.payload);
            AssertSucceeded (line.host->ServeOne (1000));

            Assert::IsFalse (line.host->HasStreamRules(), each.what);
            Assert::IsFalse (line.recorder->writes.empty(), each.what);

            Assert::IsTrue (std::none_of (line.recorder->writes[0].begin(), line.recorder->writes[0].end(), isReserved), each.what);

            //  The program's pages, which follow for a shim or another program,
            //  have bytes of any value.
            for (const std::vector<Byte> & write : line.recorder->writes)
            {
                Assert::IsFalse (write.size() == 1 && isReserved (write[0]), each.what);
            }
        }
    }



    //  A Ready is good until the PC sends a packet, however old it is.
    TEST_METHOD (AnOldReady_IsUsed)
    {
        ScriptedLine  line;
        uint64_t      sent = 0;



        line.TakeReady();
        line.apple->Advance (60000);
        sent = line.apple->GetTickMs();
        line.apple->onPacket = [&line] (const CassoLinkPacket &) { line.apple->SendStatus(); };

        AssertSucceeded (line.ReadOne());
        Assert::AreEqual (sent, line.apple->GetPackets (CassoLinkCodec::kReadSectors)[0].ms, L"with no wait for another");
    }



    TEST_METHOD (OfSeveralReadies_TheNewestIsUsed)
    {
        ScriptedLine  line;
        uint64_t      sent = 0;



        line.TakeReady();
        line.apple->SendReady (10);
        line.apple->SendReady (20);
        line.apple->SendReady (30);
        line.apple->Advance (1000);
        sent = line.apple->GetTickMs();

        line.apple->onPacket = [&line] (const CassoLinkPacket &)
        {
            Assert::AreEqual ((size_t) 0, line.apple->GetReadableCount(), L"every Ready read before the request");
            line.apple->SendStatus();
        };

        AssertSucceeded (line.ReadOne());
        Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size());
        Assert::AreEqual (sent, line.apple->GetPackets (CassoLinkCodec::kReadSectors)[0].ms);
    }



    TEST_METHOD (AReadyWithTheStreamRules_GetsNoIdle)
    {
        ScriptedLine  line;



        line.TakeReady();
        line.apple->SendReady();
        AssertSucceeded (line.host->ServeOne (10));

        Assert::IsTrue (line.apple->GetPackets (CassoLinkCodec::kIdle).empty());
    }



    TEST_METHOD (APrompt_IsAHello)
    {
        ScriptedLine  line;



        AssertSucceeded (line.host->PromptReady());

        Assert::AreEqual ((size_t) 1, line.apple->events.size());
        Assert::AreEqual<int> (CassoLinkCodec::kHello, line.apple->events[0].packet.command);
    }



    TEST_METHOD (APromptOnACassetteLink_IsNothing)
    {
        StreamLine  line;



        line.SendReady (LinkProgram::kProgramVersion, LinkProgram::kCassetteReadyFlag);
        AssertSucceeded (line.host->ServeOne (1000));
        line.recorder->writes.clear();
        AssertSucceeded (line.host->PromptReady());

        Assert::IsTrue (line.recorder->writes.empty());
    }



    //  An older program on a ScriptedApple: its Ready each second, the shim's
    //  Ready after a Load program, an ACK for each of the shim's pages, and the
    //  current program's Ready after the last, unless that Ready is lost. A
    //  Hello gets a Ready from whatever is running.
    struct OlderProgram
    {
        static constexpr uint64_t  kReadyEveryMs = 1000;
        static constexpr uint64_t  kReadiesSent  = 3;

        ScriptedApple      & apple;
        Word                 running     = 0;
        size_t               pagesDue    = 0;
        bool                 isReadyLost = false;
        std::vector<Byte>    loaded;
        uint64_t             startedMs   = 0;   // when the current program starts

        OlderProgram (ScriptedApple & onApple, Word version)
            : apple   (onApple),
              running (version)
        {
            apple.isPlain  = true;
            apple.onPacket = [this] (const CassoLinkPacket & packet) { Take (packet); };

            for (uint64_t each = 0; each < kReadiesSent; each++)
            {
                apple.SendReadyFrom (version, 1 + each * kReadyEveryMs);
            }
        }

        void  Take (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kLoadProgram && running != 0)
            {
                running = 0;
                apple.SendReadyFrom (0, kReadiesSent * kReadyEveryMs);
            }
            else if (packet.command == CassoLinkCodec::kLoadProgram)
            {
                pagesDue = packet.payload[0];
            }
            else if (packet.command == CassoLinkCodec::kSectorData)
            {
                loaded.insert (loaded.end(), packet.payload.begin() + 2, packet.payload.begin() + 2 + 256);
                apple.SendByte (CassoLinkCodec::kAck);
                pagesDue--;

                if (pagesDue == 0)
                {
                    running       = LinkProgram::kProgramVersion;
                    startedMs     = apple.GetTickMs();
                    apple.isPlain = false;

                    if (!isReadyLost)
                    {
                        apple.SendReady (2);
                    }
                }
            }
            else if (packet.command == CassoLinkCodec::kHello)
            {
                apple.SendReadyFrom (running);
            }
            else if (packet.command == CassoLinkCodec::kReadSectors)
            {
                apple.SendStatus();
            }
        }
    };



    //  The shim on a ScriptedApple with a second Ready, in reply to a Hello that
    //  crossed its first one. With isLoadMissed, the Load program and page
    //  sent as that Ready goes out are lost, as on a 6551, whose buffer is one
    //  byte. Without it they are taken, as from a network card's buffer.
    struct ShimWithASecondReady
    {
        static constexpr uint64_t  kSecondReadyMs = 20;
        static constexpr uint64_t  kPageMs        = 2500;   // a page at 1,200 baud, and its CRC

        ScriptedApple      & apple;
        bool                 isLoadMissed = false;
        bool                 isLoading    = false;
        size_t               pages        = 0;
        std::vector<Byte>    loaded;

        ShimWithASecondReady (ScriptedApple & onApple, bool withLoadMissed)
            : apple        (onApple),
              isLoadMissed (withLoadMissed)
        {
            apple.isPlain  = true;
            apple.onPacket = [this] (const CassoLinkPacket & packet) { Take (packet); };
            apple.SendReadyFrom (0);
            apple.SendReadyFrom (0, kSecondReadyMs);
        }

        void  Take (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kLoadProgram)
            {
                isLoading    = !isLoadMissed;
                isLoadMissed = false;
                pages        = packet.payload[0];
            }
            else if (packet.command == CassoLinkCodec::kSectorData && isLoading)
            {
                apple.SendByte (CassoLinkCodec::kAck, loaded.empty() ? kPageMs : 1);
                loaded.insert (loaded.end(), packet.payload.begin() + 2, packet.payload.begin() + 2 + 256);

                if (loaded.size() == pages * 256)
                {
                    apple.isPlain = false;
                    apple.SendReady (loaded.size() == 256 ? kPageMs + 1 : 2);
                }
            }
        }
    };

    //  The program's load through a ShimWithASecondReady, and how many times
    //  it is started.
    static void  RunLoadWithASecondReady (bool isLoadMissed, size_t loads)
    {
        static constexpr uint64_t  kLimitMs = 10 * 1000;

        ScriptedLine          line;
        ShimWithASecondReady  shim    (*line.apple, isLoadMissed);
        std::vector<Byte>     program;
        std::string           errors;



        AssertSucceeded (LinkProgram::AssembleProgram (program, errors));
        AssertSucceeded (line.host->ServeOne (1000));

        shim.loaded.resize (program.size());
        Assert::IsTrue (shim.loaded == program, L"the program is loaded");
        Assert::AreEqual (loads, line.apple->GetPackets (CassoLinkCodec::kLoadProgram).size(), L"the loads started");
        Assert::IsTrue (line.apple->GetTickMs() - ScriptedApple::kStartMs < kLimitMs, L"the load takes less than ten seconds");
    }

    TEST_METHOD (ALoadMissedDuringTheShimsSecondReady_IsStartedAgain)
    {
        RunLoadWithASecondReady (true, 2);
    }

    TEST_METHOD (ALoadTakenAfterTheShimsSecondReady_IsNotStartedAgain)
    {
        RunLoadWithASecondReady (false, 1);
    }



    //  A program from before the stream rules, whose Ready is on a timer, is
    //  replaced. No heartbeat, resync, or escaped packet is sent before the
    //  new program's Ready, and the request after it is sent once.
    TEST_METHOD (AnOlderProgramsTimedReady_GetsTheNewProgram_InPlainPackets)
    {
        for (Word version : { 123, 126, 127, 128 })
        {
            ScriptedLine       line;
            OlderProgram       older   (*line.apple, version);
            std::vector<Byte>  program;
            std::string        errors;
            std::wstring       what    = std::format (L"version {}", version);



            AssertSucceeded (LinkProgram::AssembleProgram (program, errors));
            AssertSucceeded (line.ReadOne());

            older.loaded.resize (program.size());
            Assert::IsTrue (older.loaded == program, what.c_str());
            Assert::AreEqual (LinkProgram::kProgramVersion, line.host->GetClient().programVersion, what.c_str());
            Assert::IsTrue (line.host->HasStreamRules(), what.c_str());
            Assert::AreEqual ((size_t) 1, line.apple->GetPackets (CassoLinkCodec::kReadSectors).size(), what.c_str());

            for (const ScriptedApple::Event & event : line.apple->events)
            {
                Assert::IsTrue (event.control == 0 || event.ms > older.startedMs, what.c_str());
            }
        }
    }



    //  The new program sends its first Ready once. With that Ready lost, a
    //  Hello gets another.
    TEST_METHOD (WithTheNewProgramsReadyLost_AHelloIsSent)
    {
        ScriptedLine                       line;
        OlderProgram                       older  (*line.apple, 126);
        std::vector<ScriptedApple::Event>  hellos;



        older.isReadyLost = true;

        AssertSucceeded (line.ReadOne());

        hellos = line.apple->GetPackets (CassoLinkCodec::kHello);
        Assert::AreEqual ((size_t) 1, hellos.size());
        Assert::IsTrue (hellos[0].ms >= older.startedMs + CassoLinkHost::kResyncMs, L"once the Ready is late");
        Assert::IsTrue (line.host->HasStreamRules());
    }



    //  The SOS disk has no shim, so a disk from another version can't be sent
    //  the program, and the message is to make the disk again.
    TEST_METHOD (AnOlderSosDisk_GetsTheMessageToMakeItAgain)
    {
        for (Word version : { 126, LinkProgram::kProgramVersion - 1, LinkProgram::kProgramVersion + 1 })
        {
            ScriptedLine  line;
            std::wstring  what = std::format (L"version {}", version);



            line.apple->SendReadyFrom (version, 1, LinkProgram::kSosReadyFlag);

            AssertSucceeded (line.host->ServeOne (10));
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH), line.host->GetLastResult(), what.c_str());
            Assert::AreEqual ((size_t) 1, line.activity.size(), what.c_str());
            Assert::IsTrue (line.activity[0].starts_with ("The CassoLink SOS disk doesn't match this version of Casso. Make the disk again"), what.c_str());
            Assert::IsTrue (line.apple->events.empty(), (what + L": nothing is sent").c_str());
        }
    }
};
