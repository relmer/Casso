#include "Pch.h"

#include "Devices/Serial/TcpSerialLink.h"
#include "Net/ListenGate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::Connect
//
//  Closes any connection and starts looking up the host; Poll connects once
//  the lookup is done.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TcpSerialLink::Connect (
    const std::string  & host,
    uint16_t             port)
{
    HRESULT  hr = S_OK;



    Close();

    CBREx (m_network != nullptr, E_NOT_VALID_STATE);

    hr = m_network->LookUpHost (host, m_lookup);
    CHR (hr);

    m_host  = host;
    m_port  = port;
    m_peer  = std::format ("{}:{}", host, port);
    m_state = State::LookingUp;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::Listen
//
//  A port another program has bound fails with WSAEADDRINUSE. A port the
//  firewall would block is deferred, which is not a failure.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TcpSerialLink::Listen (uint32_t address, uint16_t port)
{
    HRESULT                       hr         = S_OK;
    bool                          isLoopback = (address >> kNetworkShift) == kLoopbackNetwork;
    bool                          isBlocked  = m_gate != nullptr && !isLoopback && !m_gate->Admits (HostSocketKind::Tcp, port);
    std::unique_ptr<IHostSocket>  listener;



    StopListening();

    CBREx (m_network != nullptr, E_NOT_VALID_STATE);

    if (isBlocked)
    {
        m_deferredPort = port;
        m_gateVersion  = m_gate->GetVersion();
    }

    BAIL_OUT_IF (isBlocked, S_OK);

    hr = m_network->CreateSocket (HostSocketKind::Tcp, listener);
    CHR (hr);

    hr = listener->Bind ({ address, port }, false);
    CHR (hr);

    hr = listener->Listen();
    CHR (hr);

    m_listener = std::move (listener);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::IsListenDue
//
////////////////////////////////////////////////////////////////////////////////

bool TcpSerialLink::IsListenDue() const
{
    return m_deferredPort != 0 && m_gate->GetVersion() != m_gateVersion;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::GetDescription
//
////////////////////////////////////////////////////////////////////////////////

std::string TcpSerialLink::GetDescription() const
{
    switch (m_state)
    {
        case State::LookingUp:   return "looking up " + m_host;
        case State::Connecting:  return std::format ("connecting to {}:{}", m_host, m_port);
        case State::Connected:   return "connected to " + m_peer;
        default:                 return IsListening() ? "waiting for a connection" : "not connected";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::StopListening
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::StopListening()
{
    m_listener.reset();
    m_deferredPort = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::Close
//
//  Ends the connection or the connect under way; a listening port goes on
//  listening.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::Close()
{
    m_lookup.reset();
    m_socket.reset();
    m_outgoing.clear();
    m_inbound.clear();
    m_telnet.Reset();
    m_state           = State::Idle;
    m_hasRemoteClosed = false;
    m_isReadPending   = false;
    m_isBacklogged    = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::Send
//
//  Queued for the next poll; dropped when no connection is open, and when the
//  queue is full, which happens only when the caller sends while
//  IsBacklogged.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::Send (std::span<const Byte> data)
{
    size_t  room = (m_outgoing.size() < kOutgoingLimit) ? kOutgoingLimit - m_outgoing.size() : 0;



    if (m_state != State::Connected)
    {
        return;
    }

    data = data.first (std::min (data.size(), room));

    if (m_isTelnet)
    {
        m_telnet.Encode (data, m_outgoing);
    }
    else
    {
        m_outgoing.insert (m_outgoing.end(), data.begin(), data.end());
    }

    UpdateBacklog();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::UpdateBacklog
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::UpdateBacklog()
{
    size_t  limit = m_isBacklogged ? kBacklogOff + 1 : kBacklogOn;



    m_isBacklogged = m_outgoing.size() >= limit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::DiscardInbound
//
//  Drops the data read but not yet taken. After the remote end closes, the
//  next poll then ends the connection.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::DiscardInbound()
{
    m_inbound.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::Poll
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::Poll (
    size_t                receiveLimit,
    std::vector<Byte>   & outData,
    PollResult          & outResult)
{
    outResult = PollResult();

    switch (m_state)
    {
    case State::LookingUp:
        PollLookup (outResult);
        break;

    case State::Connecting:
        PollConnect (outResult);
        break;

    case State::Connected:
        PollReceive (receiveLimit, outData, outResult);
        break;

    case State::Idle:
        break;
    }

    PollListener (outResult);
    PollSend (outResult);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::PollLookup
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::PollLookup (PollResult & outResult)
{
    HRESULT   hr     = S_OK;
    HRESULT   result = S_OK;
    uint32_t  ipv4   = 0;
    bool      isDone = m_lookup->TryGetResult (result, ipv4);



    BAIL_OUT_IF (!isDone, S_OK);

    m_lookup.reset();
    CHRF (result, Fail (result, true, outResult));

    hr = m_network->CreateSocket (HostSocketKind::Tcp, m_socket);
    CHRF (hr, Fail (hr, false, outResult));

    hr = m_socket->Connect ({ ipv4, m_port });
    CHRF (hr, Fail (hr, false, outResult));

    m_state = State::Connecting;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::PollConnect
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::PollConnect (PollResult & outResult)
{
    HRESULT              hr        = S_OK;
    HostSocketReadiness  readiness = {};



    hr = m_socket->Poll (readiness);
    CHRF (hr, Fail (hr, false, outResult));

    CBRF (!readiness.failed, Fail (HRESULT_FROM_WIN32 (WSAECONNREFUSED), false, outResult));
    BAIL_OUT_IF (!readiness.writable, S_OK);

    m_state               = State::Connected;
    outResult.isConnected = true;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::PollListener
//
//  A connection arriving while none is open is taken; any other is closed at
//  once, including one arriving while this end is connecting out. While the
//  open connection may be ending, an arriving one is not accepted yet, so a
//  program that disconnects and connects again is taken once the old
//  connection has ended. For the same reason, any after the one taken wait
//  for the next poll, when that one's socket has been read.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::PollListener (PollResult & outResult)
{
    HRESULT                       hr         = S_OK;
    std::unique_ptr<IHostSocket>  accepted;
    HostEndpoint                  peer;
    bool                          wouldBlock = false;
    bool                          isEnding   = IsEnding (outResult);



    BAIL_OUT_IF (m_listener == nullptr, S_OK);
    BAIL_OUT_IF (isEnding,              S_OK);

    for (;;)
    {
        accepted.reset();

        hr = m_listener->Accept (accepted, peer, wouldBlock);
        CHR (hr);

        if (wouldBlock || accepted == nullptr)
        {
            break;
        }

        if (m_state == State::Idle)
        {
            OpenConnection (std::move (accepted), FormatEndpoint (peer));
            outResult.isAccepted = true;
            break;
        }
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::IsEnding
//
//  The connection closed in this poll or closes once its data is taken, or
//  its socket may have a close that is not read yet.
//
////////////////////////////////////////////////////////////////////////////////

bool TcpSerialLink::IsEnding (const PollResult & result) const
{
    return result.isClosed || m_hasRemoteClosed || m_isReadPending;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::PollReceive
//
//  Passes up to the limit from the inbound buffer. An orderly close or an
//  error ends the connection once the bytes before it are taken.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::PollReceive (
    size_t                receiveLimit,
    std::vector<Byte>   & outData,
    PollResult          & outResult)
{
    size_t  count = 0;



    ReadInbound (outResult);

    count = std::min (receiveLimit, m_inbound.size());

    if (count != 0)
    {
        outData.insert (outData.end(), m_inbound.begin(), m_inbound.begin() + count);
        m_inbound.erase (m_inbound.begin(), m_inbound.begin() + count);
        outResult.isBusy = true;
    }

    if (m_hasRemoteClosed && m_inbound.empty())
    {
        EndConnection (outResult);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::ReadInbound
//
//  Reads what fits in the inbound buffer. With Telnet on, the data is
//  decoded as it is read, and the replies are queued to send; nothing is read
//  while there is no room to queue them.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::ReadInbound (PollResult & outResult)
{
    HRESULT                       hr       = S_OK;
    std::array<Byte, kReadChunk>  buffer   = {};
    size_t                        received = 0;
    bool                          isEof    = false;
    size_t                        room     = (m_inbound.size() < kInboundLimit) ? kInboundLimit - m_inbound.size() : 0;
    size_t                        wanted   = std::min (room, buffer.size());
    std::vector<Byte>             replies;



    if (m_isTelnet && m_outgoing.size() >= kOutgoingLimit)
    {
        wanted = 0;
    }

    m_isReadPending = wanted == 0;

    BAIL_OUT_IF (m_hasRemoteClosed || wanted == 0, S_OK);

    hr = m_socket->Receive (std::span<Byte> (buffer.data(), wanted), received, isEof);
    CHRF (hr,     m_hasRemoteClosed = true);
    CBRF (!isEof, m_hasRemoteClosed = true);

    BAIL_OUT_IF (received == 0, S_OK);

    m_isReadPending  = true;
    outResult.isBusy = true;

    if (m_isTelnet)
    {
        m_telnet.Decode (std::span<const Byte> (buffer.data(), received), m_inbound, replies);
        m_outgoing.insert (m_outgoing.end(), replies.begin(), replies.end());
        UpdateBacklog();
    }
    else
    {
        m_inbound.insert (m_inbound.end(), buffer.begin(), buffer.begin() + received);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::PollSend
//
//  A failed send means the remote end is gone. Data received before then is
//  passed on first, as when the remote end closes.
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::PollSend (PollResult & outResult)
{
    HRESULT  hr        = S_OK;
    size_t   sent      = 0;
    bool     isWaiting = m_state == State::Connected && !m_outgoing.empty();



    BAIL_OUT_IF (!isWaiting, S_OK);

    hr = m_socket->Send (m_outgoing, sent);
    CHR (hr);

    m_outgoing.erase (m_outgoing.begin(), m_outgoing.begin() + sent);
    UpdateBacklog();
    outResult.isBusy = outResult.isBusy || sent != 0;

Error:
    if (FAILED (hr))
    {
        m_outgoing.clear();
        UpdateBacklog();
        m_hasRemoteClosed = true;

        if (m_inbound.empty())
        {
            EndConnection (outResult);
        }
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::OpenConnection
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::OpenConnection (
    std::unique_ptr<IHostSocket>    socket,
    const std::string             & peer)
{
    m_socket          = std::move (socket);
    m_peer            = peer;
    m_state           = State::Connected;
    m_hasRemoteClosed = false;
    m_isReadPending   = false;
    m_isBacklogged    = false;
    m_outgoing.clear();
    m_inbound.clear();
    m_telnet.Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::Fail
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::Fail (
    HRESULT        hr,
    bool           isLookup,
    PollResult   & outResult)
{
    Close();

    outResult.isFailed        = true;
    outResult.isLookupFailure = isLookup;
    outResult.failure         = hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::EndConnection
//
////////////////////////////////////////////////////////////////////////////////

void TcpSerialLink::EndConnection (PollResult & outResult)
{
    Close();

    outResult.isClosed = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink::FormatEndpoint
//
////////////////////////////////////////////////////////////////////////////////

std::string TcpSerialLink::FormatEndpoint (const HostEndpoint & endpoint)
{
    constexpr int  kOctetBits = 8;
    constexpr int  kOctets    = 4;
    std::string    address;
    int            i          = 0;



    for (i = kOctets - 1; i >= 0; i--)
    {
        address += std::format ("{}{}", (Byte) (endpoint.ipv4 >> (i * kOctetBits)), (i > 0) ? "." : "");
    }

    return std::format ("{}:{}", address, endpoint.port);
}