#include "Pch.h"

#include "MachineBuilder.h"
#include "Apple3MachineBuilder.h"
#include "Machines/Apple3/Apple3VideoOutput.h"
#include "StorageCardWiring.h"

#include "Audio/DriveAudioMixer.h"
#include "Audio/PrinterAudioSource.h"
#include "Core/ComponentRegistry.h"
#include "Core/CpuFactory.h"
#include "Core/JsonParser.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/Prng.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/SerialPortDevice.h"
#include "Devices/SerialTrafficLog.h"
#include "Seams/IByteStreamFactory.h"
#include "Devices/Printer/PrintRaster.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Core/TextEncoding.h"
#include "Machines/MachineDefinitions.h"
#include "Machines/MachineDeviceTypes.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleLoResMode.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Common/ExpansionRomBus.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple2/Common/ParallelFirmware.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple2/Common/SscSwitches.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Audio/Floppy35AudioSource.h"
#include "Audio/HardDiskAudioSource.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"
#include "Machines/Apple2/Apple2eGs/Apple2eGs.h"
#include "Machines/Apple2/Apple2eGs/GsIoPage.h"
#include "Machines/Apple2/Apple2gs/FpiClock.h"
#include "Devices/RomGeneration.h"
#include "Devices/Scc8530.h"
#include "Machines/Apple2/Apple2cPlus/MigChip.h"
#include "Devices/Floppy35/LironCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/StockHardDiskImage.h"
#include "Print/PrintJobStore.h"
#include "Print/PrinterWorker.h"
#include "WasapiAudio.h"
#include "../AssetBootstrap.h"
#include "Machines/Apple2/Common/CharacterRomData.h"
#include "Machines/MachineDefinition.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::MachineBuilder
//
////////////////////////////////////////////////////////////////////////////////

