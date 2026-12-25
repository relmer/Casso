#include "Pch.h"

#include "EhmTestHelper.h"
#include "DiskEventLog.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineLoan.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/FullSend/FullSendStatus.h"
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
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Machines/Apple2/Common/WozLoader.h"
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

        struct Shared : IByteStream
        {
            std::shared_ptr<IByteStream>  inner;
            TestMachine                 * machine = nullptr;

            void      Pause (uint64_t microseconds) override                                            { machine->GetRunner().RunCycles (microseconds * machine->GetConfig().clockSpeed / 1'000'000); }

            HRESULT   Write (const Byte * data, size_t count) override                                  { return inner->Write (data, count); }
            HRESULT   Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { return inner->Read (buffer, capacity, timeoutMs, outRead); }
            size_t    GetReadableCount() override                                                       { return inner->GetReadableCount(); }
            bool      IsClosed() const override                                                         { return inner->IsClosed(); }
            void      Close() override                                                                  { }
            uint64_t  GetTickMs() override                                                              { return inner->GetTickMs(); }
        };

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  shared = std::make_unique<Shared>();

            MachineLoan::ClaimForThisThread (*machine);

            shared->inner   = stream;
            shared->machine = machine;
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
        std::optional<MachineLoan>            loan;

        //  In FindFloppy35's order, found before the loan, since FindFloppy35
        //  runs only on the thread with the disk store's token.
        std::vector<Sony35Drive *>            floppies35;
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
            CassoLinkSettings               settings;
            std::shared_ptr<LinkOperation>  bootstrap;



            machine.EnsureVideoTiming();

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
                machine.GetRunner().RunCycles (3 * machine.GetConfig().clockSpeed);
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
            AssertSucceeded (machine.GetConnectors().AttachSerialStream (kPort, machineEnd));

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

            for (int i = 0; i < (int) volumes.size(); i++)
            {
                floppies35.push_back (machine.GetStorage().FindFloppy35 (GetFloppy35Slot (drives), i));
            }

            loan.emplace (machine);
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
                machine.GetRunner().RunCycles (kKeyCycles);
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

                machine.GetRunner().RunCycles (machine.GetConfig().clockSpeed / 10);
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
        }
        while (snapshot.disks.size() < 2 && GetTickCount64() < deadline && !rig.sink.WaitForDone (send, 0));

        Assert::AreEqual<size_t> (2, snapshot.disks.size(), rig.WidenWithScreen ("both drives' disks are sent").c_str());

        //  Each drive has a row from row 7, and the start's text on rows 15
        //  to 22 is cleared once the send begins.
        rows = TextScreenScraper::Scrape (rig.machine);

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
        Sony35Drive                   * refill   = rig.floppies35.at (0);
        Sony35Drive                   * second   = (rig.floppies35.size() > 1) ? rig.floppies35[1] : nullptr;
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



    //  Runs a machine from power on with its disk in drive 1, and returns the
    //  disk events.
    static void  TraceBoot (TestMachine & machine, const char * what, DiskEventLog & outLog)
    {
        static constexpr uint64_t  kSlice = 2'000;
        static constexpr uint64_t  kTotal = 60'000'000;

        std::string  folder = EmulatorLink::GetSetting ("CASSO_LINK_OUT");
        std::string  band;



        machine.PowerCycle();
        machine.GetRefs().diskController->SetEventSink (&outLog);

        for (outLog.cycles = 0; outLog.cycles < kTotal; outLog.cycles += kSlice)
        {
            machine.GetRunner().RunCycles (kSlice);
        }

        machine.GetRefs().diskController->SetEventSink (nullptr);

        for (const char * position : { "5", "5.5", "6" })
        {
            std::string  text  = std::format (" data {} t", position);
            int          count = 0;

            for (size_t at = outLog.lines.find (text); at != std::string::npos; at = outLog.lines.find (text, at + 1))
            {
                count++;
            }

            band += std::format (" {}: {}", position, count);
        }

        Logger::WriteMessage (std::format ("{}: {} data fields, the last sector read at {:.1f}M cycles, highest track {}, PC {:04X}; data fields at{}\n",
                                           what, outLog.reads, outLog.lastMark / 1e6, outLog.highest / 4.0, machine.GetCpu()->GetPC(), band).c_str());

        if (!folder.empty())
        {
            std::ofstream (std::filesystem::path (folder) / (std::string (what) + ".log")) << outLog.lines;
        }
    }


    //  The WOZ in CASSO_RAW_WRITE_IMAGE, a disk with an extra-wide track such
    //  as Archon, written to drive 1 of a //c by the session, then booted in
    //  that drive, and booted from a WOZ saved of it. Both boots go as far as
    //  the image's: past the check of tracks 5, 5.5 and 6, to the last track
    //  it loads. With CASSO_LINK_OUT set, each boot's disk events are saved
    //  there.
    TEST_METHOD (OnDemand_AnExtraWideTracksDisk_WrittenByTheSession_Boots)
    {
        static constexpr const char *  kWritten = "C:\\Box\\wide.woz";

        std::string                     path = EmulatorLink::GetSetting ("CASSO_RAW_WRITE_IMAGE");
        std::vector<Byte>               file;
        std::vector<Byte>               saved;
        DiskEventLog                    original;
        DiskEventLog                    written;
        DiskEventLog                    reloaded;
        std::shared_ptr<LinkOperation>  write;



        if (path.empty())
        {
            Logger::WriteMessage ("CASSO_RAW_WRITE_IMAGE isn't set; nothing to write.\n");
            return;
        }

        {
            std::ifstream  in (path, std::ios::binary);

            file.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        {
            TestMachine  machine ("Apple2c", TestMachine::Video::Timed);

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, file));
            TraceBoot (machine, "original", original);
        }

        {
            Rig  rig ("Apple2c");

            //  The DOS disk's image can't have half tracks, so the write is to
            //  a WOZ of it.
            AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (6, 0), saved));
            AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, saved));

            rig.fileIo.files[kWritten]  = file;
            rig.fileIo.stamps[kWritten] = FileStamp { file.size(), 1 };

            write = EmulatorLink::Finish (rig.sink, rig.session->WriteDisk (1, kWritten), kWholeDiskMs);
            Logger::WriteMessage (std::format ("Write result: \"{}\"\n", write->message).c_str());

            //  The machine runs on this thread from here on.
            rig.stepped->Close();
            rig.session.reset();

            AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (6, 0), saved));
            TraceBoot (rig.machine, "written", written);
        }

        {
            TestMachine  machine ("Apple2c", TestMachine::Video::Timed);

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Woz, saved));
            TraceBoot (machine, "reloaded", reloaded);
        }

        for (const DiskEventLog * log : { &written, &reloaded })
        {
            Assert::AreEqual (original.highest, log->highest, L"The boot goes to the image's last track");
            Assert::AreEqual ((double) original.lastMark, (double) log->lastMark, original.lastMark * 0.05, L"The last sector is read when the image's is");
        }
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
