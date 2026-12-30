#pragma once

#include "Pch.h"

#include "Seams/IHostFirewall.h"

class AciaBridgeEndpoint;
class AciaPrinterEndpoint;
class IAciaEndpoint;
class IByteStream;
class IHostNetwork;
class IHostSerialPorts;
class ISerialChannel;
class ListenGate;
class PrinterByteRing;
class PrinterCard;
class SscSwitches;
class RunningCassoRegistry;
class SerialLinkReports;
class SerialTrafficLog;
struct MachineConfig;
struct MachineRefs;
struct SerialPortDevice;
class SuperSerialCard;
class TcpSerialLink;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors
//
//  The machine's serial connectors and parallel cards, and what is plugged
//  into each: a loopback plug, a file, TCP, a modem, a COM port, or the
//  ImageWriter II. Any number of connectors can have the printer, and all of
//  them print to the one printout.
//
////////////////////////////////////////////////////////////////////////////////

class MachineConnectors
{
public:
    static constexpr int  kPortCount = 7;

    using ParallelCards = std::array<PrinterCard *, kPortCount + 1>;

    //  What the serial attachments reach on the PC, and where they report
    //  problems. A null network or serial port list leaves those attachments
    //  with no PC connectivity, which they report; a null traffic log
    //  captures nothing. With a null gate every port is opened.
    struct HostServices
    {
        IHostNetwork      * network     = nullptr;
        IHostSerialPorts  * serialPorts = nullptr;
        SerialTrafficLog  * trafficLog  = nullptr;
        const ListenGate  * listenGate  = nullptr;
    };

    MachineConnectors (MachineRefs & refs, PrinterByteRing & printerRing, const MachineConfig & config, SerialLinkReports & reports);
    ~MachineConnectors ();

    MachineConnectors (const MachineConnectors &)             = delete;
    MachineConnectors & operator= (const MachineConnectors &) = delete;

    void  SetHostServices (const HostServices & services) { m_services = services; }

    //  The serial ports, by number: a //c's built-in ports 1 and 2, or a
    //  Super Serial Card's slot.
    //
    //  ConnectSerialPort plugs a port's device in while the machine runs, as
    //  a cable is: the old device's connection is closed first, so a TCP port
    //  can be opened again at once. The device is a SerialPortDevice string,
    //  or one of the two file attachments, whose file is `path`. A port is
    //  empty when the new device is empty or cannot be attached. TCP, the
    //  modem and a COM port report problems in their connections to the
    //  machine's SerialLinkReports as they occur.
    //  Called on the CPU thread.
    void     SetSerialPort      (int port, ISerialChannel * channel, bool onCard = false);
    HRESULT  ConnectSerialPort  (int port, const std::string & device, const std::string & path = std::string());

    //  The text a port reports for a device ConnectSerialPort could not
    //  attach.
    static std::string  DescribeAttachmentFailure (const std::string & device, const std::string & path);

    //  The serial port whose connector listens on `tcpPort`, 0 for none, and
    //  whether a port is a Super Serial Card's. Called on the CPU thread.
    int   GetSerialPortOnTcp (uint16_t tcpPort) const;
    bool  IsSerialPortOnCard (int port) const;

    //  The TCP ports the serial attachments don't listen on because Windows
    //  Firewall would block them. PublishOpenedPorts publishes each of those
    //  that has opened since. Called on the CPU thread.
    std::vector<FirewallPort>  GetDeferredPorts   () const;
    void                       PublishOpenedPorts ();

    //  The parallel card in each slot, and the ImageWriter II attached to the
    //  card in `slot` or taken off it while the machine runs. Called on the
    //  CPU thread.
    void     SetParallelCard        (int slot, PrinterCard * card);
    HRESULT  ConnectParallelPrinter (int slot, bool attached);

    //  The Super Serial Card in each slot, or null.
    void               SetSerialCard (int slot, SuperSerialCard * card);
    SuperSerialCard  * GetSerialCard (int slot) const;

    HRESULT  AttachSerialStream     (int port, std::shared_ptr<IByteStream> stream, AciaBridgeEndpoint ** outBridge = nullptr);
    void     DetachSerialPorts      ();

