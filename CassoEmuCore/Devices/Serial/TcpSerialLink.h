#pragma once

#include "Pch.h"

#include "Devices/Serial/TelnetCodec.h"
#include "Seams/IHostNetwork.h"

class ListenGate;





////////////////////////////////////////////////////////////////////////////////
//
//  TcpSerialLink
//
//  One TCP connection for a serial attachment, over IHostNetwork's
//  non-blocking sockets, advanced only by Poll: a connect out, which looks
//  up the host first, or a listening port that takes one connection at a
//  time and closes any other at once, except that one arriving as the open
//  connection ends waits for it to end. Data to send is queued, up to
//  kOutgoingLimit bytes, and sent as the socket takes it. IsBacklogged is on
//  from kBacklogOn bytes until the queue is down to kBacklogOff, for the
//  caller to turn CTS off. Data received is read into a buffer of up to
//  kInboundLimit bytes, so a close is seen while the caller takes nothing,
//  and is passed on up to the caller's limit; beyond the buffer, the rest
//  waits in the PC's socket buffer. With Telnet on, both directions go
//  through a TelnetCodec, and its replies to the remote end's negotiation
//  are sent with the data.
//
//  A port Windows Firewall would block is not opened, as Windows prompts
//  the user when a program listens on one. The link is then deferred, and the caller
//  calls Listen again once IsListenDue is true. A 127.x.x.x address has no
//  prompt, and is always opened.
//
//  Emulation thread only.
//
////////////////////////////////////////////////////////////////////////////////

class TcpSerialLink
{
public:
    enum class State
    {
        Idle,
        LookingUp,
        Connecting,
        Connected,
    };

    //  What one poll did. A connection opens as isConnected when this end
    //  connected out and as isAccepted when it came in; isFailed is a connect
    //  that did not open, the lookup's failure when isLookupFailure; isClosed
    //  is an open connection that ended. isBusy is any byte sent or received.
    struct PollResult
    {
        bool     isConnected     = false;
        bool     isAccepted      = false;
        bool     isFailed        = false;
        bool     isLookupFailure = false;
        bool     isClosed        = false;
        bool     isBusy          = false;
        HRESULT  failure         = S_OK;
    };

    static constexpr size_t  kInboundLimit  = 4096;
    static constexpr size_t  kOutgoingLimit = 4096;
    static constexpr size_t  kBacklogOn     = 3072;
    static constexpr size_t  kBacklogOff    = 1024;

    explicit TcpSerialLink (IHostNetwork * network) : m_network (network) {}

    void     SetTelnet      (bool isOn) { m_isTelnet = isOn; }
    void     SetListenGate  (const ListenGate * gate) { m_gate = gate; }
    HRESULT  Connect        (const std::string & host, uint16_t port);
    HRESULT  Listen         (uint32_t address, uint16_t port);
    void     StopListening  ();
    void     Close          ();
    void     Send           (std::span<const Byte> data);
    void     Poll           (size_t receiveLimit, std::vector<Byte> & outData, PollResult & outResult);
    void     DiscardInbound ();

    State                GetState        () const { return m_state; }
    bool                 IsConnected     () const { return m_state == State::Connected; }
    bool                 IsListening     () const { return m_listener != nullptr; }
    bool                 HasRemoteClosed () const { return m_hasRemoteClosed; }

    //  The port deferred for the firewall, 0 for none, and whether the
    //  firewall was read again since.
    uint16_t             GetDeferredPort () const { return m_deferredPort; }
    bool                 IsListenDue     () const;

    bool                 IsBacklogged    () const { return m_isBacklogged; }
    const std::string  & GetPeer         () const { return m_peer; }

    //  The connection in words: "connected to 127.0.0.1:7066".
    std::string          GetDescription  () const;

private:
    static constexpr size_t    kReadChunk       = 512;
    static constexpr uint32_t  kLoopbackNetwork = 127;      // the first of an IPv4 address's four numbers
    static constexpr int       kNetworkShift    = 24;

    static std::string  FormatEndpoint (const HostEndpoint & endpoint);

    void  PollLookup     (PollResult & outResult);
    void  PollConnect    (PollResult & outResult);
    void  PollListener   (PollResult & outResult);
    void  PollReceive    (size_t receiveLimit, std::vector<Byte> & outData, PollResult & outResult);
    void  ReadInbound    (PollResult & outResult);
    void  PollSend       (PollResult & outResult);
    void  UpdateBacklog  ();
    bool  IsEnding       (const PollResult & result) const;
    void  OpenConnection (std::unique_ptr<IHostSocket> socket, const std::string & peer);
    void  Fail           (HRESULT hr, bool isLookup, PollResult & outResult);
    void  EndConnection  (PollResult & outResult);

    IHostNetwork                      * m_network         = nullptr;
    const ListenGate                  * m_gate            = nullptr;
    uint16_t                            m_deferredPort    = 0;
    uint32_t                            m_gateVersion     = 0;      // the gate's version when the port was deferred
    State                               m_state           = State::Idle;
    std::unique_ptr<IHostNameLookup>    m_lookup;
    std::unique_ptr<IHostSocket>        m_socket;
    std::unique_ptr<IHostSocket>        m_listener;
    std::string                         m_host;
    uint16_t                            m_port            = 0;
    std::string                         m_peer;
    bool                                m_isTelnet        = false;
    TelnetCodec                         m_telnet;
    std::vector<Byte>                   m_outgoing;
    std::vector<Byte>                   m_inbound;
    bool                                m_hasRemoteClosed = false;
    bool                                m_isReadPending   = false;  // the last read may have left data, or a close, in the socket
    bool                                m_isBacklogged    = false;
};
