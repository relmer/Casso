#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice
//
//  What is attached to an emulated serial port, read from the port's `device`
//  in the machine's configuration:
//
//      ""                      nothing
//      "serial-loopback"       the loopback plug
//      "imagewriter"           the emulated ImageWriter II
//      "tcp:6502"              listen on TCP port 6502 at every address of
//                              this PC
//      "tcp:listen:127.0.0.1:6502"
//                              listen on TCP port 6502 at one IPv4 address
//                              of this PC
//      "tcp:host:23"           connect to port 23 on host
//      "modem"                 the Hayes modem
//      "modem:6400"            the modem, answering calls on TCP port 6400
//                              at every address of this PC
//      "modem:127.0.0.1:6400"  the modem, answering calls on TCP port 6400
//                              at one IPv4 address of this PC
//      "com:COM3"              a PC COM port at the rate the 6551 sets
//      "com:COM3@9600"         a PC COM port fixed at 9600 baud
//
//  Either TCP form and the modem take "?telnet" to turn Telnet on, or
//  "?telnet=0" to turn it off. Telnet is off for TCP and on for the modem
//  unless the suffix is present. The two file attachments have a path, so
//  they are read by the connectors rather than here.
//
////////////////////////////////////////////////////////////////////////////////

struct SerialPortDevice
{
    enum class Kind { None, Loopback, Tcp, Modem, Com, Printer };

    Kind          kind     = Kind::None;
    std::string   host;                 // Tcp: the host to connect to, empty to listen
    std::string   listenAddress;        // Tcp listening and Modem: the IPv4 address for incoming connections, empty for all
    uint16_t      tcpPort  = 0;         // Tcp: the port; Modem: the port for incoming calls, 0 for none
    bool          isTelnet = false;
    std::wstring  comPort;
    DWORD         baud     = 0;         // Com: a fixed rate, or 0 to follow the 6551

    // CassoLink's TCP ports: 6500 plus the serial port's number, or a card's
    // slot, and the ports after those, for another Casso on the same PC.
    static constexpr uint16_t  kCassoLinkBasePort = 6500;
    static constexpr uint16_t  kCassoLinkLastPort = 6509;

    bool  IsListening () const { return kind == Kind::Tcp && host.empty(); }

    static bool         IsCassoLinkPort (uint16_t port) { return port > kCassoLinkBasePort && port <= kCassoLinkLastPort; }

    // Telnet's setting when the device has no suffix.
    static bool         IsTelnetDefault (Kind kind) { return kind == Kind::Modem; }

    static HRESULT      Parse  (const std::string & device, SerialPortDevice & outDevice);
    static std::string  Format (const SerialPortDevice & device);

    // A dotted IPv4 address, such as 192.168.1.20, in host byte order.
    static bool         TryParseIpv4 (std::string_view text, uint32_t & outAddress);
    static std::string  FormatIpv4   (uint32_t address);

private:
    static HRESULT      ParseTcp     (std::string_view text, SerialPortDevice & outDevice);
    static HRESULT      ParseModem   (std::string_view text, SerialPortDevice & outDevice);
    static HRESULT      ParseListen  (std::string_view text, SerialPortDevice & outDevice);
    static HRESULT      ParseCom     (std::string_view text, SerialPortDevice & outDevice);
    static HRESULT      ParseTelnet  (std::string_view suffix, bool & outIsTelnet);
    static HRESULT      ParseNumber  (std::string_view text, uint32_t maximum, uint32_t & outValue);
    static HRESULT      ParsePort    (std::string_view text, uint16_t & outPort);

    static constexpr std::string_view  s_kTcpPrefix    = "tcp:";
    static constexpr std::string_view  s_kListenPrefix = "listen:";
    static constexpr std::string_view  s_kComPrefix    = "com:";
    static constexpr std::string_view  s_kModem        = "modem";
    static constexpr std::string_view  s_kPrinter      = "imagewriter";
    static constexpr std::string_view  s_kLoopback     = "serial-loopback";
    static constexpr std::string_view  s_kTelnet       = "?telnet";
    static constexpr std::string_view  s_kTelnetOff    = "?telnet=0";
    static constexpr std::string_view  s_kTelnetOn     = "?telnet=1";
};