    //  The switches of the Super Serial Card in `slot`, set while the machine
    //  runs. Called on the CPU thread.
    void     SetSerialCardSwitches  (int slot, const SscSwitches & switches);

    //  Called after a device goes on or off a connector and after the
    //  switches change, so that reverse execution takes a keyframe.
    using ChangeListener = std::function<void ()>;

    void     SetChangeListener      (ChangeListener listener) { m_onChange = std::move (listener); }

    //  Where a file for each port listening on TCP is written for Casso
    //  Explorer: written when the port starts listening, deleted when it is
    //  connected elsewhere or detached. With null, no file is written.
    void  SetRunningRegistry  (RunningCassoRegistry * registry) { m_runningRegistry = registry; }
    void  WithdrawSerialPorts ();

    //  The machine is live again at a point in the past: the connection on
    //  each port that listens on one of CassoLink's TCP ports is closed, so
    //  Casso Explorer connects again and starts its session over. Other
    //  connections stay open. True when there is such a port, so a boundary
    //  keyframe is due. Emulation thread.
    bool  DropCassoLinkConnections ();

    //  The bridges and the printer endpoint, after every instruction.
    void  Tick (Byte cycles) { if (m_hasTickedEndpoint) { TickEndpoints (cycles); } }

    const ParallelCards  & GetParallelCards () const noexcept { return m_parallelCards; }

private:
    //  An attachment that listens on TCP, null for none; and for a TCP
    //  attachment deferred for the firewall, what to publish once it opens.
    struct Listener
    {
        const TcpSerialLink  * link         = nullptr;
        uint16_t               tcpPort      = 0;
        uint32_t               address      = 0;
        bool                   isPublishDue = false;
    };

    //  Puts `endpoint` on the port in place of whatever was there, closing
    //  the old bridge's stream. `bridge` is the endpoint when it is one.
    void  InstallSerialEndpoint (int port, std::unique_ptr<IAciaEndpoint> endpoint, AciaBridgeEndpoint * bridge);

    //  The kinds of device ConnectSerialPort attaches: the ImageWriter II,
    //  a loopback plug or file, and TCP, the modem or a COM port.
    void     NotifyChange         () const;
    void     AttachSerialPrinter  (int port);
    HRESULT  AttachCardEndpoint   (int port, const std::string & device, const std::string & path);
    void     AttachHostLink       (int port, const SerialPortDevice & device);
    void     UpdatePrinterRing    ();
    void     TickEndpoints        (Byte cycles);
    void     UpdateHasTicked      ();
    void     PublishListeningPort (int port, const Listener & listener);

    //  "Serial port 2" or "Super Serial Card, slot 2", for reports.
    std::string  GetPortTitle (int port) const;

    MachineRefs           & m_refs;
    PrinterByteRing       & m_printerRing;
    const MachineConfig   & m_config;
    SerialLinkReports     & m_reports;
    HostServices            m_services;

    std::array<ISerialChannel *, kPortCount + 1>                  m_serialPorts     = {};
    std::array<std::unique_ptr<IAciaEndpoint>, kPortCount + 1>   m_serialEndpoints;
    std::array<AciaBridgeEndpoint *, kPortCount + 1>              m_serialBridges   = {};
    std::array<bool, kPortCount + 1>                              m_serialOnCard    = {};
    std::array<uint16_t, kPortCount + 1>                          m_serialTcpPorts  = {};   // each connector's TCP port, 0 for none
    std::array<Listener, kPortCount + 1>                          m_listeners       = {};

    //  The ImageWriter II's endpoint on each serial port that has the
    //  printer, ticked with the bridges.
    std::array<AciaPrinterEndpoint *, kPortCount + 1>             m_printerEndpoints = {};

    //  Whether any port has a bridge or a printer endpoint.
    bool                                                          m_hasTickedEndpoint = false;

    //  The parallel cards by slot, and whether each has the printer.
    ParallelCards                                                 m_parallelCards    = {};
    std::array<bool, kPortCount + 1>                              m_parallelPrinters = {};

    //  The Super Serial Cards by slot.
    std::array<SuperSerialCard *, kPortCount + 1>                 m_serialCards      = {};

    RunningCassoRegistry  * m_runningRegistry = nullptr;
    ChangeListener          m_onChange;
};
