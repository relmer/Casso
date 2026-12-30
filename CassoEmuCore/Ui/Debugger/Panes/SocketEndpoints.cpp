#include "Pch.h"

#include "Ui/Debugger/Panes/SocketEndpoints.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Devices/Network/W5100Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SocketEndpoints::Add
//
////////////////////////////////////////////////////////////////////////////////

void SocketEndpoints::Add (const IoLogRow & row)
{
    if (row.kind != DebugLogRowKind::Event || row.event.chip >= kSocketCount)
    {
        return;
    }

    if (row.event.kind == IoEventKind::NetworkCommand)
    {
        AddCommand (row.event);
    }
    else if (row.event.kind == IoEventKind::SocketReceived && row.data != nullptr)
    {
        AddAnswer (*row.data);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SocketEndpoints::AddCommand
//
//  A TCP socket that has just opened has no other end yet.
//
////////////////////////////////////////////////////////////////////////////////

void SocketEndpoints::AddCommand (const IoEvent & event)
{
    using R = W5100Registers;

    std::wstring  & endpoint = m_endpoints[event.chip];
    auto            found    = m_names.find (event.block);



    if (event.value == R::kCmdOpen)
    {
        endpoint = (event.reg == R::kProtocolUdp) ? std::format (L"port {}", event.length) : std::wstring();
    }
    else if (event.value == R::kCmdListen)
    {
        endpoint = std::format (L"port {}", event.length);
    }
    else if (event.value == R::kCmdConnect)
    {
        endpoint = std::format (L"{}:{}", TextEncoding::NarrowToWide ((found != m_names.end()) ? found->second : DeviceEventText::FormatIp (event.block)), event.length);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SocketEndpoints::AddAnswer
//
//  Each address in a DNS answer is of the name in its question. The answer's
//  records can have another name, the one an alias is of.
//
////////////////////////////////////////////////////////////////////////////////

void SocketEndpoints::AddAnswer (std::span<const Byte> datagram)
{
    constexpr size_t       kPortAt         = 4;
    constexpr uint32_t     kDnsPort        = 53;
    constexpr size_t       kFlagsAt        = 2;
    constexpr uint32_t     kAnswerFlag     = 0x8000;
    constexpr size_t       kQuestionsAt    = 4;
    constexpr size_t       kAnswersAt      = 6;
    constexpr size_t       kDnsHeaderBytes = 12;
    constexpr size_t       kQuestionBytes  = 4;    // the type and class after a question's name
    constexpr size_t       kRecordBytes    = 10;   // the type, class, lifetime, and length after a record's name
    constexpr size_t       kLengthAt       = 8;
    constexpr uint32_t     kTypeAddress    = 1;
    constexpr size_t       kAddressBytes   = 4;
    std::span<const Byte>  message;
    std::string            name;
    size_t                 at              = kDnsHeaderBytes;
    size_t                 length          = 0;



    if (datagram.size() < kUdpHeaderBytes + kDnsHeaderBytes || ReadNumber (datagram, kPortAt, 2) != kDnsPort)
    {
        return;
    }

    message = datagram.subspan (kUdpHeaderBytes);

    if ((ReadNumber (message, kFlagsAt, 2) & kAnswerFlag) == 0 || ReadNumber (message, kQuestionsAt, 2) != 1)
    {
        return;
    }

    name  = ReadName (message, at);
    at   += kQuestionBytes;

    for (uint32_t i = ReadNumber (message, kAnswersAt, 2); i > 0 && !name.empty(); i--)
    {
        (void) ReadName (message, at);

        if (at + kRecordBytes > message.size())
        {
            return;
        }

        length = ReadNumber (message, at + kLengthAt, 2);

        if (ReadNumber (message, at, 2) == kTypeAddress && length == kAddressBytes && at + kRecordBytes + length <= message.size())
        {
            m_names[ReadNumber (message, at + kRecordBytes, kAddressBytes)] = name;
        }

        at += kRecordBytes + length;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SocketEndpoints::ReadNumber
//
//  High byte first.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t SocketEndpoints::ReadNumber (
    std::span<const Byte>  bytes,
    size_t                 at,
    size_t                 count)
{
    uint32_t  number = 0;



    for (size_t i = at; i < at + count; i++)
    {
        number = (number << 8) | bytes[i];
    }

    return number;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SocketEndpoints::ReadName
//
//  The labels of a name with dots between them, and `at` moved past it. A
//  pointer to an earlier name ends one, and isn't followed, because the name
//  of a record isn't used. Empty for a name that isn't whole or isn't text.
//
////////////////////////////////////////////////////////////////////////////////

std::string SocketEndpoints::ReadName (
    std::span<const Byte>    message,
    size_t                 & at)
{
    constexpr Byte  kPointerBits = 0xC0;
    std::string     name;
    size_t          length       = 0;



    while (at < message.size())
    {
        length = message[at++];

        if (length == 0)
        {
            return name;
        }

        if ((length & kPointerBits) != 0)
        {
            at++;
            return name;
        }

        if (at + length > message.size())
        {
            break;
        }

        name += name.empty() ? "" : ".";

        for (Byte value : message.subspan (at, length))
        {
            name += (value > ' ' && value < 0x7F) ? (char) value : '?';
        }

        at += length;
    }

    at = message.size();
    return std::string();
}
