#include "Pch.h"

#include "Apple3MachineBuilder.h"
#include "MachineBuilder.h"
#include "Core/EmuCpu.h"
#include "Core/MachineConfig.h"
#include "Core/Prng.h"
#include "Machines/Apple2/Common/StockBootDisks.h"
#include "Machines/Apple3/Apple2EmulationImage.h"
#include "Machines/Apple3/Apple3ProFileCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Audio/DriveAudioMixer.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileDrive.h"
#include "Shell/MachineStorage.h"
#include "Devices/SerialTrafficLog.h"
#include "Shell/MachineConnectors.h"
#include "Machines/Apple3/Apple3VideoOutput.h"
#include "Machines/Apple3/Cpu6502Apple3.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/MachineHost.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/Store/WriteEndQueue.h"





static constexpr size_t         s_kBytesPerK         = 1024;
static constexpr int            s_kSerialPortNumber  = 1;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3MachineBuilder
//
////////////////////////////////////////////////////////////////////////////////

Apple3MachineBuilder::Apple3MachineBuilder (MachineHost & host, const MachineBuildServices & services, MachineBuilder & builder)
    : m_host     (host),
      m_services (services),
      m_builder  (builder)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Build
//
//  The system first, since the CPU has a reference to its memory map; the
//  CPU before the map is initialized, since the CPU's constructor maps its
//  RAM into the bus and the map replaces that mapping.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3MachineBuilder::Build (const MachineConfig & config)
{
    HRESULT  hr = S_OK;



    m_host.SetApple3 (std::make_unique<Apple3System> (m_host.GetMemoryBus()));

    CreateCpu();

    hr = CreateSystem (config);
    CHR (hr);

    WireDiskDrive (config);
    m_builder.WireDriveAudio (Apple3DiskController::kDriveCount);
    WireSound (config);
    WireSerialPort (config);

    hr = WireProFiles (config);
    CHR (hr);

    CreateVideo();

    hr = m_host.GetMemoryBus().Validate();
    CHR (hr);

    m_host.GetApple3()->PowerOn (*m_host.GetPrng());
    m_host.GetStorage().BindDiskDrives();
    m_host.GetCpu()->InitForEmulation (*m_host.GetPrng());

    LoadApple2Emulation (config);
    m_host.EnterApple2Emulation();

    m_host.AttachDevices();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateCpu
//
////////////////////////////////////////////////////////////////////////////////

void Apple3MachineBuilder::CreateCpu()
{
    std::unique_ptr<ICpu>   cpu = std::make_unique<Cpu6502Apple3> (m_host.GetMemoryBus(), m_host.GetApple3()->GetMmu());



    m_host.SetCpu (std::make_unique<EmuCpu> (m_host.GetMemoryBus(), std::move (cpu)));
    m_host.GetCpu()->GetCpu6502()->GetTrace().SetBankSource (&m_host.GetApple3()->GetMmu());

    if (m_services.GetTraceCapacity() > 0)
    {
        m_host.GetCpu()->EnableTrace (m_services.GetTraceCapacity());
    }

    m_host.GetInterruptController().SetCpu (m_host.GetCpu()->GetCpu());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateSystem
//
//  The system ROM must be the Apple ///'s 4K; a file of another size fails
//  the build with ERROR_INVALID_DATA. A missing file fails the config load
//  before this, through the missing-ROM path every machine uses.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3MachineBuilder::CreateSystem (const MachineConfig & config)
{
    HRESULT                    hr         = S_OK;
    std::vector<Byte>          rom;
    Apple3System             & system     = *m_host.GetApple3();
    const MachineDefinition  * definition = MachineDefinitions::Find (config.machineId);
    bool                       isRomSize  = false;



    hr = MachineBuilder::ReadRomFileBytes (config.systemRom.resolvedPath, rom);
    CHR (hr);

    isRomSize = rom.size() == kRomBytes;
    CBREx (isRomSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = system.Initialize (m_host.GetInterruptController(), (size_t) config.memoryK * s_kBytesPerK, rom);
    CHR (hr);

    system.GetDiskController().SetExternalDriveCount (config.externalDrives);
    system.GetKeyboard().SetHasDeleteKey (definition != nullptr && definition->hasApple3DeleteKey);

    m_host.GetRefs().keyboard     = &system.GetKeyboard();
    m_host.GetRefs().apple3Analog = &system.GetAnalogInputs();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadApple2Emulation
//
//  The Apple II ROM is on Apple's Apple II Emulation disk, which is a
//  download. A machine whose disk is missing or is another disk starts as an
//  Apple ///.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3MachineBuilder::LoadApple2Emulation (const MachineConfig & config)
{
    HRESULT               hr = S_OK;
    std::vector<Byte>     disk;
    Apple2EmulationImage  image;



    if (config.apple2Emulation != Apple2EmulationLanguage::None)
    {
        hr = MachineBuilder::ReadRomFileBytes (StockBootDisks::GetPath (StockBootDisks::Which::Apple2EmulationDisk), disk);

        if (SUCCEEDED (hr))
        {
            hr = image.Load (disk, config.apple2Emulation);
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_host.SetApple2EmulationImage (std::move (image));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireDiskDrive
//
//  The built-in drive is the Disk II logic's drive 1, at the slot 6
//  addresses, so the disk store, the drive widgets and the debugger access
//  it as the Disk II controller. Its clock is the floppy controller's, in
//  master clocks, not the CPU's ticks. The save and reload callbacks are
//  the Apple II machines', on the host, which outlives this builder.
//
//  The drives and their disks move between threads with the disk store's
//  token. A bay with no drive behind it fails a mount.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3MachineBuilder::WireDiskDrive (const MachineConfig & config)
{
    Disk2Controller  & diskII    = m_host.GetApple3()->GetDiskController().GetDiskII();
    MachineHost      * host      = &m_host;
    bool               isWatched = !m_services.IsImageWatchDisabled();



    diskII.SetThreadOwnership (m_host.GetDiskStore().GetThreadOwnership());

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            m_host.GetDiskStore().SetDriveAttached (slot, drive, config.IsDiskDriveAttached (slot, drive));
        }
    }

    m_host.GetRefs().diskController = &diskII;
    m_host.GetRefs().diskControllers.push_back (&diskII);   // read for fast floppies
    m_host.GetRefs().apple3Disk     = &m_host.GetApple3()->GetDiskController();
    m_host.GetApple3()->GetDiskController().SetCycleSources (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetCpu()->GetCycleCounterPtr());

    diskII.GetRecorder().SetInstructionAddressSource (m_host.GetCpu()->GetInstructionStartPtr());

    diskII.GetSignals().SetMotorOffFlushCallback ([host] ()
    {
        host->GetDiskStore().GetFlusher().SaveAllUnlessHeld();
        host->GetDiskStore().GetWriteEndQueue().RunReady();
        host->GetDiskStore().GetChangeMonitor().ApplyPendingReload();
        host->GetDiskStore().DrainIo();
    });

    diskII.GetSignals().SetIdleCallback ([host, isWatched] ()
    {
        host->GetDiskStore().GetWriteEndQueue().RunReady();

        if (isWatched)
        {
            host->GetDiskStore().GetChangeMonitor().ApplyPendingReload();
        }

        host->GetDiskStore().DrainIo();
    });

    m_host.GetDiskStore().SetMachineRestartCallback (m_services.requestPowerCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireSound
//
//  The speaker is the audio path's toggle log, as on an Apple II. The
//  beeper and the DAC are a source in the sound card mixer. Both count the
//  CPU's cycles, which are the time base's ticks.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3MachineBuilder::WireSound (const MachineConfig & config)
{
    Apple3Sound  & sound = m_host.GetApple3()->GetSound();



    sound.GetSpeaker().SetCycleCounter (m_host.GetCpu()->GetCycleCounterPtr());
    sound.SetTickSource (m_host.GetCpu()->GetCycleCounterPtr(), (double) config.clockSpeed);

    m_host.GetRefs().speaker = &sound.GetSpeaker();

    if (m_services.mockingboardAudioMixer != nullptr)
    {
        m_services.mockingboardAudioMixer->UnregisterAllSources();
        m_services.mockingboardAudioMixer->RegisterSource (&sound);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireSerialPort
//
//  The built-in 6551 is serial port 1, and the "serial" port setting
//  attaches its device. It takes each attachment a Super Serial Card does.
//  The serial log and the input journal include it through the serial chip
//  list; the system's device sync ticks it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3MachineBuilder::WireSerialPort (const MachineConfig & config)
{
    const PortConfig  * port = config.FindPort (kpszApple3SerialPortName);
    HRESULT             hr   = S_OK;



    m_host.GetApple3()->GetAcia().SetCommPort (Acia6551::kCommPortBuiltIn);
    m_host.GetRefs().serialChips.push_back (&m_host.GetApple3()->GetAcia());

    m_host.GetConnectors().SetSerialPort (s_kSerialPortNumber, &m_host.GetApple3()->GetAcia());

    hr = m_host.GetConnectors().ConnectSerialPort (s_kSerialPortNumber, (port != nullptr) ? port->device : std::string(),
                                                   (port != nullptr) ? port->path : std::string());
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireProFiles
//
//  A ProFile interface card in each slot that lists one, with the drive its
//  port lists, 5 or 10 MB, and the drive's image. An unknown drive is a
//  5 MB. A card without a drive isn't connected. When an image
//  fails to attach, the drive is empty, and the reason is added to the
//  machine's media problems. The drive's clock is the CPU's cycle count, for
//  the activity lamp.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3MachineBuilder::WireProFiles (const MachineConfig & config)
{
    HRESULT  hr = S_OK;



    for (const SlotConfig & slot : config.slots)
    {
        std::string             device   = slot.ports.empty() ? std::string (kpszProFile5Device) : slot.ports[0].device;
        const BlockDriveSpec  * drive    = BlockDeviceCatalog::FindDrive (device);
        std::wstring            error;
        Apple3ProFileCard     * card     = nullptr;
        HRESULT                 hrAttach = S_OK;



        if (!slot.enabled || slot.device != kpszApple3ProFileCardDevice || device.empty())
        {
            continue;
        }

        if (drive == nullptr || (device != kpszProFile5Device && device != kpszProFile10Device))
        {
            drive = BlockDeviceCatalog::FindDrive (kpszProFile5Device);
        }

        hr = m_host.GetApple3()->AttachProFileCard (slot.slot, std::make_unique<ProFileDrive> (slot.slot, drive->maxBlocks));
        CHR (hr);

        card = m_host.GetApple3()->GetProFileCard (slot.slot);
        card->GetDrive().SetClock (m_host.GetCpu()->GetBusCyclePtr());

        m_host.GetRefs().apple3ProFileCards.push_back (card);
        m_host.GetRefs().blockDeviceSources.push_back (card);
        m_host.GetRefs().replayMediaSources.push_back (card);

        if (slot.ports.empty() || slot.ports[0].image.empty())
        {
            continue;
        }

        hrAttach = card->GetDrive().GetMedia().Attach (m_host.GetStorage().GetBlockMediaFileIo(), slot.ports[0].image, drive->maxBlocks,
                                                       m_host.GetStorage().ProbeBlockMedia (slot.ports[0].image), error);

        if (FAILED (hrAttach))
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, ProFile: {}", slot.slot, error), BlockMediaProblem::Drive { true, slot.slot, 0 } });
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateVideo
//
////////////////////////////////////////////////////////////////////////////////

void Apple3MachineBuilder::CreateVideo()
{
    auto  output = std::make_unique<Apple3VideoOutput> (m_host.GetApple3()->GetVideo());



    // The last machine's scanner has pointers to its freed devices, and its
    // scanline table can have a split screen. The Apple /// uses neither.
    m_host.GetVideoScanner() = VideoScanner();
    m_host.GetScanlineSwitches().Reset (0);

    m_builder.CreateVideoModes();
    output->SetApple2Modes (m_host.GetRefs().loRes, m_host.GetRefs().hiRes);

    m_host.GetRefs().apple3Video     = output.get();
    m_host.GetRefs().activeVideoMode = output.get();
    m_host.GetVideoModes().push_back (std::move (output));
}
