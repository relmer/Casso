#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/SerialPortDevice.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDeviceTests
//
//  The device on an emulated serial port, as the machine's configuration
//  writes it: nothing, the loopback plug, the ImageWriter II, TCP, the
//  modem, or a COM port with an optional fixed speed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SerialPortDeviceTests)
{
public:

    TEST_METHOD (EmptyIsNothing)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::None);
    }


    TEST_METHOD (TheLoopbackPlugIsADevice)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("serial-loopback", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::Loopback);
    }


    TEST_METHOD (TheImageWriterIsThePrinter_AndWritesBackTheSame)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("imagewriter", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::Printer);
        Assert::AreEqual (std::string ("imagewriter"), SerialPortDevice::Format (device));
    }


    TEST_METHOD (TcpWithAPortListens)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("tcp:6502", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::Tcp);
        Assert::AreEqual<uint16_t> (6502, device.tcpPort);
        Assert::IsTrue (device.IsListening());
        Assert::IsFalse (device.isTelnet, L"Telnet is off for TCP");
    }


    TEST_METHOD (CassoLinksPortsAre6501To6509)
    {
        Assert::IsFalse (SerialPortDevice::IsCassoLinkPort (0));
        Assert::IsFalse (SerialPortDevice::IsCassoLinkPort (1977));
        Assert::IsFalse (SerialPortDevice::IsCassoLinkPort (6500));
        Assert::IsTrue  (SerialPortDevice::IsCassoLinkPort (6501));
        Assert::IsTrue  (SerialPortDevice::IsCassoLinkPort (6509));
        Assert::IsFalse (SerialPortDevice::IsCassoLinkPort (6510));
    }


    TEST_METHOD (TcpWithAHostConnects)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("tcp:bbs.example.com:23?telnet", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::Tcp);
        Assert::AreEqual (std::string ("bbs.example.com"), device.host);
        Assert::AreEqual<uint16_t> (23, device.tcpPort);
        Assert::IsFalse (device.IsListening());
        Assert::IsTrue (device.isTelnet);
    }


    TEST_METHOD (TheModemUsesTelnetAndTakesAListenPort)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("modem", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::Modem);
        Assert::AreEqual<uint16_t> (0, device.tcpPort);
        Assert::IsTrue (device.isTelnet, L"Telnet is on for the modem");

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("modem:6400?telnet=0", device));
        Assert::AreEqual<uint16_t> (6400, device.tcpPort);
        Assert::IsTrue (device.listenAddress.empty(), L"with no address, calls arrive at every address");
        Assert::IsFalse (device.isTelnet);
    }


    TEST_METHOD (TheModemAnswersAtOneAddress)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("modem:127.0.0.1:6400", device));
        Assert::AreEqual (std::string ("127.0.0.1"), device.listenAddress);
        Assert::AreEqual<uint16_t> (6400, device.tcpPort);

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("modem:0.0.0.0:6400", device));
        Assert::IsTrue (device.listenAddress.empty(), L"0.0.0.0 is every address");
        Assert::AreEqual (std::string ("modem:6400"), SerialPortDevice::Format (device));
    }


    TEST_METHOD (TcpListensAtOneAddress)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("tcp:listen:127.0.0.1:6502", device));
        Assert::IsTrue (device.IsListening());
        Assert::AreEqual (std::string ("127.0.0.1"), device.listenAddress);
        Assert::AreEqual<uint16_t> (6502, device.tcpPort);

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("tcp:listen:6502", device));
        Assert::IsTrue (device.IsListening());
        Assert::IsTrue (device.listenAddress.empty());
        Assert::AreEqual (std::string ("tcp:6502"), SerialPortDevice::Format (device));
    }


    TEST_METHOD (Ipv4AddressesParse)
    {
        uint32_t  address = 0;

        Assert::IsTrue  (SerialPortDevice::TryParseIpv4 ("192.168.1.20", address));
        Assert::AreEqual<uint32_t> (0xC0A80114, address);
        Assert::AreEqual (std::string ("192.168.1.20"), SerialPortDevice::FormatIpv4 (address));

        for (const char * text : { "", "1.2.3", "1.2.3.4.5", "1.2.3.256", "1..3.4", "a.b.c.d", "host", "1.2.3.4." })
        {
            Assert::IsFalse (SerialPortDevice::TryParseIpv4 (text, address), TextEncoding::NarrowToWide (text).c_str());
        }
    }


    TEST_METHOD (ComFollowsThe6551UnlessASpeedIsGiven)
    {
        SerialPortDevice  device;

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("com:COM3", device));
        Assert::IsTrue (device.kind == SerialPortDevice::Kind::Com);
        Assert::AreEqual (std::wstring (L"COM3"), device.comPort);
        Assert::AreEqual<DWORD> (0, device.baud);

        Assert::AreEqual (S_OK, SerialPortDevice::Parse ("com:COM12@9600", device));
        Assert::AreEqual (std::wstring (L"COM12"), device.comPort);
        Assert::AreEqual<DWORD> (9600, device.baud);
    }


    TEST_METHOD (MalformedDevicesFailAndReadAsNothing)
    {
        const char *  bad[] = { "tcp:", "tcp:0", "tcp:70000", "tcp:12x", "tcp::23", "tcp:host:", "com:", "com:@9600", "com:COM3@",
                                "com:COM3@0", "com:COM3?telnet", "printer", "TCP:6502", "modem:", "modem:0", "modemx",
                                "modem:host:6400", "modem:127.0.0.1:", "modem::6400",
                                "tcp:listen:", "tcp:listen:host:6502", "tcp:listen:127.0.0.1:",
                                "tcp:6502?telnet=2", "tcp:6502?bogus", "imagewriter?telnet", "serial-tcp" };

        for (const char * text : bad)
        {
            SerialPortDevice  device;

            Assert::AreEqual (E_INVALIDARG, SerialPortDevice::Parse (text, device), TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (device.kind == SerialPortDevice::Kind::None);
        }
    }


    TEST_METHOD (FormatWritesBackWhatParseRead)
    {
        const char *  texts[] = { "", "serial-loopback", "imagewriter", "tcp:1977", "tcp:6502?telnet", "tcp:example.com:23",
                                  "tcp:10.0.0.2:6502?telnet", "modem", "modem:6400", "modem?telnet=0", "modem:6400?telnet=0",
                                  "modem:127.0.0.1:6400", "modem:192.168.1.20:6400?telnet=0",
                                  "tcp:listen:127.0.0.1:6502", "tcp:listen:192.168.1.20:6502?telnet",
                                  "com:COM3", "com:COM4@9600" };

        for (const char * text : texts)
        {
            SerialPortDevice  device;

            Assert::AreEqual (S_OK, SerialPortDevice::Parse (text, device));
            Assert::AreEqual (std::string (text), SerialPortDevice::Format (device));
        }
    }
};
