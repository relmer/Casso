#pragma once

#include "Pch.h"

#include "Devices/IAciaEndpoint.h"
#include "Devices/Serial/TcpSerialLink.h"

class ISerialChannel;
class IHostNetwork;
class SerialLinkReports;





////////////////////////////////////////////////////////////////////////////////
//
//  AciaTcpEndpoint
//
//  A serial port attached to TCP: connected out to a host and port, or listening on
//  a port for one connection at a time. DCD and DSR are on while a
//  connection is open. CTS is off only while the data waiting to be sent is
//  backlogged, as when the far end stops reading. A connect out that fails,
//  or a connection the far end closes, starts again every kRetrySeconds of
//  emulated time, as a cable plugged back in.
//
//  What is received is read from the PC no faster than the port takes it:
//  at most kReceiveQueueLimit bytes wait in the chip, and the rest wait in
//  the PC's socket buffer. Problems go to the machine's SerialLinkReports
//  under the port's title.
//
////////////////////////////////////////////////////////////////////////////////

class AciaTcpEndpoint : public IAciaEndpoint
{
public:
    struct Settings
    {
        std::string  host;
        int          port          = 0;
        bool         isListen      = false;
        bool         isTelnet      = false;
        uint32_t     listenAddress = 0;     // in host byte order, 0 for every address
    };

    static constexpr size_t    kReceiveQueueLimit = 64;
    static constexpr uint32_t  kRetrySeconds      = 5;

    AciaTcpEndpoint (ISerialChannel     & channel,
                     IHostNetwork       * network,
                     SerialLinkReports  & reports,
                     std::string          portTitle,
                     Settings             settings);

    void  OnByteTransmitted (Byte value) override;
    void  OnAttached        () override;
    bool  IsHostLink        () const override { return true; }
    bool  Poll              (uint64_t cycles) override;
    void  DropConnection    () override;

    std::string  GetDescription () const override { return "TCP, " + m_link.GetDescription(); }

    //  Set before the chip attaches the endpoint, which is when it listens.
    void  SetListenGate (const ListenGate * gate) { m_link.SetListenGate (gate); }

    const TcpSerialLink &  GetLink () const { return m_link; }

private:
    static constexpr int  kMaxPort = 65535;

    void  StartConnect   ();
    void  StartListening ();
    void  OnLinkEvents   (const TcpSerialLink::PollResult & result, uint64_t cycles);
    void  Report         (const std::string & text);
    void  ReportFailure  (const TcpSerialLink::PollResult & result);

    ISerialChannel     & m_channel;
    IHostNetwork       * m_network        = nullptr;
    SerialLinkReports  & m_reports;
    std::string          m_portTitle;
    Settings             m_settings;
    TcpSerialLink        m_link;
    bool                 m_isUsable       = false;  // the settings are valid and the network present
    uint64_t             m_retryAt        = 0;      // the elapsed cycle count at which to connect again; 0 for none
    std::vector<Byte>    m_received;
};