MachineBuilder::MachineBuilder (MachineHost & host, const MachineBuildServices & services)
    : m_host (host),
      m_services (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::Build
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineBuilder::Build (const MachineConfig & config)
{
    HRESULT                    hr         = S_OK;
    const MachineDefinition  * definition = MachineDefinitions::Find (config.machineId);



    //  The registry the device pass creates from. This used to be filled by
    //  EmulatorShell::Initialize, between initializing OLE and allocating
    //  framebuffers, so a machine built by anything other than a starting
    //  window came up with every registry-made device missing -- and
    //  silently, because an unknown device type is a diagnostic and a
    //  `continue`. The machine that needs the factories is the one being
    //  built, and this is where it is built.
    ComponentRegistry::RegisterBuiltinDevices (m_host.GetRegistry());
    m_host.GetStorage().GetBlockMediaProblems().clear();

    //  The Apple /// has no ROM device to change the count, and the host can
    //  have the ROM identity of the machine it had before.
    RomGeneration::Bump();

    //  The serial attachments report again as they are made.
    m_host.GetSerialLinkReports().Clear();
    m_host.GetConnectors().SetHostServices (MachineConnectors::HostServices { m_services.hostNetwork,
                                                                              m_services.hostSerialPorts,
                                                                              (m_services.serialLog != nullptr) ? m_services.serialLog->get() : nullptr,
                                                                              m_services.listenGate });

    //  The Apple /// isn't an Apple II, so Apple3MachineBuilder builds it.
    if (definition != nullptr && definition->hasBankedMemory)
    {
        return Apple3MachineBuilder (m_host, m_services, *this).Build (config);
    }

    hr = CreateMemoryDevices (config);
    CHR (hr);

    WireLanguageCard();
    WireAuxCard (config);

    WirePremiumSoftCard (config);

    // //c banked ROM: layer the $C028 bank-switch coordinator + no-slots
    // $Cxxx routing on top of the flat bank-0 split WireLanguageCard just
    // did. Without this a //c has no ROM banking (and no SetNoExternalSlots),
    // so $C800 floats and the firmware derails to a garbage screen. No-op for
    // non-banked machines (romBankSize == 0).
    WireBankedRom();

    // //c Plus: the MIG is in the internal ROM window, so it goes in
    // after the bank coordinator it consults.
    StorageCardWiring (*this, m_host, m_services).WireMig();

    CreateVideoModes();

    // Overlapping device address ranges are a build error, not something to
    // discover when the guest reads one of them.
    hr = m_host.GetMemoryBus().Validate();
    CHR (hr);

    hr = CreateCpu (config);
    CHR (hr);

    WireJoyport();

    WirePageTable();

    WireFloatingBus();
    MarkVideoWatchPages();

    m_host.GetStorage().InsertStartupFloppies();

    // A journal that was on before a machine switch records against the new
    // devices too.
    m_host.AttachDevices();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateMemoryDevices
//
//  Builds the machine's address space from its config: character ROM, RAM
//  regions, system ROM, soft switches, and the slot cards.
//
//  Devices are added to the bus AND kept in an owned list, because the bus
//  holds raw pointers -- it is a routing table, not an owner -- so the owned
//  list is what keeps them alive and what a machine switch tears down.
//
//  Aux-bank RAM regions are SKIPPED here. The Apple2eMmu owns the auxiliary
//  64 KiB internally and re-points pages at it, so adding a bus device for the
//  same addresses would put two claimants on one range. The first main region
//  is remembered separately, since the MMU page-table wiring needs to name it.
//
//  A missing or unreadable character ROM falls back to the embedded font
//  rather than failing. Text is how the machine tells the user anything,
//  including that something is wrong, so a machine that boots with the wrong
//  font is far more useful than one that will not boot at all.
//
//  System ROM has two shapes. A flat image (//e and earlier) maps directly. A
//  banked image (//c) has its BANK 0 added here as an ordinary flat
//  $C000-$FFFF device, specifically so the normal WireLanguageCard split
//  applies unchanged; the $C028 bank flip is layered on afterwards by
//  WireBankedRom. Building the banking into this step would fork the
//  language-card wiring for one machine.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineBuilder::CreateMemoryDevices (const MachineConfig & config)
{
    HRESULT  hr      = S_OK;
    bool     romOk   = false;



    std::wstring  wideError;
    std::string   error;
    std::string   charRomPath;



    // Load character generator ROM (used by video renderers, not on bus). A
    // --videorom file replaces the one the config specifies.
    charRomPath = m_host.GetCharacterRomOverride().empty() ? config.characterRom.resolvedPath
                                                           : m_host.GetCharacterRomOverride();

    if (!charRomPath.empty())
    {
        HRESULT hrChar = m_host.GetCharacterRom().LoadFromFile (charRomPath);

        if (FAILED (hrChar))
        {
            DEBUGMSG (L"Failed to load character ROM '%hs', using fallback\n",
                      charRomPath.c_str());
            m_host.GetCharacterRom().LoadEmbeddedFallback();
        }
    }
    else
    {
        m_host.GetCharacterRom().LoadEmbeddedFallback();
    }

    // RAM regions. Skip aux-bank entries: the Apple2eMmu owns the
    // auxiliary 64 KiB internally. Track the main RAM RamDevice for
    // MMU page-table wiring.
    for (const auto & region : config.ram)
    {
        Word                        start  = 0;
        Word                        end    = 0;
        std::unique_ptr<RamDevice>  device;

        if (!region.bank.empty())
        {
            continue;
        }

        start = region.address;
        end = static_cast<Word> (region.address + region.size - 1);

        device = std::make_unique<RamDevice> (start, end);
        device->AttachPages (m_host.GetMemoryBus());

        if (m_host.GetRefs().mainRamDev == nullptr)
        {
            m_host.GetRefs().mainRamDev = device.get();
        }

        m_host.GetMemoryBus().AddDevice (device.get());
        m_host.GetOwnedDevices().push_back (std::move (device));
    }

    // System ROM. Two shapes:
    //   - Flat (//e and earlier): one image mapped at systemRom.address.
    //   - Banked (//c): a multi-bank file whose active bank is toggled at
    //     runtime. Bank 0 is added here as a flat $C000-$FFFF image so the
    //     normal WireLanguageCard split (LC + CxxxRomRouter) applies; the
    //     Apple2cRomBank is layered on afterward (WireBankedRom) to
    //     enable the $C028 flip.
    if (config.systemRom.romBankSize != 0)
    {
        std::vector<Byte>  fileBytes;
        Word               romStart  = 0;
        Word               romEnd    = 0;

        hr = ReadRomFileBytes (config.systemRom.resolvedPath, fileBytes);

        if (FAILED (hr) || fileBytes.size() < config.systemRom.romBankSize)
        {
            wideError = L"Cannot read banked system ROM: " +
                        TextEncoding::NarrowToWide (config.systemRom.resolvedPath);
            CBRN (false, wideError.c_str());
        }

        romStart = config.systemRom.address;
        romEnd = static_cast<Word> (config.systemRom.address + config.systemRom.romBankSize - 1);

        auto device = RomDevice::CreateFromData (romStart, romEnd,
                                                 fileBytes.data(),
                                                 config.systemRom.romBankSize);

        m_host.GetMemoryBus().AddDevice (device.get());
        m_host.GetOwnedDevices().push_back (std::move (device));
    }
    else
    {
        Word romStart = config.systemRom.address;
        Word romEnd   = static_cast<Word> (config.systemRom.address + config.systemRom.fileSize - 1);

        auto device = RomDevice::CreateFromFile (romStart,
                                                 romEnd,
                                                 config.systemRom.resolvedPath,
                                                 error);

        romOk = (device != nullptr);

        if (!romOk)
        {
            wideError = TextEncoding::NarrowToWide (error);
            CBRN (false, wideError.c_str());
        }

        m_host.GetMemoryBus().AddDevice (device.get());
        m_host.GetOwnedDevices().push_back (std::move (device));
    }

    // Internal motherboard devices
    for (const auto & idev : config.internalDevices)
    {
        DeviceConfig                   devCfg;
        std::unique_ptr<MemoryDevice>  device;
        devCfg.type = idev.type;

        // The //e MMU is a coordinator object, not a bus device -- it
        // owns the auxiliary 64 KiB and rebinds the page table on every
        // banking-changed event. Instantiate it directly here; full
        // wiring (siblings, Initialize) happens after the device pass.
        if (devCfg.type == MachineDeviceTypes::kMmu)
        {
            m_host.SetMmu (std::make_unique<Apple2eMmu>());
            continue;
        }

        //  Built once the parts they connect to are, in WireGsSerialPorts and
        //  WireGsClock.
        if (devCfg.type == MachineDeviceTypes::kScc8530 || devCfg.type == MachineDeviceTypes::kFpiClock)
        {
            continue;
        }

        device = m_host.GetRegistry().Create (devCfg.type, devCfg, m_host.GetMemoryBus());

        if (!device)
        {
            DEBUGMSG (L"Warning: Unknown device type '%hs'\n", devCfg.type.c_str());
            continue;
        }

        // Track specific device pointers for quick access
        if (devCfg.type == "apple2-family-keyboard" ||
            devCfg.type == "apple2e-family-keyboard")
        {
            m_host.GetRefs().keyboard = static_cast<AppleKeyboard *> (device.get());

            // Resolve the derived //e pointer here, where the configured
            // device type already says which keyboard was built, rather than
            // dynamic_cast-ing it back out of the base pointer at each use.
            if (devCfg.type == "apple2e-family-keyboard")
            {
                m_host.GetRefs().iieKeyboard =
                    static_cast<Apple2eKeyboard *> (m_host.GetRefs().keyboard);
            }
        }
        else if (devCfg.type == "apple2-family-softswitches" ||
                 devCfg.type == "apple2e-family-softswitches")
        {
            m_host.GetRefs().softSwitches = static_cast<AppleSoftSwitchBank *> (device.get());

            // Resolve the derived //e pointer here, where the configured
            // device type already says which bank was built, rather than
            // dynamic_cast-ing it back out of the base pointer at each use.
            if (devCfg.type == "apple2e-family-softswitches")
            {
                m_host.GetRefs().iieSoftSwitches =
                    static_cast<Apple2eSoftSwitchBank *> (m_host.GetRefs().softSwitches);
            }
        }
        else if (devCfg.type == "apple2-family-gameport")
        {
            m_host.GetRefs().gamePort = static_cast<AppleGamePort *> (device.get());
        }
        else if (devCfg.type == "apple2-family-speaker")
        {
            m_host.GetRefs().speaker = static_cast<AppleSpeaker *> (device.get());
        }
        else if (devCfg.type == "apple2-family-cassette")
        {
            m_host.GetRefs().cassettePort = static_cast<CassettePort *> (device.get());
        }

        m_host.GetMemoryBus().AddDevice (device.get());
        m_host.GetOwnedDevices().push_back (std::move (device));
    }

    // Wire IIe keyboard <-> softswitch sibling so $C00C-$C00F reaches
    // the softswitch (the keyboard's range $C000-$C063 would otherwise
    // eat it).
    {
        auto * iieKbd = m_host.GetRefs().iieKeyboard;
        auto * iieSw  = m_host.GetRefs().iieSoftSwitches;

        // One test per device, with everything that device owns wired inside
        // it. The sibling link needs both, so it nests rather than adding a
        // second test of either -- the machines that have one of these have
        // the other, but nothing here depends on that.
        if (iieKbd != nullptr)
        {
            if (iieSw != nullptr)
            {
                iieKbd->SetSoftSwitchSibling (iieSw);
                iieSw->SetKeyboard           (iieKbd);
            }

            if (m_host.GetRefs().speaker != nullptr)
            {
                iieKbd->SetSpeakerSibling (m_host.GetRefs().speaker);
            }

            if (m_host.GetMmu() != nullptr)
            {
                iieKbd->SetMmu (m_host.GetMmu());
            }

            if (m_host.GetVideoTiming() != nullptr)
            {
                iieKbd->SetVideoTiming (m_host.GetVideoTiming());
            }
        }

        if (iieSw != nullptr)
        {
            if (m_host.GetVideoTiming() != nullptr)
            {
                iieSw->SetVideoTiming (m_host.GetVideoTiming());
            }

            if (m_host.GetMmu() != nullptr)
            {
                iieSw->SetMmu (m_host.GetMmu());
            }
        }
    }

    // Initialize the //e MMU once main RAM exists. The MMU rebinds the
    // page table for $0000-$BFFF based on RAMRD/RAMWRT/ALTZP/80STORE.
    if (m_host.GetMmu() != nullptr && m_host.GetRefs().mainRamDev != nullptr)
    {
        HRESULT hrMmu = m_host.GetMmu()->Initialize (
            &m_host.GetMemoryBus(),
            m_host.GetRefs().mainRamDev,
            nullptr,
            nullptr,
            nullptr,
            m_host.GetRefs().iieSoftSwitches);

        if (FAILED (hrMmu))
        {
            DEBUGMSG (L"Apple2eMmu::Initialize failed (hr=0x%08x)\n", hrMmu);
        }
        else if (config.noSlotClock)
        {
            m_host.GetMmu()->EnableNoSlotClock();
            m_host.GetRefs().noSlotClock = m_host.GetMmu()->GetNoSlotClock();
        }
    }

    // Slot devices and slot ROMs. The last machine's Disk II ROMs go with its
    // devices.
    m_host.GetStorage().ClearDisk2Roms();

    for (const auto & slot : config.slots)
    {
        // A slot the user disabled in Machine configuration installs neither its
        // device nor its slot ROM -- e.g. removing the slot-6 Disk II
        // controller actually stops the machine from booting off floppy.
        if (!slot.enabled)
        {
            continue;
        }

        // The machine steps one coprocessor, so a second SoftCard isn't
        // installed.
        if (slot.device == kpszSoftCardDevice && m_host.GetRefs().coprocessor != nullptr)
        {
            continue;
        }

        // Slot device (e.g., disk-ii)
        if (!slot.device.empty())
        {
            DeviceConfig                   devCfg;
            std::unique_ptr<MemoryDevice>  device;
            devCfg.type    = slot.device;
            devCfg.slot    = slot.slot;
            devCfg.hasSlot = true;

            device = m_host.GetRegistry().Create (devCfg.type, devCfg, m_host.GetMemoryBus());

            if (!device)
            {
                DEBUGMSG (L"Warning: Unknown slot device type '%hs'\n", devCfg.type.c_str());
            }
            else
            {
                MemoryDevice *  raw = device.get();

                if (slot.device == kpszParallelPrinterDevice)
                {
                    WireParallelPrinter (slot, *static_cast<PrinterCard *> (raw));
                }

                m_host.GetMemoryBus().AddDevice (device.get());
                m_host.GetOwnedDevices().push_back (std::move (device));

                if (slot.device == kpszSuperSerialCardDevice)
                {
                    WireSuperSerialCard (slot, *static_cast<SuperSerialCard *> (raw));
                }
                else if (slot.device == kpszMemoryExpansionDevice)
                {
                    WireMemoryExpansion (slot, *static_cast<MemoryExpansionCard *> (raw));
                }
                else if (slot.device == kpszThunderClockDevice)
                {
                    m_host.GetRefs().thunderClocks.push_back (static_cast<ThunderClockCard *> (raw));
                }
                else if (slot.device == kpszSoftCardDevice)
                {
                    WireSoftCard (config, *static_cast<Z80Card *> (raw));
                }
                else if (slot.device == kpszAppleScsiCardDevice)
                {
                    StorageCardWiring (*this, m_host, m_services).WireAppleScsiCard (slot, *static_cast<AppleScsiCard *> (raw));
                }
                else if (slot.device == kpszProFileCardDevice)
                {
                    StorageCardWiring (*this, m_host, m_services).WireProFileCard (slot, *static_cast<ProFileCard *> (raw));
                }
                else if (slot.device == kpszApple35CardDevice)
                {
                    StorageCardWiring (*this, m_host, m_services).WireApple35Card (slot, *static_cast<Apple35ControllerCard *> (raw));
                }
                else if (slot.device == kpszSiderCardDevice)
                {
                    StorageCardWiring (*this, m_host, m_services).WireSiderCard (slot, *static_cast<SiderCard *> (raw));
                }
                else if (slot.device == kpszLironCardDevice)
                {
                    StorageCardWiring (*this, m_host, m_services).WireLironCard (slot, *static_cast<LironCard *> (raw));
                }
            }
        }

        // This card's firmware is Casso's, so its slot ROM is installed from
        // bytes in the program rather than from a ROM file.
        if (slot.device == kpszThunderClockDevice)
        {
            InstallSlotFirmware (slot.slot, ThunderClockCard::GetFirmware());
        }

        // Slot ROM at $Cs00-$CsFF
        if (!slot.rom.empty())
        {
            Word romStart = static_cast<Word> (0xC000 + slot.slot * 0x100);
            Word romEnd   = static_cast<Word> (romStart + slot.romSize - 1);

            auto device = RomDevice::CreateFromFile (romStart,
                                                     romEnd,
                                                     slot.resolvedRomPath,
                                                     error);

            if (device == nullptr)
            {
                wideError = TextEncoding::NarrowToWide (error);
                CBRN (false, wideError.c_str());
            }

            // On //e the Apple2eMmu owns the $C100-$CFFF router and
            // dispatches between internal ROM and slot ROMs based on
            // INTCXROM/SLOTC3ROM/INTC8ROM. On ][/][+, the slot ROM is
            // bus-resident as before (no INTCXROM concept).
            if (m_host.GetMmu() != nullptr)
            {
                std::vector<Byte>  bytes (slot.romSize);

                for (size_t i = 0; i < slot.romSize; i++)
                {
                    bytes[i] = device->Read (static_cast<Word> (romStart + i));
                }

                m_host.GetMmu()->AttachSlotRom (slot.slot, std::move (bytes));
            }
            else
            {
                m_host.GetMemoryBus().AddDevice (device.get());
            }

            if (slot.device == kpszDiskIiDevice)
            {
                WireDisk2Roms (*static_cast<RomDevice *> (device.get()), slot);
            }

            m_host.GetOwnedDevices().push_back (std::move (device));
        }
    }

    // Apple //c: the built-in 5.25" drive is an IWM at slot 6 ($C0E0-$C0EF).
    // Unlike the //e it is not a card in a slot, so it is created here rather
    // than from the config's (empty) slot list. Its $C600 boot firmware is part
    // of the internal //c ROM (served by the no-slots CxxxRomRouter set in
    // WireBankedRom), so no slot ROM is attached -- only the controller,
    // in IWM mode so the reset firmware's mode/status probe passes.
    // //c IOU mouse: destroyed with the outgoing machine, rebuilt
    // below for the //c. The keyboard/soft-switch bank holding the old
    // pointer are torn down with the same machine, and the CPU thread is
    // stopped during construction, so no stale-pointer window exists.
    m_host.SetMouse (nullptr);

    if (m_host.GetConfig().systemRom.romBankSize != 0)
    {
        if (m_host.GetCurrentMachineName() == L"Apple2cPlus")
        {
            auto port = std::make_unique<Apple2cPlusDiskPort>();

            StorageCardWiring (*this, m_host, m_services).WireApple2cPlusDrives (*port);

            // 5.25-inch drives at the end of the disk port's chain are a
            // Disk II controller's, in IWM mode at $C0E0. The port has the
            // IWM, and the controller's drives are its 5.25-inch drives.
            if (port->GetFloppyCount() > 0)
            {
                auto floppies = std::make_unique<Disk2Controller> (6);

                floppies->SetIwmMode (true);
                floppies->SetPort (port.get());
                m_host.GetMemoryBus().AddDevice (floppies.get());
                m_host.GetOwnedDevices().push_back (std::move (floppies));
            }
            else
            {
                m_host.GetMemoryBus().AddDevice (port.get());
            }

            m_host.GetOwnedDevices().push_back (std::move (port));
        }
        else
        {
            auto iwm = std::make_unique<Disk2Controller> (6);
            iwm->SetIwmMode (true);
            StorageCardWiring (*this, m_host, m_services).WireDiskPortChain (*iwm);
            m_host.GetMemoryBus().AddDevice (iwm.get());
            m_host.GetOwnedDevices().push_back (std::move (iwm));
        }

        // //c built-in IOU mouse: not a bus device -- the keyboard
        // ($C048 ack, $C063 button) and soft-switch bank ($C015/$C017/$C019
        // status, $C066/$C067 direction, $C058-$C05F IOU programming,
        // $C078/$C079 gate, $C070 VBL clear) forward its register surface;
        // the real ROM 4 mouse firmware (phantom slot 7) runs against it.
        // IRQ lines aggregate through the shared interrupt controller; the
        // CPU cycle fan-out tick is wired in CreateCpu.
        {
            HRESULT                  hrIc   = S_OK;
            Apple2eKeyboard        * iieKbd = nullptr;
            Apple2eSoftSwitchBank  * iieSw  = nullptr;

            m_host.SetMouse (std::make_unique<AppleMouse> ());

            hrIc = m_host.GetMouse()->AttachInterruptController (&m_host.GetInterruptController());
            IGNORE_RETURN_VALUE (hrIc, S_OK);

            m_host.GetMouse()->SetBus (&m_host.GetMemoryBus());

            // The firmware's screen holes are main RAM, whatever the CPU's
            // banking. Without an MMU nothing banks the holes, the buffer is
            // null and the bus serves them.
            m_host.GetMouse()->SetMainRam (GetMainRamBuffer());

            if (m_host.GetVideoTiming() != nullptr)
            {
                m_host.GetMouse()->SetVideoTiming (m_host.GetVideoTiming());
            }

            iieKbd = m_host.GetRefs().iieKeyboard;
            iieSw = m_host.GetRefs().iieSoftSwitches;

            if (iieKbd != nullptr)
            {
                iieKbd->SetMouse (m_host.GetMouse());

                // Enable the //c case switches ($C060 80/40 read + the
                // keyboard-layout remap). Dormant on the //e.
                iieKbd->SetApple2cMode (true);
            }

            if (iieSw != nullptr)
            {
                iieSw->SetMouse (m_host.GetMouse());
            }
        }

        // //c dual 6551 ACIA serial ports (phantom slots 1 & 2): port 1
        // ($C098) = printer, port 2 ($C0A8) = modem. Built in like the IWM
        // (the //c has no config slots) -- the serial firmware is part of the
        // internal //c ROM. Each raises IRQs through the shared interrupt
        // controller. AttachSerialDevices connects each to the device on its
        // back-panel port; a port with no device has nothing attached. Both
        // are ticked with the CPU so their character timing follows its clock.
        for (int slot = 1; slot <= 2; ++slot)
        {
            HRESULT                    hrIc  = S_OK;
            std::unique_ptr<Acia6551>  acia;
            std::string                title = std::format ("Serial port {}", slot);

            Word  base = static_cast<Word> (Acia6551::kSlotIoBase
                                            + slot * Acia6551::kSlotIoStride
                                            + Acia6551::kAciaRegOffset);
            acia = std::make_unique<Acia6551> (base);

            hrIc = acia->AttachInterruptController (&m_host.GetInterruptController());
            IGNORE_RETURN_VALUE (hrIc, S_OK);

            acia->SetCpuClockHz      (m_host.GetConfig().clockSpeed);
            acia->SetDiagnosticsName (std::format ("serial-port-{}", slot), title);
            acia->SetCommPort        ((Byte) (Acia6551::kCommPortBuiltIn | slot));

            m_host.GetRefs().serialChips.push_back (acia.get());
            m_host.GetMemoryBus().AddDevice (acia.get());
            m_host.GetConnectors().SetSerialPort (slot, acia.get());
            m_host.GetOwnedDevices().push_back (std::move (acia));
        }

        AttachSerialDevices (config);

        WireZRam (config);

        // The //c's memory expansion, at slot 4's $C0C0. The internal ROM has
        // its firmware, so only the registers are added. A //c with a Z-RAM has
        // no room for it.
        if (config.memoryExpansionKB > 0 && m_host.GetZRam() == nullptr)
        {
            HRESULT                               hrMemory = S_OK;
            std::string                           errors;
            std::unique_ptr<MemoryExpansionCard>  memory   = std::make_unique<MemoryExpansionCard> (
                MemoryExpansionCard::kApple2cSlot, MemoryExpansionCard::Form::BuiltIn, m_host.GetMemoryBus());

            hrMemory = memory->SetMemory (config.memoryExpansionKB, errors);
            IGNORE_RETURN_VALUE (hrMemory, S_OK);

            m_host.GetMemoryBus().AddDevice (memory.get());
            m_host.GetRefs().memoryExpansions.push_back (memory.get());
            m_host.GetOwnedDevices().push_back (std::move (memory));
        }
    }

    WireGsSerialPorts (config);

    WireDiskControllers (config);

    for (Disk2Controller * dc : m_host.GetRefs().diskControllers)
    {
        for (int drive = 0; drive < Disk2Controller::kDriveCount; drive++)
        {
            dc->SetDriveAttached (drive, config.IsDiskDriveAttached (dc->GetSlot(), drive));
        }
    }

    WireDriveAudio (Disk2Controller::kDriveCount);

    // Bytes from the last machine that were never drained are not this
    // machine's to print. The teardown before a build stops the drain.
    if (m_services.printerWorker == nullptr || !m_services.printerWorker->IsRunning())
    {
        m_host.GetPrinterRing().Clear();
    }

    if (m_host.GetRefs().printerRing != nullptr)
    {
        StartPrinterDrain (m_host, m_services.printerWorker, m_services.printerAutoOpenActivity);
    }

    hr = WireMockingboards();
    CHR (hr);

    hr = WireUthernet (config);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireSecondDiskAudio
//
//  A source for each Disk II card after the main one, for both of its drives.
//  They follow the main card's drive sources in the list, in the order of
//  MachineRefs::diskControllers. With a source each, one card's motor
//  stopping doesn't silence the other's.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireSecondDiskAudio()
{
    for (Disk2Controller * controller : m_host.GetRefs().diskControllers)
    {
        std::unique_ptr<Disk2AudioSource>  source;



        if (controller == m_host.GetRefs().diskController)
        {
            continue;
        }

        source = std::make_unique<Disk2AudioSource>();
        source->SetPan (DriveAudioMixer::kSpeakerCenter, DriveAudioMixer::kSpeakerCenter);
        m_services.driveAudioMixer->RegisterSource (source.get());

        if (m_services.driveMotorVolume != nullptr)
        {
            source->SetVolumes (*m_services.driveMotorVolume, *m_services.driveHeadVolume, *m_services.driveDoorVolume);
        }

        controller->GetSignals().SetAudioSink (source.get());
        m_services.diskAudioSources->push_back (std::move (source));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::IsOtherDiskMotorOn
//
////////////////////////////////////////////////////////////////////////////////

bool MachineBuilder::IsOtherDiskMotorOn (const Disk2Controller * controller) const
{
    const std::vector<Disk2Controller *> & all = m_host.GetRefs().diskControllers;



    return std::any_of (all.begin(), all.end(), [controller] (const Disk2Controller * other) { return other != controller && other->GetLines().IsMotorOn(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireMockingboards
//
//  Attaches each Mockingboard's two VIA timer interrupts to the shared
//  controller, and registers its two PSG audio sources (PSG #1 hard left, PSG
//  #2 hard right) and its voice source with the Mockingboard mixer. The mixer
//  has pointers to the cards' sources, which are dropped on the next teardown.
//
//  On the //e the Apple2eMmu's CxxxRomRouter owns $C100-$CFFF, so a bus device
//  at $Cn00 would be shadowed. Each card is registered as its slot's active
//  I/O device, and the router delegates that page to it (INTCXROM=0). On the
//  ][ and ][+ there is no MMU and the card is bus-resident.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineBuilder::WireMockingboards()
{
    HRESULT       hr   = S_OK;
    MachineRefs & refs = m_host.GetRefs();



    refs.mockingboard = nullptr;
    refs.mockingboards.clear();

    if (m_services.mockingboardAudioMixer != nullptr)
    {
        m_services.mockingboardAudioMixer->UnregisterAllSources();
    }

    for (auto & dev : m_host.GetOwnedDevices())
    {
        MockingboardCard *  mb = dynamic_cast<MockingboardCard *> (dev.get());

        if (mb != nullptr)
        {
            refs.mockingboards.push_back (mb);
        }
    }

    for (MockingboardCard * mb : refs.mockingboards)
    {
        hr = mb->AttachInterruptController (&m_host.GetInterruptController());
        CHR (hr);

        if (m_services.mockingboardAudioMixer != nullptr)
        {
            m_services.mockingboardAudioMixer->RegisterSource (mb->GetAudioSource (0));
            m_services.mockingboardAudioMixer->RegisterSource (mb->GetAudioSource (1));

            // Only the sound and speech card has a speech chip.
            if (mb->GetSpeech() != nullptr)
            {
                m_services.mockingboardAudioMixer->RegisterSource (mb->GetSpeechAudioSource());
            }
        }

        if (m_services.wasapiAudio != nullptr)
        {
            mb->SetSampleRate (m_services.wasapiAudio->GetSampleRate());
        }

        if (m_host.GetMmu() != nullptr)
        {
            m_host.GetMmu()->GetCxxxRouter()->SetSlotIoDevice (mb->GetSlot(), mb);
        }
    }

    refs.mockingboard = refs.mockingboards.empty() ? nullptr : refs.mockingboards.front();

    for (MockingboardCard * mb : refs.mockingboards)
    {
        mb->SetIsSecondCard (mb != refs.mockingboard);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireSoftCard
//
//  On a //e the MMU's router is the device for $C100-$CFFF, and it sends a
//  slot's page to the card only when INTCXROM and SLOTC3ROM select the slot. A
//  card on the bus as well would take slot 1's page ahead of the router.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireSoftCard (const MachineConfig & config, Z80Card & card)
{
    Apple2eMmu  * mmu = m_host.GetMmu();



    if (mmu != nullptr)
    {
        m_host.GetMemoryBus().RemoveDevice (&card);
        mmu->GetCxxxRouter()->SetSlotIoDevice (card.GetSlot(), &card);
    }

    card.Set6502Name (config.cpu);
    m_host.GetRefs().coprocessor = &card;
    m_host.GetRefs().softCard    = &card;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireZRam
//
//  A //c only. The //c Plus has no socket for the board.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireZRam (const MachineConfig & config)
{
    ZRam::Model            model = ZRam::GetModelFromNumber (config.zramModel);
    Apple2eMmu           * mmu   = m_host.GetMmu();
    std::unique_ptr<ZRam>  zram;



    if (model != ZRam::Model::kNone && mmu != nullptr && m_host.GetCurrentMachineName() == L"Apple2c")
    {
        zram = std::make_unique<ZRam> (model, config.zramKB, m_host.GetMemoryBus(), *mmu);

        if (zram->GetZ80Card() != nullptr)
        {
            zram->GetZ80Card()->Set6502Name (config.cpu);
        }

        m_host.GetRefs().coprocessor = zram->GetZ80Card();
        m_host.SetZRam (std::move (zram));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WirePremiumSoftCard
//
//  The //e is the only machine with an auxiliary slot. The card changes where
//  the language card's auxiliary RAM is, so the language card is wired first.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WirePremiumSoftCard (const MachineConfig & config)
{
    const std::wstring  & machine = m_host.GetCurrentMachineName();
    Apple2eMmu          * mmu     = m_host.GetMmu();
    bool                  isIIe   = machine == L"Apple2e" || machine == L"Apple2eEnhanced";



    if (config.auxCard == kpszPremiumSoftCard && mmu != nullptr && isIIe)
    {
        m_host.SetPremiumSoftCard (std::make_unique<PremiumSoftCard> (config.clockSpeed, m_host.GetMemoryBus(), *mmu));
        m_host.GetPremiumSoftCard()->Set6502Name (config.cpu);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireUthernet
//
//  Finds the Uthernet II the slot loop installed, if any, and connects its
//  interrupt line, the PC's network and the settings from its slot entry.
//  The card has no ROM, so the //e's Cxxx router has no slot device to add.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineBuilder::WireUthernet (const MachineConfig & config)
{
    HRESULT                      hr       = S_OK;
    UthernetCard               * card     = nullptr;
    const NetworkCardSettings  * settings = nullptr;
    NetworkCardSettings          defaults;



    m_host.GetRefs().uthernet = nullptr;

    for (auto & dev : m_host.GetOwnedDevices())
    {
        card = dynamic_cast<UthernetCard *> (dev.get());

        if (card != nullptr)
        {
            break;
        }
    }

    BAIL_OUT_IF (card == nullptr, S_OK);

    settings = &defaults;

    for (const SlotConfig & slot : config.slots)
    {
        if (slot.enabled && slot.slot == card->GetSlot())
        {
            settings = &slot.network;
        }
    }

    hr = card->AttachInterruptController (&m_host.GetInterruptController());
    CHR (hr);

    card->SetListenGate (m_services.listenGate);
    card->AttachNetwork (m_services.hostNetwork, *settings);
    m_host.GetRefs().uthernet = card;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireDiskControllers
//
//  Points every Disk II controller at the disk store's thread token, so the
//  drives and their disks move between threads together. Slot 6's
//  controller, else the first one found, goes in the refs for the status-bar
//  drive indicator and the disk store's bay 6: a second card in slot 5 is built
//  ahead of slot 6, so the first one found is not always slot 6's. A bay with
//  no drive behind it fails a mount instead of taking a disk the guest can
//  never read.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireDiskControllers (const MachineConfig & config)
{
    ThreadOwnership  & ownership = m_host.GetDiskStore().GetThreadOwnership();



    m_host.GetRefs().diskController = nullptr;

    for (auto & dev : m_host.GetOwnedDevices())
    {
        Disk2Controller *  dc = dynamic_cast<Disk2Controller *> (dev.get());

        if (dc == nullptr)
        {
            continue;
        }

        dc->SetThreadOwnership (ownership);
        m_host.GetRefs().diskControllers.push_back (dc);

        if (m_host.GetRefs().diskController == nullptr || dc->GetSlot() == 6)
        {
            m_host.GetRefs().diskController = dc;
        }
    }

    for (Disk2Controller * controller : m_host.GetRefs().diskControllers)
    {
        controller->SetIsSecondCard (controller != m_host.GetRefs().diskController);
    }

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            m_host.GetDiskStore().SetDriveAttached (slot, drive, config.IsDiskDriveAttached (slot, drive));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireLanguageCard
//
//  Converts a flat ROM device into the language-card arrangement: the ROM
//  image moves INTO the card, the flat device leaves the bus, and a bank
//  device takes over $D000-$FFFF to route each access to card RAM or ROM
//  according to the soft switches.
//
//  Both halves are found by searching the existing device set rather than
//  being passed in, which keeps this a post-pass over whatever
//  CreateMemoryDevices built -- a machine with no language card, or no ROM
//  covering $D000-$FFFF, simply gets nothing wired and needs no special case.
//
//  Splitting the flat ROM is the delicate part. A ROM image starting below
//  $D000 also covers the slot ROM area, so the part below is re-added
//  SEPARATELY and clamped to start at $C100 -- $C000-$C0FF is I/O space, and
//  shadowing it with ROM would break every soft switch in the machine.
//
//  Where that lower ROM goes depends on the machine. A //e hands it to the
//  MMU's CxxxRomRouter, which arbitrates internal ROM against slot cards; a
//  ][ or ][+ has no such arbitration and keeps a plain bus-resident device.
//
//  The //e cross-links exist because three unrelated things need to see
//  language-card state: the MMU re-points the card's read window on ALTZP
//  flips, and both the keyboard and the soft-switch bank report card status
//  through $C011/$C012.
//
//  RebindWindow is called last to seed the read-page mapping now that the ROM
//  image and the MMU are both in place; after this it re-points on its own for
//  every card switch, reset, and ALTZP flip.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireLanguageCard()
{
    LanguageCard *  lc        = nullptr;
    RomDevice    *  romDevice = nullptr;



    // Find the LanguageCard device
    for (auto & dev : m_host.GetOwnedDevices())
    {
        if (lc == nullptr)
        {
            lc = dynamic_cast<LanguageCard *> (dev.get());
        }
    }

    // Find a ROM device covering $D000-$FFFF. Only looked for once the card
    // exists -- with no card there is nothing to hand the ROM image to.
    if (lc != nullptr)
    {
        for (const auto & entry : m_host.GetMemoryBus().GetEntries())
        {
            auto * rom = dynamic_cast<RomDevice *> (entry.device);

            if (romDevice == nullptr && rom != nullptr && entry.start <= 0xD000 && entry.end >= 0xFFFF)
            {
                romDevice = rom;
            }
        }
    }

    // No card or no covering ROM: this machine has no language card to wire.
    if (romDevice != nullptr)
    {
        Word                                 romStart = romDevice->GetStart();
        std::unique_ptr<LanguageCardBank>    lcBank;
        const IMachine                     * machine  = nullptr;
        Apple2eKeyboard                    * iieKbd   = nullptr;
        Apple2eSoftSwitchBank              * iieSw    = nullptr;

        // Copy $D000-$FFFF ROM data to language card
        std::vector<Byte>  lcRomData (0x3000);

        for (size_t i = 0; i < 0x3000; i++)
        {
            lcRomData[i] = romDevice->Read (static_cast<Word> (0xD000 + i));
        }

        machine = MachineDefinitions::FindMachine (m_host.GetConfig().machineId);

        if (machine != nullptr)
        {
            machine->PatchSystemRom (lcRomData);
        }

        lc->SetRomData (lcRomData);
        m_host.GetMemoryBus().RemoveDevice (romDevice);

        // Re-add slot ROM ($C100-$CFFF) if original extended below $D000.
        // $C000-$C0FF is I/O space and must not be shadowed by ROM.
        if (romStart < 0xD000)
        {
            Word   slotRomStart = static_cast<Word> (std::max (static_cast<int> (romStart), 0xC100));
            size_t dataOffset   = slotRomStart - romStart;
            size_t lowerSize    = 0xD000 - slotRomStart;

            UNREFERENCED_PARAMETER (dataOffset);

            std::vector<Byte>  lowerData (lowerSize);

            for (size_t i = 0; i < lowerSize; i++)
            {
                lowerData[i] = romDevice->Read (static_cast<Word> (slotRomStart + i));
            }

            // On //e: hand to the MMU's CxxxRomRouter. On ][/][+: keep the
            // legacy bus-resident ROM device.
            if (m_host.GetMmu() != nullptr)
            {
                m_host.GetMmu()->AttachInternalCxxxRom (std::move (lowerData));
            }
            else
            {
                auto lowerRom = RomDevice::CreateFromData (
                    slotRomStart, static_cast<Word> (0xCFFF),
                    lowerData.data(), lowerData.size());

                m_host.GetMemoryBus().AddDevice (lowerRom.get());
                m_host.GetOwnedDevices().push_back (std::move (lowerRom));
            }
        }

        // Bank device intercepts $D000-$FFFF, routing to LC RAM or ROM
        lcBank = std::make_unique<LanguageCardBank> (*lc);
        m_host.GetMemoryBus().AddDevice (lcBank.get());
        m_host.GetOwnedDevices().push_back (std::move (lcBank));

        m_host.GetRefs().languageCard = lc;

        // //e wiring: LC needs the MMU (for ALTZP routing) and the
        // keyboard sibling needs the LC pointer for $C011/$C012 status
        // reads.
        if (m_host.GetMmu() != nullptr)
        {
            lc->SetMmu (m_host.GetMmu());

            // Let ALTZP flips re-point the LC's $D000-$FFFF read window (aux/main).
            m_host.GetMmu()->SetLanguageCard (lc);
        }

        iieKbd = m_host.GetRefs().iieKeyboard;

        if (iieKbd != nullptr)
        {
            iieKbd->SetLanguageCard (lc);
        }

        iieSw = m_host.GetRefs().iieSoftSwitches;

        if (iieSw != nullptr)
        {
            iieSw->SetLanguageCard (lc);
        }

        // Seed the $D000-$FFFF read-page mapping now that the ROM image and MMU are
        // wired. Thereafter it re-points on LC switches, reset, and ALTZP flips.
        lc->RebindWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireDriveAudio
//
//  Drive-audio wiring (spec 005-disk-ii-audio FR-008 / FR-012 /
//  FR-015 / FR-016). Allocate one Disk2AudioSource per drive, register
//  each with the mixer, and route the controller's audio-sink events into
//  drive 0's source (single sink covers both drives; the head / motor
//  events themselves are not currently drive-tagged in Disk2Controller --
//  a follow-up could split per-drive sinks).
//
//  The sources are created UNCONDITIONALLY -- even for a machine with no
//  (realized) Disk ][ controller -- so the settings drive-sound preview
//  (#84 Phase C) is audible after slot 6 is turned on in settings and before
//  the controller is committed into the running machine.
//  Without a controller the sources simply receive no real head / motor
//  events; the mixer mixes them as silence until a test sound is fired.
//
//  Pan policy: each drive's stereo position comes from the shell's
//  stored per-drive pan (user-adjustable). Defaults place Drive 1
//  left-of-center and Drive 2 right-of-center (kDefaultDriveOnePan /
//  kDefaultDriveTwoPan).
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireDriveAudio (int driveCount)
{
    int  drive = 0;



    if (m_services.diskAudioSources == nullptr || m_services.driveAudioMixer == nullptr)
    {
        return;
    }

    m_services.diskAudioSources->clear();
    m_services.driveAudioMixer->UnregisterAllSources();

    for (drive = 0; drive < driveCount; drive++)
    {
        auto   src  = std::make_unique<Disk2AudioSource>();
        float  panL = DriveAudioMixer::kSpeakerCenter;
        float  panR = DriveAudioMixer::kSpeakerCenter;

        // Per-drive stereo position from the shell's stored pan
        // (user-adjustable; defaults place Drive 1 left-of-center and
        // Drive 2 right-of-center). The Apple ///'s drives 3 and 4 take
        // drive 2's.
        if (m_services.drivePan != nullptr)
        {
            DriveAudioMixer::PanToStereo (m_services.drivePan[std::min (drive, kPannedDriveCount - 1)], panL, panR);
        }

        src->SetPan (panL, panR);

        m_services.driveAudioMixer->RegisterSource (src.get());
        src->SetDriveIndex (drive);

        if (m_services.driveMotorVolume != nullptr)
        {
            src->SetVolumes (*m_services.driveMotorVolume,
                             *m_services.driveHeadVolume,
                             *m_services.driveDoorVolume);
        }

        m_services.diskAudioSources->push_back (std::move (src));
    }

    // The emulated ImageWriter shares the generic drive-audio bus
    // (FR-016). It is a single persistent shell-owned source; the
    // UnregisterAllSources above dropped it along with the disk sources,
    // so re-register it here on every machine build. Silent until the
    // live preview publishes a paced reveal.
    if (m_services.printerAudio != nullptr)
    {
        m_services.driveAudioMixer->RegisterSource (m_services.printerAudio);
    }

    // Feed real disk head / motor / door events to drive 0's source only
    // when the machine actually has the Disk ][ controller realized.
    if (m_host.GetRefs().diskController != nullptr && !m_services.diskAudioSources->empty())
    {
        m_host.GetRefs().diskController->GetSignals().SetAudioSink ((*m_services.diskAudioSources)[0].get());
    }

    WireSecondDiskAudio();

    StorageCardWiring (*this, m_host, m_services).WireDeviceAudio();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireAuxCard
//
//  The //e is the only machine with an auxiliary slot, and it already has the
//  extended 80-column card's memory. The board goes in the owned devices for
//  its section of a saved state, and not on the bus, where the soft switch
//  bank decodes its register.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireAuxCard (const MachineConfig & config)
{
    const std::wstring             & machine = m_host.GetCurrentMachineName();
    Apple2eMmu                     * mmu     = m_host.GetMmu();
    bool                             isIIe   = machine == L"Apple2e" || machine == L"Apple2eEnhanced";
    DeviceConfig                     device;
    std::unique_ptr<MemoryDevice>    board;



    if (config.auxCard != kpszRamWorksDevice || mmu == nullptr || !isIIe)
    {
        return;
    }

    device.type = config.auxCard;
    board       = m_host.GetRegistry().Create (device.type, device, m_host.GetMemoryBus());

    if (board != nullptr)
    {
        static_cast<RamWorksCard *> (board.get())->Connect (*mmu, config.auxMemoryKB);
        m_host.GetOwnedDevices().push_back (std::move (board));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartPrinterDrain
//
//  Starts the background printer drain on the host's ring, seeding it with
//  this machine's persisted pending strip if one exists. A missing
//  or corrupt sidecar falls back to empty paper, and a temporary machine
//  starts with empty paper. Symmetric save is in
//  SwitchMachine teardown and OnDestroy. A drain already running is left
//  as it is, so the printer can move between connectors mid-page.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::StartPrinterDrain (MachineHost & host, PrinterWorker * worker, uint64_t * autoOpenActivity)
{
    PrintRaster  pending;
    HRESULT      hrLoad   = E_FAIL;
    bool         starting = worker != nullptr && !worker->IsRunning();



    if (starting)
    {
        if (!host.GetConfig().isTemporary)
        {
            hrLoad = PrintJobStore::Load (host.GetPendingPrintDir(), pending);
        }

        worker->Start (host.GetPrinterRing(), SUCCEEDED (hrLoad) ? std::move (pending) : PrintRaster());

        // Pace the drain off the guest clock so the card applies real
        // backpressure -- the guest prints at ImageWriter speed (faster at max
        // perf), never racing ahead of the preview. The cycle pointer is stable
        // for this machine's CPU, so setting it once covers later restarts.
        if (host.GetCpu() != nullptr)
        {
            worker->SetCycleClock (host.GetCpu()->GetCycleCounterPtr());
        }

        // Prime the live-preview auto-open baseline to the worker's current
        // activity, so a page restored from a previous session does not count
        // as a fresh print and open the preview on boot. Only new printing does.
        if (autoOpenActivity != nullptr)
        {
            *autoOpenActivity = worker->GetActivityCount();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRomFileBytes
//
//  Reads an entire ROM image into memory. Used for the //c's banked ROM,
//  whose 32K file does not fit RomDevice::CreateFromFile's exact-size rule.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineBuilder::ReadRomFileBytes (const std::string & path, std::vector<Byte> & out)
{
    HRESULT         hr       = S_OK;
    bool            isOpen   = false;
    bool            hasBytes = false;
    bool            wasRead  = false;
    std::streamoff  size     = 0;
    std::ifstream   file (path, std::ios::binary | std::ios::ate);



    isOpen = file.good();
    CBR (isOpen);

    size     = file.tellg();
    hasBytes = (size > 0);
    CBR (hasBytes);

    file.seekg (0, std::ios::beg);
    out.resize (static_cast<size_t> (size));
    file.read (reinterpret_cast<char *> (out.data()), size);

    wasRead = file.good();
    CBR (wasRead);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireBankedRom
//
//  Layers the Apple //c firmware-bank coordinator on top of the language
//  card + CxxxRomRouter that WireLanguageCard already populated from bank 0.
//  SetBankImages re-applies bank 0 (idempotent) and enables the $C028 flip
//  via the soft-switch bank's IRomBankSwitch hook. No-op for flat-ROM
//  machines (the //e and earlier).
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireBankedRom()
{
    const RomReference &  sysRom = m_host.GetConfig().systemRom;



    Apple2eMmu            * mmu      = m_host.GetMmu();
    Apple2eSoftSwitchBank * sw       = m_host.GetRefs().iieSoftSwitches;
    LanguageCard          * lc       = nullptr;
    std::vector<Byte>       fileBytes;
    size_t                  twoBanks = static_cast<size_t> (sysRom.romBankSize) * 2;
    HRESULT                 hrRead   = S_OK;
    bool                    banked   = (sysRom.romBankSize != 0);

    // romBankSize 0 is a flat-ROM machine (the //e and earlier) -- not a
    // failure, so it gets no diagnostic.
    if (banked)
    {
        lc     = m_host.GetRefs().languageCard;
        banked = (mmu != nullptr && sw != nullptr && lc != nullptr);

        if (!banked)
        {
            DEBUGMSG (L"WireBankedRom: missing MMU/soft-switches/LC; banking disabled\n");
        }
    }

    if (banked)
    {
        hrRead = ReadRomFileBytes (sysRom.resolvedPath, fileBytes);
        banked = SUCCEEDED (hrRead) && fileBytes.size() >= twoBanks;

        if (!banked)
        {
            DEBUGMSG (L"WireBankedRom: cannot read both ROM banks; banking disabled\n");
        }
    }

    if (banked)
    {
        std::vector<Byte>   bank0 (fileBytes.begin(),                     fileBytes.begin() + sysRom.romBankSize);
        std::vector<Byte>   bank1 (fileBytes.begin() + sysRom.romBankSize, fileBytes.begin() + twoBanks);

        // A machine with no card slots has nothing that could answer in
        // $C100-$CFFF, so the router leaves the whole range to the internal
        // firmware. That is a fact about the machine, and the machine says
        // it: the //c declares zero slots, every other model declares seven.
        // Reading it here rather than assuming it means a later banked-ROM
        // machine that DOES have slots keeps them. It is set before the bank
        // images go in, because applying a bank maps the $C1-$CF read pages
        // only when the router already knows there are no slots.
        {
            const MachineDefinition *  definition =
                MachineDefinitions::Find (TextEncoding::WideToNarrow (m_host.GetCurrentMachineName()));

            if (definition != nullptr && definition->slotCount == 0)
            {
                mmu->GetCxxxRouter()->SetNoExternalSlots (true);
            }
        }

        m_host.SetApple2cRomBank (std::make_unique<Apple2cRomBank> (*lc, *mmu));
        m_host.GetApple2cRomBank()->SetBankImages (std::move (bank0), std::move (bank1));
        sw->SetRomBankSwitch (m_host.GetApple2cRomBank());

        //  The built-in drive's boot page, and the 13-sector ROM that a
        //  13-sector disk swaps in over it.
        if (!m_host.GetConfig().builtInDisk2Rom13Path.empty())
        {
            constexpr int      kDiskSlot = 6;
            std::vector<Byte>  rom16     = m_host.GetApple2cRomBank()->GetMainBankPage (0xC600);
            std::vector<Byte>  rom13;
            HRESULT            hr13      = ReadRomFileBytes (m_host.GetConfig().builtInDisk2Rom13Path, rom13);

            if (SUCCEEDED (hr13) && rom13.size() == rom16.size())
            {
                m_host.GetStorage().AddDisk2Roms (kDiskSlot, std::move (rom16), std::move (rom13), nullptr);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WirePageTable
//
//  Sets up the MemoryBus page table to point each $0000-$BFFF page at
//  the CPU's main RAM buffer (memory[]). This is the baseline
//  mapping; the IIe may later swap pages to aux RAM via 80STORE /
//  PAGE2 banking.
//
//  On a machine with an MMU, the MMU's mapping replaces the baseline at
//  once. Main RAM there is the first RAM device, and a load maps every page
//  to it, so a read of a page mapped to memory[] until its switch changed
//  would return other bytes once a snapshot was loaded.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WirePageTable()
{
    Byte * mainRam = nullptr;



    if (!m_host.GetCpu())
    {
        return;
    }

    mainRam = const_cast<Byte *> (m_host.GetCpu()->GetMemory());

    // Map all RAM pages ($0000-$BFFF) to main memory
    for (int page = 0x00; page < 0xC0; page++)
    {
        Byte * pagePtr = mainRam + (page * 0x100);
        m_host.GetMemoryBus().SetReadPage  (page, pagePtr);
        m_host.GetMemoryBus().SetWritePage (page, pagePtr);
    }

    // Register banking-change callback so soft switches can trigger
    // remapping.
    m_host.GetMemoryBus().SetBankingChangedCallback ([&host = m_host]()
    {
        RebuildBankingPages (host);
    });

    // Initial state
    RebuildBankingPages (m_host);

    if (m_host.GetMmu() != nullptr)
    {
        m_host.GetMmu()->RebindPageTable();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireFloatingBus
//
//  Points the video scanner at this machine's timing, display switches and
//  main RAM, and makes it what unmapped I/O and the display switches read.
//  The display switches also get the machine's scanline table, with the
//  scanner to time their changes.
//
//  The ][ and ][+ keep their RAM in the CPU's memory array; the //e's and
//  the //c's main bank is the first RAM device, which the MMU pages from.
//  The //c reads the scanner's byte too. Neither edition of the Apple IIc
//  Technical Reference Manual describes a floating bus, but ProDOS 2.4.2
//  probes the empty slot 4 for a status the screen's bytes satisfy, and
//  hangs on ADTPro's client disk when the read returns the 0 just written.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireFloatingBus()
{
    VideoScanner         &  scanner = m_host.GetVideoScanner();
    IFloatingBusSource   *  source  = nullptr;
    const Byte           *  mainRam = nullptr;



    scanner = VideoScanner();

    if (m_host.GetCpu() != nullptr && m_host.GetVideoTiming() != nullptr)
    {
        if (m_host.GetMmu() == nullptr)
        {
            mainRam = m_host.GetCpu()->GetMemory();
        }
        else if (m_host.GetRefs().mainRamDev != nullptr)
        {
            mainRam = m_host.GetRefs().mainRamDev->GetData();
        }
    }

    if (mainRam != nullptr)
    {
        scanner.SetTiming        (m_host.GetVideoTiming());
        scanner.SetCycleCounters (m_host.GetCpu()->GetCycleCounterPtr(), m_host.GetCpu()->GetBusCyclePtr());
        scanner.SetSwitches      (m_host.GetRefs().softSwitches, m_host.GetRefs().iieSoftSwitches);
        scanner.SetMainRam       (mainRam);
        scanner.SetApple2OrPlus  (m_host.GetMmu() == nullptr);

        source = &scanner;
    }

    m_host.GetMemoryBus().SetFloatingBusSource (source);

    if (m_host.GetRefs().softSwitches != nullptr)
    {
        m_host.GetRefs().softSwitches->SetFloatingBusSource (source);
        m_host.GetRefs().softSwitches->AttachScanlineTable (&m_host.GetScanlineSwitches(), (source != nullptr) ? &scanner : nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkVideoWatchPages
//
//  Marks the display pages so a write into them raises the bus video-dirty
//  flag that drives the render-skip gate: text pages 1 and 2 ($0400-$0BFF)
//  and hi-res pages 1 and 2 ($2000-$5FFF). Aux writes share these page
//  indices (the //e MMU re-points them), so watching the index covers main
//  and aux.
//
//  The marks belong to the bus, and a machine switch replaces the bus, so
//  every build makes them.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::MarkVideoWatchPages()
{
    static constexpr int  kTextPageFirst  = 0x04;
    static constexpr int  kTextPageLast   = 0x0B;
    static constexpr int  kHiResPageFirst = 0x20;
    static constexpr int  kHiResPageLast  = 0x5F;
    int                   page            = 0;



    for (page = kTextPageFirst; page <= kTextPageLast; page++)
    {
        m_host.GetMemoryBus().SetVideoWatchPage (page, true);
    }

    for (page = kHiResPageFirst; page <= kHiResPageLast; page++)
    {
        m_host.GetMemoryBus().SetVideoWatchPage (page, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAuxRamBuffer
//
//  Returns the //e auxiliary 64 KiB buffer (owned by Apple2eMmu) or
//  nullptr when no MMU is wired (Apple ][ / ][+).
//
////////////////////////////////////////////////////////////////////////////////

Byte * MachineBuilder::GetAuxRamBuffer()
{
    return m_host.GetMmu() != nullptr ? m_host.GetMmu()->GetAuxBuffer() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMainRamBuffer
//
//  Returns main RAM as the display and the firmware screen holes see it, or
//  nullptr when no MMU is wired (Apple ][ / ][+). On a //e or //c the bus
//  pages follow the CPU's banking -- RAMRD, and 80STORE with PAGE2 -- so a
//  bus read can return aux; this is the buffer the MMU treats as main, which
//  spans $0000-$BFFF. Without an MMU nothing banks main RAM away, and the bus
//  serves it.
//
////////////////////////////////////////////////////////////////////////////////

Byte * MachineBuilder::GetMainRamBuffer()
{
    Byte *  result = nullptr;



    if (m_host.GetMmu() != nullptr && m_host.GetRefs().mainRamDev != nullptr)
    {
        result = m_host.GetRefs().mainRamDev->GetData();
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RebuildBankingPages
//
//  When the //e MMU is present, it owns all $0000-$BFFF page-table
//  routing (RAMRD/RAMWRT/ALTZP/80STORE+PAGE2/HIRES) and is invoked
//  directly by the soft-switch bank on every banking-changed event.
//  This shim only handles the legacy fallback where no MMU exists
//  (][/][+) -- those machines never set 80STORE so all pages stay
//  bound to main RAM.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::RebuildBankingPages (MachineHost & host)
{
    Byte *  mainRam = nullptr;
    int     page    = 0;



    // Only the legacy no-MMU path does anything here: with an MMU present it
    // owns every $0000-$BFFF page and this would fight it.
    if (host.GetCpu() && host.GetMmu() == nullptr)
    {
        mainRam = const_cast<Byte *> (host.GetCpu()->GetMemory());

        // Text page 1 ($0400-$07FF) and hi-res page 1 ($2000-$3FFF) -- the
        // two windows 80STORE/PAGE2 would otherwise re-point.
        for (page = 0x04; page <= 0x07; page++)
        {
            host.GetMemoryBus().SetReadPage  (page, mainRam + (page * 0x100));
            host.GetMemoryBus().SetWritePage (page, mainRam + (page * 0x100));
        }

        for (page = 0x20; page <= 0x3F; page++)
        {
            host.GetMemoryBus().SetReadPage  (page, mainRam + (page * 0x100));
            host.GetMemoryBus().SetWritePage (page, mainRam + (page * 0x100));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateVideoModes
//
//  Builds every renderer up front, publishes each one by name in
//  the refs, and installs 40-column text as the active one.
//
//  Every mode is created regardless of machine, because SelectVideoMode
//  switches between them per frame from the soft-switch state and cannot
//  afford to construct one mid-render.
//
//  The machine's video-mode vector owns them and its refs point at them.
//  This is the ONLY function that
//  touches the vector's contents, so its order carries no meaning and adding
//  a mode cannot disturb the existing ones -- which was not true while every
//  caller reached in by index and downcast to whatever it believed that slot
//  held.
//
//  Aux memory is wired into the modes that read it -- 80-column text, double
//  lo-res, and double hi-res -- and main RAM into every mode, only when an MMU
//  provides them, so a ][+ gets the same objects reading through the bus
//  rather than a shorter list.
//
//  Text mode starts active because that is what a machine displays at power-on
//  before any program selects otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::CreateVideoModes()
{
    Byte *                                   auxBuf          = nullptr;
    Byte *                                   mainBuf         = nullptr;
    std::unique_ptr<AppleTextMode>           textMode;
    std::unique_ptr<AppleLoResMode>          loResMode;
    std::unique_ptr<AppleHiResMode>          hiResMode;
    std::unique_ptr<AppleDoubleHiResMode>    doubleHiResMode;
    std::unique_ptr<AppleDoubleLoResMode>    doubleLoResMode;
    std::unique_ptr<Apple80ColTextMode>      text80;



    textMode        = std::make_unique<AppleTextMode>        (m_host.GetMemoryBus(), m_host.GetCharacterRom());
    loResMode       = std::make_unique<AppleLoResMode>       (m_host.GetMemoryBus());
    hiResMode       = std::make_unique<AppleHiResMode>       (m_host.GetMemoryBus());
    doubleHiResMode = std::make_unique<AppleDoubleHiResMode> (m_host.GetMemoryBus());
    doubleLoResMode = std::make_unique<AppleDoubleLoResMode> (m_host.GetMemoryBus());
    text80          = std::make_unique<Apple80ColTextMode>   (m_host.GetMemoryBus(), m_host.GetCharacterRom());

    m_host.GetRefs().text40      = textMode.get();
    m_host.GetRefs().loRes       = loResMode.get();
    m_host.GetRefs().hiRes       = hiResMode.get();
    m_host.GetRefs().doubleHiRes = doubleHiResMode.get();
    m_host.GetRefs().doubleLoRes = doubleLoResMode.get();
    m_host.GetRefs().text80      = text80.get();

    m_host.GetRefs().activeVideoMode = m_host.GetRefs().text40;

    auxBuf  = GetAuxRamBuffer();
    mainBuf = GetMainRamBuffer();

    if (auxBuf != nullptr)
    {
        text80->SetAuxMemory          (auxBuf);
        doubleHiResMode->SetAuxMemory (auxBuf);
        doubleLoResMode->SetAuxMemory (auxBuf);
    }

    // Every mode reads main RAM directly where an MMU banks the bus. The bus
    // pages follow the CPU's banking -- RAMRD, and 80STORE with PAGE2
    // ($0400-$07FF always, $2000-$3FFF with HIRES) -- while the display scans
    // main for 40-column text, lo-res and hi-res whatever that banking is, and
    // DHR, double lo-res, and 80-column text need both banks at once. Read
    // through the bus, the 40-column modes showed aux while a program had
    // RAMRD on, DHR rendered the aux bytes into both halves of every pair,
    // and the mixed-mode text overlay showed aux in both columns.
    if (mainBuf != nullptr)
    {
        textMode->SetMainMemory        (mainBuf);
        loResMode->SetMainMemory       (mainBuf);
        hiResMode->SetMainMemory       (mainBuf);
        doubleHiResMode->SetMainMemory (mainBuf);
        doubleLoResMode->SetMainMemory (mainBuf);
        text80->SetMainMemory          (mainBuf);
    }

    m_host.GetVideoModes().push_back (std::move (textMode));
    m_host.GetVideoModes().push_back (std::move (loResMode));
    m_host.GetVideoModes().push_back (std::move (hiResMode));
    m_host.GetVideoModes().push_back (std::move (doubleHiResMode));
    m_host.GetVideoModes().push_back (std::move (doubleLoResMode));
    m_host.GetVideoModes().push_back (std::move (text80));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateCpu
//
//  Builds the CPU the config asks for and wires everything that rides on its
//  cycle fan-out.
//
//  The core is chosen through CpuFactory -- 65C02 for the Enhanced //e and the
//  //c, NMOS 6502 for everything else -- and that seam exists to stop the
//  wrong part being built silently. An unbuildable strategy means a shipped
//  config names a CPU we do not have, which is our bug, so it asserts here
//  while CpuFactory itself merely returns E_INVALIDARG and stays a clean,
//  testable validator.
//
//  Three consumers hang off the per-cycle fan-out, and all three are here
//  because they must stay phase-locked to CPU progress rather than to frames:
//
//    video timing        every AddCycles ticks it, so $C019 (RDVBLBAR) tracks
//                        the 17,030-cycle frame
//    interrupt lines     the //c's mouse VBL / movement and the two ACIAs
//                        assert through the controller; quiet on earlier
//                        machines, but the seam is shared
//    //c mouse           VBL-edge latching and paced movement interrupts
//
//  System and slot ROMs are additionally COPIED into the base Cpu's internal
//  memory array. That array is not what execution reads -- the bus is -- but
//  PeekByte and the disassembler read it, so without the copy the debugger
//  shows zeros wherever ROM lives.
//
//  Both the initial build and a machine switch run through here, which is why
//  the trace ring is (re)allocated in this function rather than at startup.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineBuilder::CreateCpu (const MachineConfig & config)
{
    HRESULT                  hr      = S_OK;
    std::unique_ptr<ICpu>    cpu     = nullptr;
    std::ifstream            romFile;
    Word                     addr    = 0;
    char                     byte    = 0;



    // Select the CPU strategy per the machine profile (65C02 for the
    // Enhanced //e and //c; NMOS 6502 for everything else). Building the
    // wrong part silently is the exact defect this seam removes; an
    // unbuildable strategy means a broken machine profile (a shipped config
    // naming a CPU we don't have), so CHRA asserts -- a debug build breaks
    // for a dev to dig in -- before the machine build fails here. CpuFactory
    // itself just returns E_INVALIDARG, so it stays a clean, testable validator.
    hr = CpuFactory::Create (config.cpu, m_host.GetMemoryBus(), cpu);
    CHRA (hr);

    m_host.SetCpu (std::make_unique<EmuCpu> (m_host.GetMemoryBus(),
                                                       std::move (cpu)));

    // --trace: allocate the CPU execution-trace ring now that the CPU
    // exists. Covers both initial machine build and machine switches,
    // since both paths run through here.
    if (m_services.GetTraceCapacity() > 0)
    {
        m_host.GetCpu()->EnableTrace (m_services.GetTraceCapacity());
    }

    // Wire the //e video timing model into the EmuCpu cycle fan-out.
    // Every AddCycles call now ticks VideoTiming so $C019 (RDVBLBAR)
    // tracks the 17,030-cycle frame. Null-safe for tests/builds that
    // haven't constructed a timing model.
    if (m_host.GetVideoTiming() != nullptr)
    {
        m_host.GetCpu()->SetVideoTiming (m_host.GetVideoTiming());
    }

    // Wire the InterruptController to the CPU. On the //c the mouse's VBL +
    // movement lines (and the two ACIAs) assert through it; on the //e and
    // earlier no sources assert yet, so the seam is shared but quiet.
    m_host.GetInterruptController().SetCpu (m_host.GetCpu()->GetCpu());

    // //c IOU mouse: tick the device from the per-instruction cycle fan-out
    // so VBL-edge latching and paced movement interrupts stay phase-locked
    // to CPU progress (null for every other machine).
    if (m_host.GetMouse() != nullptr)
    {
        m_host.GetCpu()->SetCycleSink (m_host.GetMouse());
    }

    // The base Cpu class uses an internal memory[] array. Copy system
    // ROM and slot ROMs into that array so PeekByte/disassembly can
    // see them.
    {
        // System ROM
        if (!config.systemRom.resolvedPath.empty())
        {
            romFile.open (config.systemRom.resolvedPath, std::ios::binary);

            if (romFile.good())
            {
                addr = config.systemRom.address;

                while (romFile.good() && addr < config.systemRom.address + config.systemRom.fileSize)
                {
                    romFile.read (&byte, 1);

                    if (romFile.gcount() == 1)
                    {
                        m_host.GetCpu()->PokeByte (addr, static_cast<Byte> (byte));
                        addr++;
                    }
                }

                romFile.close();
            }
        }

        // Slot ROMs
        for (const auto & slot : config.slots)
        {
            if (!slot.enabled || slot.rom.empty() || slot.resolvedRomPath.empty())
            {
                continue;
            }

            romFile.open (slot.resolvedRomPath, std::ios::binary);

            if (!romFile.good())
            {
                continue;
            }

            addr = static_cast<Word> (0xC000 + slot.slot * 0x100);

            while (romFile.good() && addr < 0xC000 + slot.slot * 0x100 + slot.romSize)
            {
                romFile.read (&byte, 1);

                if (romFile.gcount() == 1)
                {
                    m_host.GetCpu()->PokeByte (addr, static_cast<Byte> (byte));
                    addr++;
                }
            }

            romFile.close();
        }
    }

    m_host.GetCpu()->InitForEmulation(*m_host.GetPrng());

    // On a machine with an MMU, main RAM is the first RAM device, so it is
    // filled with the power-on pattern too.
    if (m_host.GetMmu() != nullptr && m_host.GetRefs().mainRamDev != nullptr)
    {
        m_host.GetRefs().mainRamDev->PowerCycle (*m_host.GetPrng());
    }

    // Connect speaker to CPU cycle counter for audio timestamps
    if (m_host.GetRefs().speaker != nullptr)
    {
        m_host.GetRefs().speaker->SetCycleCounter (m_host.GetCpu()->GetCycleCounterPtr());
    }

    // Issue #67: drive Disk2Controller bit-stream catch-up off the CPU
    // cycle counter so every $C0Ex read/write resyncs the engine to
    // elapsed CPU time before the soft-switch dispatch fires (matches
    // AppleWin's CpuCalcCycles-at-top-of-handler pattern). MachineManager
    // owns both the EmuCpu and the device list, so this is the right
    // wiring point -- the controller is cached into the refs' diskController
    // just above in AddDevices.
    for (AppleScsiCard * scsiCard : m_host.GetRefs().scsiCards)
    {
        scsiCard->SetCpuCycleSource (m_host.GetCpu()->GetBusCyclePtr());
    }

    for (MockingboardCard * mockingboard : m_host.GetRefs().mockingboards)
    {
        mockingboard->SetCpuCycleSource (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetCpu()->GetCycleCounterPtr());
    }

    for (ProFileCard * proFileCard : m_host.GetRefs().proFileCards)
    {
        proFileCard->GetDrive().SetClock (m_host.GetCpu()->GetBusCyclePtr());
        proFileCard->GetCassoFirmware().SetClock (m_host.GetCpu()->GetBusCyclePtr());
    }

    for (SiderCard * siderCard : m_host.GetRefs().siderCards)
    {
        for (size_t port = 0; port < SiderCard::kPortCount; port++)
        {
            if (siderCard->HasDrive (port))
            {
                siderCard->GetDrive (port).SetClock (m_host.GetCpu()->GetBusCyclePtr());
            }
        }
    }

    for (Apple35ControllerCard * apple35Card : m_host.GetRefs().apple35Cards)
    {
        apple35Card->SetHostClock (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetCpu()->GetCycleCounterPtr(), m_host.GetConfig().clockSpeed);
    }

    for (LironCard * lironCard : m_host.GetRefs().lironCards)
    {
        lironCard->SetHostClock (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetCpu()->GetCycleCounterPtr(), m_host.GetConfig().clockSpeed);
    }

    if (m_host.GetRefs().apple2cSmartPort != nullptr)
    {
        m_host.GetRefs().apple2cSmartPort->GetPort().SetHostClock (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetCpu()->GetCycleCounterPtr(), m_host.GetConfig().clockSpeed);
    }

    if (m_host.GetRefs().apple2cPlusDiskPort != nullptr)
    {
        m_host.GetRefs().apple2cPlusDiskPort->GetPort().SetHostClock (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetCpu()->GetCycleCounterPtr(), m_host.GetConfig().clockSpeed);
        m_host.SetAccelerator (std::make_unique<Apple2cPlusAccelerator> (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetConfig().clockSpeed));
    }

    WireGsClock();

    for (Disk2Controller * controller : m_host.GetRefs().diskControllers)
    {
        controller->SetCpuCycleSource (m_host.GetCpu()->GetBusCyclePtr(), m_host.GetConfig().clockSpeed);
        controller->GetRecorder().SetInstructionAddressSource (m_host.GetCpu()->GetInstructionStartPtr());

        // Motor-idle auto-flush: when the drive spins down (operation done),
        // persist dirty images so writes survive a crash / kill before the
        // next eject or exit. The callback fires on the CPU thread inside
        // Tick, which makes the guest's disk writes, so no guest write is in
        // progress. It skips clean images, does nothing behind live or while a
        // replay runs, and the flush-error reporter surfaces failures.
        // A second card's motor may be running with a sector half written, so
        // the flush is done when the last motor stops.
        controller->GetSignals().SetMotorOffFlushCallback ([this, controller] ()
        {
            if (IsOtherDiskMotorOn (controller))
            {
                return;
            }

            m_host.GetDiskStore().GetFlusher().SaveAllUnlessHeld();

            m_host.GetDiskStore().GetWriteEndQueue().RunReady();

            // The disk has just stopped, so this is the quietest moment there
            // is to swap what is under it. One line and no decisions: which
            // bay, whether anything settled and what to do about it are all
            // the store's.
            m_host.GetDiskStore().GetChangeMonitor().ApplyPendingReload();
            m_host.GetDiskStore().DrainIo();
        });

        // The spindown hook above is not enough on its own, and the gap is the
        // ordinary case rather than an edge: it fires only on a motor-on to
        // motor-off transition, so a guest sitting at a BASIC prompt -- which
        // is exactly where a build loop leaves it -- would never learn that its
        // disk changed. It is rate-limited to once an emulated frame.
        //  A motor can be on, on this card or another. The store skips a drive
        //  partway through a write.
        //  Under --no-image-watch, the measurement seam, this is only for the
        //  end of a write. A change is found by the check before a save, which
        //  has to be enough without the watcher.
        controller->GetSignals().SetIdleCallback ([this] ()
        {
            m_host.GetDiskStore().GetWriteEndQueue().RunReady();

            if (!m_services.IsImageWatchDisabled())
            {
                m_host.GetDiskStore().GetChangeMonitor().ApplyPendingReload();
            }

            m_host.GetDiskStore().DrainIo();
        });

        // Restarting after a pick-up. The decision is the store's and the
        // action is the shell's -- a device-layer image store reaching machine
        // lifecycle directly would be a layering inversion.
        m_host.GetDiskStore().SetMachineRestartCallback (m_services.requestPowerCycle);
    }

    // Drive the analog paddle/joystick PREAD timer ($C070 strobe,
    // $C064-$C067 countdown) off the same CPU bus-cycle accumulator so a
    // paddle read measures elapsed cycles since the strobe.
    {
        auto * iieSw = m_host.GetRefs().iieSoftSwitches;

        if (iieSw != nullptr)
        {
            iieSw->SetCpuCycleSource (m_host.GetCpu()->GetBusCyclePtr());
        }

        if (m_host.GetRefs().gamePort != nullptr)
        {
            m_host.GetRefs().gamePort->SetCpuCycleSource (m_host.GetCpu()->GetBusCyclePtr());
        }
    }

    WireCassettePort();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireJoyport
//
//  Every machine whose game socket carries the annunciator outputs gets a
//  Sirius Joyport, detached; the shell attaches it from the machine's saved
//  setting. It is not a bus device: the soft-switch bank gives it the
//  annunciators, and the devices that answer the pushbutton and paddle reads
//  ask it first. The //c gets none. Runs after CreateCpu, because the reset
//  window is measured on the CPU's cycle counter.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireJoyport()
{
    HRESULT                    hr          = S_OK;
    const MachineDefinition  * definition  = MachineDefinitions::Find (m_host.GetConfig().machineId);
    MachineRefs              & refs        = m_host.GetRefs();
    SiriusJoyport            * joyport     = nullptr;
    bool                       isSupported = false;



    m_host.SetJoyport (nullptr);

    isSupported = definition != nullptr && definition->hasAnnunciators && refs.softSwitches != nullptr;
    BAIL_OUT_IF (!isSupported, S_OK);

    m_host.SetJoyport (std::make_unique<SiriusJoyport> ());

    joyport = m_host.GetJoyport();
    joyport->SetAnnunciatorSource (refs.softSwitches);
    joyport->SetCycleSource       (m_host.GetCpu()->GetCycleCounterPtr());

    if (refs.gamePort != nullptr)
    {
        refs.gamePort->SetJoyport (joyport);
    }

    if (refs.iieKeyboard != nullptr)
    {
        refs.iieKeyboard->SetJoyport (joyport);
    }

    if (refs.iieSoftSwitches != nullptr)
    {
        refs.iieSoftSwitches->SetJoyport (joyport);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::AttachSerialDevices
//
//  Connects each port to the device on it through
//  MachineConnectors::ConnectSerialPort. A device that cannot be attached,
//  a file that cannot be opened or a printer on another connector, leaves
//  the port empty, and ConnectSerialPort reports the problem.
//  TCP, the modem and a COM port report their own problems as they occur.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::AttachSerialDevices (const MachineConfig & config)
{
    static constexpr const char          * kpszPortNames[] = { kpszSerialPort1Name, kpszSerialPort2Name };
    const std::vector<ISerialChannel *>  & chips           = m_host.GetRefs().serialChips;



    for (int number = 1; number <= (int) std::size (kpszPortNames) && number <= (int) chips.size(); number++)
    {
        PortConfig  port;
        HRESULT     hr   = S_OK;

        for (const PortConfig & each : config.ports)
        {
            port = (each.name == kpszPortNames[number - 1]) ? each : port;
        }

        hr = m_host.GetConnectors().ConnectSerialPort (number, port.device, port.path);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireGsSerialPorts
//
//  The 8530 at $C038 and the I/O page that sends it its addresses. Its
//  crystal and clock are the IIgs's. Channel A is port 1 and channel B is
//  port 2, each with firmware in its slot. A card in slot 1 or 2 takes the
//  port's place, and then the channel has no connector.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireGsSerialPorts (const MachineConfig & config)
{
    constexpr Word              kSccBase     = 0xC038;
    constexpr Scc8530Clocks     kClocks      = { .rtxcHz = 3'686'400, .isRtxcCrystal = true, .pclkHz = 3'579'545 };
    constexpr int               kPortCount   = 2;
    HRESULT                     hr           = S_OK;
    std::unique_ptr<Scc8530>    scc;
    std::unique_ptr<GsIoPage>   page;
    bool                        hasScc       = false;



    for (const InternalDevice & device : config.internalDevices)
    {
        hasScc = hasScc || device.type == MachineDeviceTypes::kScc8530;
    }

    BAIL_OUT_IF (!hasScc, S_OK);

    scc = std::make_unique<Scc8530> (kSccBase, kClocks);

    hr = scc->AttachInterruptController (&m_host.GetInterruptController());
    IGNORE_RETURN_VALUE (hr, S_OK);

    scc->SetCpuClockHz (m_host.GetConfig().clockSpeed);

    for (int port = 1; port <= kPortCount; port++)
    {
        Scc8530Channel  & channel = (port == 1) ? scc->GetChannelA() : scc->GetChannelB();
        bool              hasCard = std::any_of (config.slots.begin(), config.slots.end(),
                                                 [port] (const SlotConfig & slot) { return slot.slot == port && slot.enabled; });

        m_host.GetRefs().serialChips.push_back (&channel);

        if (!hasCard)
        {
            channel.SetDiagnosticsName (std::format ("serial-port-{}", port), std::format ("Serial port {}", port));
            channel.SetCommPort        ((Byte) (Acia6551::kCommPortBuiltIn | port));

            m_host.GetConnectors().SetSerialPort (port, &channel);
            m_host.GetMmu()->AttachSlotRom (port, Apple2eGs::MakePortFirmware());
        }
    }

    page = std::make_unique<GsIoPage> (*m_host.GetRefs().keyboard, *scc);

    m_host.GetRefs().gsIoPage = page.get();
    m_host.GetMemoryBus().AddDevice (page.get());
    m_host.GetOwnedDevices().push_back (std::move (scc));
    m_host.GetOwnedDevices().push_back (std::move (page));

    AttachSerialDevices (config);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuilder::WireGsClock
//
//  The machine has no IIgs ROM to set the speed after a reset, so the clock
//  resets to what that ROM sets for a disk in slot 6: 2.8 MHz, with slot 6's
//  motor detector on.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireGsClock()
{
    constexpr Byte             kResetSpeed = FpiClock::kFastBit | FpiClock::kSlot6Detector;
    constexpr Word             kRomStart   = 0xD000;
    LanguageCard             * card        = m_host.GetRefs().languageCard;
    std::unique_ptr<FpiClock>  clock;
    bool                       hasClock    = false;



    for (const InternalDevice & device : m_host.GetConfig().internalDevices)
    {
        hasClock = hasClock || device.type == MachineDeviceTypes::kFpiClock;
    }

    if (!hasClock)
    {
        return;
    }

    clock = std::make_unique<FpiClock> (m_host.GetCpu()->GetInstructionStartPtr(), m_host.GetConfig().clockSpeed, kResetSpeed,
                                        [card] (Word address) { return address >= kRomStart && card != nullptr && !card->IsReadRam(); });

    if (m_host.GetRefs().gsIoPage != nullptr)
    {
        m_host.GetRefs().gsIoPage->SetClock (clock.get());
    }

    m_host.SetAccelerator (std::move (clock));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireCassettePort
//
//  Connects the cassette jacks to the recorder the host owns, times them off
//  the CPU's bus-cycle counter, and hands them to whichever device decodes
//  $C060 and $C068: the game port on the ][ and ][+, the keyboard and the
//  soft-switch bank on the //e. Machines without the jacks have no port and
//  nothing here runs.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireCassettePort()
{
    MachineRefs   & refs = m_host.GetRefs();
    CassettePort  * port = refs.cassettePort;



    if (port == nullptr)
    {
        return;
    }

    port->SetCpuCycleSource (m_host.GetCpu()->GetBusCyclePtr());
    port->SetDeck           (&m_host.GetTape().GetDeck());
    m_host.GetTape().GetDeck().SetCpuClock ((double) m_host.GetConfig().clockSpeed);

    if (refs.gamePort != nullptr)
    {
        refs.gamePort->SetCassettePort (port);
    }

    if (refs.iieKeyboard != nullptr)
    {
        refs.iieKeyboard->SetCassettePort (port);
    }

    if (refs.iieSoftSwitches != nullptr)
    {
        refs.iieSoftSwitches->SetCassettePort (port);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectVideoMode
//
//  The active renderer and the switch mirror, from the live switches.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::SelectVideoMode()
{
    AppleSoftSwitchBank  * softSwitches = m_host.GetRefs().softSwitches;



    SelectVideoMode ((softSwitches != nullptr) ? softSwitches->GetDisplayState() : static_cast<Byte> (0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectVideoMode
//
//  The active renderer and the switch mirror, from a packed display state.
//
//  Page 2 is set on the 40-column text renderer as well as the active one,
//  because mixed mode overlays text rows over graphics.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::SelectVideoMode (Byte displayState)
{
    SoftSwitchMirror  & mirror = m_host.GetSoftSwitchMirror();



    // No machine built yet, or one torn down. The modes are created and
    // cleared together, so text40 answers for all of them.
    if (m_host.GetRefs().text40 == nullptr)
    {
        return;
    }

    // The Apple ///'s modes are decoded by Apple3Video.
    if (m_host.GetRefs().apple3Video != nullptr)
    {
        m_host.GetRefs().activeVideoMode = m_host.GetRefs().apple3Video;
        return;
    }

    mirror.graphicsMode = (displayState & ScanlineSwitchTable::kGraphics) != 0;
    mirror.mixedMode    = (displayState & ScanlineSwitchTable::kMixed)    != 0;
    mirror.page2        = (displayState & ScanlineSwitchTable::kPage2)    != 0;
    mirror.hiresMode    = (displayState & ScanlineSwitchTable::kHires)    != 0;

    m_host.GetRefs().activeVideoMode = PrepareVideoMode (displayState);

    m_host.GetRefs().text40->SetPage2 (mirror.page2);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareVideoMode
//
//  The renderer for a display state, with the state's page set on it and the
//  state's character set on both text renderers.
//
//  Double hi-res and double lo-res require AN3 off *and* 80COL together. AN3
//  alone is not enough -- the modes depend on the 80-column circuitry to
//  interleave main and aux -- so a program that sets only AN3 gets standard
//  hi-res or lo-res, which is what the hardware does.
//
//  The machine's renderers must exist.
//
////////////////////////////////////////////////////////////////////////////////

VideoOutput * MachineBuilder::PrepareVideoMode (Byte displayState)
{
    MachineRefs  & refs       = m_host.GetRefs();
    VideoOutput  * mode       = nullptr;
    bool           is80Col    = (displayState & ScanlineSwitchTable::k80Col)       != 0;
    bool           isDouble   = (displayState & ScanlineSwitchTable::kDoubleHires) != 0 && is80Col;
    bool           altCharSet = (displayState & ScanlineSwitchTable::kAltCharSet)  != 0;



    if ((displayState & ScanlineSwitchTable::kGraphics) == 0)
    {
        mode = is80Col ? static_cast<VideoOutput *> (refs.text80) : static_cast<VideoOutput *> (refs.text40);
    }
    else if ((displayState & ScanlineSwitchTable::kHires) == 0)
    {
        mode = isDouble ? static_cast<VideoOutput *> (refs.doubleLoRes) : static_cast<VideoOutput *> (refs.loRes);
    }
    else
    {
        mode = isDouble ? static_cast<VideoOutput *> (refs.doubleHiRes) : static_cast<VideoOutput *> (refs.hiRes);
    }

    mode->SetPage2 ((displayState & ScanlineSwitchTable::kPage2) != 0);

    refs.text40->SetAltCharSet (altCharSet);
    refs.text80->SetAltCharSet (altCharSet);

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstallSlotFirmware
//
//  Puts a card's firmware in its slot's ROM page, padded to a full page with
//  the floating-bus byte. On a //e, the MMU's $C100-$CFFF router owns the
//  page (INTCXROM / SLOTCXROM switching) and pads it. A ][ or ][+ has no such
//  router, so the page is a device on the bus, as the Disk II's ROM is.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::InstallSlotFirmware (int slot, std::vector<Byte> firmware)
{
    constexpr Byte                 kFloatFill = 0xFF;
    constexpr size_t               kPageSize  = 0x100;
    Word                           romStart   = static_cast<Word> (0xC000 + slot * kPageSize);
    Word                           romEnd     = static_cast<Word> (romStart + kPageSize - 1);
    std::unique_ptr<MemoryDevice>  device;



    if (m_host.GetMmu() != nullptr)
    {
        m_host.GetMmu()->AttachSlotRom (slot, std::move (firmware));
        return;
    }

    firmware.resize (kPageSize, kFloatFill);

    device = RomDevice::CreateFromData (romStart, romEnd, firmware.data(), firmware.size());

    m_host.GetMemoryBus().AddDevice (device.get());
    m_host.GetOwnedDevices().push_back (std::move (device));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireParallelPrinter
//
//  Attaches the ImageWriter II to a parallel card whose connector lists it,
//  or lists nothing. Otherwise the card's connector is empty.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireParallelPrinter (const SlotConfig & slot, PrinterCard & card)
{
    HRESULT  hr     = S_OK;
    bool     wanted = slot.ports.empty() || slot.ports.front().device == kpszImageWriterDevice;



    m_host.GetConnectors().SetParallelCard (slot.slot, &card);
    m_host.GetRefs().printerCards.push_back (&card);

    // The page has a status register, so reads of it go to the card. The
    // firmware is installed too, because a saved state's ROM check uses the
    // ROMs that are installed. On the bus, the device added last is the one
    // that is read.
    InstallSlotFirmware (slot.slot, std::vector<Byte> (std::begin (s_kParallelFirmwareBytes), std::end (s_kParallelFirmwareBytes)));

    if (m_host.GetMmu() != nullptr)
    {
        m_host.GetMmu()->GetCxxxRouter()->SetSlotIoDevice (slot.slot, &card.GetRom());
    }
    else
    {
        m_host.GetMemoryBus().AddDevice (&card.GetRom());
    }

    if (wanted)
    {
        hr = m_host.GetConnectors().ConnectParallelPrinter (slot.slot, true);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireSuperSerialCard
//
//  Connects a Super Serial Card the registry just created: its firmware, its
//  switches, its $Cs00 page and the shared expansion space, its interrupt,
//  its clock and its serial connector.
//
//  The page and the expansion space are routed by machine. On the //e the
//  CxxxRomRouter owns $C100-$CFFF and passes the card's page and the
//  expansion space to it under the //e's ROM switches; on the ][ and ][+ both
//  are plain bus devices.
//
//  With a firmware file that is missing or the wrong size, the card has no
//  firmware, and the shell reports the slot's status from the config.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireSuperSerialCard (const SlotConfig & slot, SuperSerialCard & card)
{
    HRESULT            hr        = S_OK;
    MachineRefs      & refs      = m_host.GetRefs();
    SscSwitches        switches  = SscSwitches::MakeDefault();
    vector<Byte>       firmware;
    bool               parsedSw1 = false;
    bool               parsedSw2 = false;



    if (slot.firmwareStatus == SlotFirmwareStatus::Present)
    {
        hr = ReadRomFileBytes (slot.firmwarePath, firmware);

        if (SUCCEEDED (hr))
        {
            hr = card.SetFirmware (move (firmware));
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (!slot.switchesSw1.empty())
    {
        parsedSw1 = switches.TryParseBankText (SscBank::Sw1, slot.switchesSw1);
        IGNORE_RETURN_VALUE (parsedSw1, false);
    }

    if (!slot.switchesSw2.empty())
    {
        parsedSw2 = switches.TryParseBankText (SscBank::Sw2, slot.switchesSw2);
        IGNORE_RETURN_VALUE (parsedSw2, false);
    }

    card.SetSwitches (switches);

    AddExpansionRomCard (slot.slot, card, card.GetSlotPage());

    hr = card.GetAcia().AttachInterruptController (&m_host.GetInterruptController());
    IGNORE_RETURN_VALUE (hr, S_OK);

    card.GetAcia().SetCpuClockHz (m_host.GetConfig().clockSpeed);
    card.GetAcia().SetCommPort   ((Byte) slot.slot);
    refs.serialChips.push_back (&card.GetAcia());
    refs.superSerialCards.push_back (&card);

    if (refs.superSerialCard == nullptr)
    {
        refs.superSerialCard = &card;
    }

    m_host.GetConnectors().SetSerialCard (slot.slot, &card);
    m_host.GetConnectors().SetSerialPort (slot.slot, &card.GetAcia(), true);
    AttachSerialEndpoint (slot, card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireMemoryExpansion
//
//  Sets a memory expansion card's size, which builds its firmware, and adds
//  its slot page and expansion ROM.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireMemoryExpansion (const SlotConfig & slot, MemoryExpansionCard & card)
{
    HRESULT      hr       = S_OK;
    int          memoryKB = slot.memoryKB > 0 ? slot.memoryKB : MemoryExpansionCard::kDefaultMemoryKB;
    std::string  errors;



    hr = card.SetMemory (memoryKB, errors);

    if (FAILED (hr))
    {
        DEBUGMSG (L"The memory expansion firmware didn't assemble: %hs\n", errors.c_str());
    }

    m_host.GetRefs().memoryExpansions.push_back (&card);
    AddExpansionRomCard (slot.slot, card, card.GetSlotPage());
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddExpansionRomCard
//
//  Puts a card's $Cn00 page and its share of the $C800-$CFFF expansion space
//  on the machine. On the //e the CxxxRomRouter owns $C100-$CFFF and passes
//  the card's page and the expansion space to it under the //e's ROM
//  switches; on the ][ and ][+ both are plain bus devices. The expansion bus
//  is made with the first card that needs it.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::AddExpansionRomCard (int slot, IExpansionRomCard & card, SlotRomPage & slotPage)
{
    MachineRefs  & refs = m_host.GetRefs();



    if (refs.expansionRomBus == nullptr)
    {
        auto  bus = std::make_unique<ExpansionRomBus> (m_host.GetMemoryBus());

        refs.expansionRomBus = bus.get();

        if (m_host.GetMmu() != nullptr)
        {
            m_host.GetMmu()->GetCxxxRouter()->SetExpansionRomBus (refs.expansionRomBus);
        }
        else
        {
            m_host.GetMemoryBus().AddDevice (refs.expansionRomBus);
        }

        m_host.GetOwnedDevices().push_back (std::move (bus));
    }

    refs.expansionRomBus->AddCard (&card);
    slotPage.SetExpansionBus (refs.expansionRomBus);

    if (m_host.GetMmu() != nullptr)
    {
        m_host.GetMmu()->GetCxxxRouter()->SetSlotIoDevice (slot, &slotPage);
    }
    else
    {
        m_host.GetMemoryBus().AddDevice (&slotPage);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachSerialEndpoint
//
//  Plugs the attachment the slot's first port specifies into the card's
//  serial connector through MachineConnectors::ConnectSerialPort. A device
//  that cannot be attached is stored on the card for the shell to report.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::AttachSerialEndpoint (const SlotConfig & slot, SuperSerialCard & card)
{
    HRESULT     hr   = S_OK;
    PortConfig  port;



    if (!slot.ports.empty())
    {
        port = slot.ports.front();
    }

    hr = m_host.GetConnectors().ConnectSerialPort (slot.slot, port.device, port.path);

    if (FAILED (hr))
    {
        card.SetAttachmentProblem (MachineConnectors::DescribeAttachmentFailure (port.device, port.path));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireDisk2Roms
//
//  The Disk II card's ROM and the other of the 16-sector and 13-sector ROMs
//  from the same folder, so the host can swap them with the disk.
//
////////////////////////////////////////////////////////////////////////////////

void MachineBuilder::WireDisk2Roms (RomDevice & device, const SlotConfig & slot)
{
    std::filesystem::path  path    = slot.resolvedRomPath;
    bool                   is13    = _stricmp (path.filename().string().c_str(), MachineHost::s_kDisk2Rom13) == 0;
    std::filesystem::path  other   = path.parent_path() / (is13 ? MachineHost::s_kDisk2Rom16 : MachineHost::s_kDisk2Rom13);
    std::vector<Byte>      current (device.GetData(), device.GetData() + device.GetSize());
    std::vector<Byte>      sibling;
    HRESULT                hr      = S_OK;



    hr = ReadRomFileBytes (other.string(), sibling);

    if (FAILED (hr) || sibling.size() != current.size())
    {
        sibling.clear();
    }

    m_host.GetStorage().AddDisk2Roms (slot.slot, is13 ? sibling : current, is13 ? current : sibling, m_host.GetMmu() == nullptr ? &device : nullptr);
}
