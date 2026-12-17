#include "Pch.h"

#include "CassoLink/RunningCassoRegistry.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaByteSourceEndpoint.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Devices/Serial/AciaComPortEndpoint.h"
#include "Devices/Serial/AciaModemEndpoint.h"
#include "Devices/Serial/AciaTcpEndpoint.h"
#include "Devices/Serial/SerialLinkReports.h"
#include "Devices/SerialPortDevice.h"
#include "Devices/SerialTrafficLog.h"
#include "Machines/Apple2/Common/PrinterCard.h"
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

void MachineConnectors::SetSerialPort (int port, Acia6551 * acia, bool onCard)
{
    SerialTrafficLog  * log = m_services.trafficLog;



    if (port >= 1 && port <= kPortCount)
    {
        m_serialPorts[(size_t) port]  = acia;
        m_serialOnCard[(size_t) port] = onCard;
    }

    if (acia != nullptr && log != nullptr && port >= 1 && port <= kPortCount)
    {
        acia->SetTrafficLog ([log, port] (bool fromGuest, Byte value, uint64_t cycle)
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
//  device is nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::ConnectSerialPort (int port, const std::string & device, const std::string & path)
{
    HRESULT           hr     = S_OK;
    bool              known  = port >= 1 && port <= kPortCount;
    Acia6551        * acia   = known ? m_serialPorts[(size_t) port] : nullptr;
    bool              isFile = device == kpszSerialFileOut || device == kpszSerialFileIn;
    SerialPortDevice  parsed;



    CBRAEx (known, E_INVALIDARG);
    CBREx (acia != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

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
            hr = AttachSerialPrinter (port);
            CHR (hr);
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
    Acia6551                               * acia    = m_serialPorts[(size_t) port];
    std::unique_ptr<AciaFileEndpoint>        fileOut;
    std::unique_ptr<AciaByteSourceEndpoint>  fileIn;
    AciaByteSourceEndpoint                 * source  = nullptr;
    std::vector<Byte>                        bytes;



    if (device == kpszSerialLoopback)
    {
        InstallSerialEndpoint (port, std::make_unique<AciaLoopbackEndpoint> (acia), nullptr);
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

        fileIn = std::make_unique<AciaByteSourceEndpoint> (acia, std::move (bytes));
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



    if (device == kpszImageWriterDevice)
    {
        text = "The ImageWriter II is attached to another connector.";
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

    if (attached)
    {
        CBREx (m_refs.printerRing == nullptr || m_printerSlot == slot, HRESULT_FROM_WIN32 (ERROR_BUSY));

        card->SetByteRing (&m_printerRing);
        m_printerSlot      = slot;
        m_refs.printerRing = &m_printerRing;
    }
    else if (m_printerSlot == slot)
    {
        card->SetByteRing (nullptr);
        m_printerSlot      = 0;
        m_refs.printerRing = nullptr;
    }
    else
    {
        card->SetByteRing (nullptr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachSerialPrinter
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::AttachSerialPrinter (int port)
{
    HRESULT                               hr       = S_OK;
    bool                                  attached = m_refs.printerRing != nullptr;
    std::unique_ptr<AciaPrinterEndpoint>  printer;
    AciaPrinterEndpoint                 * raw      = nullptr;



    CBREx (!attached, HRESULT_FROM_WIN32 (ERROR_BUSY));

    printer = std::make_unique<AciaPrinterEndpoint> (m_serialPorts[(size_t) port], &m_printerRing);
    raw     = printer.get();

    InstallSerialEndpoint (port, std::move (printer), nullptr);

    m_printerEndpoint  = raw;
    m_printerPort      = port;
    m_refs.printerRing = &m_printerRing;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachHostLink
//
//  TCP, the modem or a COM port. Each opens its connection when the chip
//  attaches it and reports a problem in it to the machine's
//  SerialLinkReports, so the port has its attachment whether or not the
//  connection opens.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::AttachHostLink (int port, const SerialPortDevice & device)
{
    Acia6551                        & acia          = *m_serialPorts[(size_t) port];
    std::string                       title         = GetPortTitle (port);
    std::unique_ptr<IAciaEndpoint>    endpoint;
    uint32_t                          listenAddress = 0;



    (void) SerialPortDevice::TryParseIpv4 (device.listenAddress, listenAddress);

    if (device.kind == SerialPortDevice::Kind::Tcp)
    {
        endpoint = std::make_unique<AciaTcpEndpoint> (acia,
                                                      m_services.network,
                                                      m_reports,
                                                      title,
                                                      AciaTcpEndpoint::Settings { device.host,
                                                                                  device.tcpPort,
                                                                                  device.IsListening(),
                                                                                  device.isTelnet,
                                                                                  listenAddress });
    }
    else if (device.kind == SerialPortDevice::Kind::Modem)
    {
        endpoint = std::make_unique<AciaModemEndpoint> (acia,
                                                        m_services.network,
                                                        m_reports,
                                                        title,
                                                        AciaModemEndpoint::Settings { device.isTelnet, device.tcpPort, listenAddress });
    }
    else
    {
        endpoint = std::make_unique<AciaComPortEndpoint> (acia,
                                                          m_services.serialPorts,
                                                          m_reports,
                                                          title,
                                                          TextEncoding::WideToNarrow (device.comPort),
                                                          device.baud);
    }

    InstallSerialEndpoint (port, std::move (endpoint), nullptr);

    if (device.IsListening())
    {
        m_serialTcpPorts[(size_t) port] = device.tcpPort;
    }

    //  Casso Explorer finds the port by its file; one that cannot be written
    //  does not stop the port; the port is only unlisted.
    if (m_runningRegistry != nullptr && device.IsListening())
    {
        HRESULT  published = m_runningRegistry->Publish (GetCurrentProcessId(), port, m_config.name, device.tcpPort, m_serialOnCard[(size_t) port]);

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
    bool  onCard = port >= 1 && port <= kPortCount && m_serialOnCard[(size_t) port];



    return onCard ? std::format ("Super Serial Card, slot {}", port) : std::format ("Serial port {}", port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::DropPublishedConnections
//
//  A port listening for Casso Explorer drops its connection; Casso Explorer
//  connects again on its own.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::DropPublishedConnections()
{
    for (int port = 1; port <= kPortCount; port++)
    {
        Acia6551  * acia = m_serialPorts[(size_t) port];

        if (acia != nullptr && m_serialTcpPorts[(size_t) port] != 0)
        {
            acia->DropConnection();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConnectors::AttachSerialStream
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConnectors::AttachSerialStream (int port, std::shared_ptr<IByteStream> stream, AciaBridgeEndpoint ** outBridge)
{
    HRESULT                              hr     = S_OK;
    Acia6551                           * acia   = nullptr;
    std::unique_ptr<AciaBridgeEndpoint>  bridge;
    AciaBridgeEndpoint                 * raw    = nullptr;



    CBRAEx (port >= 1 && port <= kPortCount, E_INVALIDARG);
    CBRAEx (stream != nullptr, E_INVALIDARG);

    acia = m_serialPorts[(size_t) port];
    CBREx (acia != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    bridge = std::make_unique<AciaBridgeEndpoint> (acia, std::move (stream));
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
    if (m_printerPort == port)
    {
        m_printerPort      = 0;
        m_printerEndpoint  = nullptr;
        m_refs.printerRing = nullptr;
    }

    m_serialPorts[(size_t) port]->SetEndpoint (endpoint.get());

    m_serialBridges[(size_t) port]   = bridge;
    m_serialEndpoints[(size_t) port] = std::move (endpoint);
    m_serialTcpPorts[(size_t) port]  = 0;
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
        AciaBridgeEndpoint  * bridge = m_serialBridges[(size_t) port];
        Acia6551            * acia   = m_serialPorts[(size_t) port];

        if (bridge != nullptr && bridge->GetStream() != nullptr)
        {
            bridge->GetStream()->Close();
        }

        if (acia != nullptr)
        {
            acia->SetEndpoint (nullptr);
        }

    }

    WithdrawSerialPorts();

    m_serialPorts     = {};
    m_serialBridges   = {};
    m_serialEndpoints = {};
    m_serialOnCard    = {};
    m_serialTcpPorts  = {};
    m_printerPort     = 0;
    m_printerEndpoint = nullptr;
    m_parallelCards   = {};
    m_printerSlot     = 0;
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
//  MachineConnectors::Tick
//
//  The bridges and the ImageWriter II's endpoint, after every instruction.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConnectors::Tick (Byte cycles)
{
    for (AciaBridgeEndpoint * bridge : m_serialBridges)
    {
        if (bridge != nullptr)
        {
            bridge->Tick (cycles);
        }
    }

    if (m_printerEndpoint != nullptr)
    {
        m_printerEndpoint->Tick (cycles);
    }
}
