#include "Pch.h"

#include "HResultAssert.h"

#include "Config/NetworkCardSettings.h"
#include "Core/TextEncoding.h"
#include "Devices/Network/VirtualSubnet.h"

#include "GuestSession.h"
#include "GuestWait.h"
#include "KeystrokeInjector.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "../UnitTest/NetworkTests/FakeHostNetwork.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UthernetSoftwareTests
//
//  Real Apple II network software on an enhanced //e with the Uthernet II in
//  slot 3: IP65's WGET65 (the W5100's hardware TCP socket), IP65's Telnet65
//  (raw Ethernet mode, IP65's TCP) and Contiki's web server (raw Ethernet
//  mode, uIP's TCP, through a port forward). The PC's side of each connection
//  is a FakeHostNetwork that the test polls between slices of emulation, so
//  the guest's timeouts and the replies are on the machine's clock.
//
//  The disks are third-party releases, not committed. scripts/
//  FetchNetworkDisks.ps1, which `RunTests.ps1 -Scenario` runs first, puts
//  them under Disks/Network/; a case whose disk is missing fails, as the
//  suite's other guest-visible cases do.
//
////////////////////////////////////////////////////////////////////////////////

namespace UthernetSoftwareTests
{
    static constexpr uint64_t  kSliceCycles   = 10'230;          // 10 ms at 1.023 MHz
    static constexpr uint64_t  kKeyCycles     = 3'000'000;
    static constexpr uint64_t  kKeyGap        = 40'000;
    static constexpr uint64_t  kWaitCap       = 60'000'000;
    static constexpr uint64_t  kLoadCap       = 120'000'000;
    static constexpr int       kSlicesPerLook = 5;
    static constexpr int       kMaxMoves      = 12;
    static constexpr Byte      kKeyDown       = 0x0A;
    static constexpr Byte      kKeyReturn     = 0x0D;
    static constexpr Byte      kKeyTab        = 0x09;
    static constexpr uint16_t  kWebPort       = 80;
    static constexpr uint16_t  kHostPort      = 8080;
    static constexpr uint16_t  kClientPort    = 51000;

    static constexpr const char *  kpszIp65Disk    = "Disks/Network/ip65.dsk";
    static constexpr const char *  kpszContikiDisk = "Disks/Network/contiki-apple2-3.dsk";


    //  The test's end of a connection writes text to the guest.
    static void SendAll (FakeSocketState & peer, const std::string & text)
    {
        peer.inbound.insert (peer.inbound.end(), text.begin(), text.end());
    }


    //  Appends what the guest has sent since the last call.
    static void ReceiveSome (FakeSocketState & peer, std::string & inOutText)
    {
        inOutText.append (peer.sent.begin(), peer.sent.end());
        peer.sent.clear();
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Guest
    //
    //  The //e, the card in slot 3 on the fake host network, and a callback
    //  for the PC's side of the connection between slices of emulation.
    //
    ////////////////////////////////////////////////////////////////////////////

    class Guest
    {
    public:

        explicit Guest (std::vector<PortForward> forwards = {})
            : m_machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped,
                         [this, forwards] (MachineConfig & config, MachineBuildServices & services)
                         {
                             for (SlotConfig & slot : config.slots)
                             {
                                 if (slot.device == "uthernet2")
                                 {
                                     slot.enabled              = true;
                                     slot.network.portForwards = forwards;
                                 }
                             }

                             services.hostNetwork = &m_host;
                         })
        {
            Assert::IsNotNull (m_machine.GetRefs().uthernet, L"the card must be installed");
            SharedBoot::DisableTrace (m_machine);
        }

        FakeHostNetwork  & GetHost()    { return m_host; }
        TestMachine      & GetMachine() { return m_machine; }

        void  SetPoll (std::function<void()> poll) { m_poll = std::move (poll); }

        void  Run (uint64_t cycles)
        {
            uint64_t  spent = 0;



            while (spent < cycles)
            {
                spent += m_machine.GetRunner().RunCycles (kSliceCycles);

                if (m_poll)
                {
                    m_poll();
                }
            }
        }

        void  Press (Byte key)
        {
            AssertSucceeded (KeystrokeInjector::InjectKey (m_machine, key, kKeyCycles), L"the guest reads the key");
            Run (kKeyGap);
        }

        // Types the text and Return.
        void  Type (const std::string & text)
        {
            for (char ch : text)
            {
                Press ((Byte) ch);
            }

            Press (kKeyReturn);
        }

        bool  ShowsText (const std::string & text)
        {
            return GuestSession::AnyRowContains (TextScreenScraper::Scrape (m_machine), text);
        }

        void  WaitFor (const std::string & text, uint64_t cap = kWaitCap)
        {
            uint64_t  spent = 0;



            while (!ShowsText (text) && spent < cap)
            {
                Run (kSliceCycles * kSlicesPerLook);
                spent += kSliceCycles * kSlicesPerLook;
            }

            Assert::IsTrue (ShowsText (text), std::format (L"not on the screen: \"{}\"\n{}", TextEncoding::NarrowToWide (text), Screen()).c_str());
        }

        // Presses `key` until a row contains `marker`, as an inverse-video
        // highlight appears in the scraped text.
        void  MoveTo (Byte key, const std::string & marker)
        {
            int  moves = 0;

            for (moves = 0; moves < kMaxMoves && !ShowsText (marker); moves++)
            {
                Press (key);
                Settle (L"the highlight moves", kMoveQuiet);
            }

            Assert::IsTrue (ShowsText (marker), std::format (L"no highlight on \"{}\"\n{}", TextEncoding::NarrowToWide (marker), Screen()).c_str());
        }

        // Until a program has loaded and drawn its screen.
        void  Settle (const wchar_t * what, uint64_t quiet = GuestWait::kQuietCycles)
        {
            GuestWait::RunUntilScreenStill (m_machine, kLoadCap, what, quiet);
        }

        std::wstring  Screen()
        {
            std::wstring  text;

            for (const std::string & row : TextScreenScraper::Scrape (m_machine))
            {
                text += TextEncoding::NarrowToWide (row) + L"\n";
            }

            return text;
        }

    private:

        static constexpr uint64_t  kMoveQuiet = 500'000;

        FakeHostNetwork         m_host;
        TestMachine             m_machine;
        std::function<void()>   m_poll;
    };





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Listener
    //
    //  A server on the PC at kHostPort of 127.0.0.1, which the guest connects
    //  to at the gateway address.
    //
    ////////////////////////////////////////////////////////////////////////////

