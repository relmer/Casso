#include "Pch.h"

#include "Devices/Network/W5100SocketBridge.h"
#include "CassoLink/LinkAnnouncement.h"
#include "Devices/Network/DhcpServer.h"
#include "Devices/Network/PacketCodec.h"
#include "Devices/Network/VirtualNetwork.h"
#include "Devices/Network/VirtualSubnet.h"
#include "Devices/Network/W5100.h"
#include "Net/ListenGate.h"

using R = W5100Registers;





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::~W5100SocketBridge
//
////////////////////////////////////////////////////////////////////////////////

W5100SocketBridge::~W5100SocketBridge() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnCommand
//
//  The chip has already applied its own part: OPEN set Sn_SR from the
//  protocol, CLOSE set SOCK_CLOSED, RECV moved Sn_RX_RD.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnCommand (
    int   socket,
    Byte  command)
{
    switch (command)
    {
        case R::kCmdOpen:
            OnOpen (socket);
            break;

        case R::kCmdListen:
            OnListen (socket);
            break;

        case R::kCmdConnect:
            OnConnect (socket);
            break;

        case R::kCmdDisconnect:
            OnDisconnect (socket);
            break;

        case R::kCmdClose:
            CloseSlot (socket);
            break;

        case R::kCmdSend:
        case R::kCmdSendMac:
            OnSend (socket);
            break;

        case R::kCmdRecv:
            PumpSocket (socket, m_now);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnReset
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnReset()
{
    CloseAll();
    m_failedListens.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::CloseAll
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::CloseAll()
{
    int  socket = 0;



    for (socket = 0; socket < kSocketCount; socket++)
    {
        CloseSlot (socket);
    }

    m_network.Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::Resync
//
//  The chip's sockets were restored from an earlier point, and the host's
//  sockets are from later: each is brought back in step with the chip.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::Resync (
    const ResumeTraffic  & traffic,
    uint64_t               now)
{
    int  socket = 0;



    for (socket = 0; socket < kSocketCount; socket++)
    {
        ResyncSocket (socket, traffic, now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::ResyncSocket
//
//  A host socket that matches the chip's socket, and didn't close after the
//  point, stays open. What it received after the point goes into the RX
//  buffer again, ahead of anything new; a connection the peer closed since
//  then reads as closed by the peer. The guest's bytes that were queued for
//  the host are queued again from the chip's TX buffer. A MACRAW socket's
//  virtual network returns to the point (VirtualNetwork::Rewind). A
//  connection the chip has and the host doesn't reads as reset by the peer;
//  a connect, a listen or a UDP socket starts again on the host.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::ResyncSocket (
    int                    socket,
    const ResumeTraffic  & traffic,
    uint64_t               now)
{
    Slot  & slot   = m_slots[socket];
    Byte    status = m_chip.GetSocketStatus (socket);



    if (IsInStep (socket) && !traffic.isClosedAfter[socket])
    {
        slot.resent.assign (traffic.received[socket].begin(), traffic.received[socket].end());
        slot.isCloseAfterResent = slot.phase == Phase::PeerClosed && status == R::kSockEstablished;

        if (slot.phase == Phase::Established || slot.phase == Phase::PeerClosed)
        {
            slot.txQueue.clear();
            slot.sendPending = false;

            if (m_chip.GetTxPending (socket) > 0)
            {
                SendTcp (socket);
            }
        }

        PumpResent (socket);
        return;
    }

    if (slot.phase == Phase::MacRaw && status == R::kSockMacRaw && !traffic.isClosedAfter[socket])
    {
        m_network.Rewind (traffic.toGuest, traffic.firstToGuestAfter, traffic.fromGuest, traffic.firstFromGuestAfter, now);
        return;
    }

    CloseSlot (socket);

    switch (status)
    {
        case R::kSockClosed:
        case R::kSockInit:
            break;

        case R::kSockSynSent:
            m_chip.SetSocketStatus (socket, R::kSockInit);
            OnConnect (socket);
            break;

        case R::kSockListen:
            m_chip.SetSocketStatus (socket, R::kSockInit);
            OnListen (socket);
            break;

        case R::kSockUdp:
        case R::kSockMacRaw:
            OnOpen (socket);
            break;

        default:
            Fail (socket, R::kSnIrDisconnect);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpResent
//
//  The blocks a resume put back, each whole once the RX buffer has room for
//  it. Returns true once none is waiting.
//
////////////////////////////////////////////////////////////////////////////////

bool W5100SocketBridge::PumpResent (int socket)
{
    Slot  & slot = m_slots[socket];



    while (!slot.resent.empty() && m_chip.TryAppendRx (socket, slot.resent.front()))
    {
        slot.resent.pop_front();
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrReceive);
    }

    if (slot.resent.empty() && slot.isCloseAfterResent)
    {
        slot.isCloseAfterResent = false;

        m_chip.SetSocketStatus      (socket, R::kSockCloseWait);
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrDisconnect);
    }

    return slot.resent.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::IsInStep
//
//  The slot's phase is the one the chip's socket status follows from, at
//  the same endpoints. A MACRAW socket is never in step.
//
////////////////////////////////////////////////////////////////////////////////

bool W5100SocketBridge::IsInStep (int socket) const
{
    const Slot  & slot     = m_slots[socket];
    Byte          status   = m_chip.GetSocketStatus (socket);
    bool          isPhase  = false;
    bool          isSource = slot.sourcePort == m_chip.GetSourcePort (socket);
    bool          isPeer   = isSource && slot.destinationIp == m_chip.GetDestinationIp (socket) && slot.destinationPort == m_chip.GetDestinationPort (socket);



    switch (status)
    {
        case R::kSockClosed:
        case R::kSockInit:
            isPhase = slot.phase == Phase::Idle;
            break;

        case R::kSockSynSent:
            isPhase = slot.phase == Phase::Connecting && isPeer;
            break;

        case R::kSockListen:
            isPhase = slot.phase == Phase::Listening && isSource;
            break;

        case R::kSockEstablished:
            isPhase = (slot.phase == Phase::Established || slot.phase == Phase::PeerClosed) && isPeer;
            break;

        case R::kSockCloseWait:
            isPhase = slot.phase == Phase::PeerClosed && isPeer;
            break;

        case R::kSockUdp:
            isPhase = slot.phase == Phase::Udp && isSource;
            break;

        default:
            break;
    }

    return isPhase;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::NoteEndpoints
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::NoteEndpoints (int socket)
{
    Slot  & slot = m_slots[socket];



    slot.sourcePort      = m_chip.GetSourcePort      (socket);
    slot.destinationIp   = m_chip.GetDestinationIp   (socket);
    slot.destinationPort = m_chip.GetDestinationPort (socket);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::CloseSlot
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::CloseSlot (int socket)
{
    if (m_slots[socket].phase == Phase::MacRaw)
    {
        m_network.Reset();
    }

    m_slots[socket] = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::GetInboundPorts
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::GetInboundPorts (std::vector<FirewallPort> & outPorts) const
{
    for (int socket = 0; socket < kSocketCount; socket++)
    {
        const Slot  & slot    = m_slots[(size_t) socket];
        bool          inbound = slot.hostPort != 0 && (slot.phase == Phase::Listening || slot.phase == Phase::Udp);

        if (inbound)
        {
            outPorts.push_back (slot.phase == Phase::Udp ? FirewallPort { HostSocketKind::Udp, slot.hostPort } : GetListenRange (socket));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::GetFailedListens
//
////////////////////////////////////////////////////////////////////////////////

std::vector<W5100SocketBridge::ListenFailure> W5100SocketBridge::GetFailedListens() const
{
    std::vector<ListenFailure>  failures;



    for (const auto & [port, failure] : m_failedListens)
    {
        failures.push_back (failure);
    }

    return failures;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::GetDeferredPorts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FirewallPort> W5100SocketBridge::GetDeferredPorts() const
{
    std::vector<FirewallPort>  ports;



    for (int socket = 0; socket < kSocketCount; socket++)
    {
        const Slot  & slot = m_slots[(size_t) socket];

        if (slot.deferred)
        {
            ports.push_back (slot.phase == Phase::Udp ? FirewallPort { HostSocketKind::Udp, slot.hostPort } : GetListenRange (socket));
        }
    }

    return ports;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::GetMovedListens
//
////////////////////////////////////////////////////////////////////////////////

std::vector<W5100SocketBridge::MovedListen> W5100SocketBridge::GetMovedListens() const
{
    std::vector<MovedListen>  moved;



    for (int socket = 0; socket < kSocketCount; socket++)
    {
        const Slot  & slot  = m_slots[(size_t) socket];
        uint16_t      guest = m_chip.GetSourcePort (socket);
        bool          open  = slot.phase == Phase::Listening && slot.host != nullptr;

        if (open && slot.hostPort != guest)
        {
            moved.push_back ({ guest, slot.hostPort });
        }
    }

    return moved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::GetListenRange
//
//  The PC ports a listener can use: the guest's port and the ones after it.
//
////////////////////////////////////////////////////////////////////////////////

FirewallPort W5100SocketBridge::GetListenRange (int socket) const
{
    uint16_t  guest = m_chip.GetSourcePort (socket);
    uint32_t  last  = (std::min) ((uint32_t) guest + kListenPorts - 1, (uint32_t) 65535);



    return { HostSocketKind::Tcp, m_slots[(size_t) socket].hostPort, (uint16_t) last, guest };
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::IsDeferred
//
//  With LAN access off a listener binds 127.0.0.1, which the firewall does
//  not filter, so only a socket bound to the PC's addresses is deferred.
//
////////////////////////////////////////////////////////////////////////////////

bool W5100SocketBridge::IsDeferred (HostSocketKind protocol, uint16_t port) const
{
    return m_lanAccess && m_gate != nullptr && port != 0 && !m_gate->Admits (protocol, port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OpenDeferred
//
//  Each deferred socket whose port the gate now admits opens its PC socket. A
//  deferred listener is bound again as a listener the setting moved would be.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OpenDeferred()
{
    for (int socket = 0; socket < kSocketCount; socket++)
    {
        Slot  & slot = m_slots[(size_t) socket];
        bool    tcp  = slot.phase == Phase::Listening;

        if (!slot.deferred || IsDeferred (tcp ? HostSocketKind::Tcp : HostSocketKind::Udp, slot.hostPort))
        {
            continue;
        }

        slot.deferred = false;

        if (tcp)
        {
            Relisten (socket);
        }
        else
        {
            OpenUdp (socket);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OpenUdp
//
//  A UDP socket binds its source port on the PC when the PC has it free and
//  the firewall admits it. Otherwise it is left unbound, and the first send
//  binds it to a temporary port: an explicit bind to the any-address raises
//  a Windows Firewall prompt for a program with no rule, and an unbound
//  socket's send doesn't. With LAN access on, a port the firewall doesn't
//  admit is deferred before this, as other computers send to it.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OpenUdp (int socket)
{
    HRESULT   hr     = S_OK;
    Slot    & slot   = m_slots[(size_t) socket];
    uint16_t  port   = m_chip.GetSourcePort (socket);
    bool      admits = m_gate == nullptr || m_gate->Admits (HostSocketKind::Udp, port);
    HRESULT   bind   = E_FAIL;
    bool      bound  = false;



    hr = m_hostNetwork->CreateSocket (HostSocketKind::Udp, slot.host);
    CHR (hr);

    if (admits)
    {
        bind = slot.host->Bind ({ VirtualSubnet::kAnyIp, port }, true);
    }

    bound         = SUCCEEDED (bind);
    slot.hostPort = bound ? port : 0;

    if (!bound)
    {
        hr = slot.host->AllowBroadcast();
        CHR (hr);
    }

Error:
    if (FAILED (hr))
    {
        Fail (socket, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::DescribeListenFailure
//
//  A clash with the machine's serial connector is the one the user can fix in
//  Casso, so that case comes first: the link's boot disk listens on port 6502,
//  the port a serial connector is most often set to.
//
////////////////////////////////////////////////////////////////////////////////

std::string W5100SocketBridge::DescribeListenFailure (const ListenFailure & failure, int serialPort, bool onCard)
{
    std::string  text  = std::format ("The Uthernet II cannot listen on TCP port {}", failure.port);
    bool         inUse = failure.hr == HRESULT_FROM_WIN32 (WSAEADDRINUSE) || failure.hr == HRESULT_FROM_WIN32 (WSAEACCES);



    if (serialPort != 0 && onCard)
    {
        text += std::format (", because the Super Serial Card in slot {} is already using that port. Change the card's serial connector on the Slots tab in Machine configuration.", serialPort);
    }
    else if (serialPort != 0)
    {
        text += std::format (", because serial port {} is already using that port. Change that port's connector on the Ports tab in Machine configuration.", serialPort);
    }
    else if (inUse && failure.lastPort > failure.port)
    {
        text  = std::format ("The Uthernet II cannot listen on TCP port {} or any port after it up to {}, because other programs on this PC have them.", failure.port, failure.lastPort);
    }
    else if (inUse)
    {
        text += ", because another program on this PC has it.";
    }
    else
    {
        text += ".";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::DescribeMovedListen
//
////////////////////////////////////////////////////////////////////////////////

std::string W5100SocketBridge::DescribeMovedListen (const MovedListen & moved)
{
    return std::format ("The Uthernet II is listening on TCP port {}, because port {} is in use on this PC.", moved.hostPort, moved.guestPort);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::Fail
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::Fail (
    int   socket,
    Byte  interrupt)
{
    CloseSlot (socket);
    m_chip.SetSocketStatus (socket, R::kSockClosed);
    m_chip.RaiseSocketInterrupt (socket, interrupt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnOpen
//
//  Without a host network, or while its port is deferred, a UDP socket opens with
//  no host socket, so DHCP to the virtual server works.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnOpen (int socket)
{
    HRESULT   hr     = S_OK;
    Slot    & slot   = m_slots[socket];
    Byte      status = m_chip.GetSocketStatus (socket);
    uint16_t  port   = m_chip.GetSourcePort (socket);



    CloseSlot     (socket);
    NoteEndpoints (socket);

    if (status == R::kSockMacRaw)
    {
        slot.phase = Phase::MacRaw;
    }

    BAIL_OUT_IF (status != R::kSockUdp, S_OK);

    slot.phase = Phase::Udp;
    BAIL_OUT_IF (m_hostNetwork == nullptr, S_OK);

    slot.deferred     = IsDeferred (HostSocketKind::Udp, port);
    slot.hostPort = slot.deferred ? port : 0;
    BAIL_OUT_IF (slot.deferred, S_OK);

    OpenUdp (socket);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnConnect
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnConnect (int socket)
{
    HRESULT        hr     = S_OK;
    Slot         & slot   = m_slots[socket];
    HostEndpoint   remote = { VirtualSubnet::GuestToHost (m_chip.GetDestinationIp (socket)), m_chip.GetDestinationPort (socket) };
    Byte           status = m_chip.GetSocketStatus (socket);



    BAIL_OUT_IF (status != R::kSockInit, S_OK);
    CBR (m_hostNetwork != nullptr);

    hr = m_hostNetwork->CreateSocket (HostSocketKind::Tcp, slot.host);
    CHR (hr);

    hr = slot.host->Connect (remote);
    CHR (hr);

    slot.phase = Phase::Connecting;
    NoteEndpoints (socket);
    m_chip.SetSocketStatus (socket, R::kSockSynSent);

Error:
    if (FAILED (hr))
    {
        Fail (socket, R::kSnIrTimeout);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnListen
//
//  Loopback only unless LAN access is on. When every port the listener can
//  use fails, the socket closes with TIMEOUT rather than appearing to listen.
//  A deferred port listens on the guest's side with nothing behind it until
//  the gate admits it.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnListen (int socket)
{
    HRESULT  hr     = S_OK;
    Byte     status = m_chip.GetSocketStatus (socket);



    BAIL_OUT_IF (status != R::kSockInit, S_OK);
    CBR (m_hostNetwork != nullptr);

    hr = BindListener (socket);
    CHR (hr);

    m_slots[socket].phase = Phase::Listening;
    NoteEndpoints (socket);
    m_chip.SetSocketStatus (socket, R::kSockListen);

Error:
    if (FAILED (hr))
    {
        Fail (socket, R::kSnIrTimeout);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::BindListener
//
//  The guest's port first, then each port after it that the PC has in use,
//  up to kListenPorts. A port the gate does not admit is deferred, and no PC
//  socket is opened for it, so no Windows Firewall prompt appears. Any
//  failure other than a port in use ends the search.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT W5100SocketBridge::BindListener (int socket)
{
    HRESULT   hr      = S_OK;
    Slot    & slot    = m_slots[(size_t) socket];
    uint32_t  address = m_lanAccess ? VirtualSubnet::kAnyIp : VirtualSubnet::kLoopbackIp;
    uint16_t  guest   = m_chip.GetSourcePort (socket);
    uint32_t  last    = GetListenRange (socket).GetLastPort();
    uint32_t  port    = guest;
    bool      inUse   = true;



    for (port = guest; inUse && port <= last; port++)
    {
        slot.hostPort = (uint16_t) port;
        slot.deferred = IsDeferred (HostSocketKind::Tcp, slot.hostPort);
        BAIL_OUT_IF (slot.deferred, S_OK);

        hr = m_hostNetwork->CreateSocket (HostSocketKind::Tcp, slot.host);
        CHR (hr);

        hr = slot.host->Bind ({ address, slot.hostPort }, false);

        if (SUCCEEDED (hr))
        {
            hr = slot.host->Listen();
        }

        BAIL_OUT_IF (SUCCEEDED (hr), S_OK);

        slot.host.reset();
        inUse = hr == HRESULT_FROM_WIN32 (WSAEADDRINUSE) || hr == HRESULT_FROM_WIN32 (WSAEACCES);
    }

    m_failedListens[guest] = { guest, slot.hostPort, hr };
    slot.hostPort          = 0;

Error:
    if (SUCCEEDED (hr))
    {
        m_failedListens.erase (guest);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::SetLanAccess
//
//  A socket listening when LAN access changes is listening on the address
//  the old setting gave it, so it is bound again on the new one: the PC's
//  addresses with LAN access on, 127.0.0.1 with it off.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::SetLanAccess (bool lanAccess)
{
    bool  changed = lanAccess != m_lanAccess;



    m_lanAccess = lanAccess;

    for (int socket = 0; changed && socket < kSocketCount; socket++)
    {
        Slot  & slot = m_slots[(size_t) socket];

        if (slot.phase == Phase::Listening)
        {
            slot.deferred = false;
            Relisten (socket);
        }
        else if (slot.phase == Phase::Udp && slot.deferred && !IsDeferred (HostSocketKind::Udp, slot.hostPort))
        {
            slot.deferred = false;
            OpenUdp (socket);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::Relisten
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::Relisten (int socket)
{
    HRESULT   hr   = S_OK;
    Slot    & slot = m_slots[(size_t) socket];



    slot.host.reset();
    slot.deferred = false;

    CBR (m_hostNetwork != nullptr);

    hr = BindListener (socket);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        Fail (socket, R::kSnIrTimeout);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnDisconnect
//
//  Queued bytes the host accepts now are sent before the shutdown.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnDisconnect (int socket)
{
    HRESULT   hr        = S_OK;
    Slot    & slot      = m_slots[socket];
    bool      connected = slot.phase == Phase::Established || slot.phase == Phase::PeerClosed;



    if (connected)
    {
        PumpTcpTransfer (socket);
    }

    //  A failed send closes the slot, which releases its host socket.
    if (connected && slot.host != nullptr)
    {
        hr = slot.host->ShutdownSend();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    CloseSlot (socket);
    m_chip.SetSocketStatus (socket, R::kSockClosed);

    if (connected)
    {
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrDisconnect);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::OnSend
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::OnSend (int socket)
{
    switch (m_slots[socket].phase)
    {
        case Phase::Established:
        case Phase::PeerClosed:
            SendTcp (socket);
            break;

        case Phase::Udp:
            SendUdp (socket);
            break;

        case Phase::MacRaw:
            SendMacRaw (socket, m_now);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::SendTcp
//
//  Copies the bytes written since the last SEND onto the queue for the host
//  and sends what the host takes now. Sn_TX_RD advances as the host takes
//  bytes, which is what raises Sn_TX_FSR; SEND_OK follows once the queue is
//  empty.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::SendTcp (int socket)
{
    Slot               & slot    = m_slots[socket];
    size_t               pending = m_chip.GetTxPending (socket);
    size_t               queued  = slot.txQueue.size();
    std::vector<Byte>    fresh;



    if (pending > queued)
    {
        m_chip.CopyTx (socket, queued, pending - queued, fresh);
        slot.txQueue.insert (slot.txQueue.end(), fresh.begin(), fresh.end());
    }

    slot.sendPending = true;
    PumpTcpTransfer (socket);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::SendUdp
//
//  One SEND is one datagram. Port 67 is the virtual DHCP server; its reply
//  arrives from the gateway, port 67.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::SendUdp (int socket)
{
    HRESULT              hr       = S_OK;
    Slot               & slot     = m_slots[socket];
    size_t               pending  = m_chip.GetTxPending (socket);
    uint16_t             port     = m_chip.GetDestinationPort (socket);
    HostEndpoint         remote   = { VirtualSubnet::GuestToHost (m_chip.GetDestinationIp (socket)), port };
    std::vector<Byte>    payload;
    std::vector<Byte>    reply;



    m_chip.CopyTx (socket, 0, pending, payload);
    m_chip.CommitTx (socket, pending);

    if (port == DhcpServer::kServerPort)
    {
        reply = m_network.ProcessDhcp (payload);

        if (!reply.empty())
        {
            slot.udpPending.push_back ({ { VirtualSubnet::kLoopbackIp, DhcpServer::kServerPort }, std::move (reply) });
        }
    }
    else if (slot.host != nullptr)
    {
        //  With LAN access off a broadcast stays on the PC, so another PC
        //  doesn't list an Apple whose ports it can't reach.
        if (!m_lanAccess && VirtualSubnet::IsBroadcast (remote.ipv4))
        {
            remote.ipv4 = VirtualSubnet::kLoopbackIp;
        }

        RewriteAnnouncement (payload);

        hr = slot.host->SendTo (remote, payload);
        IGNORE_RETURN_VALUE (hr, S_OK);

        slot.udpPeers.insert (PackEndpoint (remote));
    }

    m_chip.RaiseSocketInterrupt (socket, R::kSnIrSendOk);
    PumpUdpReceive (socket);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::RewriteAnnouncement
//
//  A CassoLink announcement contains the port its program listens on. When
//  the PC moved that listener to a later port, the announcement gets the
//  PC's port, so Casso Explorer connects to this Casso and not to another
//  one on the guest's port.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::RewriteAnnouncement (std::vector<Byte> & payload) const
{
    LinkAnnouncement  announcement;



    if (!LinkAnnouncement::Parse (payload, announcement))
    {
        return;
    }

    for (int socket = 0; socket < kSocketCount; socket++)
    {
        const Slot  & slot     = m_slots[(size_t) socket];
        bool          listener = slot.phase == Phase::Listening && m_chip.GetSourcePort (socket) == announcement.port;

        if (listener && slot.hostPort != announcement.port)
        {
            LinkAnnouncement::SetPort (payload, slot.hostPort);
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::SendMacRaw
//
//  One SEND is one frame. Frames the virtual network produces at once, such
//  as an ARP reply, are in the RX buffer before this returns.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::SendMacRaw (
    int       socket,
    uint64_t  now)
{
    size_t             pending = m_chip.GetTxPending (socket);
    std::vector<Byte>  frame;



    m_chip.CopyTx (socket, 0, pending, frame);
    m_chip.CommitTx (socket, pending);

    m_network.OnGuestFrame (frame, now);

    m_chip.RaiseSocketInterrupt (socket, R::kSnIrSendOk);
    PumpMacRaw (socket);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::IsActive
//
////////////////////////////////////////////////////////////////////////////////

bool W5100SocketBridge::IsActive() const
{
    for (const Slot & slot : m_slots)
    {
        if (slot.phase != Phase::Idle)
        {
            return true;
        }
    }

    return m_network.IsActive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::Pump
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::Pump (uint64_t now)
{
    int  socket = 0;



    m_now = now;

    //  The verdicts may have changed, so a deferred socket may open now.
    if (m_gate != nullptr && m_gate->GetVersion() != m_gateVersion)
    {
        m_gateVersion = m_gate->GetVersion();
        OpenDeferred();
    }

    m_network.Pump (now, m_slots[0].phase == Phase::MacRaw);

    for (socket = 0; socket < kSocketCount; socket++)
    {
        PumpSocket (socket, now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpSocket
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpSocket (
    int       socket,
    uint64_t  now)
{
    (void) now;

    switch (m_slots[socket].phase)
    {
        case Phase::Connecting:
            PumpConnecting (socket);
            break;

        case Phase::Listening:
            PumpListening (socket);
            break;

        case Phase::Established:
            PumpTcpTransfer (socket);

            //  A failed send closes the slot, which releases its host socket.
            if (PumpResent (socket) && m_slots[socket].phase == Phase::Established)
            {
                PumpTcpReceive (socket);
            }

            break;

        case Phase::PeerClosed:
            PumpTcpTransfer (socket);
            PumpResent (socket);
            break;

        case Phase::Udp:
            if (PumpResent (socket))
            {
                PumpUdpReceive (socket);
            }

            break;

        case Phase::MacRaw:
            PumpMacRaw (socket);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpConnecting
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpConnecting (int socket)
{
    HRESULT              hr        = S_OK;
    Slot               & slot      = m_slots[socket];
    HostSocketReadiness  readiness;



    hr = slot.host->Poll (readiness);

    if (FAILED (hr) || readiness.failed)
    {
        Fail (socket, R::kSnIrTimeout);
        return;
    }

    if (readiness.writable)
    {
        slot.phase = Phase::Established;
        m_chip.SetSocketStatus (socket, R::kSockEstablished);
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrConnect);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpListening
//
//  The first connection takes the socket, as on the chip; the listener
//  closes with it.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpListening (int socket)
{
    HRESULT                        hr         = S_OK;
    Slot                         & slot       = m_slots[socket];
    std::unique_ptr<IHostSocket>   accepted;
    HostEndpoint                   peer;
    bool                           wouldBlock = false;



    //  A deferred listener has no PC socket to accept on.
    if (slot.host == nullptr)
    {
        return;
    }

    hr = slot.host->Accept (accepted, peer, wouldBlock);

    if (FAILED (hr) || wouldBlock)
    {
        return;
    }

    slot.host  = std::move (accepted);
    slot.phase = Phase::Established;

    m_chip.SetDestination (socket, VirtualSubnet::HostToGuest (peer.ipv4), peer.port);
    NoteEndpoints (socket);
    m_chip.SetSocketStatus (socket, R::kSockEstablished);
    m_chip.RaiseSocketInterrupt (socket, R::kSnIrConnect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpTcpTransfer
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpTcpTransfer (int socket)
{
    HRESULT   hr   = S_OK;
    Slot    & slot = m_slots[socket];
    size_t    sent = 0;



    if (!slot.txQueue.empty())
    {
        hr = slot.host->Send (slot.txQueue, sent);

        if (FAILED (hr))
        {
            Fail (socket, R::kSnIrTimeout);
            return;
        }

        slot.txQueue.erase (slot.txQueue.begin(), slot.txQueue.begin() + sent);
        m_chip.CommitTx (socket, sent);
    }

    if (slot.sendPending && slot.txQueue.empty())
    {
        slot.sendPending = false;
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrSendOk);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpTcpReceive
//
//  No more than the RX buffer has room for; the rest stays in the PC's
//  socket buffer, under TCP flow control, until the guest frees space with
//  RECV.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpTcpReceive (int socket)
{
    HRESULT   hr       = S_OK;
    Slot    & slot     = m_slots[socket];
    size_t    room     = m_chip.GetRxFree (socket);
    size_t    received = 0;
    bool      eof      = false;
    bool      appended = false;



    if (room == 0)
    {
        return;
    }

    m_buffer.resize (room);

    hr = slot.host->Receive (m_buffer, received, eof);

    if (FAILED (hr))
    {
        Fail (socket, R::kSnIrDisconnect);
        return;
    }

    if (received != 0)
    {
        appended = m_chip.TryAppendRx (socket, std::span<const Byte> (m_buffer).first (received));
        ASSERT (appended);
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrReceive);
    }

    if (eof)
    {
        slot.phase = Phase::PeerClosed;
        m_chip.SetSocketStatus (socket, R::kSockCloseWait);
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrDisconnect);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpUdpReceive
//
//  Datagrams wait, in order, for room in the RX buffer. Unless LAN access is
//  on, only datagrams from this PC or from a peer this socket has sent to
//  are delivered.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpUdpReceive (int socket)
{
    constexpr int   kMaxPerPump = 16;
    HRESULT         hr          = S_OK;
    Slot          & slot        = m_slots[socket];
    size_t          received    = 0;
    HostEndpoint    from;
    int             count       = 0;
    bool            allowed     = false;



    while (!slot.udpPending.empty() && TryDeliverDatagram (socket, slot.udpPending.front()))
    {
        slot.udpPending.pop_front();
    }

    if (!slot.udpPending.empty() || slot.host == nullptr)
    {
        return;
    }

    m_buffer.resize (kReceiveBuffer);

    for (count = 0; count < kMaxPerPump; count++)
    {
        hr = slot.host->ReceiveFrom (m_buffer, received, from);

        if (FAILED (hr) || received == 0)
        {
            break;
        }

        allowed = m_lanAccess || VirtualSubnet::IsLoopback (from.ipv4) || slot.udpPeers.contains (PackEndpoint (from));

        if (!allowed)
        {
            continue;
        }

        slot.udpPending.push_back ({ from, std::vector<Byte> (m_buffer.begin(), m_buffer.begin() + received) });

        if (!TryDeliverDatagram (socket, slot.udpPending.front()))
        {
            break;
        }

        slot.udpPending.pop_front();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::TryDeliverDatagram
//
//  The 8-byte header is the peer's address, port and payload length (the
//  datasheet's receive procedure reads that many bytes after the header).
//  A datagram larger than the whole buffer can never fit and is discarded,
//  which counts as delivered.
//
////////////////////////////////////////////////////////////////////////////////

bool W5100SocketBridge::TryDeliverDatagram (
    int               socket,
    const Datagram  & datagram)
{
    std::vector<Byte>  block (R::kUdpHeaderLength);
    size_t             total = R::kUdpHeaderLength + datagram.payload.size();
    bool               fits  = false;



    if (total > m_chip.GetRxBufferSize (socket))
    {
        return true;
    }

    PacketCodec::WriteU32 (block, 0, VirtualSubnet::HostToGuest (datagram.from.ipv4));
    PacketCodec::WriteU16 (block, 4, datagram.from.port);
    PacketCodec::WriteU16 (block, 6, (uint16_t) datagram.payload.size());
    block.insert (block.end(), datagram.payload.begin(), datagram.payload.end());

    fits = m_chip.TryAppendRx (socket, block);

    if (fits)
    {
        m_chip.RaiseSocketInterrupt (socket, R::kSnIrReceive);
    }

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PumpMacRaw
//
//  Frames from the virtual network, each behind a 2-byte length that counts
//  itself. With the MAC filter on, only frames for SHAR or broadcast pass.
//
////////////////////////////////////////////////////////////////////////////////

void W5100SocketBridge::PumpMacRaw (int socket)
{
    std::array<Byte, R::kMacLength>  shar    = {};
    bool                             filter  = (m_chip.GetSocketMode (socket) & R::kSnMrMacFilter) != 0;
    std::vector<Byte>                block;
    size_t                           total   = 0;
    bool                             match   = false;



    m_chip.GetSourceMac (shar);

    while (m_network.HasFrame())
    {
        const std::vector<Byte>  & frame = m_network.PeekFrame();

        total = R::kMacRawHeaderLength + frame.size();
        match = !filter
             || std::equal (shar.begin(), shar.end(), frame.begin())
             || std::equal (PacketCodec::kBroadcastMac.begin(), PacketCodec::kBroadcastMac.end(), frame.begin());

        if (match && total <= m_chip.GetRxBufferSize (socket))
        {
            if (total > m_chip.GetRxFree (socket))
            {
                break;
            }

            block.assign (R::kMacRawHeaderLength, 0);
            PacketCodec::WriteU16 (block, 0, (uint16_t) total);
            block.insert (block.end(), frame.begin(), frame.end());

            m_chip.TryAppendRx (socket, block);
            m_chip.RaiseSocketInterrupt (socket, R::kSnIrReceive);
        }

        m_network.PopFrame();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  W5100SocketBridge::PackEndpoint
//
////////////////////////////////////////////////////////////////////////////////

uint64_t W5100SocketBridge::PackEndpoint (const HostEndpoint & endpoint)
{
    return ((uint64_t) endpoint.ipv4 << 16) | endpoint.port;
}
