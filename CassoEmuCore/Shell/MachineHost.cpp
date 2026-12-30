#include "Pch.h"

#include "Shell/MachineHost.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/LironCard.h"
#include "CassoLink/RunningCassoRegistry.h"

#include "Core/ICoprocessor.h"
#include "Core/IParallelProcessor.h"
#include "Core/Prng.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Shell/StorageCardWiring.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Seams/Win32DiskFileIo.h"
#include "Shell/DiskManager.h"
#include "Devices/Floppy35/IFloppy35EventSink.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/VideoScanner.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaByteSourceEndpoint.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/SerialPortDevice.h"
#include "Devices/SerialTrafficLog.h"
#include "Seams/IByteStreamFactory.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Shell/MachineBuilder.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Devices/Acia6551.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::MachineHost
//
////////////////////////////////////////////////////////////////////////////////

MachineHost::MachineHost() :
    m_memoryBus (std::make_unique<MemoryBus>()),
    m_charRom   (std::make_unique<CharacterRomData>()),
    m_videoTiming (std::make_unique<VideoTiming>()),
    m_diskStore (std::make_unique<DiskImageStore>()),
    m_config    (std::make_unique<MachineConfig>()),
    m_tapeDeck  (std::make_unique<TapeDeck>()),
    m_printerRing (std::make_unique<PrinterByteRing>())
{
    m_memoryBus->SetFloatingBusSource ([this]() { return ReadFloatingBus(); });

    //  The store frees an image on an eject or a remount, so the controller
    //  is re-pointed on every bay change rather than by each caller.
    m_diskStore->SetBayChangeSink ([this] (int slot, int drive, BayChange)
    {
        ConnectDiskToController (slot, drive);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::~MachineHost
//
//  Out of line so the header can forward-declare the types it holds by
//  unique_ptr rather than including all of them.
//
////////////////////////////////////////////////////////////////////////////////

MachineHost::~MachineHost()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ResetMemoryBus
//
//  An empty bus for a machine switch. The floating-bus source is installed
//  again: without it an unmapped I/O read returns the last byte written, and
//  ProDOS hangs on the //c Plus polling an empty slot 4 for a nonzero value.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ResetMemoryBus()
{
    *m_memoryBus = MemoryBus();
    m_memoryBus->SetFloatingBusSource ([this]() { return ReadFloatingBus(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetBlockMediaFileIo
//
//  Null restores the host's file system and its write-protect probe.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetBlockMediaFileIo (IDiskFileIo * fileIo, WriteProtectProbe probe)
{
    m_blockFileIo = fileIo;
    m_blockProbe  = std::move (probe);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetBlockMediaFileIo
//
////////////////////////////////////////////////////////////////////////////////

IDiskFileIo & MachineHost::GetBlockMediaFileIo()
{
    if (m_blockFileIo != nullptr)
    {
        return *m_blockFileIo;
    }

    if (m_hostBlockFileIo == nullptr)
    {
        m_hostBlockFileIo = std::make_unique<Win32DiskFileIo>();
    }

    return *m_hostBlockFileIo;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ProbeBlockMedia
//
//  The host file's read-only attribute and write permission, for the host's
//  file system; nothing for an in-memory one without a probe.
//
////////////////////////////////////////////////////////////////////////////////

WriteProtectInfo MachineHost::ProbeBlockMedia (const std::string & path) const
{
    WriteProtectInfo  info;



    if (m_blockProbe)
    {
        return m_blockProbe (path);
    }

    if (m_blockFileIo == nullptr)
    {
        DiskManager::ProbeFileWritability (path, info.readOnlyFile, info.noPermission);
    }

    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetCpu
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetCpu (std::unique_ptr<EmuCpu> cpu)
{
    m_cpu = std::move (cpu);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetPrng
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetPrng (std::unique_ptr<Prng> prng)
{
    m_prng = std::move (prng);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetMmu
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetMmu (std::unique_ptr<Apple2eMmu> mmu)
{
    m_mmu = std::move (mmu);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetApple2cRomBank
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetApple2cRomBank (std::unique_ptr<Apple2cRomBank> romBank)
{
    m_apple2cRomBank = std::move (romBank);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetMouse
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetMouse (std::unique_ptr<AppleMouse> mouse)
{
    m_mouse = std::move (mouse);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetAccelerator
//
//  The memory bus watches the soft switches for the accelerator, so the
//  bus is pointed at the new one before the old one is deleted.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetAccelerator (std::unique_ptr<Apple2cPlusAccelerator> accelerator)
{
    m_memoryBus->SetIoObserver (accelerator.get());
    m_accelerator = std::move (accelerator);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetZRam
//
//  The board watches $C073 through the memory bus. The //c Plus accelerator
//  uses the same observer, and no machine has both, so removing a board that
//  isn't there doesn't change the observer.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetZRam (std::unique_ptr<ZRam> zram)
{
    if (zram != nullptr || m_zram != nullptr)
    {
        m_memoryBus->SetIoObserver (zram.get());
    }

    m_zram = std::move (zram);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetPremiumSoftCard
//
//  The card watches $C07E through the memory bus. No other device of a //e
//  uses the observer.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetPremiumSoftCard (std::unique_ptr<PremiumSoftCard> card)
{
    if (card != nullptr || m_premiumSoftCard != nullptr)
    {
        m_memoryBus->SetIoObserver (card.get());
    }

    m_refs.parallelProcessor = card.get();
    m_premiumSoftCard        = std::move (card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetJoyport
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetJoyport (std::unique_ptr<SiriusJoyport> joyport)
{
    m_joyport = std::move (joyport);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetVideoTiming
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetVideoTiming (std::unique_ptr<VideoTiming> videoTiming)
{
    m_videoTiming = std::move (videoTiming);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetPendingPrintDir
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path MachineHost::GetPendingPrintDir() const
{
    std::filesystem::path  dir = std::filesystem::path (m_assetBaseDir) / L"Machines" /
                                 std::filesystem::path (m_currentMachineName) / L"PendingPrint";



    return (dir);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::StartBootSlot
//
//  After the monitor's setup, a ][+'s ROM jumps to slot 6, and a ]['s
//  monitor reads the keyboard at the * prompt. Either point is where a user
//  types PR#7 or C700G. Slot 6's ROM hasn't run yet, so its drive is off.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::StartBootSlot()
{
    constexpr Word  kSlot6Page = 0xC600;
    constexpr Word  kKeyIn     = 0xFD1B;
    Word            pc         = m_cpu->GetPC();
    bool            isAtBoot   = (pc & 0xFF00) == kSlot6Page || pc == kKeyIn;



    if (isAtBoot)
    {
        m_cpu->SetPC ((Word) (0xC000 | (((m_onceBootSlot != 0) ? m_onceBootSlot : m_config->bootSlot) << 8)));
        m_isBootPending = false;
        m_onceBootSlot  = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::StepOne
//
//  One instruction, and the devices that measure time in instructions.
//
//  The Disk ][ nibble engine is pumped per instruction rather than per slice
//  because the boot ROM sits in a tight LDA $C0EC / BPL loop reading the data
//  latch: advance the engine only at slice boundaries and the CPU sees one
//  valid nibble per ~1000 cycles instead of ~32, and never accumulates enough
//  sync bytes to find a sector header.
//
//  AddCycles is what moves the machine's clock, and through it the //e video
//  timing and the //c mouse. It belongs here, with the instruction that spent
//  the cycles, rather than at each call site -- a single-step that ticked the
//  disk controller but left the clock standing was the shape of the defect
//  this consolidates away.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineHost::StepOne()
{
    Byte  cycles = 0;



    if (m_cpu == nullptr)
    {
        return (0);
    }

    if (m_refs.coprocessor != nullptr && m_refs.coprocessor->IsActive())
    {
        // The 6502 is stopped, and an interrupt is pending until it runs again.
        // Devices time their accesses by the 6502's bus cycle, which only a
        // 6502 instruction updates.
        *m_cpu->GetBusCyclePtr() = m_cpu->GetTotalCycles();

        cycles = (Byte) m_refs.coprocessor->Step();
    }
    else
    {
        if (m_isBootPending)
        {
            StartBootSlot();
        }

        // StepOne polls the interrupt lines itself and dispatches a pending
        // NMI/IRQ vector in place of the opcode fetch, reporting the cost through
        // GetLastInstructionCycles either way -- so a bare StepOne is the whole
        // step, and a separate interrupt poll would be a second, redundant one.
        m_cpu->StepOne();

        cycles = m_cpu->GetLastInstructionCycles();
    }

    //  The //c Plus's accelerator runs the CPU faster than the machine's
    //  clock, so the instruction takes fewer of the machine's cycles.
    if (m_accelerator != nullptr)
    {
        cycles = m_accelerator->Scale (cycles);
    }

    m_cpu->AddCycles (cycles);

    if (m_refs.parallelProcessor != nullptr)
    {
        m_refs.parallelProcessor->Advance (cycles);
    }

    for (Disk2Controller * controller : m_refs.diskControllers)
    {
        controller->Tick (cycles);
    }

    for (MockingboardCard * mockingboard : m_refs.mockingboards)
    {
        mockingboard->Tick (cycles);
    }

    for (Acia6551 * acia : m_refs.serialChips)
    {
        acia->Tick (cycles);
    }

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

    if (m_refs.uthernet != nullptr)
    {
        m_refs.uthernet->Tick (cycles);
    }

    return (cycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetSerialPort
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetSerialPort (int port, Acia6551 * acia, bool onCard)
{
    if (port >= 1 && port <= s_kSerialPortCount)
    {
        m_serialPorts[(size_t) port]  = acia;
        m_serialOnCard[(size_t) port] = onCard;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ConnectSerialPort
//
//  The port loops back before the new device is opened, so after a device
//  that fails to open, the port is a //c's with nothing plugged in.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::ConnectSerialPort (int port, const std::string & device, IByteStreamFactory * factory, SerialTrafficLog * log,
                                        const std::string & path)
{
    HRESULT           hr     = S_OK;
    bool              known  = port >= 1 && port <= s_kSerialPortCount;
    Acia6551        * acia   = known ? m_serialPorts[(size_t) port] : nullptr;
    bool              onCard = known && m_serialOnCard[(size_t) port];
    bool              cardly = onCard && (device == kpszSerialLoopback || device == kpszSerialFileOut || device == kpszSerialFileIn);
    SerialPortDevice  parsed;



    CBRAEx (known, E_INVALIDARG);
    CBREx (acia != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    InstallSerialEndpoint (port, onCard ? nullptr : std::make_unique<AciaLoopbackEndpoint> (acia), nullptr);

    if (m_runningRegistry != nullptr)
    {
        m_runningRegistry->Withdraw (GetCurrentProcessId(), port);
    }

    if (cardly)
    {
        hr = AttachCardEndpoint (port, device, path);
        CHR (hr);
    }
    else
    {
        hr = SerialPortDevice::Parse (device, parsed);
        CHR (hr);
    }

    BAIL_OUT_IF (cardly || parsed.kind == SerialPortDevice::Kind::Loopback, S_OK);

    if (parsed.kind == SerialPortDevice::Kind::Printer)
    {
        hr = AttachSerialPrinter (port);
        CHR (hr);
    }
    else
    {
        hr = OpenSerialStream (port, parsed, factory, log);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::AttachCardEndpoint
//
//  A card connector's loopback plug, or a file that receives what the card
//  sends, or a file whose bytes are sent into the card.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::AttachCardEndpoint (int port, const std::string & device, const std::string & path)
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
//  MachineHost::DescribeAttachmentFailure
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineHost::DescribeAttachmentFailure (const std::string & device, const std::string & path)
{
    std::string  text;



    if (device == kpszImageWriterDevice)
    {
        text = "The ImageWriter II is attached to another connector.";
    }
    else if (device.starts_with ("tcp:"))
    {
        text = "Cannot listen on TCP port " + device.substr (4) + " for the serial connector.";
    }
    else if (device.starts_with ("com:"))
    {
        text = "Cannot open " + device.substr (4) + " for the serial connector.";
    }
    else if (device == kpszSerialFileIn)
    {
        text = "Cannot read " + path + " for the serial connector.";
    }
    else
    {
        text = "Cannot open " + path + " for the serial connector.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::GetSerialPortOnTcp
//
////////////////////////////////////////////////////////////////////////////////

int MachineHost::GetSerialPortOnTcp (uint16_t tcpPort) const
{
    int  found = 0;



    for (int port = 1; port <= s_kSerialPortCount && found == 0 && tcpPort != 0; port++)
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
//  MachineHost::IsSerialPortOnCard
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHost::IsSerialPortOnCard (int port) const
{
    return port >= 1 && port <= s_kSerialPortCount && m_serialOnCard[(size_t) port];
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SetParallelCard
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SetParallelCard (int slot, PrinterCard * card)
{
    if (slot >= 1 && slot <= s_kSerialPortCount)
    {
        m_parallelCards[(size_t) slot] = card;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ConnectParallelPrinter
//
//  Bytes in the ring when the printer comes off the card are printed; the
//  ring is the host's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::ConnectParallelPrinter (int slot, bool attached)
{
    HRESULT        hr    = S_OK;
    bool           known = slot >= 1 && slot <= s_kSerialPortCount;
    PrinterCard  * card  = known ? m_parallelCards[(size_t) slot] : nullptr;



    CBRAEx (known, E_INVALIDARG);
    CBREx (card != nullptr, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    if (attached)
    {
        CBREx (m_refs.printerRing == nullptr || m_printerSlot == slot, HRESULT_FROM_WIN32 (ERROR_BUSY));

        card->SetByteRing (m_printerRing.get());
        m_printerSlot      = slot;
        m_refs.printerRing = m_printerRing.get();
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
//  MachineHost::AttachSerialPrinter
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::AttachSerialPrinter (int port)
{
    HRESULT                               hr       = S_OK;
    bool                                  attached = m_refs.printerRing != nullptr;
    std::unique_ptr<AciaPrinterEndpoint>  printer;
    AciaPrinterEndpoint                 * raw      = nullptr;



    CBREx (!attached, HRESULT_FROM_WIN32 (ERROR_BUSY));

    printer = std::make_unique<AciaPrinterEndpoint> (m_serialPorts[(size_t) port], m_printerRing.get());
    raw     = printer.get();

    InstallSerialEndpoint (port, std::move (printer), nullptr);

    m_printerEndpoint  = raw;
    m_printerPort      = port;
    m_refs.printerRing = m_printerRing.get();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::OpenSerialStream
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::OpenSerialStream (int port, const SerialPortDevice & device, IByteStreamFactory * factory, SerialTrafficLog * log)
{
    HRESULT                       hr     = S_OK;
    std::unique_ptr<IByteStream>  stream;
    AciaBridgeEndpoint          * bridge = nullptr;



    CBREx (factory != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    if (device.kind == SerialPortDevice::Kind::Tcp)
    {
        hr = factory->ListenTcp (device.tcpPort, LinkTransport::Emulated, stream);
    }
    else
    {
        hr = factory->OpenComPort (device.comPort, ComSettings { device.baud }, stream);
    }

    CHR (hr);

    hr = AttachSerialStream (port, std::shared_ptr<IByteStream> (std::move (stream)), &bridge);
    CHR (hr);

    m_serialTcpPorts[(size_t) port] = (device.kind == SerialPortDevice::Kind::Tcp) ? device.tcpPort : (uint16_t) 0;

    //  Casso Explorer finds the port by its file; one that cannot be written
    //  does not stop the port; the port is only unlisted.
    if (m_runningRegistry != nullptr && device.kind == SerialPortDevice::Kind::Tcp)
    {
        HRESULT  published = m_runningRegistry->Publish (GetCurrentProcessId(), port, m_config->name, device.tcpPort, m_serialOnCard[(size_t) port]);

        IGNORE_RETURN_VALUE (published, S_OK);
    }

    if (log != nullptr)
    {
        bridge->SetByteLog ([log, port] (bool fromGuest, Byte value, uint64_t cycle)
        {
            log->Append (port, fromGuest, value, cycle);
        });
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::AttachSerialStream
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::AttachSerialStream (int port, std::shared_ptr<IByteStream> stream, AciaBridgeEndpoint ** outBridge)
{
    HRESULT                              hr     = S_OK;
    Acia6551                           * acia   = nullptr;
    std::unique_ptr<AciaBridgeEndpoint>  bridge;
    AciaBridgeEndpoint                 * raw    = nullptr;



    CBRAEx (port >= 1 && port <= s_kSerialPortCount, E_INVALIDARG);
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
//  MachineHost::InstallSerialEndpoint
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::InstallSerialEndpoint (int port, std::unique_ptr<IAciaEndpoint> endpoint, AciaBridgeEndpoint * bridge)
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
//  MachineHost::DetachSerialPorts
//
//  Before the devices go, so no bridge is ticked against a port that no
//  longer exists. Each stream is closed, which releases its TCP or COM port.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::DetachSerialPorts()
{
    for (int port = 1; port <= s_kSerialPortCount; port++)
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
    m_printerPort     = 0;
    m_printerEndpoint = nullptr;
    m_parallelCards   = {};
    m_printerSlot     = 0;
    m_ownedAciaEndpoints.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::WithdrawSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::WithdrawSerialPorts()
{
    for (int port = 1; port <= s_kSerialPortCount && m_runningRegistry != nullptr; port++)
    {
        m_runningRegistry->Withdraw (GetCurrentProcessId(), port);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ReadFloatingBus
//
//  The byte the video scanner is reading now, from main RAM as the display
//  scans it whatever the CPU's banking. A machine with no video timing or no
//  display switches, as in tests that build none, returns the last byte on
//  the bus. The timing advances once per instruction, so the position is the
//  instruction's first cycle rather than the cycle of the read.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineHost::ReadFloatingBus()
{
    AppleSoftSwitchBank  * switches = m_refs.softSwitches;
    Byte                 * mainRam  = (m_mmu != nullptr && m_refs.mainRamDev != nullptr) ? m_refs.mainRamDev->GetData() : nullptr;
    Byte                   value    = m_memoryBus->GetFloatingBusValue();
    VideoScanMode          mode;
    Word                   address  = 0;



    if (m_videoTiming != nullptr && switches != nullptr)
    {
        mode.graphics = switches->IsGraphicsMode();
        mode.mixed    = switches->IsMixedMode();
        mode.page2    = switches->IsPage2();
        mode.hires    = switches->IsHiresMode();
        mode.store80  = m_refs.iieSoftSwitches != nullptr && m_refs.iieSoftSwitches->Is80Store();

        address = VideoScanner::GetScannedAddress (m_videoTiming->GetCycleInFrame(), mode);
        value   = (mainRam != nullptr) ? mainRam[address] : m_memoryBus->ReadByte (address);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::RunCycles
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineHost::RunCycles (uint64_t cycleBudget)
{
    uint64_t  spent = 0;



    if (m_cpu == nullptr)
    {
        return (0);
    }

    while (spent < cycleBudget)
    {
        spent += StepOne();
    }

    //  Cards with separate processors run up to the Apple's time, so their
    //  firmware's timers run while the guest doesn't access them.
    for (LironCard * lironCard : m_refs.lironCards)
    {
        lironCard->CatchUp (CatchUpKind::BetweenFrames);
    }

    for (Apple35ControllerCard * apple35Card : m_refs.apple35Cards)
    {
        apple35Card->CatchUp (CatchUpKind::BetweenFrames);
    }

    if (m_refs.apple2cSmartPort != nullptr)
    {
        m_refs.apple2cSmartPort->GetPort().CatchUp (CatchUpKind::BetweenFrames);
    }

    if (m_refs.apple2cPlusDiskPort != nullptr)
    {
        m_refs.apple2cPlusDiskPort->GetPort().CatchUp (CatchUpKind::BetweenFrames);
    }

    return (spent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::SoftReset
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::SoftReset()
{
    HRESULT  hrFlush = S_OK;



    // A reset stops the recorder, as pressing reset mid-load would leave a real
    // one running into a guest that is no longer listening. The tape stays in.
    StopTape();

    // Dirty disks are flushed through the store before the controller's reset
    // flushes them itself. A store flush updates the file's size and time in
    // the bay's identity; a write by the controller alone left them stale, so
    // the file was taken as changed by another program and the next flush
    // saved the guest's disk as a spare copy beside it.
    if (m_diskStore != nullptr)
    {
        hrFlush = m_diskStore->GetFlusher().FlushAll();
        IGNORE_RETURN_VALUE (hrFlush, S_OK);
    }

    m_memoryBus->SoftResetAll();

    if (m_refs.coprocessor != nullptr)
    {
        m_refs.coprocessor->Reset();
    }

    if (m_accelerator != nullptr)
    {
        m_accelerator->Reset();
    }

    if (m_mmu != nullptr)
    {
        m_mmu->OnSoftReset();
    }

    m_interruptController.SoftReset();

    // //c IOU mouse: /RESET clears the interrupt latches + enables and
    // shuts the IOU access gate (matches power-on state).
    if (m_mouse != nullptr)
    {
        m_mouse->Reset();
    }

    if (m_videoTiming != nullptr)
    {
        m_videoTiming->SoftReset();
    }

    if (m_cpu != nullptr)
    {
        m_cpu->SoftReset();
    }

    // Last, so the window is stamped from the CPU's post-reset counter.
    if (m_joyport != nullptr)
    {
        m_joyport->OnMachineReset();
    }

    PressEscapeForReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::DoesResetNeedControl
//
//  On a ][ or ][ plus the Reset key is connected directly to the processor. The
//  //e, //c and //c Plus reset only with Control down.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHost::DoesResetNeedControl() const
{
    return m_refs.iieKeyboard != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::PressResetKey
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::PressResetKey()
{
    if (!DoesResetNeedControl())
    {
        SoftReset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::PowerCycle
//
//  Refills every DRAM-owning device with the power-on pattern, then runs the
//  reset sequence.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::PowerCycle()
{
    HRESULT  hrFlush = S_OK;
    int      drive   = 0;



    if (m_prng == nullptr)
    {
        return;
    }

    StopTape();

    // Auto-flush dirty disks before reseeding device state so writes don't
    // get lost across a power cycle. Mounts persist (matching
    // DiskImageStore::SoftReset semantics -- see the comment block on
    // DiskImageStore::PowerCycle, which is the unmount-everything variant
    // tests can opt into directly).
    hrFlush = m_diskStore->GetFlusher().FlushAll();
    IGNORE_RETURN_VALUE (hrFlush, S_OK);

    m_memoryBus->PowerCycleAll (*m_prng);

    if (m_refs.coprocessor != nullptr)
    {
        m_refs.coprocessor->Reset();
    }

    if (m_zram != nullptr)
    {
        m_zram->PowerCycle();
    }

    if (m_premiumSoftCard != nullptr)
    {
        m_premiumSoftCard->PowerCycle (*m_prng);
    }

    if (m_accelerator != nullptr)
    {
        m_accelerator->Reset();
    }

    // The Disk II controller's power cycle selects its empty disks, so the
    // drives are pointed back at the store's mounts. Without this, a disk
    // mounted from memory, which has no file to remount, is disconnected.
    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            ConnectDiskToController (slot, drive);
        }
    }

    if (m_mmu != nullptr)
    {
        m_mmu->OnPowerCycle (*m_prng);
    }

    m_interruptController.PowerCycle();

    // //c IOU mouse: power-on state (latches clear, interrupts masked, IOU
    // access gate shut).
    if (m_mouse != nullptr)
    {
        m_mouse->Reset();
    }

    if (m_videoTiming != nullptr)
    {
        m_videoTiming->PowerCycle (*m_prng);
    }

    if (m_cpu != nullptr)
    {
        m_cpu->PowerCycle (*m_prng);
    }

    m_isBootPending = m_config != nullptr && m_config->bootSlot != 0;
    m_onceBootSlot  = 0;

    // After the CPU's power cycle, which is what fills main RAM.
    ApplyPowerOnOverrides();

    // Last: the CPU's power cycle zeroes the cycle counter, and the window
    // is measured from that zero.
    if (m_joyport != nullptr)
    {
        m_joyport->OnMachineReset();
    }

    PressEscapeForReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::PressEscapeForReset
//
//
//  Esc is down when the user holds it through the reset, and whenever the
//  machine's accelerator is turned off in its settings.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::PressEscapeForReset()
{
    bool  isAcceleratorOff = m_accelerator != nullptr && m_config != nullptr && !m_config->accelerator;



    if ((m_isEscapeHeld || isAcceleratorOff) && m_refs.iieKeyboard != nullptr)
    {
        m_refs.iieKeyboard->HoldEscapeThroughReset();
    }

    m_isEscapeHeld = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ApplyPowerOnOverrides
//
//  Bytes whose power-on contents software reads before writing, and which the
//  fill must not decide.
//
//  $03F2-$03F4: the autostart ROM treats a reset as warm, and jumps through
//  the soft-entry vector at $03F2, when the power-up byte at $03F4 equals the
//  vector's high byte XOR $A5. Zeroing all three fails that check, so a power
//  cycle always cold-boots. Without it, a power-on fill that happened to pass
//  sent the ROM into garbage with the screen never cleared (GH #157).
//
//  $4E/$4F: the monitor's random seed, counted up while the ROM waits for a
//  key. A disk that autostarts never waits, so a program that seeds from it
//  sees the fill, and the pattern puts 00 00 here. Pooyan loops forever on a
//  zero seed, so each byte is forced nonzero, the rest of it from the Prng.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ApplyPowerOnOverrides()
{
    constexpr Word  kSoftEntryLo  = 0x03F2;
    constexpr Word  kPowerUpByte  = 0x03F4;
    constexpr Word  kRandomSeedLo = 0x004E;
    constexpr Word  kRandomSeedHi = 0x004F;
    constexpr Byte  kNonzeroBit   = 0x20;



    Word  address = 0;



    for (address = kSoftEntryLo; address <= kPowerUpByte; address++)
    {
        m_memoryBus->WriteByte (address, 0);
    }

    m_memoryBus->WriteByte (kRandomSeedLo, static_cast<Byte> (kNonzeroBit | m_prng->NextByte()));
    m_memoryBus->WriteByte (kRandomSeedHi, static_cast<Byte> (kNonzeroBit | m_prng->NextByte()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::AttachObservers
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::AttachObservers (const MachineObservers & observers)
{
    for (Disk2Controller * controller : m_refs.diskControllers)
    {
        controller->SetEventSink (observers.disk);
    }

    if (m_refs.keyboard != nullptr)
    {
        m_refs.keyboard->SetInputEventSink (observers.input);
    }

    // The //e soft-switch bank reports the switches the keyboard does not
    // own (80COL, 80STORE, ALTCHARSET); null on a ][ or ][+.
    if (m_refs.iieSoftSwitches != nullptr)
    {
        m_refs.iieSoftSwitches->SetInputEventSink (observers.input);
    }

    if (m_refs.gamePort != nullptr)
    {
        m_refs.gamePort->SetInputEventSink (observers.input);
    }

    for (IBlockDeviceEventSource * source : m_refs.blockDeviceSources)
    {
        source->SetBlockDeviceEventSink (observers.blockDevice);
    }

    for (IFloppy35EventSource * source : m_refs.floppy35Sources)
    {
        source->SetFloppy35EventSink (observers.floppy35);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ConnectDiskToController
//
//  Points the controller's drive at the store's image for that bay. A null
//  image, on an eject, selects the controller's empty disk.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ConnectDiskToController (int slot, int drive)
{
    Disk2Controller  *  controller = FindDiskController (slot);



    if (controller == nullptr)
    {
        return;
    }

    controller->SetExternalDisk (drive, m_diskStore->GetImage (slot, drive));

    if (drive == 0)
    {
        MatchDisk2Rom (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::FindDiskController
//
//  The main card is slot 6's, or the first one on a machine with none in
//  slot 6, and its drives are bay 6 of the store. A second card's drives are
//  the bay of its slot, which is never 6.
//
////////////////////////////////////////////////////////////////////////////////

Disk2Controller * MachineHost::FindDiskController (int slot) const
{
    constexpr int      kMainBay = 6;
    Disk2Controller  * found    = nullptr;



    if (slot == kMainBay)
    {
        return m_refs.diskController;
    }

    for (Disk2Controller * controller : m_refs.diskControllers)
    {
        if (controller != m_refs.diskController && controller->GetSlot() == slot)
        {
            found = controller;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::AddDisk2Roms
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::AddDisk2Roms (int cardSlot, std::vector<Byte> rom16, std::vector<Byte> rom13, RomDevice * device)
{
    constexpr int  kMainBay = 6;
    Disk2Roms      roms;



    roms.slot     = (m_config->slots.empty() || cardSlot == m_config->GetDiskIiSlot()) ? kMainBay : cardSlot;
    roms.cardSlot = cardSlot;
    roms.rom16    = std::move (rom16);
    roms.rom13    = std::move (rom13);
    roms.device   = device;

    m_disk2Roms.push_back (std::move (roms));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::ClearDisk2Roms
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::ClearDisk2Roms()
{
    m_disk2Roms.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::MatchDisk2Rom
//
//  A real card has one ROM or the other. Swapping it with the disk lets a
//  13-sector disk boot with PR#6 or a power cycle on any machine with the
//  card, and a 16-sector disk boot after it. On a //c the built-in drive's
//  boot page at $C600 in the main ROM bank is swapped the same way.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::MatchDisk2Rom (int slot)
{
    DiskImage  *  image  = m_diskStore->GetImage (slot, 0);
    bool          want13 = image != nullptr && ThirteenSectorCodec::IsThirteenSectorBoot (*image);



    for (Disk2Roms & roms : m_disk2Roms)
    {
        if (roms.slot != slot || roms.rom16.empty() || roms.rom13.size() != roms.rom16.size() || want13 == roms.is13)
        {
            continue;
        }

        if (roms.device != nullptr)
        {
            roms.device->Patch (want13 ? roms.rom13 : roms.rom16);
        }
        else if (m_apple2cRomBank != nullptr)
        {
            m_apple2cRomBank->PatchMainBankPage (0xC600, want13 ? roms.rom13 : roms.rom16);
        }
        else if (m_mmu != nullptr)
        {
            m_mmu->PatchSlotRom (roms.cardSlot, want13 ? roms.rom13 : roms.rom16);
        }

        roms.is13 = want13;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::StopTape
//
//  Stops the recorder at the current bus cycle; the tape stays inserted.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::StopTape()
{
    uint64_t  now = m_cpu != nullptr ? *m_cpu->GetBusCyclePtr() : 0;



    m_tapeDeck->Stop (now);
    m_tapeResetCount.fetch_add (1, std::memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::FindFloppy35
//
////////////////////////////////////////////////////////////////////////////////

Sony35Drive * MachineHost::FindFloppy35 (int slot, int drive)
{
    Sony35Drive  * found = nullptr;
    size_t         index = (size_t) drive;



    // The //c Plus's drive 0 is its internal drive, then the chain in order.
    if (slot == 0 && m_refs.apple2cPlusDiskPort != nullptr)
    {
        Apple2cPlusDiskPort  & port     = *m_refs.apple2cPlusDiskPort;
        size_t                 external = (size_t) port.GetExternalCount();



        if (drive == 0)
        {
            found = &port.GetInternalDrive();
        }
        else if (index <= external)
        {
            found = &port.GetExternalDrive (drive - 1);
        }
        else if (index - 1 - external < port.GetPort().GetDriveCount())
        {
            found = &port.GetPort().GetDrive (index - 1 - external).GetMechanism();
        }
    }
    else if (slot == 0 && m_refs.apple2cSmartPort != nullptr && index < m_refs.apple2cSmartPort->GetPort().GetDriveCount())
    {
        found = &m_refs.apple2cSmartPort->GetPort().GetDrive (index).GetMechanism();
    }

    for (LironCard * card : m_refs.lironCards)
    {
        if (card->GetSlot() == slot && index < card->GetDriveCount())
        {
            found = &card->GetDrive (index).GetMechanism();
        }
    }

    for (Apple35ControllerCard * card : m_refs.apple35Cards)
    {
        if (card->GetSlot() == slot && (drive == 0 || drive == 1))
        {
            found = &card->GetCardMemory().GetDrive (drive);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::InsertFloppy
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::InsertFloppy (
    FloppyMedium         medium,
    int                  slot,
    int                  drive,
    const std::string  & path,
    MountDiagnosis     & outDiagnosis,
    std::wstring       & outError)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = nullptr;



    if (medium == FloppyMedium::FiveQuarterInch)
    {
        hr = m_diskStore->Mount (slot, drive, path, outDiagnosis);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    target = FindFloppy35 (slot, drive);
    CBREx (target != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    //  An image in another 3.5-inch drive moves to this one.
    EjectFloppy35Elsewhere (slot, drive, path);

    hr = target->Insert (GetBlockMediaFileIo(), path, ProbeBlockMedia (path), outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::EjectFloppy35Elsewhere
//
//  Ejects the image at `path` from every 3.5-inch drive but (slot, drive).
//  An image is attached to one drive at a time.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::EjectFloppy35Elsewhere (int slot, int drive, const std::string & path)
{
    constexpr int  kSlotCount  = 8;
    constexpr int  kDriveLimit = 8;
    HRESULT        hr          = S_OK;
    Sony35Drive  * other       = nullptr;



    for (int s = 0; s < kSlotCount; s++)
    {
        for (int d = 0; d < kDriveLimit; d++)
        {
            other = (s == slot && d == drive) ? nullptr : FindFloppy35 (s, d);

            if (other == nullptr || !other->HasDisk() || !MountedImageState::IsSamePath (other->GetImagePath(), path))
            {
                continue;
            }

            hr = other->Eject();
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::InsertStartupFloppies
//
//  After every drive is registered, so each address resolves.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHost::InsertStartupFloppies()
{
    for (const StartupFloppy & floppy : m_refs.startupFloppies)
    {
        MountDiagnosis  diagnosis;
        std::wstring    error;
        HRESULT         hr = InsertFloppy (FloppyMedium::ThreePointFiveInch, floppy.slot, floppy.drive, floppy.path, diagnosis, error);



        if (FAILED (hr))
        {
            m_blockMediaProblems.push_back (std::format (L"{}: {}", floppy.where, error));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::EjectFloppy35
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::EjectFloppy35 (int slot, int drive)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = FindFloppy35 (slot, drive);



    CBREx (target != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = target->Eject();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHost::AttachHardDisk
//
//  The image before is attached again when the new one fails, so a failed
//  change is no change.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHost::AttachHardDisk (int slot, int drive, const std::string & path, std::wstring & outError)
{
    HRESULT                  hr         = S_OK;
    HRESULT                  hrPrevious = S_OK;
    BlockDeviceMedia       * media      = nullptr;
    PortConfig             * port       = nullptr;
    const BlockDriveSpec   * spec       = nullptr;
    uint32_t                 maxBlocks  = 0;
    SiderCard              * sider      = nullptr;
    uint64_t                 imageBytes = 0;
    std::string              device;
    std::string              label      = "hard disk";
    std::wstring             notice;
    std::string              previous;
    std::wstring             ignored;



    for (AppleScsiCard * card : m_refs.scsiCards)
    {
        if (card->GetSlot() == slot && drive >= 0 && drive < AppleScsiCard::kTargets)
        {
            media = &card->GetTarget (drive).GetMedia();
        }
    }

    for (SiderCard * card : m_refs.siderCards)
    {
        if (card->GetDrive().GetSlot() == slot && drive >= 0 && card->HasDrive ((size_t) drive))
        {
            media = &card->GetDrive ((size_t) drive).GetMedia();
            sider = card;
        }
    }

    for (ProFileCard * card : m_refs.proFileCards)
    {
        if (card->GetDrive().GetSlot() == slot && drive == 0)
        {
            media     = &card->GetDrive().GetMedia();
            maxBlocks = card->GetDrive().GetCapacity();
        }
    }

    for (SlotConfig & entry : m_config->slots)
    {
        if (entry.slot == slot && drive >= 0 && (size_t) drive < entry.ports.size())
        {
            port = &entry.ports[(size_t) drive];
        }
    }

    CBREx (media != nullptr && port != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    spec = BlockDeviceCatalog::FindDrive (port->device);

    if (spec != nullptr)
    {
        label = spec->label;
    }

    hr = StorageCardWiring::CheckChdImage (GetBlockMediaFileIo(), path, sider != nullptr, label, outError);
    CHR (hr);

    if (sider != nullptr)
    {
        hr = StorageCardWiring::GetSiderImageBytes (GetBlockMediaFileIo(), path, imageBytes);
        CHRF (hr, outError = L"The image can't be read.");

        device = port->device;
        hr     = StorageCardWiring::ChooseSiderModel (imageBytes, device, notice, outError);
        CHR (hr);

        spec      = BlockDeviceCatalog::FindDrive (device);
        maxBlocks = spec->maxBlocks;
    }

    if (maxBlocks == 0)
    {
        spec = BlockDeviceCatalog::FindDrive (port->device);
        CBREx (spec != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

        maxBlocks = spec->maxBlocks;
    }

    previous = media->GetPath();

    hr = media->Attach (GetBlockMediaFileIo(), path, maxBlocks, ProbeBlockMedia (path), outError);

    if (SUCCEEDED (hr) && StorageCardWiring::RejectFloppyImage (*media, outError))
    {
        hr = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
    }

    if (FAILED (hr) && !previous.empty())
    {
        hrPrevious = media->Attach (GetBlockMediaFileIo(), previous, maxBlocks, ProbeBlockMedia (previous), ignored);
        IGNORE_RETURN_VALUE (hrPrevious, S_OK);
    }

    CHR (hr);

    port->image = path;

    if (sider != nullptr && !notice.empty())
    {
        port->device = device;
        sider->SetDriveModel (device, (size_t) drive);
        outError     = notice;
    }

Error:
    return hr;
}
