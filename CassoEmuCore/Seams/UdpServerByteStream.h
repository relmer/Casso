#pragma once

#include "Pch.h"

#include "Seams/IByteStream.h"
#include "Seams/IHostNetwork.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream
//
//  IByteStream over a UDP socket bound to a port on this PC, as ADTPro's
//  server listens for its Ethernet client. The sender of each datagram
//  received becomes the peer, and its bytes are appended to the bytes Read
//  takes. Each write is one datagram to the peer, of at most kDatagramMax
//  bytes; a write before any datagram has arrived has no peer and is
//  dropped. The socket is bound without address reuse, so a port another
//  program has bound fails Open with WSAEADDRINUSE.
//
////////////////////////////////////////////////////////////////////////////////

class UdpServerByteStream : public IByteStream
{
public:
    //  The largest UDP payload in one Ethernet frame, the most ADTPro's
    //  Ethernet client takes in one datagram.
    static constexpr size_t  kDatagramMax = 1472;

    //  A stream on `network`'s socket bound to `port` on every address.
    //  `owned`, when set, is `network`, and is destroyed after the socket.
    static HRESULT  Open (IHostNetwork & network, std::shared_ptr<IHostNetwork> owned, uint16_t port, std::unique_ptr<UdpServerByteStream> & outStream);

    ~UdpServerByteStream() override;

    HRESULT  Write            (const Byte * data, size_t count) override;
    HRESULT  Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override;
    size_t   GetReadableCount () override;
    bool     IsClosed         () const override;
    void     Close            () override;

    //  The sender of the last datagram received; false before any.
    bool     TryGetPeer       (HostEndpoint & outPeer) const;

private:
    HRESULT  Drain ();

    static constexpr DWORD   kPollMs        = 1;
    static constexpr size_t  kReceiveBuffer = 2048;

    std::shared_ptr<IHostNetwork>  m_network;   // destroyed after m_socket
    std::unique_ptr<IHostSocket>   m_socket;
    mutable std::mutex             m_lock;
    std::deque<Byte>               m_received;
    std::optional<HostEndpoint>    m_peer;
    bool                           m_closed  = false;
};
