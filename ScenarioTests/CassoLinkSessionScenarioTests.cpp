#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/SteppedByteStream.h"
#include "Core/MachineConfig.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Core/PathResolver.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionScenarioTests
//
//  The PC's session, as Casso Explorer runs it, on each emulated Apple II
//  with a serial port: the ][, the ][ plus, the //e and the enhanced //e
//  with Apple's Super Serial Card in slot 2, and the //c and //c Plus on
//  their port 2. Each has the two drives it was sold with: a Disk II card's
//  two drives, the //c's internal drive and a Disk IIc, and the //c Plus's
//  internal Apple 3.5 Drive and a second one. IN#2 is typed (and Ctrl-A
//  14B on a //c), and the session's bootstrap types the loader.
//
//  The machine runs on the session's thread, through a SteppedByteStream,
//  only while the session reads the line, so nothing depends on the PC's
//  clock. The bootstrap and the machine's model run with the scenario
//  suite. File operations, a disk read and written, and a Full Send of
//  both drives run on demand.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionScenarioTests)
{
public:

    static constexpr uint64_t  kKeyCycles      = 100'000;
    static constexpr int       kPort           = 2;
    static constexpr int       kLironSlot      = 5;
    static constexpr DWORD     kBootstrapMs    = 10 * 60 * 1000;
    static constexpr DWORD     kFileMs         = 10 * 60 * 1000;
    static constexpr DWORD     kWholeDiskMs    = 30 * 60 * 1000;
    static constexpr DWORD     kFullSendMs     = 2 * 60 * 1000;
    static constexpr DWORD     kBlockSendMs    = 10 * 60 * 1000;
    static constexpr DWORD     kPollMs         = 200;
    static constexpr Word      kOverlayFirst   = 0x4400;
    static constexpr Word      kOverlayEnd     = 0x4700;

    static constexpr const char *  kComPort    = "COM9";
    static constexpr const char *  kFolder     = "C:\\Box";
    static constexpr const char *  kD2Image    = "C:\\Box\\d2.dsk";
    static constexpr const char *  kD2Written  = "C:\\Box\\written.dsk";
    static constexpr const char *  kD2Again    = "C:\\Box\\again.dsk";
    static constexpr const char *  kD1Path     = "C:\\Disks\\drive1.po";
    static constexpr const char *  kD2Path     = "C:\\Disks\\drive2.po";
    static constexpr const char *  kD3Path     = "C:\\Disks\\drive3.po";
    static constexpr const char *  kLaterPath  = "C:\\Disks\\later.po";
    static constexpr size_t        k800KBlocks = 1600;
    static constexpr size_t        k400KBlocks = 800;

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";

    static bool  IsIIc (const std::string & machineId)
    {
        return machineId == "Apple2c" || machineId == "Apple2cPlus";
    }

    static std::filesystem::path  RequireFirmwarePath()
    {
        std::filesystem::path  folder  = PathResolver::GetDataFolder();
        std::filesystem::path  path    = folder / L"Devices" / L"SuperSerialCard" / L"SSC.rom";
        std::error_code        ec;
        std::wstring           message = std::format (
            L"Apple's Super Serial Card firmware is REQUIRED by this case and was not found in the "
            L"data folder {}. To get it, run scripts/FetchRoms.ps1", folder.wstring());



        Assert::AreEqual<uintmax_t> (2048, std::filesystem::file_size (path, ec), message.c_str());

        return path;
    }

    //  The card in slot 2, turned on, with Apple's firmware; a //c has no
    //  card, and its port 2 is left as it ships.
    static void  ConfigureCard (MachineConfig & config, const std::string & machineId)
    {
        if (IsIIc (machineId))
        {
            return;
        }

        std::filesystem::path  firmware = RequireFirmwarePath();

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot           = kPort;
                slot.enabled        = true;
                slot.firmwarePath   = firmware.string();
                slot.firmwareStatus = SlotFirmwareStatus::Present;
                slot.switchesSw1    = kCommunicationsSw1;
                slot.switchesSw2    = kShippedSw2;
                slot.ports.clear();
            }
        }
    }

    //  A serial port's streams are the machine's line, through the stream
    //  the session's thread steps the machine with. A pause runs the machine
    //  for its length, so the loader is typed at the session's pace in the
    //  machine's time.
    struct RigStreams : IByteStreamFactory
    {
        std::shared_ptr<IByteStream>  stream;
        TestMachine                 * machine = nullptr;
        std::vector<Byte>             written;    // the bytes the session wrote, to be read once it is stopped
        std::atomic<bool>             isCut   = false;    // the PC is gone: each read and write fails, and no byte is sent

        struct Shared : IByteStream
        {
            std::shared_ptr<IByteStream>  inner;
            TestMachine                 * machine = nullptr;
            std::vector<Byte>           * writes  = nullptr;
            std::atomic<bool>           * isCut   = nullptr;

            static constexpr HRESULT  kCut = HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE);

            void      Pause (uint64_t microseconds) override                                            { machine->RunCycles (microseconds * machine->GetConfig().clockSpeed / 1'000'000); }

            HRESULT   Write (const Byte * data, size_t count) override                                  { if (*isCut) { return kCut; } writes->insert (writes->end(), data, data + count); return inner->Write (data, count); }
            HRESULT   Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { if (*isCut) { outRead = 0; return kCut; } return inner->Read (buffer, capacity, timeoutMs, outRead); }
            size_t    GetReadableCount() override                                                       { return inner->GetReadableCount(); }
            bool      IsClosed() const override                                                         { return *isCut || inner->IsClosed(); }
            void      Close() override                                                                  { }
            uint64_t  GetTickMs() override                                                              { return inner->GetTickMs(); }
        };

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  shared = std::make_unique<Shared>();

            shared->inner   = stream;
            shared->machine = machine;
            shared->writes  = &written;
            shared->isCut   = &isCut;
            outStream       = std::move (shared);
            return S_OK;
        }
    };

    static bool  IsIIcPlus (const std::string & machineId)
    {
        return machineId == "Apple2cPlus";
    }

    //  The drives a rig's machine has.
    //
    //      Standard        a Disk II card's two drives on a ][, ][ plus, //e
    //                      or enhanced //e; a //c's internal drive and a Disk
    //                      IIc on its disk port; a //c Plus's internal Apple
    //                      3.5 Drive and a second one on its disk port
    //      LironUniDisk    the Disk II drives, and a UniDisk 3.5 on a UniDisk
    //                      3.5 interface card in slot 5
    //      Apple35Card     the Disk II drives, and two Apple 3.5 Drives on an
    //                      Apple 3.5 controller card in slot 5
    //      IIcUniDisk      a //c's internal drive, and a UniDisk 3.5 on its
    //                      disk port
    //      IIcPlusDiskIIc  a //c Plus's internal drive, and a Disk IIc on its
    //                      disk port
    //      IIcPlusUniDisk  a //c Plus's internal drive, and a UniDisk 3.5 on
    //                      its disk port
    //      Apple35Card400K as Apple35Card, with a 400K disk in each drive
    //
    //  The //c Plus's and the UniDisk 3.5's firmware list a 400K disk as 1,600
    //  blocks, so 400K disks are on the Apple 3.5 card, whose firmware lists
    //  them as 800.
    enum class Drives
    {
        Standard,
        LironUniDisk,
        Apple35Card,
        IIcUniDisk,
        IIcPlusDiskIIc,
        IIcPlusUniDisk,
        Apple35Card400K,
    };

    //  The slot FindFloppy35 has the 3.5-inch drives at: the card's for a
    //  card, and 0 for a //c's or a //c Plus's disk port.
    static int  GetFloppy35Slot (Drives drives)
    {
        return (drives == Drives::LironUniDisk || IsApple35Card (drives)) ? kLironSlot : 0;
    }

    static bool  IsApple35Card (Drives drives)
    {
        return drives == Drives::Apple35Card || drives == Drives::Apple35Card400K;
    }

    //  The volume on each 3.5-inch drive, in FindFloppy35's order.
    static std::vector<const char *>  GetVolumeNames (const std::string & machineId, Drives drives)
    {
        std::vector<const char *>  names;



        switch (drives)
        {
            case Drives::Standard:       names = IsIIcPlus (machineId) ? std::vector<const char *> { "DRIVEONE", "DRIVETWO" } : std::vector<const char *> {}; break;
            case Drives::LironUniDisk:   names = { "DRIVETHREE" };              break;
            case Drives::Apple35Card:    names = { "CARDONE", "CARDTWO" };      break;
            case Drives::IIcUniDisk:     names = { "UNIDISK" };                 break;
            case Drives::IIcPlusDiskIIc: names = { "DRIVEONE" };                break;
            case Drives::IIcPlusUniDisk: names = { "DRIVEONE", "UNIDISK" };     break;
            case Drives::Apple35Card400K: names = { "SMALLONE", "SMALLTWO" };  break;
        }

        return names;
    }

    //  Whether the machine boots DOS 3.3's master from a 5.25-inch drive, or,
    //  for a //c Plus with only 3.5-inch drives, starts at Applesoft's prompt.
    static bool  BootsDos (const std::string & machineId, Drives drives)
    {
        return !IsIIcPlus (machineId) || drives == Drives::IIcPlusDiskIIc;
    }

    //  Whether slot 6's drive 2 has the DOS 3.3 fixture: a Disk II card's
    //  second drive, or a //c's Disk IIc.
    static bool  HasSecondFloppy (const std::string & machineId, Drives drives)
    {
        return !IsIIcPlus (machineId) && drives != Drives::IIcUniDisk;
    }

    //  The machine with `drives`, each 3.5-inch drive with its volume from
    //  `volumes` through `io`.
    static std::unique_ptr<TestMachine>  MakeMachine (const std::string                     & machineId,
                                                      FakeDiskFileIo                        & io,
                                                      Drives                                  drives,
                                                      const std::vector<std::vector<Byte>>  & volumes)
    {
        static constexpr const char *  kPaths[] = { kD1Path, kD2Path, kD3Path };

        std::vector<PortConfig>  ports;
        PortConfig               internal;
        PortConfig               diskPort;



        for (size_t each = 0; each < volumes.size(); each++)
        {
            io.files[kPaths[each]]  = volumes[each];
            io.stamps[kPaths[each]] = FileStamp { volumes[each].size(), 1 };
        }

        //  Slot 7's hard disk card would be another block device.
        auto  configureSlots = [machineId] (MachineConfig & config, MachineBuildServices &)
        {
            ConfigureCard (config, machineId);
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == 7; });
        };

        internal.name   = "internal";
        internal.device = kpszApple35DriveDevice;
        internal.image  = kD1Path;
        diskPort.name   = "disk";

        switch (drives)
        {
            case Drives::LironUniDisk:
                ports.assign (1, PortConfig {});
                ports[0].device = kpszUniDisk35Device;
                ports[0].image  = kD1Path;

                return std::make_unique<TestMachine> (machineId, TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kLironSlot, kpszLironCardDevice, ports } }, io, configureSlots);

            case Drives::Apple35Card:
            case Drives::Apple35Card400K:
                ports.assign (2, PortConfig {});
                ports[0].device = kpszApple35DriveDevice;
                ports[0].image  = kD1Path;
                ports[1].device = kpszApple35DriveDevice;
                ports[1].image  = kD2Path;

                return std::make_unique<TestMachine> (machineId, TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kLironSlot, kpszApple35CardDevice, ports } }, io, configureSlots);

            case Drives::IIcUniDisk:
                diskPort.chain.resize (1);
                diskPort.chain[0].device = kpszUniDisk35Device;
                diskPort.chain[0].image  = kD1Path;

                return std::make_unique<TestMachine> (machineId, std::vector<PortConfig> { diskPort }, io);

            case Drives::IIcPlusDiskIIc:
                diskPort.chain.resize (1);
                diskPort.chain[0].device = kpszDiskIicDevice;

                return std::make_unique<TestMachine> (machineId, std::vector<PortConfig> { internal, diskPort }, io);

            case Drives::IIcPlusUniDisk:
                diskPort.chain.resize (1);
                diskPort.chain[0].device = kpszUniDisk35Device;
                diskPort.chain[0].image  = kD2Path;

                return std::make_unique<TestMachine> (machineId, std::vector<PortConfig> { internal, diskPort }, io);

            case Drives::Standard:
                break;
        }

        if (!IsIIcPlus (machineId))
        {
            return std::make_unique<TestMachine> (machineId, [machineId] (MachineConfig & config)
            {
                ConfigureCard (config, machineId);

                for (PortConfig & port : config.ports)
                {
                    if (port.name == "disk")
                    {
                        port.device = kpszDiskIicDevice;
                    }
                }
            });
        }

        diskPort.chain.resize (1);
        diskPort.chain[0].device = kpszApple35DriveDevice;
        diskPort.chain[0].image  = kD2Path;

        return std::make_unique<TestMachine> (machineId, std::vector<PortConfig> { internal, diskPort }, io);
    }

    //  A ProDOS volume of `blocks` blocks, with a file on it when `withFile`
    //  is set.
    static std::vector<Byte>  MakeVolume (const char * volume, bool withFile, size_t blocks = k800KBlocks)
    {
        std::vector<Byte>  image (blocks * 512, 0);
        std::vector<Byte>  written;



        AssertSucceeded (ProDosSkeleton::Write (image, volume));

        if (withFile)
        {
            AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("HELLO"), EmulatorLink::MakeBinary (1500, 9), written));
            image = std::move (written);
        }

        return image;
    }

    //  The machine with `drives` at BASIC's prompt with IN#2 typed, a disk
    //  in each drive, and a session bootstrapped onto it and ready. DOS 3.3
    //  is booted from its master in drive 1, and drive 2 has the DOS 3.3
    //  fixture. Each 3.5-inch drive has a ProDOS volume, 800K or, for
    //  Apple35Card400K, 400K, and the drives are listed as block devices. A //c
    //  Plus with only 3.5-inch drives starts at Applesoft's prompt. On a
    //  //c Plus with Standard drives, master and disk are its two volumes.
    struct Rig
    {
        std::string                           machineId;
        Drives                                drives  = Drives::Standard;
        FakeDiskFileIo                        machineIo;
        std::vector<std::vector<Byte>>        volumes;
        std::vector<Byte>                     master;
        std::vector<Byte>                     disk;
        std::unique_ptr<TestMachine>          owned;
        TestMachine                         & machine;
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::shared_ptr<SteppedByteStream>    stepped;
        RigStreams                            streams;
        InMemoryCassoLinkFolder               folder;
        FakeDiskFileIo                        fileIo;
        EmulatorLink::Sink                    sink;
        CassoLinkSettings                     settings;
        std::unique_ptr<CassoLinkSession>     session;
        int                                   drive2  = 2;

        explicit Rig (const char * id, Drives withDrives = Drives::Standard)
            : machineId (id),
              drives    (withDrives),
              volumes   (MakeVolumes (id, withDrives)),
              master    (BootsDos (id, withDrives) ? GuestSession::RequireDos33Master() : volumes[0]),
              disk      (HasSecondFloppy (id, withDrives) ? ReadFixture() : (volumes.size() > 1 ? volumes[1] : std::vector<Byte>())),
              owned     (MakeMachine (id, machineIo, withDrives, volumes)),
              machine   (*owned)
        {
            std::shared_ptr<LinkOperation>  bootstrap;



            machine.SetVideoTiming (std::make_unique<VideoTiming>());
            machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());

            if (!BootsDos (machineId, drives))
            {
                //  No volume is bootable: ROM 05 reports it, and
                //  Control-Reset then goes to Applesoft's prompt.
                machine.PowerCycle();
                GuestSession::StartFromPowerOn (machine);
                Assert::IsTrue (RunUntilScreenShows ("UNABLE TO FIND A BOOTABLE DISK"), Widen ("ROM 05 finds no bootable disk").c_str());

                //  ROM 05 is busy for a moment after the reset, and a key
                //  pressed then isn't read.
                machine.SoftReset();
                machine.RunCycles (3 * machine.GetConfig().clockSpeed);
                Assert::IsTrue (RunUntilScreenShows ("]"), Widen ("Applesoft's prompt after Control-Reset").c_str());
            }
            else
            {
                GuestSession::BootToPrompt (machine, master);

                if (HasSecondFloppy (machineId, drives))
                {
                    AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "", DiskFormat::Dsk, disk));
                }
            }

            InProcessByteStream::CreatePair (machineEnd, pcEnd);
            AssertSucceeded (machine.AttachSerialStream (kPort, machineEnd));

            Type ("IN#2\r");

            if (IsIIc (machineId))
            {
                Type ("\x01" "14B");
            }

            stepped            = std::make_shared<SteppedByteStream> (machine, pcEnd);
            streams.stream     = stepped;
            streams.machine    = &machine;
            settings.name      = "Rig";
            settings.transport = LinkTransport::Serial;
            settings.port      = kComPort;

            session = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
            AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));

            Assert::IsTrue (sink.WaitForDone (bootstrap, kBootstrapMs), Widen ("the bootstrap finishes").c_str());
            Assert::IsTrue (SUCCEEDED (bootstrap->result), Widen (std::format ("the bootstrap: {:08X} {}", (uint32_t) bootstrap->result, bootstrap->message)).c_str());
            Assert::IsTrue (sink.WaitForState (LinkState::Ready, kBootstrapMs), Widen ("the link is ready").c_str());

            //  The overlay area is filled with a pattern, which
            //  AssertOverlayUntouched checks at the scenario's end.
            for (Word at = kOverlayFirst; at < kOverlayEnd; at++)
            {
                machine.GetMemoryBus().WriteByte (at, GetOverlayByte (at));
            }

            if (!volumes.empty())
            {
                std::string  listed;



                EmulatorLink::Finish (sink, session->ListBlockDevices(), kFileMs);

                for (const CassoLinkBlockDevice & device : session->GetBlockDevices())
                {
                    listed += std::format (" [s{} u{} {} blocks {} '{}']", device.slot, device.unit, device.device, device.blocks, device.volume);
                }

                Assert::AreEqual<size_t> (volumes.size(), session->GetBlockDevices().size(), Widen ("each 3.5-inch drive is a block device:" + listed).c_str());
            }

            if (IsIIcPlus (machineId) && drives == Drives::Standard)
            {
                drive2 = CassoLinkBlockDevices::kFirstDrive + 1;
            }
        }

        //  Each 3.5-inch drive's volume, with a file on it.
        static std::vector<std::vector<Byte>>  MakeVolumes (const std::string & id, Drives drives)
        {
            std::vector<std::vector<Byte>>  made;



            for (const char * name : GetVolumeNames (id, drives))
            {
                made.push_back (MakeVolume (name, true, drives == Drives::Apple35Card400K ? k400KBlocks : k800KBlocks));
            }

            return made;
        }

        static std::vector<Byte>  ReadFixture()
        {
            FixtureProvider       fixtures;
            std::vector<uint8_t>  bytes;



            AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
            return std::vector<Byte> (bytes.begin(), bytes.end());
        }

        static Byte  GetOverlayByte (Word at)
        {
            return (Byte) ((at * 7) ^ 0x5A);
        }

        //  Nothing but a krunch writes to the overlay area, $4400 to $46FF
        //  (MemoryMap.md).
        void  AssertOverlayUntouched()
        {
            for (Word at = kOverlayFirst; at < kOverlayEnd; at++)
            {
                Assert::AreEqual (GetOverlayByte (at), machine.GetMemoryBus().ReadByte (at), Widen (std::format ("${:04X} in the overlay area is written", at)).c_str());
            }
        }

        //  The session's Stop closes its line to end an operation, and a
        //  RigStreams line's Close has no effect on the machine's end, so the
        //  stepped stream is closed first. Otherwise an operation under way
        //  when a wait fails goes on running the machine, and the join in
        //  Stop never returns.
        ~Rig()
        {
            if (stepped)
            {
                stepped->Close();
            }

            session.reset();
        }

        void  Type (const char * text)
        {
            for (size_t i = 0; text[i] != '\0'; i++)
            {
                AssertSucceeded (KeystrokeInjector::InjectKey (machine, (Byte) text[i]));
                machine.RunCycles (kKeyCycles);
            }
        }

        std::wstring  Widen (const std::string & text) const
        {
            return TextEncoding::NarrowToWide (machineId + ": " + text);
        }

        //  The text, then the Apple's text screen a row a line, for a failed
        //  wait's message.
        std::wstring  WidenWithScreen (const std::string & text) const
        {
            std::string  message = text + "\nThe Apple's screen:";

            for (const std::string & row : TextScreenScraper::Scrape (machine))
            {
                message += "\n|" + row + "|";
            }

            return Widen (message);
        }

        //  Runs the machine a tenth of a second at a time, for at most 30
        //  seconds, until `needle` is on the text screen.
        bool  RunUntilScreenShows (const std::string & needle)
        {
            for (int tenth = 0; tenth < 300; tenth++)
            {
                for (const std::string & row : TextScreenScraper::Scrape (machine))
                {
                    if (row.find (needle) != std::string::npos)
                    {
                        return true;
                    }
                }

                machine.RunCycles (machine.GetConfig().clockSpeed / 10);
            }

            return false;
        }
    };

    static std::vector<std::string>  GetNames (const VolumeListing & listing)
    {
        return EmulatorLink::GetNames (listing);
    }

    static bool  Contains (const std::vector<std::string> & names, const char * name)
    {
        return std::find (names.begin(), names.end(), std::string (name)) != names.end();
    }



    //  The session's bootstrap, and the model the session reports from the
    //  program's Ready.
    static void  RunBootstrap (const char * machineId, const wchar_t * model)
    {
        Rig  rig (machineId);



        Assert::AreEqual (std::wstring (model), rig.session->GetModelName(), rig.Widen ("the model").c_str());
    }



    //  Drive 2's catalog, a file copied from it, and a binary file copied to
    //  it, read back, renamed and deleted: a DOS 3.3 binary on a 5.25-inch
    //  disk, and a ProDOS one on the //c Plus's 800K disk.
    static void  RunFileOperations (const char * machineId)
    {
        Rig                       rig    (machineId);
        FilePayload               copied = EmulatorLink::MakeBinary (3000, 5);
        std::vector<std::string>  names;



        if (!IsIIcPlus (machineId))
        {
            copied.type = Dos33Volume::kTypeBinary;
        }

        auto  catalog = EmulatorLink::Finish (rig.sink, rig.session->Enumerate (rig.drive2, FilePath()), kFileMs);

        names = GetNames (catalog->listing);
        Assert::IsFalse (names.empty(), rig.Widen ("drive 2's catalog").c_str());

        auto  first = EmulatorLink::Finish (rig.sink, rig.session->ReadFile (rig.drive2, FilePath::Parse (names[0])), kFileMs);

        Assert::IsFalse (first->file.bytes.empty(), rig.Widen ("a file copied from the Apple: " + names[0]).c_str());

        EmulatorLink::Finish (rig.sink, rig.session->WriteFile (rig.drive2, FilePath::Parse ("COPIED"), copied), kFileMs);

        auto  back = EmulatorLink::Finish (rig.sink, rig.session->ReadFile (rig.drive2, FilePath::Parse ("COPIED")), kFileMs);

        Assert::IsTrue (back->file.bytes == copied.bytes, rig.Widen ("the file copied to the Apple reads back").c_str());

        EmulatorLink::Finish (rig.sink, rig.session->Rename (rig.drive2, FilePath::Parse ("COPIED"), "RENAMED"), kFileMs);

        catalog = EmulatorLink::Finish (rig.sink, rig.session->Enumerate (rig.drive2, FilePath()), kFileMs);
        names   = GetNames (catalog->listing);
        Assert::IsTrue (Contains (names, "RENAMED") && !Contains (names, "COPIED"), rig.Widen ("the file is renamed").c_str());

        EmulatorLink::Finish (rig.sink, rig.session->Delete (rig.drive2, FilePath::Parse ("RENAMED")), kFileMs);

        catalog = EmulatorLink::Finish (rig.sink, rig.session->Enumerate (rig.drive2, FilePath()), kFileMs);
        Assert::IsFalse (Contains (GetNames (catalog->listing), "RENAMED"), rig.Widen ("the file is deleted").c_str());
        rig.AssertOverlayUntouched();
    }



    //  Drive 2 read to an image, an image written to it, and the disk read
    //  again. The //c Plus's 3.5-inch drive is read and written as a block
    //  device.
    //  Two Apples in one process, each with a separate session, at once: a
    //  //c Plus's 800K drive is read while a 5.25-inch disk is written on an
    //  enhanced //e. Each image is that machine's disk, and the //e's disk
    //  read back after is the one written.
    static void  RunTwoApplesAtOnce()
    {
        Rig                             plus    ("Apple2cPlus");
        Rig                             iie     ("Apple2eEnhanced");
        std::vector<Byte>               toWrite (NibbleFormat::kImageByteSize, 0);
        std::shared_ptr<LinkOperation>  read;
        std::shared_ptr<LinkOperation>  write;



        AssertSucceeded (Dos33Skeleton::Write (toWrite, 200));
        iie.fileIo.files[kD2Written]  = toWrite;
        iie.fileIo.stamps[kD2Written] = FileStamp { toWrite.size(), 1 };

        read  = plus.session->ReadBlockDevice (plus.drive2, kD2Image, false);
        write = iie.session->WriteDisk (iie.drive2, kD2Written);

        EmulatorLink::Finish (iie.sink,  write, kWholeDiskMs);
        EmulatorLink::Finish (plus.sink, read,  kWholeDiskMs);

        Assert::IsTrue  (plus.fileIo.files[kD2Image] == plus.disk, plus.Widen ("drive 2's image is its disk").c_str());
        Assert::IsFalse (iie.fileIo.files.contains (kD2Image), iie.Widen ("the //c Plus's image is only in its folder").c_str());

        EmulatorLink::Finish (iie.sink, iie.session->ReadDisk (iie.drive2, kD2Again, false), kWholeDiskMs);
        Assert::IsTrue (iie.fileIo.files[kD2Again] == toWrite, iie.Widen ("the disk read back is the one written").c_str());
    }



    static void  RunReadAndWriteADisk (const char * machineId)
    {
        Rig                rig     (machineId);
        bool               blocks  = IsIIcPlus (machineId);
        std::vector<Byte>  toWrite;



        if (blocks)
        {
            toWrite = MakeVolume ("WRITTEN", true);
        }
        else
        {
            toWrite.assign (NibbleFormat::kImageByteSize, 0);
            AssertSucceeded (Dos33Skeleton::Write (toWrite, 200));
        }

        auto  readDisk = [&rig, blocks] (const char * path)
        {
            return blocks ? rig.session->ReadBlockDevice (rig.drive2, path, false) : rig.session->ReadDisk (rig.drive2, path, false);
        };

        EmulatorLink::Finish (rig.sink, readDisk (kD2Image), kWholeDiskMs);
        Assert::IsTrue (rig.fileIo.files[kD2Image] == rig.disk, rig.Widen ("drive 2's image is its disk").c_str());

        rig.fileIo.files[kD2Written]  = toWrite;
        rig.fileIo.stamps[kD2Written] = FileStamp { toWrite.size(), 1 };

        EmulatorLink::Finish (rig.sink, blocks ? rig.session->WriteBlockDevice (rig.drive2, kD2Written, false) : rig.session->WriteDisk (rig.drive2, kD2Written), kWholeDiskMs);
        EmulatorLink::Finish (rig.sink, readDisk (kD2Again), kWholeDiskMs);
        Assert::IsTrue (rig.fileIo.files[kD2Again] == toWrite, rig.Widen ("drive 2 has the image written to it").c_str());
        rig.AssertOverlayUntouched();
    }



    //  The bits of `image`'s quarter track, one to a byte.
    static std::vector<uint8_t>  GetTrackBits (const DiskImage & image, int quarter)
    {
        std::vector<uint8_t>  bits;
        int                   slot = image.ResolveQuarterTrack (quarter);



        for (size_t at = 0; slot >= 0 && at < image.GetTrackBitCount (slot); at++)
        {
            bits.push_back (image.ReadBit (slot, at));
        }

        return bits;
    }

    //  A 5.25-inch disk on a //c Plus's port, whose loops counted in cycles run
    //  at 1 MHz in a program that is otherwise at 4 MHz: an image written,
    //  which formats and times track 0 first, read back, and captured; then a
    //  copy-protected image written raw.
    TEST_METHOD (OnDemand_A525InchDisk_IsWrittenReadAndCaptured_OnAnApple2cPlus)
    {
        static constexpr const char *  kCapture = "C:\\Box\\capture.woz";
        static constexpr const char *  kRaw     = "C:\\Box\\raw.woz";
        static constexpr size_t        kWindow  = 8000;

        std::vector<Byte>         game     = GuestSession::FindGameImage (L"Choplifter.woz");
        Rig                       rig ("Apple2cPlus", Drives::IIcPlusDiskIIc);
        std::vector<Byte>         toWrite (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>         sectors;
        std::vector<uint8_t>      expected;
        std::vector<uint8_t>      written;
        SectorDecodeReport        report;
        DiskImage                 image;



        Assert::IsFalse (game.empty(), L"Choplifter.woz is in the game images");
        AssertSucceeded (Dos33Skeleton::Write (toWrite, 200));

        rig.fileIo.files[kD2Written]  = toWrite;
        rig.fileIo.stamps[kD2Written] = FileStamp { toWrite.size(), 1 };
        rig.fileIo.files[kRaw]        = game;
        rig.fileIo.stamps[kRaw]       = FileStamp { game.size(), 1 };

        EmulatorLink::Finish (rig.sink, rig.session->WriteDisk (1, kD2Written), kWholeDiskMs);
        EmulatorLink::Finish (rig.sink, rig.session->ReadDisk (1, kD2Again, false), kWholeDiskMs);
        Assert::IsTrue (rig.fileIo.files[kD2Again] == toWrite, rig.Widen ("the disk has the image written to it").c_str());

        EmulatorLink::Finish (rig.sink, rig.session->CaptureDisk (1, kCapture), kWholeDiskMs);
        AssertSucceeded (VolumeImage::Load (rig.fileIo.files[kCapture], "capture.woz", sectors, report));
        Assert::IsTrue (sectors == toWrite, rig.Widen ("the capture has the disk's sectors").c_str());

        EmulatorLink::Finish (rig.sink, rig.session->WriteDisk (1, kRaw), kWholeDiskMs);
        AssertSucceeded (WozLoader::Load (game, image));

        expected = GetTrackBits (image, 0);
        written  = GetTrackBits (*rig.machine.GetDiskStore().GetImage (6, 0), 0);
        written.insert (written.end(), written.begin(), written.end());
        Assert::IsTrue (expected.size() > kWindow, L"the game's track 0");
        Assert::IsTrue (std::search (written.begin(), written.end(), expected.begin(), expected.begin() + (ptrdiff_t) kWindow) != written.end(), rig.Widen ("track 0 as the raw image has it").c_str());
    }


    //  The 800K CassoLink ProDOS disk, written over the link to a //c Plus's
    //  second 3.5-inch drive and read back, boots another //c Plus from its
    //  internal drive to BASIC.SYSTEM's prompt.
    TEST_METHOD (OnDemand_The800KProDosDisk_IsWrittenAndBoots_OnAnApple2cPlus)
    {
        static constexpr uint64_t  kBootCycles = 60'000'000;

        Rig                       rig ("Apple2cPlus");
        std::vector<Byte>         linkDisk;
        std::vector<PortConfig>   internal (1);
        FakeDiskFileIo            bootIo;
        std::vector<std::string>  rows;



        AssertSucceeded (CassoLinkProDosDisk::Make (GuestSession::RequireProDosUsersDisk(), "Users.dsk", LinkShimOptions(), k800KBlocks, linkDisk));

        rig.fileIo.files[kD2Written]  = linkDisk;
        rig.fileIo.stamps[kD2Written] = FileStamp { linkDisk.size(), 1 };

        EmulatorLink::Finish (rig.sink, rig.session->WriteBlockDevice (rig.drive2, kD2Written, false), kWholeDiskMs);
        EmulatorLink::Finish (rig.sink, rig.session->ReadBlockDevice (rig.drive2, kD2Again, false), kWholeDiskMs);
        Assert::IsTrue (rig.fileIo.files[kD2Again] == linkDisk, rig.Widen ("the drive has the CassoLink ProDOS disk").c_str());

        bootIo.files[kD1Path]  = rig.fileIo.files[kD2Again];
        bootIo.stamps[kD1Path] = FileStamp { linkDisk.size(), 1 };

        internal[0].name   = "internal";
        internal[0].device = kpszApple35DriveDevice;
        internal[0].image  = kD1Path;

        TestMachine  booted ("Apple2cPlus", internal, bootIo);

        booted.SetVideoTiming (std::make_unique<VideoTiming>());
        booted.GetCpu()->SetVideoTiming (booted.GetVideoTiming());
        booted.PowerCycle();
        GuestSession::StartFromPowerOn (booted);
        booted.RunCycles (kBootCycles);

        Assert::IsTrue (GuestSession::TryPageToPrompt (booted, rows), L"the written disk boots to BASIC.SYSTEM's prompt");
    }



    //  A Full Send with a disk in each drive: Space at the entry screen sends
    //  drive 1, then drive 2 when its disk is found, and Q at the pause after
    //  ends it. The keys are pressed on the PC. The //c Plus, with two
    //  3.5-inch drives, is RunBlockFullSend's case.
    static void  RunFullSend (const char * machineId)
    {
        Rig                             rig (machineId);
        std::shared_ptr<LinkOperation>  send;
        FullSendSnapshot                snapshot;
        ULONGLONG                       deadline = GetTickCount64() + kFullSendMs;
        bool                            master   = false;
        bool                            fixture  = false;
        std::vector<std::string>        rows;



        send = rig.session->FullSend (kFolder, "", "");
        rig.session->PressFullSendKey (CassoLinkCodec::kKeySpace);

        do
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));
            snapshot = rig.session->GetFullSendStatus().GetSnapshot();

            //  While drive 2 is read, as the pause after it has text on rows
            //  15 to 22.
            if (snapshot.disks.size() == 1)
            {
                rows = TextScreenScraper::Scrape (rig.machine);
            }
        }
        while (snapshot.disks.size() < 2 && GetTickCount64() < deadline && !rig.sink.WaitForDone (send, 0));

        Assert::AreEqual<size_t> (2, snapshot.disks.size(), rig.WidenWithScreen ("both drives' disks are sent").c_str());

        //  Each drive has a row from row 7, and the start's text on rows 15
        //  to 22 is cleared once the send begins.

        for (std::string & row : rows)
        {
            std::transform (row.begin(), row.end(), row.begin(), [] (char c) { return (char) toupper ((unsigned char) c); });
        }

        Assert::IsTrue (rows.size() >= 23, rig.Widen ("the text screen is scraped").c_str());
        Assert::IsTrue (rows[7].starts_with ("D1: "), rig.Widen ("drive 1's row is row 7: " + rows[7]).c_str());
        Assert::IsTrue (rows[8].starts_with ("D2: "), rig.Widen ("drive 2's row is row 8: " + rows[8]).c_str());

        for (size_t r = 15; r <= 22; r++)
        {
            Assert::IsTrue (rows[r].find_first_not_of (' ') == std::string::npos, rig.Widen ("the start's text is cleared: " + rows[r]).c_str());
        }

        rig.session->PressFullSendKey (CassoLinkCodec::kKeyQuit);
        Assert::IsTrue (rig.sink.WaitForDone (send, kFullSendMs), rig.WidenWithScreen ("Q ends the Full Send").c_str());
        Assert::IsTrue (send->state == LinkOperationState::Canceled, rig.Widen (send->message).c_str());
        Assert::IsTrue (send->message.find ("2 sent") != std::string::npos, rig.Widen (send->message).c_str());

        for (const auto & [path, bytes] : rig.fileIo.files)
        {
            master  = master  || bytes == rig.master;
            fixture = fixture || bytes == rig.disk;
        }

        Assert::IsTrue (master,  rig.Widen ("drive 1's image is DOS 3.3's master").c_str());
        Assert::IsTrue (fixture, rig.Widen ("drive 2's image is its disk").c_str());
        Assert::IsTrue (rig.fileIo.files.contains (std::string (kFolder) + "\\manifest.fullsend"), rig.Widen ("the manifest").c_str());
        rig.AssertOverlayUntouched();
    }



    //  An image's bytes are `disk`'s, or `disk`'s after a 2MG header.
    static bool  IsImageOf (const std::vector<Byte> & image, const std::vector<Byte> & disk)
    {
        static constexpr size_t  kHeaderBytes = 64;



        if (image == disk)
        {
            return true;
        }

        return image.size() == disk.size() + kHeaderBytes && std::equal (disk.begin(), disk.end(), image.begin() + kHeaderBytes);
    }



    //  A Full Send with 3.5-inch drives (SC-081), on `machineId` with
    //  `drives`. Space at the entry screen sends every drive's disk, and each
    //  3.5-inch disk is ejected after it is sent. Once each 3.5-inch drive is
    //  empty, another disk is put in the first one, 400K on an Apple 3.5 card
    //  and 800K otherwise, and the pause ends with no key and sends it. Q at the next pause ends the Full Send.
    static void  RunBlockFullSend (const char * machineId, Drives drives)
    {
        std::vector<Byte>               later    = MakeVolume ("LATER", true, IsApple35Card (drives) ? k400KBlocks : k800KBlocks);
        std::atomic<bool>               inserted = false;
        Rig                             rig (machineId, drives);
        int                             slot     = GetFloppy35Slot (drives);
        Sony35Drive                   * refill   = rig.machine.FindFloppy35 (slot, 0);
        Sony35Drive                   * second   = (rig.volumes.size() > 1) ? rig.machine.FindFloppy35 (slot, 1) : nullptr;
        std::shared_ptr<LinkOperation>  send;
        FullSendSnapshot                snapshot;
        ULONGLONG                       deadline = GetTickCount64() + kBlockSendMs;
        std::vector<std::vector<Byte>>  disks    = rig.volumes;
        size_t                          expected = 0;



        Assert::IsNotNull (refill, rig.Widen ("the first 3.5-inch drive").c_str());

        if (BootsDos (machineId, drives))
        {
            disks.push_back (rig.master);
        }

        if (HasSecondFloppy (machineId, drives))
        {
            disks.push_back (rig.disk);
        }

        disks.push_back (later);
        expected = disks.size();

        rig.machineIo.files[kLaterPath]  = later;
        rig.machineIo.stamps[kLaterPath] = FileStamp { later.size(), 1 };

        //  The hook runs on the session's thread, between the machine's
        //  steps, so the drive is changed only while the machine is stopped.
        rig.stepped->SetStepHook ([&inserted, &rig, refill, second] ()
        {
            bool          isEmpty = !refill->HasDisk() && (second == nullptr || !second->HasDisk());
            std::wstring  error;



            if (!inserted && isEmpty)
            {
                HRESULT  hrInsert = refill->Insert (rig.machineIo, kLaterPath, WriteProtectInfo(), error);

                inserted = SUCCEEDED (hrInsert);
            }
        });

        send = rig.session->FullSend (kFolder, "", "");
        rig.session->PressFullSendKey (CassoLinkCodec::kKeySpace);

        do
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));
            snapshot = rig.session->GetFullSendStatus().GetSnapshot();
        }
        while (snapshot.disks.size() < expected && GetTickCount64() < deadline && !rig.sink.WaitForDone (send, 0));

        Assert::IsTrue (inserted, rig.WidenWithScreen (std::format ("a disk is put in the first 3.5-inch drive once each is ejected; {:08X} {}", (uint32_t) send->result, send->message)).c_str());
        std::string  saved;

        for (const auto & [path, bytes] : rig.fileIo.files)
        {
            saved += std::format ("\n  {} ({} bytes)", path, bytes.size());
        }

        Assert::AreEqual<size_t> (expected, snapshot.disks.size(), rig.WidenWithScreen ("every disk is sent, the last on its insert; saved:" + saved).c_str());

        rig.session->PressFullSendKey (CassoLinkCodec::kKeyQuit);
        Assert::IsTrue (rig.sink.WaitForDone (send, kFullSendMs), rig.WidenWithScreen ("Q ends the Full Send").c_str());
        Assert::IsTrue (send->state == LinkOperationState::Canceled, rig.WidenWithScreen (std::format ("{:08X} {}", (uint32_t) send->result, send->message)).c_str());
        Assert::IsTrue (send->message.find (std::format ("{} sent", expected)) != std::string::npos, rig.Widen (send->message).c_str());

        for (size_t each = 0; each < disks.size(); each++)
        {
            const std::vector<Byte>  & disk   = disks[each];
            bool                       isSent = std::any_of (rig.fileIo.files.begin(), rig.fileIo.files.end(), [&disk] (const auto & entry) { return IsImageOf (entry.second, disk); });

            Assert::IsTrue (isSent, rig.Widen (std::format ("an image of disk {} of {}, {} bytes; saved:{}", each + 1, disks.size(), disk.size(), saved)).c_str());
        }

        Assert::IsFalse (refill->HasDisk(), rig.Widen ("the inserted disk is ejected once it is sent").c_str());
        Assert::IsTrue (rig.fileIo.files.contains (std::string (kFolder) + "\\manifest.fullsend"), rig.Widen ("the manifest").c_str());
        rig.AssertOverlayUntouched();
    }



    //  The next packet from the Apple within `timeoutMs` of its time, with the
    //  bytes ahead of it that are no packet, as the shim's ACKs are, in outBare.
    static bool  ReadPacket (Rig & rig, std::vector<Byte> & received, DWORD timeoutMs, CassoLinkPacket & outPacket, std::vector<Byte> & outBare)
    {
        static constexpr DWORD  kStepMs  = 20;

        uint64_t  until    = rig.stepped->GetTickMs() + timeoutMs;
        size_t    consumed = 0;
        size_t    count    = 0;
        bool      complete = false;
        Byte      got[256] = {};



        while (!complete && rig.stepped->GetTickMs() < until)
        {
            AssertSucceeded (rig.stepped->Read (got, sizeof (got), kStepMs, count));
            received.insert (received.end(), got, got + count);

            while (!received.empty() && received[0] != CassoLinkCodec::kStart)
            {
                outBare.push_back (received[0]);
                received.erase (received.begin());
            }

            if (!received.empty())
            {
                AssertSucceeded (CassoLinkCodec::Decode (received, consumed, outPacket, complete));
                received.erase (received.begin(), received.begin() + (ptrdiff_t) consumed);
            }

            if (!complete && outBare.size() != 0)
            {
                break;
            }
        }

        return complete;
    }

    //  Loads program-126.bin, the program of Casso v1.34.2 built from its
    //  sources, as that version's host does: Load program returns the current
    //  program to the shim, and the shim takes each page.
    static void  LoadProgram126 (Rig & rig)
    {
        static constexpr DWORD   kReadyMs   = 10 * 1000;
        static constexpr size_t  kPageBytes = 256;
        static constexpr Byte    kVersion   = 126;

        FixtureProvider       fixtures;
        std::vector<uint8_t>  program;
        std::vector<Byte>     wire;
        std::vector<Byte>     received;
        std::vector<Byte>     bare;
        CassoLinkPacket       packet;
        Byte                  pages    = 0;



        AssertSucceeded (fixtures.OpenFixture ("CassoLink/program-126.bin", program));
        pages = (Byte) ((program.size() + kPageBytes - 1) / kPageBytes);
        program.resize (pages * kPageBytes);

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kLoadProgram, std::vector<Byte> { pages }, wire));
        AssertSucceeded (rig.stepped->Write (wire.data(), wire.size()));

        do
        {
            bare.clear();
            Assert::IsTrue (ReadPacket (rig, received, kReadyMs, packet, bare), rig.Widen ("the shim's Ready").c_str());
        }
        while (packet.command != CassoLinkCodec::kReady || packet.payload[0] != 0);

        AssertSucceeded (rig.stepped->Write (wire.data(), wire.size()));

        for (Byte page = 0; page < pages; page++)
        {
            wire.clear();
            bare.clear();
            AssertSucceeded (CassoLinkCodec::EncodeSectorData (page, page, std::span<const Byte> (program).subspan (page * kPageBytes, kPageBytes), wire));
            AssertSucceeded (rig.stepped->Write (wire.data(), wire.size()));

            while (bare.empty())
            {
                Assert::IsFalse (ReadPacket (rig, received, kReadyMs, packet, bare), rig.Widen (std::format ("page {}: a packet", page)).c_str());
            }

            Assert::AreEqual<int> (CassoLinkCodec::kAck, bare[0], rig.Widen (std::format ("page {}", page)).c_str());
        }

        //  Its Ready is on a timer, so it comes again with nothing sent.
        for (int ready = 0; ready < 2; ready++)
        {
            bare.clear();
            Assert::IsTrue (ReadPacket (rig, received, kReadyMs, packet, bare), rig.Widen ("the older program's Ready").c_str());
            Assert::AreEqual<int> (CassoLinkCodec::kReady, packet.command);
            Assert::AreEqual<int> (kVersion, packet.payload[0], rig.Widen ("its version").c_str());
        }
    }

    //  An older program left running on the Apple is replaced when the session
    //  connects, and until then the PC sends it plain packets (FR-013).
    static void  RunOlderProgram (const char * machineId)
    {
        Rig                             rig  (machineId);
        std::vector<Byte>               load;
        std::vector<Byte>::iterator     first;
        std::shared_ptr<LinkOperation>  read;



        rig.session->Stop();
        LoadProgram126 (rig);

        rig.streams.written.clear();
        AssertSucceeded (rig.session->Start (rig.settings));
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready, kBootstrapMs), rig.WidenWithScreen ("the link is ready").c_str());

        read = EmulatorLink::Finish (rig.sink, rig.session->ReadDisk (rig.drive2, kD2Image, false), kWholeDiskMs);
        Assert::IsTrue (rig.fileIo.files[kD2Image] == rig.disk, rig.Widen ("the disk read").c_str());
        rig.session->Stop();

        //  The first bytes are a Hello and Load program, with nothing else
        //  between packets until the shim's pages.
        AssertSucceeded (LinkProgram::AssembleProgram (load, read->message));
        first = std::search (rig.streams.written.begin(), rig.streams.written.end(), load.begin(), load.begin() + 64);
        Assert::IsTrue (first != rig.streams.written.end(), rig.Widen ("the current program is sent").c_str());
        Assert::IsTrue (std::none_of (rig.streams.written.begin(), first, [] (Byte b) { return b >= CassoLinkCodec::kStreamEscape && b <= CassoLinkCodec::kStreamCancel; }), rig.Widen ("no reserved byte before it").c_str());
    }

    TEST_METHOD (AnOlderProgramRunning_IsReplaced_OnAnApple2eEnhanced) { RunOlderProgram ("Apple2eEnhanced"); }
    TEST_METHOD (AnOlderProgramRunning_IsReplaced_OnAnApple2c)         { RunOlderProgram ("Apple2c"); }

    //  The link idle until the program has measured the time between two
    //  heartbeats, as it has by the time a user starts an operation.
    static void  AwaitMeasure (Rig & rig)
    {
        std::unordered_map<std::string, Word>  symbols;
        ULONGLONG                              until = GetTickCount64() + kFullSendMs;
        Byte                                   high  = 0;



        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, symbols));

        do
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs / 10));
            high = rig.machine.GetMemoryBus().ReadByte ((Word) (symbols.at ("gap") + 1));
        }
        while (high != 0 && GetTickCount64() < until);

        Assert::AreEqual<int> (0, high, rig.Widen ("the heartbeats are measured").c_str());
    }

    //  The PC gone partway through `pending`, as when CE's process ends: from
    //  the moment the Apple starts a request with `op`, past `percent` of the
    //  operation, no byte is sent to it. Then the status row, within two
    //  seconds of the Apple's time.
    static void  CutDuring (Rig & rig, const std::shared_ptr<LinkOperation> & pending, Byte op, int percent)
    {
        static constexpr int  kTenths = 20;

        std::unordered_map<std::string, Word>  symbols;
        Word                                   opAt    = 0;
        Byte                                   last    = op;
        ULONGLONG                              until   = GetTickCount64() + kFullSendMs;
        bool                                   isQuiet = false;



        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, symbols));
        opAt = symbols.at ("op");

        //  The hook runs on the session's thread, between the machine's steps.
        rig.stepped->SetStepHook ([&rig, &pending, &last, op, opAt, percent] ()
        {
            Byte  now = rig.machine.GetMemoryBus().ReadByte (opAt);



            if (now == op && last != op && pending->progress.load() >= percent)
            {
                rig.streams.isCut = true;
            }

            last = now;
        });

        while (!rig.streams.isCut && GetTickCount64() < until)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs / 10));
        }

        Assert::IsTrue (rig.streams.isCut, rig.Widen ("the operation gets partway").c_str());
        rig.session->Stop();
        rig.stepped->SetStepHook ({});

        for (int tenth = 0; tenth < kTenths && !isQuiet; tenth++)
        {
            rig.machine.RunCycles (rig.machine.GetConfig().clockSpeed / 10);
            isQuiet = TextScreenScraper::Scrape (rig.machine)[0].starts_with ("CassoLink: No reply");
        }

        Assert::IsTrue (isQuiet, rig.WidenWithScreen ("the status row within two seconds").c_str());
    }

    static void  PressEscape (Rig & rig)
    {
        AssertSucceeded (KeystrokeInjector::InjectKey (rig.machine, 0x1B));
        rig.machine.RunCycles (rig.machine.GetConfig().clockSpeed);
    }

    //  The session started again with the program running, and drive 2 read.
    static void  ConnectAgain (Rig & rig)
    {
        rig.streams.isCut = false;
        AssertSucceeded (rig.session->Start (rig.settings));
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready, kBootstrapMs), rig.WidenWithScreen ("the link is ready again").c_str());

        EmulatorLink::Finish (rig.sink, rig.session->ReadDisk (rig.drive2, kD2Again, false), kWholeDiskMs);
        Assert::IsTrue (rig.fileIo.files[kD2Again] == rig.disk, rig.Widen ("the disk read after it").c_str());
        Assert::IsTrue (TextScreenScraper::Scrape (rig.machine)[0].starts_with ("CassoLink: Connected"), rig.WidenWithScreen ("the status row after it").c_str());
        rig.session->Stop();
    }

    //  A read's requests are over when the row changes, so the Apple is
    //  between operations, and Escape there ends CassoLink.
    TEST_METHOD (ThePCGoneDuringARead_IsOnTheApplesScreen_AndConnectsAgain)
    {
        Rig  rig ("Apple2eEnhanced");



        AwaitMeasure (rig);
        CutDuring (rig, rig.session->ReadDisk (rig.drive2, kD2Image, false), 1, 10);
        ConnectAgain (rig);

        rig.streams.isCut = true;
        rig.machine.RunCycles (2 * rig.machine.GetConfig().clockSpeed);
        PressEscape (rig);
        Assert::IsTrue (rig.RunUntilScreenShows ("]"), rig.WidenWithScreen ("Escape ends CassoLink").c_str());
    }

    //  Escape ends the write, which waits for a sector, and the program runs on.
    TEST_METHOD (ThePCGoneDuringAWrite_IsOnTheApplesScreen_AndEscapeEndsIt)
    {
        Rig                       rig ("Apple2eEnhanced");
        std::vector<std::string>  rows;



        rig.fileIo.files[kD2Written]  = rig.disk;
        rig.fileIo.stamps[kD2Written] = FileStamp { rig.disk.size(), 1 };

        AwaitMeasure (rig);
        CutDuring (rig, rig.session->WriteDisk (rig.drive2, kD2Written), 2, 10);
        rows = TextScreenScraper::Scrape (rig.machine);
        Assert::IsTrue (rows[10].find ("Idle") == std::string::npos, rig.WidenWithScreen ("the write waits").c_str());

        PressEscape (rig);
        rows = TextScreenScraper::Scrape (rig.machine);
        Assert::IsTrue (rows[10].find ("Idle") != std::string::npos, rig.WidenWithScreen ("Escape ends the write").c_str());
        Assert::IsTrue (rows[0].starts_with ("CassoLink: No reply"), rig.WidenWithScreen ("the row after Escape").c_str());

        //  The write is whole once it is done again.
        rig.streams.isCut = false;
        AssertSucceeded (rig.session->Start (rig.settings));
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready, kBootstrapMs), rig.WidenWithScreen ("the link is ready again").c_str());
        EmulatorLink::Finish (rig.sink, rig.session->WriteDisk (rig.drive2, kD2Written), kWholeDiskMs);
        rig.session->Stop();
        ConnectAgain (rig);
    }

    //  The Full Send's screen has its end about five seconds after the PC's
    //  last byte, and Escape returns to the standard screen.
    TEST_METHOD (ThePCGoneDuringAFullSend_IsOnTheApplesScreen_AndEscapeEndsIt)
    {
        Rig                             rig ("Apple2eEnhanced");
        std::shared_ptr<LinkOperation>  send;
        std::vector<std::string>        rows;



        AwaitMeasure (rig);
        send = rig.session->FullSend (kFolder, "", "");
        rig.session->PressFullSendKey (CassoLinkCodec::kKeySpace);
        CutDuring (rig, send, 1, 0);

        rig.machine.RunCycles (6 * rig.machine.GetConfig().clockSpeed);
        rows = TextScreenScraper::Scrape (rig.machine);
        Assert::IsTrue (rows[15].starts_with ("Send ended incomplete"), rig.WidenWithScreen ("the Full Send's end").c_str());

        PressEscape (rig);
        rows = TextScreenScraper::Scrape (rig.machine);
        Assert::IsTrue (rows[14].starts_with ("History:"), rig.WidenWithScreen ("the standard screen").c_str());
        Assert::IsTrue (rows[15].starts_with ("--:-- Link lost: no reply from the PC"), rig.WidenWithScreen ("the history").c_str());
        Assert::IsTrue (rows[23].find ("F: Full Send") != std::string::npos, rig.WidenWithScreen ("the keys").c_str());

        ConnectAgain (rig);
    }

    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2)               { RunBootstrap ("Apple2",          L"Apple ]["); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2Plus)             { RunBootstrap ("Apple2Plus",      L"Apple ][+"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2e)                { RunBootstrap ("Apple2e",         L"Apple //e"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2eEnhanced)        { RunBootstrap ("Apple2eEnhanced", L"Apple //e enhanced"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2c)                { RunBootstrap ("Apple2c",         L"Apple //c (ROM 4)"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2cPlus)            { RunBootstrap ("Apple2cPlus",     L"Apple //c Plus"); }

    TEST_METHOD (OnDemand_FileOperations_OnAnApple2)                 { RunFileOperations ("Apple2"); }
    TEST_METHOD (OnDemand_FileOperations_OnAnApple2Plus)             { RunFileOperations ("Apple2Plus"); }
    TEST_METHOD (OnDemand_FileOperations_OnAnApple2e)                { RunFileOperations ("Apple2e"); }
    TEST_METHOD (OnDemand_FileOperations_OnAnApple2eEnhanced)        { RunFileOperations ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_FileOperations_OnAnApple2c)                { RunFileOperations ("Apple2c"); }
    TEST_METHOD (OnDemand_FileOperations_OnAnApple2cPlus)            { RunFileOperations ("Apple2cPlus"); }

    TEST_METHOD (OnDemand_TwoApples_TransferAtOnce)                  { RunTwoApplesAtOnce(); }

    TEST_METHOD (OnDemand_ADiskIsReadAndWritten_OnAnApple2)          { RunReadAndWriteADisk ("Apple2"); }
    TEST_METHOD (OnDemand_ADiskIsReadAndWritten_OnAnApple2Plus)      { RunReadAndWriteADisk ("Apple2Plus"); }
    TEST_METHOD (OnDemand_ADiskIsReadAndWritten_OnAnApple2e)         { RunReadAndWriteADisk ("Apple2e"); }
    TEST_METHOD (OnDemand_ADiskIsReadAndWritten_OnAnApple2eEnhanced) { RunReadAndWriteADisk ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_ADiskIsReadAndWritten_OnAnApple2c)         { RunReadAndWriteADisk ("Apple2c"); }
    TEST_METHOD (OnDemand_ADiskIsReadAndWritten_OnAnApple2cPlus)     { RunReadAndWriteADisk ("Apple2cPlus"); }

    TEST_METHOD (OnDemand_AFullSend_SendsBothDrives_OnAnApple2)          { RunFullSend ("Apple2"); }
    TEST_METHOD (OnDemand_AFullSend_SendsBothDrives_OnAnApple2Plus)      { RunFullSend ("Apple2Plus"); }
    TEST_METHOD (OnDemand_AFullSend_SendsBothDrives_OnAnApple2e)         { RunFullSend ("Apple2e"); }
    TEST_METHOD (OnDemand_AFullSend_SendsBothDrives_OnAnApple2eEnhanced) { RunFullSend ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_AFullSend_SendsBothDrives_OnAnApple2c)         { RunFullSend ("Apple2c"); }

    TEST_METHOD (OnDemand_AFullSend_Sends35InchDisks_OnAnApple2cPlus)                { RunBlockFullSend ("Apple2cPlus",     Drives::Standard); }
    TEST_METHOD (OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2eEnhanced)     { RunBlockFullSend ("Apple2eEnhanced", Drives::LironUniDisk); }
    TEST_METHOD (OnDemand_AFullSend_SendsADiskIiAndAnApple35Card_OnAnApple2eEnhanced) { RunBlockFullSend ("Apple2eEnhanced", Drives::Apple35Card); }
    TEST_METHOD (OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2c)             { RunBlockFullSend ("Apple2c",         Drives::IIcUniDisk); }
    TEST_METHOD (OnDemand_AFullSend_SendsA35AndADiskIic_OnAnApple2cPlus)             { RunBlockFullSend ("Apple2cPlus",     Drives::IIcPlusDiskIIc); }
    TEST_METHOD (OnDemand_AFullSend_SendsA35AndAUniDisk_OnAnApple2cPlus)             { RunBlockFullSend ("Apple2cPlus",     Drives::IIcPlusUniDisk); }
    TEST_METHOD (OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2Plus)          { RunBlockFullSend ("Apple2Plus",      Drives::LironUniDisk); }
    TEST_METHOD (OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2e)             { RunBlockFullSend ("Apple2e",         Drives::LironUniDisk); }
    TEST_METHOD (OnDemand_AFullSend_Sends400KDisks_OnAnApple35Card)                  { RunBlockFullSend ("Apple2eEnhanced", Drives::Apple35Card400K); }
};
