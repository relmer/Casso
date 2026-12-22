#include "Pch.h"

#include "Seams/UdpServerByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::Open
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UdpServerByteStream::Open (
    IHostNetwork                          & network,
    std::shared_ptr<IHostNetwork>           owned,
    uint16_t                                port,
    std::unique_ptr<UdpServerByteStream>  & outStream)
{
    HRESULT                               hr     = S_OK;
    std::unique_ptr<UdpServerByteStream>  stream = std::make_unique<UdpServerByteStream>();
    HostEndpoint                          local  = { 0, port };



    stream->m_network = std::move (owned);

    hr = network.CreateSocket (HostSocketKind::Udp, stream->m_socket);
    CHR (hr);

    hr = stream->m_socket->Bind (local, false);
    CHR (hr);

    outStream = std::move (stream);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::~UdpServerByteStream
//
////////////////////////////////////////////////////////////////////////////////

UdpServerByteStream::~UdpServerByteStream()
{
    Close();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::Write
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UdpServerByteStream::Write (const Byte * data, size_t count)
{
    HRESULT                      hr    = S_OK;
    std::lock_guard<std::mutex>  guard (m_lock);



    CBRAEx (data != nullptr || count == 0, E_INVALIDARG);
    CBRAEx (count <= kDatagramMax, E_INVALIDARG);
    CBREx  (!m_closed && m_socket, HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE));
    BAIL_OUT_IF (!m_peer.has_value(), S_OK);

    hr = m_socket->SendTo (*m_peer, std::span<const Byte> (data, count));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::Read
//
//  The socket is polled every kPollMs until a datagram arrives, the timeout
//  passes, or the stream is closed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UdpServerByteStream::Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead)
{
    HRESULT   hr       = S_OK;
    uint64_t  deadline = GetTickMs() + timeoutMs;
    bool      waiting  = true;



    outRead = 0;

    CBRAEx (buffer != nullptr || capacity == 0, E_INVALIDARG);

    while (waiting)
    {
        hr = Drain();
        CHR (hr);

        {
            std::lock_guard<std::mutex>  guard (m_lock);

            waiting = m_received.empty() && !m_closed && GetTickMs() < deadline;

            while (!waiting && outRead < capacity && !m_received.empty())
            {
                buffer[outRead++] = m_received.front();
                m_received.pop_front();
            }
        }

        if (waiting)
        {
            Sleep (kPollMs);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::Drain
//
//  Every datagram pending on the socket. A connection reset is the port
//  unreachable reply to a datagram sent to a peer that has gone; it is no
//  failure of this socket, and the next datagram is read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UdpServerByteStream::Drain()
{
    HRESULT                           hr       = S_OK;
    std::lock_guard<std::mutex>       guard    (m_lock);
    std::array<Byte, kReceiveBuffer>  datagram = {};
    size_t                            received = 0;
    HostEndpoint                      from;
    bool                              more     = true;



    BAIL_OUT_IF (m_closed || !m_socket, S_OK);

    while (more)
    {
        hr = m_socket->ReceiveFrom (datagram, received, from);

        if (hr == HRESULT_FROM_WIN32 (WSAECONNRESET))
        {
            hr = S_OK;
            continue;
        }

        CHR (hr);

        more = received > 0;

        if (more)
        {
            m_peer = from;
            m_received.insert (m_received.end(), datagram.begin(), datagram.begin() + (ptrdiff_t) received);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::GetReadableCount
//
////////////////////////////////////////////////////////////////////////////////

size_t UdpServerByteStream::GetReadableCount()
{
    HRESULT  hr    = S_OK;
    size_t   count = 0;



    hr = Drain();
    IGNORE_RETURN_VALUE (hr, S_OK);

    {
        std::lock_guard<std::mutex>  guard (m_lock);

        count = m_received.size();
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::IsClosed
//
////////////////////////////////////////////////////////////////////////////////

bool UdpServerByteStream::IsClosed() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return m_closed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::Close
//
////////////////////////////////////////////////////////////////////////////////

void UdpServerByteStream::Close()
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_closed = true;
    m_socket.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UdpServerByteStream::TryGetPeer
//
////////////////////////////////////////////////////////////////////////////////

bool UdpServerByteStream::TryGetPeer (HostEndpoint & outPeer) const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    if (m_peer.has_value())
    {
        outPeer = *m_peer;
    }

    return m_peer.has_value();
}