    class Listener
    {
    public:

        explicit Listener (FakeHostNetwork & network) : m_network (network) {}

        // The open connection, accepted when the guest has just made it.
        std::shared_ptr<FakeSocketState>  GetConnection (bool & outIsNew)
        {
            std::shared_ptr<FakeSocketState>  peer = m_network.FindConnected ({ VirtualSubnet::kLoopbackIp, kHostPort });



            outIsNew = peer != nullptr && peer->connect == FakeSocketState::ConnectOutcome::Pending;

            if (outIsNew)
            {
                peer->connect = FakeSocketState::ConnectOutcome::Accepted;
            }

            return peer;
        }

    private:

        FakeHostNetwork  & m_network;
    };





    TEST_CLASS (UthernetSoftwareTests)
    {
    public:

        //  The W5100's hardware TCP socket: WGET65 fetches a file from an HTTP
        //  server on this PC through the gateway address.
        TEST_METHOD (Wget65DownloadsAFileThroughAHardwareSocket)
        {
            std::vector<Byte>  disk     = GuestSession::RequireRepoImage (kpszIp65Disk);
            std::string        body     = "HELLO FROM THE PC\r\n";
            Guest              guest;
            Listener           server (guest.GetHost());
            std::string        request;
            bool               answered = false;



            for (int i = 0; i < 40; i++)
            {
                body += "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF\r\n";
            }

            guest.SetPoll ([&]
            {
                bool                              isNew = false;
                std::shared_ptr<FakeSocketState>  peer  = server.GetConnection (isNew);

                if (peer != nullptr && !answered)
                {
                    ReceiveSome (*peer, request);

                    if (request.find ("\r\n\r\n") != std::string::npos)
                    {
                        SendAll (*peer, std::format ("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: {}\r\n\r\n{}", body.size(), body));
                        peer->inboundEof = true;
                        answered         = true;
                    }
                }
            });

            GuestSession::Mount (guest.GetMachine(), disk);
            SharedBoot::Boot    (guest.GetMachine(), L"IP65's disk");

            guest.Type    ("-WGET65");
            guest.WaitFor ("URL?");
            guest.Type    (std::format ("http://10.0.65.1:{}/hello.txt", kHostPort));
            guest.WaitFor ("File?");
            guest.Type    ("HELLO");
            guest.WaitFor ("Disconnecting - Ok");

            Assert::IsTrue (request.starts_with ("GET /hello.txt HTTP/1.0\r\n"), TextEncoding::NarrowToWide (request).c_str());
            Assert::IsTrue (guest.ShowsText (std::format ("Writing {} bytes - Ok", body.size())), guest.Screen().c_str());
        }


        //  Raw Ethernet mode with IP65's TCP: a Telnet65 session
        //  with a line-echo server on this PC, which then closes it.
        TEST_METHOD (Telnet65RoundTripWithALocalServer)
        {
            std::vector<Byte>  disk = GuestSession::RequireRepoImage (kpszIp65Disk);
            Guest              guest;
            Listener           server (guest.GetHost());
            std::string        pending;
            std::string        heard;



            guest.SetPoll ([&]
            {
                bool                              isNew = false;
                std::shared_ptr<FakeSocketState>  peer  = server.GetConnection (isNew);
                size_t                            end   = 0;
                size_t                            next  = 0;
                std::string                       line;

                if (peer == nullptr || peer->inboundEof)
                {
                    return;
                }

                if (isNew)
                {
                    SendAll (*peer, "\r\nWELCOME TO THE CASSO TEST BBS\r\n> ");
                }

                ReceiveSome (*peer, pending);
                end = pending.find_first_of ("\r\n");

                if (end == std::string::npos)
                {
                    return;
                }

                next = pending.find_first_not_of ("\r\n", end);
                line = pending.substr (0, end);
                pending.erase (0, next);
                std::erase_if (line, [] (char ch) { return (Byte) ch < 0x20 || (Byte) ch > 0x7E; });

                if (line == "BYE")
                {
                    SendAll (*peer, "\r\nGOODBYE\r\n");
                    peer->inboundEof = true;
                }
                else if (!line.empty())
                {
                    heard = line;
                    SendAll (*peer, "\r\nYOU SAID: " + line + "\r\n> ");
                }
            });

            GuestSession::Mount (guest.GetMachine(), disk);
            SharedBoot::Boot    (guest.GetMachine(), L"IP65's disk");

            guest.Type    ("-TELNET65");
            guest.WaitFor ("Hostname");
            guest.Type    ("10.0.65.1");
            guest.WaitFor ("Port Num");
            guest.Type    (std::to_string (kHostPort));
            guest.WaitFor ("WELCOME TO THE CASSO TEST BBS");
            guest.Type    ("HELLO FROM CASSO");
            guest.WaitFor ("YOU SAID: HELLO FROM CASSO");
            guest.Type    ("BYE");
            guest.WaitFor ("Disconnected");

            Assert::AreEqual (std::string ("HELLO FROM CASSO"), heard);
        }


        //  Raw Ethernet mode with uIP's TCP: Contiki takes its address from the
        //  virtual network's DHCP server, then a request from this PC, through
        //  a port forward, gets its web server's page.
        TEST_METHOD (ContikiServesItsPageThroughAPortForward)
        {
            std::vector<Byte>                 disk     = GuestSession::RequireRepoImage (kpszContikiDisk);
            Guest                             guest ({ { PortForwardProtocol::Tcp, kHostPort, kWebPort } });
            std::shared_ptr<FakeSocketState>  listener;
            std::shared_ptr<FakeSocketState>  client;
            std::string                       response;



            GuestSession::Mount (guest.GetMachine(), disk);
            guest.WaitFor ("ETHCONFI");
            guest.Settle  (L"Contiki's menu");

            //  ETHCONFI: the card, then its slot, saved to the disk in
            //  memory.
            guest.MoveTo  (kKeyDown, "`ETHCONFI");
            guest.Press   (kKeyReturn);
            guest.Settle  (L"ETHCONFI loads");
            guest.Press   ('2');
            guest.Press   ('3');
            guest.WaitFor ("Saving Config - Done");
            guest.Settle  (L"the menu after ETHCONFI");

            //  IPCONFIG: DHCP, then Save & close.
            guest.MoveTo  (kKeyDown, "`IPCONFIG");
            guest.Press   (kKeyReturn);
            guest.Settle  (L"IPCONFIG loads");
            guest.Press   (kKeyReturn);
            guest.WaitFor ("IP address _10.0.65.15");
            guest.MoveTo  (kKeyTab, "[Save`f`close]");
            guest.Press   (kKeyReturn);
            guest.Settle  (L"the menu after IPCONFIG");

            guest.MoveTo  (kKeyDown, "`WEBSERV");
            guest.Press   (kKeyReturn);
            guest.WaitFor ("Contiki up and running");

            listener = guest.GetHost().FindBound (HostSocketKind::Tcp, kHostPort);
            Assert::IsNotNull (listener.get(), L"the forward listens on the PC's port");

            client = guest.GetHost().OfferConnection (listener, { VirtualSubnet::kLoopbackIp, kClientPort });
            SendAll (*client, "GET / HTTP/1.0\r\n\r\n");

            guest.WaitFor ("10.0.65.1: /index.htm");

            for (uint64_t spent = 0; spent < kWaitCap && !client->shutdownSent && !client->destroyed; spent += kSliceCycles)
            {
                guest.Run (kSliceCycles);
            }

            Assert::IsTrue (client->shutdownSent || client->destroyed, L"the server closes the connection");

            ReceiveSome (*client, response);
            Assert::IsTrue (response.starts_with ("HTTP/1.0 200 OK"), TextEncoding::NarrowToWide (response.substr (0, 200)).c_str());
            Assert::IsTrue (response.find ("It Worked!") != std::string::npos);
        }
    };
}
