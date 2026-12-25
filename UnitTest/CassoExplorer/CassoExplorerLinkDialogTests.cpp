#include "Pch.h"

#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialogTests
//
//  The connection dialog's rules and the settings its choices become.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoExplorerLinkDialogTests)
{
public:

    TEST_METHOD (Address_IsAHostAndAPort_AndEmptyHasNoError)
    {
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddress (L"127.0.0.1:6502").empty());
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddress (L"apple.local:23").empty());
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddress (L"").empty(), L"an empty address has no error displayed");
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddress (L"127.0.0.1").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddress (L":6502").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddress (L"host:0").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddress (L"host:70000").empty());
    }



    TEST_METHOD (UthernetAddress_IsAnIpv4Address)
    {
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Uthernet, L"192.168.1.50:6502").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Uthernet, L"apple.local:6502").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Uthernet, L"192.1").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Uthernet, L"192.168.1.50:70000").empty());
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Uthernet, L"192.168.1.50").empty(), L"the port is optional");
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Udp,      L"192.168.1.50").empty(), L"the port is optional");
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Tcp, L"apple.local:6502").empty());
    }



    TEST_METHOD (PartialIpv4_IsTheBeginningOfAnAddress)
    {
        for (const wchar_t * text : { L"", L"1", L"192", L"192.", L"192.1", L"192.168.1.", L"192.168.1.5", L"255.255.255.255" })
        {
            Assert::IsTrue (CassoExplorerLinkChoices::IsPartialIpv4 (text), text);
        }

        for (const wchar_t * text : { L".", L"192..1", L"256", L"1921", L"192.168.1.999", L"192.168.1.5.", L"a", L"192.168.1.5:x", L" 192" })
        {
            Assert::IsFalse (CassoExplorerLinkChoices::IsPartialIpv4 (text), text);
        }
    }



    TEST_METHOD (Address_SplitsAtTheLastColon_AndJoinsBack)
    {
        std::wstring  host;
        std::wstring  port;



        CassoExplorerLinkChoices::SplitAddress (L"192.168.1.5:6502", host, port);
        Assert::AreEqual (std::wstring (L"192.168.1.5"), host);
        Assert::AreEqual (std::wstring (L"6502"),        port);

        CassoExplorerLinkChoices::SplitAddress (L"apple.local", host, port);
        Assert::AreEqual (std::wstring (L"apple.local"), host);
        Assert::IsTrue   (port.empty());

        Assert::AreEqual (std::wstring (L"192.168.1.5:6502"), CassoExplorerLinkChoices::JoinAddress (L"192.168.1.5", L"6502"));
        Assert::AreEqual (std::wstring (L"apple.local:6502"), CassoExplorerLinkChoices::JoinAddress (L"apple.local", L""), L"an empty port is the default");
        Assert::IsTrue   (CassoExplorerLinkChoices::JoinAddress (L"", L"").empty());
    }



    TEST_METHOD (HostAndPort_ErrorsAppearForABadPortOrAMissingHost)
    {
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"apple.local",  L"6502").empty());
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"apple.local",  L"").empty(), L"a host with no port takes the default");
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Uthernet, L"",             L"").empty(), L"an Uthernet II with no address finds any card");
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"",             L"6502").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"apple.local",  L"0").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"apple.local",  L"70000").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"apple.local",  L"x").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Tcp,      L"host:6502",    L"").empty());
        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Uthernet, L"192.168.1.50", L"6502").empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport::Uthernet, L"apple.local",  L"6502").empty());
    }



    TEST_METHOD (IsComplete_IsFalseForAHostWithNoPort)
    {
        CassoLinkSettings  link;



        link.transport = LinkTransport::Uthernet;
        link.address   = "192.168.1.50";
        Assert::IsFalse (CassoExplorerLinkChoices::IsComplete (link));

        link.address = "192.168.1.50:6502";
        Assert::IsTrue (CassoExplorerLinkChoices::IsComplete (link));

        link.address.clear();
        Assert::IsTrue (CassoExplorerLinkChoices::IsComplete (link));
    }



    TEST_METHOD (PortChoices_AreAnyOrTcpAndEthernetThenThePortsFound)
    {
        std::vector<std::wstring>  ports = { L"COM3", L"COM4" };
        CassoLinkSettings          link;
        CassoLinkSettings          server;
        CassoLinkSettings          ethernet;



        Assert::IsTrue (CassoExplorerLinkChoices::GetPortLabels (LinkTransport::Serial, ports) == std::vector<std::wstring> ({ L"Any", L"COM3", L"COM4" }));
        Assert::IsTrue (CassoExplorerLinkChoices::GetPortLabels (LinkTransport::AdtProServer, ports) == std::vector<std::wstring> ({ L"TCP address", L"Ethernet", L"COM3", L"COM4" }));
        Assert::IsTrue (CassoExplorerLinkChoices::GetPortLabels (LinkTransport::AdtProUdp, ports) == CassoExplorerLinkChoices::GetPortLabels (LinkTransport::AdtProServer, ports));

        link.port = "com4";
        Assert::AreEqual (2, CassoExplorerLinkChoices::GetPortIndex (link, ports));

        link.port = "COM9";
        Assert::AreEqual (0, CassoExplorerLinkChoices::GetPortIndex (link, ports), L"a port not found now is the first choice");

        server.transport = LinkTransport::AdtProServer;
        server.port      = "COM4";
        Assert::AreEqual (3, CassoExplorerLinkChoices::GetPortIndex (server, ports), L"an ADTPro server's ports follow Ethernet");

        ethernet.transport = LinkTransport::AdtProUdp;
        Assert::AreEqual (CassoExplorerLinkChoices::kEthernetLine, CassoExplorerLinkChoices::GetPortIndex (ethernet, ports));
        Assert::AreEqual (CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::AdtProServer), CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::AdtProUdp));
    }



    //  Switching between a serial connection and an ADTPro server keeps the
    //  same COM port chosen; Ethernet and the first choice have no
    //  counterpart, so they go to the first choice.
    TEST_METHOD (MovePortIndex_KeepsTheSameComPort)
    {
        Assert::AreEqual (3, CassoExplorerLinkChoices::MovePortIndex (LinkTransport::Serial, LinkTransport::AdtProServer, 2));
        Assert::AreEqual (2, CassoExplorerLinkChoices::MovePortIndex (LinkTransport::AdtProServer, LinkTransport::Serial, 3));
        Assert::AreEqual (0, CassoExplorerLinkChoices::MovePortIndex (LinkTransport::AdtProServer, LinkTransport::Serial, CassoExplorerLinkChoices::kEthernetLine));
        Assert::AreEqual (0, CassoExplorerLinkChoices::MovePortIndex (LinkTransport::Serial, LinkTransport::AdtProServer, 0));
    }



    TEST_METHOD (MakeSettings_KeepsOnlyTheTransportsFields_AndMakesTheName)
    {
        std::vector<std::wstring>  ports  = { L"COM3" };
        int                        speed  = CassoExplorerLinkChoices::GetSpeedIndex (19200);
        int                        boot   = CassoExplorerLinkChoices::GetSpeedIndex (4800);
        CassoLinkSettings          serial = CassoExplorerLinkChoices::MakeSettings (CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::Serial), ports, 1, L"a:1",
                                                                                     speed, boot, true, L"C:\\x");
        CassoLinkSettings          any    = CassoExplorerLinkChoices::MakeSettings (CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::Serial), ports, 0, L"",
                                                                                     0, 0, false, L"");
        CassoLinkSettings          tcp    = CassoExplorerLinkChoices::MakeSettings (CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::Tcp), ports, 1, L"192.168.1.5:6502",
                                                                                     speed, boot, true, L"");
        CassoLinkSettings          modem  = CassoExplorerLinkChoices::MakeSettings (CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::WifiModem), ports, 0, L"x:1",
                                                                                     0, 0, false, L"");



        Assert::AreEqual (std::string ("COM3"), serial.name);
        Assert::AreEqual (std::string ("COM3"), serial.port);
        Assert::AreEqual (std::string(), serial.address);
        Assert::AreEqual ((DWORD) 19200, serial.baud);
        Assert::AreEqual ((DWORD) 4800, serial.bootstrapBaud);
        Assert::IsTrue   (serial.hardwareHandshake);
        Assert::IsTrue   (serial.folder.empty());

        Assert::AreEqual (std::string ("Serial (any port)"), any.name);

        Assert::AreEqual (std::string ("TCP 192.168.1.5:6502"), tcp.name);
        Assert::AreEqual (std::string(), tcp.port);
        Assert::AreEqual (CassoLinkSettings::kDefaultBaud, tcp.baud, L"TCP has no speed");
        Assert::IsFalse  (tcp.hardwareHandshake);

        Assert::AreEqual (std::string ("Wi-Fi modem on port 6400"), modem.name);
        Assert::AreEqual (std::string ("0.0.0.0:6400"), modem.address, L"a Wi-Fi modem listens on 6400 on every address");
    }



    TEST_METHOD (AdtProServer_IsOnAComPortOrATcpAddress_WithItsFolder)
    {
        std::vector<std::wstring>  ports  = { L"COM3" };
        int                        server = CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::AdtProServer);
        CassoLinkSettings          onCom  = CassoExplorerLinkChoices::MakeSettings (server, ports, 2, L"x:1", 0, 0, true, L"C:\\Disks");
        CassoLinkSettings          onTcp  = CassoExplorerLinkChoices::MakeSettings (server, ports, 0, L"127.0.0.1:6502", 0, 0, true, L"C:\\Disks");
        CassoLinkSettings          bare   = CassoExplorerLinkChoices::MakeSettings (server, ports, 0, L"127.0.0.1:6502", 0, 0, false, L"");



        Assert::AreEqual (std::string ("ADTPro server on COM3"), onCom.name);
        Assert::AreEqual (std::wstring (L"C:\\Disks"), onCom.folder);
        Assert::IsTrue   (onCom.hardwareHandshake);
        Assert::IsTrue   (onCom.IsComPort());

        Assert::AreEqual (std::string ("ADTPro server at 127.0.0.1:6502"), onTcp.name);
        Assert::IsFalse  (onTcp.hardwareHandshake, L"TCP has no handshake");
        Assert::IsFalse  (onTcp.IsComPort());

        Assert::IsTrue   (CassoExplorerLinkChoices::IsComplete (onTcp));
        Assert::IsFalse  (CassoExplorerLinkChoices::IsComplete (bare), L"a server with no folder is incomplete");
    }



    //  The Ethernet line makes an ADTPro server over Ethernet, with no address,
    //  port, speed, or handshake, and the folder.
    TEST_METHOD (AdtProServer_OnEthernet_HasOnlyItsFolder)
    {
        std::vector<std::wstring>  ports    = { L"COM3" };
        int                        server   = CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::AdtProServer);
        int                        line     = CassoExplorerLinkChoices::kEthernetLine;
        CassoLinkSettings          ethernet = CassoExplorerLinkChoices::MakeSettings (server, ports, line, L"x:1", 0, 0, true, L"C:\\Disks");
        CassoLinkSettings          bare     = CassoExplorerLinkChoices::MakeSettings (server, ports, line, L"", 0, 0, false, L"");



        Assert::IsTrue   (ethernet.transport == LinkTransport::AdtProUdp);
        Assert::AreEqual (std::string ("ADTPro server over Ethernet"), ethernet.name);
        Assert::IsTrue   (ethernet.address.empty(), L"no address");
        Assert::IsTrue   (ethernet.port.empty(),    L"no COM port");
        Assert::IsFalse  (ethernet.hardwareHandshake);
        Assert::AreEqual (std::wstring (L"C:\\Disks"), ethernet.folder);
        Assert::IsTrue   (CassoExplorerLinkChoices::IsComplete (ethernet));
        Assert::IsFalse  (CassoExplorerLinkChoices::IsComplete (bare), L"a server with no folder is incomplete");

        Assert::IsFalse  (CassoExplorerLinkChoices::UsesAddress (LinkTransport::AdtProServer, line), L"the address field is hidden");
        Assert::IsFalse  (CassoExplorerLinkChoices::UsesSpeed   (LinkTransport::AdtProServer, line));
        Assert::IsTrue   (CassoExplorerLinkChoices::UsesFolder  (LinkTransport::AdtProUdp));
    }



    TEST_METHOD (Rows_FollowTheTransport)
    {
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesBootstrap (LinkTransport::Serial));
        Assert::IsFalse (CassoExplorerLinkChoices::UsesBootstrap (LinkTransport::AdtProServer));
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesSpeed     (LinkTransport::WifiModem, 0));
        Assert::IsFalse (CassoExplorerLinkChoices::UsesSpeed     (LinkTransport::Tcp, 0));
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesAddress   (LinkTransport::AdtProServer, 0));
        Assert::IsFalse (CassoExplorerLinkChoices::UsesAddress   (LinkTransport::AdtProServer, 1));
        Assert::IsFalse (CassoExplorerLinkChoices::UsesAddress   (LinkTransport::WifiModem, 0), L"the modem's port is fixed");
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesFolder    (LinkTransport::AdtProServer));
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesDrives    (LinkTransport::Serial), L"a serial link's virtual drives");
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesDrives    (LinkTransport::Tcp),       L"a serial card over TCP");
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesDrives    (LinkTransport::Emulated),  L"Casso's serial card");
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesDrives    (LinkTransport::Uthernet),  L"the Uthernet II driver");
        Assert::IsFalse (CassoExplorerLinkChoices::UsesDrives    (LinkTransport::AdtProServer));
        Assert::IsTrue  (CassoExplorerLinkChoices::UsesSound     (LinkTransport::Cassette), L"a cassette link's sound devices");
        Assert::IsFalse (CassoExplorerLinkChoices::UsesSound     (LinkTransport::Serial));
        Assert::IsFalse (CassoExplorerLinkChoices::UsesPort      (LinkTransport::Cassette));
        Assert::IsFalse (CassoExplorerLinkChoices::UsesSpeed     (LinkTransport::Cassette, 0));
    }



    TEST_METHOD (SoundChoices_AreTheDefaultThenTheDevices)
    {
        std::vector<AudioDeviceChoice>  devices = { { L"{a}", L"Speakers" }, { L"{b}", L"Line out" } };
        CassoLinkSettings               cassette;



        Assert::IsTrue (CassoExplorerLinkChoices::GetSoundLabels (devices) == std::vector<std::wstring> ({ L"Default device", L"Speakers", L"Line out" }));
        Assert::AreEqual (std::wstring (L"{b}"), CassoExplorerLinkChoices::GetSoundId (devices, 2));
        Assert::IsTrue   (CassoExplorerLinkChoices::GetSoundId (devices, 0).empty(), L"the default device has no id");
        Assert::AreEqual (1, CassoExplorerLinkChoices::GetSoundIndex (devices, L"{a}"));
        Assert::AreEqual (0, CassoExplorerLinkChoices::GetSoundIndex (devices, L"{gone}"), L"a device not found now is the default");

        cassette = CassoExplorerLinkChoices::MakeSettings (CassoExplorerLinkChoices::GetTransportIndex (LinkTransport::Cassette), {}, 0, L"", 0, 0, false, L"");
        Assert::AreEqual (std::string ("Cassette ports (audio)"), cassette.name);
        Assert::IsTrue   (CassoExplorerLinkChoices::IsComplete (cassette));
    }



    TEST_METHOD (IsComplete_NeedsAnAddressWhereThereIsOne)
    {
        CassoLinkSettings  tcp;



        tcp.transport = LinkTransport::Tcp;
        Assert::IsFalse (CassoExplorerLinkChoices::IsComplete (tcp), L"Add is disabled with no error displayed");

        tcp.address = "192.168.1.5:6502";
        Assert::IsTrue (CassoExplorerLinkChoices::IsComplete (tcp));
    }



    TEST_METHOD (IsComplete_AnUthernetWithNoAddressIsASearch)
    {
        CassoLinkSettings  uthernet;



        uthernet.transport = LinkTransport::Uthernet;
        Assert::IsTrue (CassoExplorerLinkChoices::IsComplete (uthernet));
        Assert::IsTrue (uthernet.IsSearch());

        uthernet.address = "192.168.1.50:6502";
        Assert::IsFalse (uthernet.IsSearch());
    }



    TEST_METHOD (Duplicate_IsAConnectionAnotherHasTheNameOf)
    {
        CassoLinkSettings  serial;



        serial.transport = LinkTransport::Serial;
        serial.name      = CassoLinkSettings::MakeName (serial);

        Assert::IsTrue  (CassoExplorerLinkChoices::ValidateDuplicate (serial, { L"COM3" }).empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateDuplicate (serial, { L"Serial (any port)" }).empty());
        Assert::IsFalse (CassoExplorerLinkChoices::ValidateDuplicate (serial, { L"serial (ANY port)" }).empty(), L"a match in all but case is a duplicate");
    }
};
