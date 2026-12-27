#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../CassoLink/InMemoryCassoLinkFolder.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/Host/CassoLinkVirtualDrives.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AnnouncedDrivesTests
//
//  The drive images of a saved Uthernet II with no address, served to one
//  Apple found by its announcement at a time. Each Apple is the far end of an in-process line
//  to its address, on which the test sends the virtual drives' driver's
//  requests. The factory's time moves only when a test sets it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AnnouncedDrivesTests)
{
public:

    static constexpr const char *     kSearchImage = "C:\\link\\Search.po";
    static constexpr const char *     kOtherImage  = "C:\\link\\Other.po";
    static constexpr const wchar_t *  kSearchPath  = L"C:\\link\\Search.po";
    static constexpr const wchar_t *  kOtherPath   = L"C:\\link\\Other.po";
    static constexpr Byte             kSearchFill  = 0x5A;
    static constexpr Byte             kOtherFill   = 0xA5;
    static constexpr size_t           kImageSize   = 143360;
    static constexpr uint16_t         kPort        = 6502;
    static constexpr uint64_t         kAMinuteMs   = 61'000;
    static constexpr DWORD            kReplyMs     = 5000;
    static constexpr auto             kLineLimit   = std::chrono::seconds (20);



    //  The lines to the Apples, by address.
    class LineFactory : public IByteStreamFactory
    {
    public:
        HRESULT   ListComPorts (std::vector<std::wstring> &) override                                      { return E_NOTIMPL; }
        HRESULT   OpenComPort  (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }
        HRESULT   ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override          { return E_NOTIMPL; }
        uint64_t  GetTickMs    () override                                                                 { return nowMs; }

        void  WaitIdle (std::condition_variable_any &, std::unique_lock<std::mutex> &, std::stop_token, DWORD, const std::function<bool()> &) override
        {
            std::this_thread::yield();
        }

        HRESULT  ConnectTcp (const std::string & host, uint16_t, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT                               hr = S_OK;
            std::shared_ptr<InProcessByteStream>  pcEnd;
            std::shared_ptr<InProcessByteStream>  appleEnd;
            std::lock_guard<std::mutex>           guard (m_lock);
            bool                                  isUp = !m_down.contains (host);



            CBREx (isUp, HRESULT_FROM_WIN32 (ERROR_HOST_UNREACHABLE));

            InProcessByteStream::CreateVirtualPair (pcEnd, appleEnd);
            m_apples[host] = appleEnd;
            outStream      = std::make_unique<PcEnd> (pcEnd);
            m_opened.notify_all();

        Error:
            return hr;
        }

        //  The Apple's end of the open line to `host`, once there is one.
        std::shared_ptr<InProcessByteStream>  WaitForLine (const std::string & host)
        {
            std::unique_lock<std::mutex>  guard (m_lock);
            bool                          isOpen = m_opened.wait_for (guard, kLineLimit, [&] () { return m_apples.contains (host) && !m_apples[host]->IsClosed(); });



            return isOpen ? m_apples[host] : nullptr;
        }

        //  The Apple turned off, or its cable pulled, and connected again.
        void  Drop (const std::string & host)
        {
            std::lock_guard<std::mutex>  guard (m_lock);



            m_down.insert (host);
            m_apples[host]->Close();
        }

        void  Restore (const std::string & host)
        {
            std::lock_guard<std::mutex>  guard (m_lock);



            m_down.erase (host);
        }

        std::atomic<uint64_t>  nowMs { InProcessByteStream::VirtualClock::kStartMs };

    private:
        //  A read with nothing to read returns at once and moves the
        //  session's time forward, so a stopped session ends without a wait.
        class PcEnd : public IByteStream
        {
        public:
            explicit PcEnd (std::shared_ptr<InProcessByteStream> end) : m_end (std::move (end)) {}

            HRESULT   Write            (const Byte * data, size_t count) override                                   { return m_end->Write (data, count); }
            size_t    GetReadableCount() override                                                                   { return m_end->GetReadableCount(); }
            bool      IsClosed         () const override                                                            { return m_end->IsClosed(); }
            void      Close            () override                                                                  { m_end->Close(); }
            uint64_t  GetTickMs        () override                                                                  { return m_nowMs; }

            HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
            {
                HRESULT  hr      = S_OK;
                bool     isEmpty = m_end->GetReadableCount() == 0 && !m_end->IsClosed();



                outRead = 0;

                if (isEmpty)
                {
                    m_nowMs++;
                    std::this_thread::yield();
                }
                else
                {
                    hr = m_end->Read (buffer, capacity, timeoutMs, outRead);
                }

                return hr;
            }

        private:
            std::shared_ptr<InProcessByteStream>  m_end;
            uint64_t                              m_nowMs = InProcessByteStream::VirtualClock::kStartMs;
        };

        std::mutex                                                   m_lock;
        std::condition_variable                                      m_opened;
        std::set<std::string>                                        m_down;
        std::map<std::string, std::shared_ptr<InProcessByteStream>>  m_apples;
    };


    struct Rig
    {
        LineFactory              factory;
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           io;
        CassoLinkConnections     links { factory, folder, io };

        Rig()
        {
            io.files[kSearchImage]  = std::vector<Byte> (kImageSize, kSearchFill);
            io.stamps[kSearchImage] = FileStamp { kImageSize, 1 };
            io.files[kOtherImage]   = std::vector<Byte> (kImageSize, kOtherFill);
            io.stamps[kOtherImage]  = FileStamp { kImageSize, 1 };
        }

        //  ProDOS's error for a read of drive 1's block 2 by the driver on the
        //  Apple at `host`, and the block's first byte. The PC's prompts are
        //  skipped, as the driver skips them.
        Byte  ReadBlock (const std::string & host, Byte & outFirst)
        {
            static constexpr Byte                 kRequest[]  = { 1, CassoLinkCodec::kVirtualRead, 2, 0 };
            std::shared_ptr<InProcessByteStream>  line        = factory.WaitForLine (host);
            std::vector<Byte>                     wire;
            std::vector<Byte>                     received;
            Byte                                  chunk[1024] = {};
            size_t                                got         = 0;
            size_t                                consumed    = 0;
            uint64_t                              until       = 0;
            CassoLinkPacket                       packet;
            bool                                  isWhole     = false;
            HRESULT                               decoded     = S_OK;



            Assert::IsNotNull (line.get(), L"The PC connects to the Apple");

            AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kVirtualBlock, kRequest, wire));
            AssertSucceeded (line->Write (wire.data(), wire.size()));

            until = line->GetTickMs() + kReplyMs;

            while (!(isWhole && packet.command == CassoLinkCodec::kVirtualBlock) && line->GetTickMs() < until)
            {
                decoded = CassoLinkCodec::Decode (received, consumed, packet, isWhole);
                received.erase (received.begin(), received.begin() + (ptrdiff_t) consumed);

                if (FAILED (decoded) || !isWhole)
                {
                    isWhole = false;
                    AssertSucceeded (line->Read (chunk, sizeof (chunk), kReplyMs, got));
                    received.insert (received.end(), chunk, chunk + got);
                }
            }

            Assert::IsTrue   (isWhole && packet.command == CassoLinkCodec::kVirtualBlock, L"The PC replies to the read");
            Assert::AreEqual (1 + CassoLinkVirtualDrives::kBlockSize + 2, packet.payload.size());

            outFirst = packet.payload[1];
            return packet.payload[0];
        }

        void  AssertServed (const std::string & host, Byte fill, const wchar_t * what)
        {
            Byte  first = 0;
            Byte  error = ReadBlock (host, first);



            Assert::AreEqual (CassoLinkVirtualDrives::kNoError, error, what);
            Assert::AreEqual (fill,                             first, what);
        }

        void  AssertNoDrives (const std::string & host, const wchar_t * what)
        {
            Byte  first = 0;



            Assert::AreEqual (CassoLinkVirtualDrives::kNoDevice, ReadBlock (host, first), what);
        }
    };


    static CassoLinkSettings  MakeUthernet (const std::string & address, const std::wstring & image)
    {
        CassoLinkSettings  settings;



        settings.transport            = LinkTransport::Uthernet;
        settings.address              = address;
        settings.name                 = CassoLinkSettings::MakeName (settings);
        settings.virtualDrives.drive1 = image;
        return settings;
    }


    static LinkAnnouncement  MakeApple (Byte host, Byte mac)
    {
        LinkAnnouncement  apple;



        apple.address = { 192, 168, 1, host };
        apple.port    = kPort;
        apple.mac     = { 0x02, 'C', 'A', 'S', 'S', mac };
        return apple;
    }


    TEST_METHOD (AnAnnouncedApple_IsServedTheSearchsImage)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1) });

        rig.AssertServed ("192.168.1.20", kSearchFill, L"The first Apple has the search's image");
    }


    TEST_METHOD (ASecondApple_HasNoDrives_WhileTheFirstIsConnected)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the first Apple");

        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (21, 2) });
        rig.links.MoveDrives();

        rig.AssertNoDrives ("192.168.1.21", L"The second Apple has no drives");
        rig.AssertServed   ("192.168.1.20", kSearchFill, L"The first Apple is served");
    }


    //  The second Apple is connected and idle, and was found long before
    //  the first one's connection dropped.
    TEST_METHOD (TheFirstApple_IsServedAgain_AfterItsConnectionDrops)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the first Apple");
        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (21, 2) });
        rig.AssertNoDrives ("192.168.1.21", L"the second Apple");

        rig.factory.nowMs += kAMinuteMs;
        rig.factory.Drop ("192.168.1.20");
        rig.links.MoveDrives();
        rig.AssertNoDrives ("192.168.1.21", L"The second Apple isn't given the drives of a dropped connection");

        rig.factory.Restore ("192.168.1.20");
        rig.AssertServed ("192.168.1.20", kSearchFill, L"The first Apple is served on a new connection");
    }


    TEST_METHOD (TheFirstApple_AtANewAddress_IsServedAgain)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (21, 2) });
        rig.AssertServed   ("192.168.1.20", kSearchFill, L"the first Apple");
        rig.AssertNoDrives ("192.168.1.21", L"the second Apple");

        rig.factory.Drop ("192.168.1.20");
        rig.links.SetAnnounced ({ MakeApple (30, 1), MakeApple (21, 2) });

        rig.AssertServed   ("192.168.1.30", kSearchFill, L"The same MAC address at a new address");
        rig.AssertNoDrives ("192.168.1.21", L"the second Apple after that");
    }


    TEST_METHOD (AnAppleAnnouncedAfterTheFirstIsGone_GetsTheDrives_AndTheFirstDoesNotWhileItIsConnected)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the first Apple");

        rig.factory.Drop ("192.168.1.20");
        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (21, 2) });
        rig.AssertServed ("192.168.1.21", kSearchFill, L"The Apple found next has the drives");

        rig.factory.Restore ("192.168.1.20");
        rig.links.MoveDrives();
        rig.AssertNoDrives ("192.168.1.20", L"The first Apple, back while the other is connected");
    }


    //  An Apple with an address from DHCP reboots with a new MAC address and
    //  a new address, before TCP closes the connection to its old one.
    TEST_METHOD (ARebootedApple_GetsTheDrives_OnceItsOldConnectionCloses)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the Apple before it reboots");

        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (30, 9) });
        rig.AssertNoDrives ("192.168.1.30", L"its old connection is open");

        rig.factory.Drop ("192.168.1.20");
        rig.links.MoveDrives();
        rig.AssertServed ("192.168.1.30", kSearchFill, L"The rebooted Apple has the drives");
    }


    //  An emulated Apple reboots with a new MAC address at the same address.
    TEST_METHOD (ARebootedApple_AtTheSameAddress_IsServedAgain)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the Apple before it reboots");

        rig.factory.Drop    ("192.168.1.20");
        rig.factory.Restore ("192.168.1.20");
        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (20, 9) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the Apple after it");
    }


    //  The Apple at a typed address has that connection's image and isn't
    //  the search's first Apple, with or without an announcement.
    TEST_METHOD (ATypedAddress_IsServedItsImage_AndTheNextAppleHasTheSearchs)
    {
        Rig                rig;
        CassoLinkSettings  typed = MakeUthernet ("192.168.1.20:6502", kOtherPath);



        rig.links.SetLinks ({ typed, MakeUthernet ("", kSearchPath) });
        AssertSucceeded (rig.links.Start (typed.name));
        rig.AssertServed ("192.168.1.20", kOtherFill, L"the typed address");

        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (21, 2) });
        rig.AssertServed ("192.168.1.20", kOtherFill,  L"the typed address after an announcement");
        rig.AssertServed ("192.168.1.21", kSearchFill, L"the first Apple with no saved address");
    }


    TEST_METHOD (AnEditedSearch_ServesItsNewImage_ToTheSameApple)
    {
        Rig  rig;



        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ MakeApple (20, 1), MakeApple (21, 2) });
        rig.AssertServed ("192.168.1.20", kSearchFill, L"the first image");

        rig.links.SetLinks ({ MakeUthernet ("", kOtherPath) });
        rig.AssertServed   ("192.168.1.20", kOtherFill, L"the image set later");
        rig.AssertNoDrives ("192.168.1.21", L"the second Apple");
    }


    //  The driver doesn't run on an original Uthernet or a LANceGS.
    TEST_METHOD (AnAppleOnAUdpCard_IsNotTheFirst)
    {
        Rig               rig;
        LinkAnnouncement  udp = MakeApple (20, 1);



        udp.udp = true;

        rig.links.SetLinks     ({ MakeUthernet ("", kSearchPath) });
        rig.links.SetAnnounced ({ udp, MakeApple (21, 2) });
        rig.AssertServed ("192.168.1.21", kSearchFill, L"the first Uthernet II");
    }
};
