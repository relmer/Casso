#include "Pch.h"

#include "CassoLink/RunningCassoRegistry.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Devices/AciaByteSourceEndpoint.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/ISerialChannel.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Devices/Serial/AciaComPortEndpoint.h"
#include "Devices/Serial/AciaModemEndpoint.h"
#include "Devices/Serial/AciaTcpEndpoint.h"
#include "Devices/Serial/SerialLinkReports.h"
#include "Devices/SerialPortDevice.h"
#include "Devices/SerialTrafficLog.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStream.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineConnectors.h"
#include "Shell/MachineRefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::MachineConnectors
//
////////////////////////////////////////////////////////////////////////////////

MachineConnectors::MachineConnectors (MachineRefs & refs, PrinterByteRing & printerRing, const MachineConfig & config, SerialLinkReports & reports) :
    m_refs        (refs),
    m_printerRing (printerRing),
    m_config      (config),
    m_reports     (reports)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::~MachineConnectors
//
////////////////////////////////////////////////////////////////////////////////

MachineConnectors::~MachineConnectors() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::SetSerialPort
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::SetSerialPort (int port, ISerialChannel * channel, bool onCard)
{
    SerialTrafficLog  * log = m_services.trafficLog;



    if (port >= 1 && port <= kPortCount)
    {
        m_serialPorts[(size_t) port]  = channel;
        m_serialOnCard[(size_t) port] = onCard;
    }

    if (channel != nullptr && log != nullptr && port >= 1 && port <= kPortCount)
    {
        channel->SetTrafficLog ([log, port] (bool fromGuest, Byte value, uint64_t cycle)
        {
            log->Append (port, fromGuest, value, cycle);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::ConnectSerialPort
//
//  The port's old device is taken off before the new one is attached, so
//  after a device that fails, the port has nothing plugged in. An empty
//  device is nothing. A built-in port's failure is posted to the machine's
//  SerialLinkReports; a card's is reported by the caller through the card.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::ConnectSerialPort (int port, const std::string & device, const std::string & path)
{
    HRESULT           hr      = S_OK;
    bool              known   = port >= 1 && port <= kPortCount;
    ISerialChannel  * channel = known ? m_serialPorts[(size_t) port] : nullptr;
    bool              isFile  = device == kpszSerialFileOut || device == kpszSerialFileIn;
    SerialPortDevice  parsed;



    CBRAEx (known, E_INVALIDARG);
    CBREx (channel != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    InstallSerialEndpoint (port, nullptr, nullptr);

    if (m_runningRegistry != nullptr)
    {
        m_runningRegistry->Withdraw (GetCurrentProcessId(), port);
    }

    m_reports.Post (GetPortTitle (port), std::string());

    if (isFile)
    {
        hr = AttachCardEndpoint (port, device, path);
        CHR (hr);
    }
    else
    {
        hr = SerialPortDevice::Parse (device, parsed);
        CHR (hr);
    }

    switch (isFile ? SerialPortDevice::Kind::None : parsed.kind)
    {
        case SerialPortDevice::Kind::Loopback:
            hr = AttachCardEndpoint (port, kpszSerialLoopback, path);
            CHR (hr);
            break;

        case SerialPortDevice::Kind::Printer:
            AttachSerialPrinter (port);
            break;

        case SerialPortDevice::Kind::Tcp:
        case SerialPortDevice::Kind::Modem:
        case SerialPortDevice::Kind::Com:
            AttachHostLink (port, parsed);
            break;

        default:
            break;
    }

Error:
    if (FAILED (hr) && channel != nullptr && !m_serialOnCard[(size_t) port])
    {
        m_reports.Post (GetPortTitle (port), DescribeAttachmentFailure (device, path));
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachCardEndpoint
//
//  A card connector's loopback plug, or a file that receives what the card
//  sends, or a file whose bytes are sent into the card.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::AttachCardEndpoint (int port, const std::string & device, const std::string & path)
{
    HRESULT                                  hr      = S_OK;
    ISerialChannel                         * channel = m_serialPorts[(size_t) port];
    std::unique_ptr<AciaFileEndpoint>        fileOut;
    std::unique_ptr<AciaByteSourceEndpoint>  fileIn;
    AciaByteSourceEndpoint                 * source  = nullptr;
    std::vector<Byte>                        bytes;



    if (device == kpszSerialLoopback)
    {
        InstallSerialEndpoint (port, std::make_unique<AciaLoopbackEndpoint> (channel), nullptr);
    }
    else if (device == kpszSerialFileOut)
    {
        fileOut = std::make_unique<AciaFileEndpoint>();

        hr = fileOut->Open (path);
        CHR (hr);

        InstallSerialEndpoint (port, std::move (fileOut), nullptr);
    }
    else
    {
        hr = MachineBuilder::ReadRomFileBytes (path, bytes);
        CHR (hr);

        fileIn = std::make_unique<AciaByteSourceEndpoint> (channel, std::move (bytes));
        source = fileIn.get();

        InstallSerialEndpoint (port, std::move (fileIn), nullptr);
        source->Start();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::DescribeAttachmentFailure
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineConnectors::DescribeAttachmentFailure (const std::string & device, const std::string & path)
{
    std::string  text;
    bool         isFile = device == kpszSerialFileIn || device == kpszSerialFileOut;



    if (isFile && path.empty())
    {
        text = "No file is selected for the serial connector.";
    }
    else if (device == kpszSerialFileIn)
    {
        text = "Cannot read " + path + " for the serial connector.";
    }
    else if (device == kpszSerialFileOut)
    {
        text = "Cannot open " + path + " for the serial connector.";
    }
    else
    {
        text = "Unknown serial attachment \"" + device + "\".";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::GetSerialPortOnTcp
//
////////////////////////////////////////////////////////////////////////////////

int MachineConnectors::GetSerialPortOnTcp (uint16_t tcpPort) const
{
    int  found = 0;



    for (int port = 1; port <= kPortCount && found == 0 && tcpPort != 0; port++)
    {
        if (m_serialTcpPorts[(size_t) port] == tcpPort)
        {
            found = port;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::IsSerialPortOnCard
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConnectors::IsSerialPortOnCard (int port) const
{
    return port >= 1 && port <= kPortCount && m_serialOnCard[(size_t) port];
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::SetParallelCard
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::SetParallelCard (int slot, PrinterCard * card)
{
    if (slot >= 1 && slot <= kPortCount)
    {
        m_parallelCards[(size_t) slot] = card;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::SetSerialCard
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::SetSerialCard (int slot, SuperSerialCard * card)
{
    if (slot >= 1 && slot <= kPortCount)
    {
        m_serialCards[(size_t) slot] = card;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::GetSerialCard
//
////////////////////////////////////////////////////////////////////////////////

SuperSerialCard * MachineConnectors::GetSerialCard (int slot) const
{
    return (slot >= 1 && slot <= kPortCount) ? m_serialCards[(size_t) slot] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::ConnectParallelPrinter
//
//  Bytes in the ring when the printer comes off the card are printed; the
//  ring is the host's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::ConnectParallelPrinter (int slot, bool attached)
{
    HRESULT        hr    = S_OK;
    bool           known = slot >= 1 && slot <= kPortCount;
    PrinterCard  * card  = known ? m_parallelCards[(size_t) slot] : nullptr;



    CBRAEx (known, E_INVALIDARG);
    CBREx (card != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    card->SetByteRing (attached ? &m_printerRing : nullptr);
    m_parallelPrinters[(size_t) slot] = attached;

    UpdatePrinterRing();

    NotifyChange();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::SetSerialCardSwitches
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::SetSerialCardSwitches (int slot, const SscSwitches & switches)
{
    SuperSerialCard  * card = GetSerialCard (slot);



    if (card != nullptr)
    {
        card->SetSwitches (switches);
        NotifyChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::NotifyChange
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::NotifyChange() const
{
    if (m_onChange)
    {
        m_onChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachSerialPrinter
//
//  Each port with the printer has an endpoint, and every endpoint writes to
//  the one ring. The printer starts ready, so its lines are raised here: a
//  modem or a TCP link before it can have left them low.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::AttachSerialPrinter (int port)
{
    std::unique_ptr<AciaPrinterEndpoint>  printer = std::make_unique<AciaPrinterEndpoint> (m_serialPorts[(size_t) port], &m_printerRing);
    AciaPrinterEndpoint                 * raw     = printer.get();



    InstallSerialEndpoint (port, std::move (printer), nullptr);
    m_serialPorts[(size_t) port]->SetModemInputs (true, true, true);

    m_printerEndpoints[(size_t) port] = raw;

    UpdatePrinterRing();
    UpdateHasTicked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::UpdatePrinterRing
//
//  The machine has the ring while any connector has the printer.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::UpdatePrinterRing()
{
    bool  isAttached = false;



    for (int port = 1; port <= kPortCount; port++)
    {
        isAttached = isAttached || m_printerEndpoints[(size_t) port] != nullptr || m_parallelPrinters[(size_t) port];
    }

    m_refs.printerRing = isAttached ? &m_printerRing : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachHostLink
//
//  TCP, the modem or a COM port. Each opens its connection when the chip
//  attaches it and reports a problem in it to the machine's
//  SerialLinkReports, so the port has its attachment whether or not the
//  connection opens. A TCP attachment is published only while it is
//  listening, since the TCP port of one that is not may be another Casso's;
//  one deferred for the firewall is published once it opens.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::AttachHostLink (int port, const SerialPortDevice & device)
{
    ISerialChannel                  & channel       = *m_serialPorts[(size_t) port];
    std::string                       title         = GetPortTitle (port);
    std::unique_ptr<IAciaEndpoint>    endpoint;
    Listener                          listener;
    uint32_t                          listenAddress = 0;



    (void) SerialPortDevice::TryParseIpv4 (device.listenAddress, listenAddress);

    if (device.kind == SerialPortDevice::Kind::Tcp)
    {
        std::unique_ptr<AciaTcpEndpoint>  tcp = std::make_unique<AciaTcpEndpoint> (channel,
                                                                                   m_services.network,
                                                                                   m_reports,
                                                                                   title,
                                                                                   AciaTcpEndpoint::Settings { device.host,
                                                                                                               device.tcpPort,
                                                                                                               device.IsListening(),
                                                                                                               device.isTelnet,
                                                                                                               listenAddress });

        tcp->SetListenGate (m_services.listenGate);

        listener = { &tcp->GetLink(), device.tcpPort, listenAddress, device.IsListening() };
        endpoint = std::move (tcp);
    }
    else if (device.kind == SerialPortDevice::Kind::Modem)
    {
        std::unique_ptr<AciaModemEndpoint>  modem = std::make_unique<AciaModemEndpoint> (channel,
                                                                                         m_services.network,
                                                                                         m_reports,
                                                                                         title,
                                                                                         AciaModemEndpoint::Settings { device.isTelnet, device.tcpPort, listenAddress });

        modem->SetListenGate (m_services.listenGate);

        listener = { &modem->GetLink(), device.tcpPort, listenAddress, false };
        endpoint = std::move (modem);
    }
    else
    {
        endpoint = std::make_unique<AciaComPortEndpoint> (channel,
                                                          m_services.serialPorts,
                                                          m_reports,
                                                          title,
                                                          TextEncoding::WideToNarrow (device.comPort),
                                                          device.baud);
    }

    InstallSerialEndpoint (port, std::move (endpoint), nullptr);

    m_listeners[(size_t) port] = listener;
    PublishOpenedPorts();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::GetDeferredPorts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FirewallPort> MachineConnectors::GetDeferredPorts() const
{
    std::vector<FirewallPort>  ports;



    for (const Listener & listener : m_listeners)
    {
        if (listener.link != nullptr && listener.link->GetDeferredPort() != 0)
        {
            ports.push_back ({ HostSocketKind::Tcp, listener.link->GetDeferredPort() });
        }
    }

    return ports;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::PublishOpenedPorts
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::PublishOpenedPorts()
{
    for (int port = 1; port <= kPortCount; port++)
    {
        Listener  & listener = m_listeners[(size_t) port];

        if (listener.isPublishDue && listener.link->IsListening())
        {
            listener.isPublishDue = false;
            PublishListeningPort (port, listener);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::PublishListeningPort
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::PublishListeningPort (int port, const Listener & listener)
{
    m_serialTcpPorts[(size_t) port] = listener.tcpPort;

    //  Casso Explorer finds the port by its file; one that cannot be written
    //  does not stop the port; the port is only unlisted.
    if (m_runningRegistry != nullptr)
    {
        HRESULT  published = m_runningRegistry->Publish (GetCurrentProcessId(), port, m_config.name, listener.tcpPort, m_serialOnCard[(size_t) port], listener.address);

        IGNORE_RETURN_VALUE (published, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::GetPortTitle
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineConnectors::GetPortTitle (int port) const
{
    bool  known   = port >= 1 && port <= kPortCount;
    bool  onCard  = known && m_serialOnCard[(size_t) port];
    bool  onePort = known && m_serialPorts[(size_t) port] != nullptr && m_serialPorts[(size_t) port]->GetCommPort() == Acia6551::kCommPortBuiltIn;



    //  An Apple /// has one serial port, without a number.
    if (onePort)
    {
        return "Serial port";
    }

    return onCard ? std::format ("Super Serial Card, slot {}", port) : std::format ("Serial port {}", port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::DropCassoLinkConnections
//
//  Casso Explorer's session doesn't rewind with the guest, and Casso Explorer
//  connects again after its connection closes. Every listening port is in the
//  registry, so the TCP port's number is what indicates CassoLink: a program
//  on any other port may not connect again.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConnectors::DropCassoLinkConnections()
{
    bool  isAnyDropped = false;



    for (int port = 1; port <= kPortCount; port++)
    {
        ISerialChannel  * channel = m_serialPorts[(size_t) port];

        if (channel != nullptr && SerialPortDevice::IsCassoLinkPort (m_serialTcpPorts[(size_t) port]))
        {
            channel->DropConnection();
            isAnyDropped = true;
        }
    }

    return isAnyDropped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachSerialStream
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::AttachSerialStream (int port, std::shared_ptr<IByteStream> stream, AciaBridgeEndpoint ** outBridge)
{
    HRESULT                              hr      = S_OK;
    ISerialChannel                     * channel = nullptr;
    std::unique_ptr<AciaBridgeEndpoint>  bridge;
    AciaBridgeEndpoint                 * raw     = nullptr;



    CBRAEx (port >= 1 && port <= kPortCount, E_INVALIDARG);
    CBRAEx (stream != nullptr, E_INVALIDARG);

    channel = m_serialPorts[(size_t) port];
    CBREx (channel != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    bridge = std::make_unique<AciaBridgeEndpoint> (channel, std::move (stream));
    raw    = bridge.get();

    InstallSerialEndpoint (port, std::move (bridge), raw);

    if (outBridge != nullptr)
    {
        *outBridge = raw;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::InstallSerialEndpoint
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::InstallSerialEndpoint (int port, std::unique_ptr<IAciaEndpoint> endpoint, AciaBridgeEndpoint * bridge)
{
    AciaBridgeEndpoint  * old = m_serialBridges[(size_t) port];



    if (old != nullptr && old->GetStream() != nullptr)
    {
        old->GetStream()->Close();
    }

    // The printer the port had is unplugged with it. Its ring is the host's,
    // so bytes not yet drained are printed.
    if (m_printerEndpoints[(size_t) port] != nullptr)
    {
        m_printerEndpoints[(size_t) port] = nullptr;
        UpdatePrinterRing();
    }

    m_listeners[(size_t) port] = Listener();
    m_serialPorts[(size_t) port]->SetEndpoint (endpoint.get());

    m_serialBridges[(size_t) port]   = bridge;
    m_serialEndpoints[(size_t) port] = std::move (endpoint);
    m_serialTcpPorts[(size_t) port]  = 0;

    UpdateHasTicked();
    NotifyChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::DetachSerialPorts
//
//  Before the devices go, so no bridge is ticked against a port that no
//  longer exists. Each stream is closed, which releases its TCP or COM port.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::DetachSerialPorts()
{
    for (int port = 1; port <= kPortCount; port++)
    {
        AciaBridgeEndpoint  * bridge  = m_serialBridges[(size_t) port];
        ISerialChannel      * channel = m_serialPorts[(size_t) port];

        if (bridge != nullptr && bridge->GetStream() != nullptr)
        {
            bridge->GetStream()->Close();
        }

        if (channel != nullptr)
        {
            channel->SetEndpoint (nullptr);
        }

    }

    WithdrawSerialPorts();

    m_serialPorts      = {};
    m_serialBridges    = {};
    m_serialEndpoints  = {};
    m_serialOnCard     = {};
    m_serialTcpPorts   = {};
    m_listeners        = {};
    m_printerEndpoints = {};
    m_parallelCards    = {};
    m_parallelPrinters = {};
    m_serialCards      = {};

    UpdateHasTicked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::WithdrawSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::WithdrawSerialPorts()
{
    for (int port = 1; port <= kPortCount && m_runningRegistry != nullptr; port++)
    {
        m_runningRegistry->Withdraw (GetCurrentProcessId(), port);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::UpdateHasTicked
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::UpdateHasTicked()
{
    m_hasTickedEndpoint = false;

    for (int port = 1; port <= kPortCount; port++)
    {
        m_hasTickedEndpoint = m_hasTickedEndpoint || m_serialBridges[(size_t) port] != nullptr || m_printerEndpoints[(size_t) port] != nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::TickEndpoints
//
//  The bridges and each ImageWriter II endpoint, after every instruction.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::TickEndpoints (Byte cycles)
{
    for (AciaBridgeEndpoint * bridge : m_serialBridges)
    {
        if (bridge != nullptr)
        {
            bridge->Tick (cycles);
        }
    }

    for (AciaPrinterEndpoint * printer : m_printerEndpoints)
    {
        if (printer != nullptr)
        {
            printer->Tick (cycles);
        }
    }
}
