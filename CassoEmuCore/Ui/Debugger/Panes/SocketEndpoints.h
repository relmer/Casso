#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SocketEndpoints
//
//  The other end of each of a W5100's sockets, from the network log's rows in
//  order: "example.com:80" for a connection, and "port 80" for a socket that
//  listens or is open for UDP. A host's name is from the DNS answer the program
//  received for it.
//
////////////////////////////////////////////////////////////////////////////////

class SocketEndpoints
{
public:
    static constexpr size_t  kSocketCount = 4;

    void                  Add (const IoLogRow & row);

    //  Empty for a socket with none.
    const std::wstring  & Get (size_t socket) const { return m_endpoints[socket]; }

private:
    static constexpr size_t  kUdpHeaderBytes = 8;    // the chip puts the sender's address and port and the length before a datagram

    void                 AddCommand  (const IoEvent & event);
    void                 AddAnswer   (std::span<const Byte> datagram);
    static uint32_t      ReadNumber  (std::span<const Byte> bytes, size_t at, size_t count);
    static std::string   ReadName    (std::span<const Byte> message, size_t & at);

    std::array<std::wstring, kSocketCount>  m_endpoints;
    std::map<uint32_t, std::string>         m_names;    // by address
};
