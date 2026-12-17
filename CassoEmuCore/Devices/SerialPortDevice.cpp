#include "Pch.h"

#include "Devices/SerialPortDevice.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::Parse
//
//  An empty device is nothing. Anything else must be one of the forms in
//  full; Parse fails on a port number of zero, a port name with nothing in
//  it, a speed that is not a number or an unknown suffix, rather than
//  reading it as nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::Parse (const std::string & device, SerialPortDevice & outDevice)
{
    HRESULT           hr       = S_OK;
    std::string_view  text     = device;
    std::string_view  suffix;
    size_t            question = text.find ('?');
    bool              isTelnet = false;
    bool              isPlain  = true;
    bool              isCom    = false;



    outDevice = SerialPortDevice();

    BAIL_OUT_IF (text.empty(), S_OK);

    if (question != std::string_view::npos)
    {
        suffix  = text.substr (question);
        text    = text.substr (0, question);
        isPlain = suffix.empty();
    }

    if (text == s_kPrinter || text == s_kLoopback)
    {
        CBREx (isPlain, E_INVALIDARG);

        outDevice.kind = (text == s_kPrinter) ? Kind::Printer : Kind::Loopback;
    }
    else if (text.starts_with (s_kTcpPrefix))
    {
        hr = ParseTcp (text.substr (s_kTcpPrefix.size()), outDevice);
        CHR (hr);
    }
    else if (text == s_kModem || text.starts_with (std::string (s_kModem) + ":"))
    {
        hr = ParseModem (text.substr (s_kModem.size()), outDevice);
        CHR (hr);
    }
    else
    {
        isCom = text.starts_with (s_kComPrefix);
        CBREx (isCom,   E_INVALIDARG);
        CBREx (isPlain, E_INVALIDARG);

        hr = ParseCom (text.substr (s_kComPrefix.size()), outDevice);
        CHR (hr);
    }

    outDevice.isTelnet = IsTelnetDefault (outDevice.kind);

    if (!suffix.empty())
    {
        hr = ParseTelnet (suffix, isTelnet);
        CHR (hr);

        outDevice.isTelnet = isTelnet;
    }

Error:
    if (FAILED (hr))
    {
        outDevice = SerialPortDevice();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParseTcp
//
//  "6502" listens; "listen:127.0.0.1:6502" listens at one address;
//  "host:6502" connects. The port is after the last colon.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParseTcp (std::string_view text, SerialPortDevice & outDevice)
{
    HRESULT  hr    = S_OK;
    size_t   colon = text.rfind (':');



    outDevice.kind = Kind::Tcp;

    if (text.starts_with (s_kListenPrefix))
    {
        hr = ParseListen (text.substr (s_kListenPrefix.size()), outDevice);
        CHR (hr);

        BAIL_OUT_IF (true, S_OK);
    }

    if (colon != std::string_view::npos)
    {
        CBREx (colon > 0, E_INVALIDARG);

        outDevice.host = std::string (text.substr (0, colon));
        text           = text.substr (colon + 1);
    }

    hr = ParsePort (text, outDevice.tcpPort);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParseModem
//
//  The text after "modem": nothing, ":6400", or ":127.0.0.1:6400".
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParseModem (std::string_view text, SerialPortDevice & outDevice)
{
    HRESULT  hr = S_OK;



    outDevice.kind = Kind::Modem;

    BAIL_OUT_IF (text.empty(), S_OK);

    hr = ParseListen (text.substr (1), outDevice);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParseListen
//
//  "6400" or "127.0.0.1:6400". The address must be a dotted IPv4 address.
//  0.0.0.0 is read as every address.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParseListen (std::string_view text, SerialPortDevice & outDevice)
{
    HRESULT   hr        = S_OK;
    size_t    colon     = text.rfind (':');
    uint32_t  address   = 0;
    bool      isAddress = false;



    if (colon != std::string_view::npos)
    {
        isAddress = TryParseIpv4 (text.substr (0, colon), address);
        CBREx (isAddress, E_INVALIDARG);

        outDevice.listenAddress = (address == 0) ? std::string() : FormatIpv4 (address);
        text                    = text.substr (colon + 1);
    }

    hr = ParsePort (text, outDevice.tcpPort);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::TryParseIpv4
//
//  Four decimal numbers from 0 to 255, separated by dots.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialPortDevice::TryParseIpv4 (std::string_view text, uint32_t & outAddress)
{
    constexpr int  kParts   = 4;
    constexpr int  kByte    = 8;
    uint32_t       address  = 0;
    uint32_t       part     = 0;
    size_t         dot      = 0;
    int            i        = 0;
    HRESULT        hr       = S_OK;



    for (i = 0; i < kParts; i++)
    {
        dot = text.find ('.');

        if ((i < kParts - 1) != (dot != std::string_view::npos))
        {
            return false;
        }

        hr = ParseNumber (text.substr (0, dot), UINT8_MAX, part);

        if (FAILED (hr))
        {
            return false;
        }

        address = (address << kByte) | part;
        text    = (dot == std::string_view::npos) ? std::string_view() : text.substr (dot + 1);
    }

    outAddress = address;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::FormatIpv4
//
////////////////////////////////////////////////////////////////////////////////

std::string SerialPortDevice::FormatIpv4 (uint32_t address)
{
    return std::format ("{}.{}.{}.{}", (address >> 24) & 0xFF, (address >> 16) & 0xFF, (address >> 8) & 0xFF, address & 0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParseCom
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParseCom (std::string_view text, SerialPortDevice & outDevice)
{
    HRESULT           hr          = S_OK;
    std::string_view  name        = text;
    size_t            at          = name.find ('@');
    uint32_t          number      = 0;
    bool              hasPortName = false;



    if (at != std::string_view::npos)
    {
        hr = ParseNumber (name.substr (at + 1), UINT32_MAX, number);
        CHR (hr);
        CBREx (number != 0, E_INVALIDARG);

        outDevice.baud = number;
        name           = name.substr (0, at);
    }

    hasPortName = !name.empty();
    CBREx (hasPortName, E_INVALIDARG);

    outDevice.kind    = Kind::Com;
    outDevice.comPort = TextEncoding::NarrowToWide (std::string (name));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParseTelnet
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParseTelnet (std::string_view suffix, bool & outIsTelnet)
{
    HRESULT  hr    = S_OK;
    bool     isOn  = suffix == s_kTelnet || suffix == s_kTelnetOn;
    bool     isOff = suffix == s_kTelnetOff;



    CBREx (isOn || isOff, E_INVALIDARG);

    outIsTelnet = isOn;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::Format
//
//  The speed and Telnet are written only when they are not the default, so
//  a device written back reads as it was typed.
//
////////////////////////////////////////////////////////////////////////////////

std::string SerialPortDevice::Format (const SerialPortDevice & device)
{
    std::string  text;



    switch (device.kind)
    {
        case Kind::Loopback:
            text = s_kLoopback;
            break;

        case Kind::Tcp:
            text = std::string (s_kTcpPrefix);

            if (!device.host.empty())
            {
                text += device.host + ":";
            }
            else if (!device.listenAddress.empty())
            {
                text += std::string (s_kListenPrefix) + device.listenAddress + ":";
            }

            text += std::to_string (device.tcpPort);
            break;

        case Kind::Modem:
            text = s_kModem;

            if (device.tcpPort != 0 && !device.listenAddress.empty())
            {
                text += ":" + device.listenAddress;
            }

            if (device.tcpPort != 0)
            {
                text += ":" + std::to_string (device.tcpPort);
            }

            break;

        case Kind::Com:
            text = std::string (s_kComPrefix) + TextEncoding::WideToNarrow (device.comPort);

            if (device.baud != 0)
            {
                text += "@" + std::to_string (device.baud);
            }

            break;

        case Kind::Printer:
            text = s_kPrinter;
            break;

        default:
            break;
    }

    if ((device.kind == Kind::Tcp || device.kind == Kind::Modem) && device.isTelnet != IsTelnetDefault (device.kind))
    {
        text += device.isTelnet ? s_kTelnet : s_kTelnetOff;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParsePort
//
//  A TCP port, 1 to 65535.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParsePort (std::string_view text, uint16_t & outPort)
{
    HRESULT   hr     = S_OK;
    uint32_t  number = 0;



    hr = ParseNumber (text, UINT16_MAX, number);
    CHR (hr);
    CBREx (number != 0, E_INVALIDARG);

    outPort = (uint16_t) number;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortDevice::ParseNumber
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SerialPortDevice::ParseNumber (std::string_view text, uint32_t maximum, uint32_t & outValue)
{
    HRESULT                 hr       = S_OK;
    uint64_t                value    = 0;
    std::from_chars_result  result   = {};
    bool                    present  = !text.empty();
    bool                    complete = false;



    outValue = 0;

    CBREx (present, E_INVALIDARG);

    result = std::from_chars (text.data(), text.data() + text.size(), value);
    complete = result.ec == std::errc{} && result.ptr == text.data() + text.size();
    CBREx (complete, E_INVALIDARG);
    CBREx (value <= maximum, E_INVALIDARG);

    outValue = (uint32_t) value;

Error:
    return hr;
}
