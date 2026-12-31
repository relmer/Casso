#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "CassoLinkCaptures.h"
#include "DatagramRecordingStream.h"
#include "InMemoryCassoLinkFolder.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/CassoLinkSettings.h"
#include "CassoLink/Session/CassoLinkConnector.h"
#include "Net/ListenGate.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"
#include "Seams/UdpServerByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AdtProUdpTests
//
//  An ADTPro-compatible server on Ethernet: the UDP listener stream, the
//  host's replies as one numbered datagram each, the session's firewall gate
//  and port in use, and the connection's settings.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AdtProUdpTests)
{
public:

    static constexpr uint16_t  kPort     = CassoLinkSettings::kAdtProUdpPort;
    static constexpr DWORD     kWaitMs   = 5000;
    static constexpr DWORD     kRetryMs  = 50;
    static constexpr size_t    kBlocks   = 280;

    static constexpr HostEndpoint  kApple     = { 0xC0A8013C, 49200 };
    static constexpr HostEndpoint  kOtherPeer = { 0xC0A8013D, 49300 };

    //  ADTPro servers on Ethernet over the fake network, each counted.
    struct NetworkFactory : IByteStreamFactory
    {
        FakeHostNetwork   network;
        std::atomic<int>  opened { 0 };
        std::mutex        lock;

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                                      { outPorts.clear(); return S_OK; }
        HRESULT  OpenComPort  (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> &) override { return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND); }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override                  { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override            { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }

        HRESULT  OpenUdpServer (uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            std::lock_guard<std::mutex>           guard (lock);
            std::unique_ptr<UdpServerByteStream>  stream;
            HRESULT                               hr    = UdpServerByteStream::Open (network, nullptr, port, stream);



            if (SUCCEEDED (hr))
            {
                opened++;
                outStream = std::move (stream);
            }

            return hr;
        }
    };

    struct QuietSink : ICassoLinkSessionSink
    {
        void  OnStateChanged (LinkState) override {}
        void  OnProgress     (const std::shared_ptr<LinkOperation> &) override {}
        void  OnDone         (const std::shared_ptr<LinkOperation> &) override {}
    };

    static CassoLinkSettings  MakeEthernetSettings()
    {
        CassoLinkSettings  settings;



        settings.transport = LinkTransport::AdtProUdp;
        settings.folder    = L"C:\\Disks";
        settings.name      = CassoLinkSettings::MakeName (settings);
        return settings;
    }

    static bool  WaitUntil (const std::function<bool()> & isDone)
    {
        auto  until = std::chrono::steady_clock::now() + std::chrono::milliseconds (kWaitMs);



        while (!isDone() && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }

        return isDone();
    }



    ////////////////////////////////////////////////////////////////////////////
    //  The stream

    TEST_METHOD (TheStream_BindsThePort_WithoutReuse)
    {
        FakeHostNetwork                       network;
        FakeHostNetwork                       busy;
        std::unique_ptr<UdpServerByteStream>  stream;
        std::unique_ptr<UdpServerByteStream>  refused;



        AssertSucceeded (UdpServerByteStream::Open (network, nullptr, kPort, stream));
        Assert::IsNotNull (network.FindBound (HostSocketKind::Udp, kPort).get(), L"the port is bound");

        busy.OccupyPort (HostSocketKind::Udp, kPort);
        Assert::AreEqual (HRESULT_FROM_WIN32 (WSAEADDRINUSE), UdpServerByteStream::Open (busy, nullptr, kPort, refused));
        Assert::IsNull   (refused.get());
    }


    //  Nothing is sent before a datagram arrives. Each datagram's sender
    //  becomes the peer the next write goes to.
    TEST_METHOD (TheStream_LearnsItsPeer_FromEachDatagram)
    {
        FakeHostNetwork                       network;
        std::unique_ptr<UdpServerByteStream>  stream;
        std::shared_ptr<FakeSocketState>      socket;
        HostEndpoint                          peer;
        Byte                                  buffer[16] = {};
        size_t                                got        = 0;
        const Byte                            reply[]    = { 0x02, 0x18, 0x01, 0x00 };



        AssertSucceeded (UdpServerByteStream::Open (network, nullptr, kPort, stream));
        socket = network.FindBound (HostSocketKind::Udp, kPort);

        AssertSucceeded (stream->Write (reply, sizeof (reply)));
        Assert::IsTrue  (socket->sentDatagrams.empty(), L"no peer yet, so nothing is sent");
        Assert::IsFalse (stream->TryGetPeer (peer));

        socket->inboundDatagrams.push_back ({ kApple, { 0xC1, 0x03 } });
        AssertSucceeded (stream->Read (buffer, sizeof (buffer), 0, got));
        Assert::AreEqual ((size_t) 2, got);
        Assert::AreEqual ((Byte) 0xC1, buffer[0]);
        Assert::IsTrue   (stream->TryGetPeer (peer) && peer == kApple);

        AssertSucceeded (stream->Write (reply, sizeof (reply)));
        Assert::AreEqual ((size_t) 1, socket->sentDatagrams.size());
        Assert::IsTrue   (socket->sentDatagrams[0].peer == kApple);
        Assert::IsTrue   (socket->sentDatagrams[0].bytes == std::vector<Byte> (std::begin (reply), std::end (reply)), L"one write is one datagram");

        socket->inboundDatagrams.push_back ({ kOtherPeer, { 0xC1 } });
        AssertSucceeded (stream->Read (buffer, sizeof (buffer), 0, got));
        AssertSucceeded (stream->Write (reply, sizeof (reply)));
        Assert::IsTrue  (socket->sentDatagrams.back().peer == kOtherPeer, L"the last sender is the peer");
    }


    TEST_METHOD (TheStream_IsClosed_AfterClose_AndUnbindsThePort)
    {
        FakeHostNetwork                       network;
        std::unique_ptr<UdpServerByteStream>  stream;
        Byte                                  buffer[4] = {};
        size_t                                got       = 0;



        AssertSucceeded (UdpServerByteStream::Open (network, nullptr, kPort, stream));
        stream->Close();

        Assert::IsTrue  (stream->IsClosed());
        Assert::IsNull  (network.FindBound (HostSocketKind::Udp, kPort).get(), L"the socket is closed");
        AssertSucceeded (stream->Read (buffer, sizeof (buffer), 0, got));
        Assert::AreEqual ((size_t) 0, got);
    }



    ////////////////////////////////////////////////////////////////////////////
    //  The host's replies

    //  The client's datagrams from a capture of ADTPro 2.1.0's Ethernet
    //  client: each reply goes out as one write, behind a packet number one
    //  more than the last, starting at 2. The served image is zeros, so
    //  block 0's reply is made from it; the capture's other replies are
    //  matched byte for byte. The final acknowledgement has no reply and
    //  completes the Get.
    TEST_METHOD (TheCapturedExchange_IsServed_AsOneNumberedDatagramPerReply)
    {
        InMemoryCassoLinkFolder                   folder;
        std::shared_ptr<InProcessByteStream>      hostEnd;
        std::shared_ptr<InProcessByteStream>      clientEnd;
        std::shared_ptr<DatagramRecordingStream>  recorder;
        std::unique_ptr<CassoLinkHost>            host;
        std::vector<CassoLinkRun>                 runs     = CassoLinkCaptures::LoadRuns ("adtpro-udp-receive.txt");
        std::vector<Byte>                         block0;
        std::vector<Byte>                         expected;
        std::atomic<bool>                         complete { false };
        size_t                                    replies  = 0;
        std::jthread                              thread;



        Assert::IsTrue (runs.size() > 2, L"the capture has datagrams");

        folder.files["CASSOLINK.DSK"] = std::vector<Byte> (kBlocks * 512, 0);
        AssertSucceeded (CassoLinkCodec::EncodeImageData (0, std::vector<Byte> (512, 0), block0));

        InProcessByteStream::CreatePair (hostEnd, clientEnd);
        recorder = std::make_shared<DatagramRecordingStream> (hostEnd);
        host     = std::make_unique<CassoLinkHost> (recorder, folder, [] () { return std::array<Byte, 4> {}; });
        host->SetClients (CassoLinkHostTypes::Clients::AdtPro);
        host->SetDatagramReplies (true);
        host->SetSendProgressSink ([&complete] (const std::string &, int, int, bool isComplete) { complete = complete || isComplete; });

        thread = std::jthread ([&host] (std::stop_token stop)
        {
            HRESULT  hr = S_OK;



            while (!stop.stop_requested() && SUCCEEDED (hr))
            {
                hr = host->ServeOne (20);
            }
        });

        for (const CassoLinkRun & run : runs)
        {
            if (run.direction == '>')
            {
                AssertSucceeded (clientEnd->Write (run.bytes.data(), run.bytes.size()));
                continue;
            }

            replies++;
            expected = run.bytes;

            if (expected.size() > 8 && expected[1] == 0xC1 && expected[6] == 0 && expected[7] == 0)
            {
                expected.assign (1, run.bytes[0]);
                expected.insert (expected.end(), block0.begin(), block0.end());
            }

            Assert::IsTrue (WaitUntil ([&] () { return recorder->GetWrites().size() >= replies; }), std::format (L"reply {} arrives", replies).c_str());
            Assert::IsTrue (recorder->GetWrites()[replies - 1] == expected, std::format (L"reply {} is the capture's, in one datagram", replies).c_str());
        }

        Assert::IsTrue  (WaitUntil ([&] () { return complete.load(); }), L"the final acknowledgement completes the Get");
        Assert::AreEqual (replies, recorder->GetWrites().size(), L"no reply to the final acknowledgement");

        thread.request_stop();
        hostEnd->Close();
    }



    ////////////////////////////////////////////////////////////////////////////
    //  The session

    //  The firewall doesn't admit UDP port 6502, so the port is not bound and
    //  the failure says why; once the firewall admits it, the next attempt
    //  binds it.
    TEST_METHOD (ThePort_IsDeferredByTheFirewall_ThenOpened)
    {
        NetworkFactory           factory;
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           fileIo;
        QuietSink                sink;
        ListenGate               gate;
        FirewallSnapshot         blocking;
        FirewallSnapshot         off;
        FirewallProgram          program;



        blocking.active = FirewallProfile::Private;
        off.active      = FirewallProfile::Private;
        off.enabled     = FirewallProfile::None;
        program.path    = L"C:\\Casso\\CassoExplorer.exe";
        gate.Set (blocking, program);

        {
            CassoLinkSession  session (factory, folder, fileIo, sink);

            session.SetRetryInterval (kRetryMs);
            session.SetListenGate (&gate);
            AssertSucceeded (session.Start (MakeEthernetSettings()));

            Assert::IsTrue   (WaitUntil ([&] () { return !session.GetOpenFailure().empty(); }), L"the open fails");
            Assert::AreEqual (std::string ("UDP port 6502 isn't open yet, because Windows Firewall would block it. Allow it in Windows Firewall to open it."), session.GetOpenFailure());
            Assert::AreEqual (0, factory.opened.load(), L"the port is not bound");

            gate.Set (off, program);
            Assert::IsTrue (WaitUntil ([&] () { return factory.opened.load() == 1; }), L"the next attempt binds the port");
        }
    }


    //  Another program has the port: the failure says so, and the session
    //  binds it once the port is free.
    TEST_METHOD (ThePort_InUse_IsReported_ThenRetried)
    {
        NetworkFactory           factory;
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           fileIo;
        QuietSink                sink;



        factory.network.OccupyPort (HostSocketKind::Udp, kPort);

        {
            CassoLinkSession  session (factory, folder, fileIo, sink);

            session.SetRetryInterval (kRetryMs);
            AssertSucceeded (session.Start (MakeEthernetSettings()));

            Assert::IsTrue   (WaitUntil ([&] () { return !session.GetOpenFailure().empty(); }), L"the open fails");
            Assert::AreEqual (std::string ("UDP port 6502 is in use by another program."), session.GetOpenFailure());

            {
                std::lock_guard<std::mutex>  guard (factory.lock);

                factory.network.ReleasePort (HostSocketKind::Udp, kPort);
            }

            Assert::IsTrue (WaitUntil ([&] () { return factory.opened.load() == 1; }), L"the next attempt binds the port");
        }
    }


    //  The connection's text, once the server is open, gives the first of
    //  this PC's addresses for SERVER IP ADDR, as the wizard lists them.
    TEST_METHOD (TheServersText_GivesThePcsFirstAddress)
    {
        NetworkFactory              factory;
        InMemoryCassoLinkFolder     folder;
        FakeDiskFileIo              fileIo;
        CassoLinkSettings           settings = MakeEthernetSettings();
        std::vector<LinkTreeEntry>  entries;
        CassoLinkConnections        connections (factory, folder, fileIo);



        connections.SetLinks ({ settings });
        connections.SetPcAddressSource ([] { return std::vector<std::wstring> { L"192.168.1.20", L"10.0.0.5" }; });
        AssertSucceeded (connections.Start (settings.name));

        Assert::IsTrue (WaitUntil ([&] () { entries = connections.BuildTreeEntries(); return entries.size() == 1 && entries[0].status.starts_with (L"Serving"); }), L"the server opens");
        Assert::AreEqual (std::wstring (L"Serving ADTPro's client from C:\\Disks.\nStart ADTPro's Ethernet client on the computer, and set SERVER IP ADDR in its configuration to 192.168.1.20."),
                          entries[0].status);
    }


    TEST_METHOD (DescribeOpenFailure_GivesTheProtocol)
    {
        Assert::AreEqual (std::string ("TCP port 6400 is in use by another program."),
                          CassoLinkConnector::DescribeOpenFailure (HRESULT_FROM_WIN32 (WSAEADDRINUSE), HostSocketKind::Tcp, 6400, std::wstring()));
        Assert::AreEqual (std::string ("UDP port 6502 is in use by another program."),
                          CassoLinkConnector::DescribeOpenFailure (HRESULT_FROM_WIN32 (WSAEADDRINUSE), HostSocketKind::Udp, 6502, std::wstring()));
    }



    ////////////////////////////////////////////////////////////////////////////
    //  The settings

    TEST_METHOD (TheSettings_RoundTrip_AndAnswerAsAnAdtProServer)
    {
        CassoLinkSettings  settings = MakeEthernetSettings();
        LinkTransport      parsed   = LinkTransport::Serial;
        FirewallPort       port;



        Assert::AreEqual (std::string ("ADTPro server over Ethernet"), settings.name);
        Assert::AreEqual ("AdtProUdp", CassoLinkSettings::GetTransportName (LinkTransport::AdtProUdp));
        Assert::IsTrue   (CassoLinkSettings::TryParseTransport ("AdtProUdp", parsed) && parsed == LinkTransport::AdtProUdp);

        Assert::IsTrue   (settings.IsAdtProServer());
        Assert::IsFalse  (settings.IsComPort());
        Assert::IsFalse  (settings.IsEthernet(), L"no CassoLink shim on the Apple");
        Assert::IsFalse  (settings.IsSearch());
        Assert::IsFalse  (settings.CanBootstrap());
        Assert::IsTrue   (CassoLinkSession::GetServedClients (LinkTransport::AdtProUdp) == CassoLinkHostTypes::Clients::AdtPro);

        Assert::IsTrue   (CassoLinkConnections::GetInboundPort (settings, port));
        Assert::IsTrue   (port.protocol == HostSocketKind::Udp);
        Assert::AreEqual (kPort, port.port);
    }
};
