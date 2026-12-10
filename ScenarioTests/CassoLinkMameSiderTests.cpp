#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "CassoLink/CassoLinkCodec.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/ISiderReportOutput.h"
#include "CassoLink/Session/SiderReport.h"
#include "CassoLink/Session/SiderReportLink.h"
#include "Seams/Win32ByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkMameSiderTests
//
//  CassoLink to a Sider's whole drive in MAME (T068): apple2ee with a Super
//  Serial Card in slot 2 on a socket and the Sider card in slot 7, through
//  scripts\EmuTargets\Mame.ps1's IIeSider target. The universal disk is in
//  slot 6, drive 1. The //e boots the Sider first, so a Lua script presses 6
//  at the Sider's main menu, which boots slot 6. The link program lists the
//  whole drive, and its blocks are read and written through the ROM's
//  command block call. MAME runs unthrottled.
//
//  CASSO_SIDER_EMULATOR set to mame runs it; with it unset, nothing is run.
//  The drive is a copy of ScenarioTests\Fixtures\Sider\default.raw, which
//  isn't in the repository.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkMameSiderTests)
{
public:

    static constexpr uint16_t  kPort          = 19806;
    static constexpr DWORD     kBaud          = 115200;     // Mame.ps1 sets IIeSider's null modem to 115,200
    static constexpr DWORD     kConnectMs     = 240'000;
    static constexpr DWORD     kOperationMs   = 120'000;
    static constexpr DWORD     kExitMs        = 120'000;
    static constexpr DWORD     kPromptMs      = 1000;
    static constexpr DWORD     kServeMs       = 250;
    static constexpr size_t    kBlock         = CassoLinkCodec::kBlockSize;
    static constexpr uint32_t  kDriveBlocks   = 612 * 4 * 16;
    static constexpr uint32_t  kDosBlock      = (1024 + 17 * 16) / 2;     // the first DOS 3.3 volume's VTOC
    static constexpr uint32_t  kWrittenBlock  = 400;                      // sectors 800 and 801, in the system area
    static constexpr size_t    kProDos1At     = 0x100 + 0xA3;             // the table's first ProDOS drive: its first track
    static constexpr uint32_t  kBlocksATrack  = 16;
    static constexpr Byte      kFormatted     = 0x6C;



    //  The Apple's end of the link, connected and with the block module.
    struct Link
    {
        std::filesystem::path              folder;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        std::unique_ptr<CassoLinkHost>     host;
        EmulatorLink::Process              emulator;
        std::vector<CassoLinkBlockDevice>  devices;
        CassoLinkBlockDevice               whole;
        bool                               hasWhole = false;
        std::string                        listed;

        //  MAME started on `drive`, with -ExtractHard to `extract` when it
        //  isn't empty, the Apple connected and its devices listed.
        void  Start (const std::filesystem::path & drive, const std::filesystem::path & extract)
        {
            LinkShimOptions                options;
            std::vector<Byte>              bootDisk;
            std::vector<Byte>              module;
            std::unique_ptr<IByteStream>   stream;
            ULONGLONG                      deadline = 0;
            ULONGLONG                      prompted = 0;
            std::wstring                   extra    = extract.empty() ? std::wstring() : std::format (L" -ExtractHard \"{}\"", extract.wstring());

            options.baud = kBaud;
            AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, bootDisk));
            EmulatorLink::WriteHostFile (folder / "boot.dsk", bootDisk);
            WriteScript();

            emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", L"-Target IIeSider -Stop");
            emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target IIeSider -Disk1 \"{}\" -HardImage \"{}\" -Port {} -Script \"{}\" -Headless -Unthrottled{}",
                                                                                       (folder / "boot.dsk").wstring(), drive.wstring(), kPort,
                                                                                       (folder / "menu.lua").wstring(), extra)),
                            folder);

            //  MAME listens on the card's socket once it runs.
            deadline = GetTickCount64() + kConnectMs;

            for (HRESULT connected = factory.ConnectTcp ("127.0.0.1", kPort, stream); FAILED (connected); connected = factory.ConnectTcp ("127.0.0.1", kPort, stream))
            {
                Assert::IsTrue (GetTickCount64() < deadline, L"MAME's serial socket listens");
                std::this_thread::sleep_for (std::chrono::milliseconds (kPromptMs));
            }

            host = std::make_unique<CassoLinkHost> (std::shared_ptr<IByteStream> (std::move (stream)), linkFolder, [] () { return std::array<Byte, 4> {}; });
            host->SetOperationTimeout (kOperationMs);

            while (!host->HasClient() && GetTickCount64() < deadline)
            {
                if (GetTickCount64() - prompted >= kPromptMs)
                {
                    AssertSucceeded (host->PromptReady());
                    prompted = GetTickCount64();
                }

                host->ServeOne (kServeMs);
            }

            Assert::IsTrue (host->HasClient(), L"the Apple boots the universal disk past the Sider's menu and connects");

            //  The first Ready is from the universal disk's loader, and the module's
            //  request loads the program over it.
            AssertSucceeded (LinkProgram::BuildBlockModule (module, LinkChip::Acia));
            AssertSucceeded (host->EnsureModule (module));
            AssertSucceeded (host->ListBlockDevices (devices));

            for (const CassoLinkBlockDevice & device : devices)
            {
                listed += std::format (" [s{} u{} sp{} kind {:02X} {} blocks '{}']", device.slot, device.unit, device.isSmartPort ? 1 : 0, device.kind, device.blocks, device.volume);

                if (device.isWholeDrive)
                {
                    whole    = device;
                    hasWhole = true;
                }
            }

            Logger::WriteMessage (("Block devices:" + listed + "\n").c_str());
            Assert::IsTrue (hasWhole, TextEncoding::NarrowToWide ("the whole drive is listed:" + listed).c_str());
        }

        //  At the Sider's main menu, 6 boots slot 6. A blank drive stops in the
        //  monitor, where C600G boots it. A quit file in the
        //  folder ends MAME, so the script writes the drive back out.
        void  WriteScript()
        {
            std::ofstream  lua (folder / "menu.lua");

            lua << "local quit = [[" << (folder / "quit").string() << "]]\n"
                << "local text = 'MAIN MENU'\n"
                << "local space = manager.machine.devices[':maincpu'].spaces['program']\n"
                << "local frames, pressed = 0, false\n"
                << "local function onScreen (text)\n"
                << "  for at = 0x400, 0x7FF - #text do\n"
                << "    local same = true\n"
                << "    for i = 1, #text do\n"
                << "      if (space:read_u8 (at + i - 1) & 0x7F) ~= text:byte (i) then same = false; break end\n"
                << "    end\n"
                << "    if same then return true end\n"
                << "  end\n"
                << "  return false\n"
                << "end\n"
                << "menuHook = emu.add_machine_frame_notifier (function()\n"
                << "  frames = frames + 1\n"
                << "  if frames % 30 ~= 0 then return end\n"
                << "  if not pressed and onScreen ('MAIN MENU') then manager.machine.natkeyboard:post ('6'); pressed = true end\n"
                << "  if not pressed and onScreen ('A=') and onScreen ('S=') then manager.machine.natkeyboard:post ('C600G\\r'); pressed = true end\n"
                << "  local file = io.open (quit, 'r')\n"
                << "  if file then file:close(); manager.machine:exit() end\n"
                << "end)\n";
        }

        //  MAME ended through the script's quit file, and the script's wait
        //  for it, which writes the drive back out with -ExtractHard.
        void  Quit()
        {
            host.reset();
            EmulatorLink::WriteHostFile (folder / "quit", std::vector<Byte> { 1 });
            Assert::AreEqual ((DWORD) WAIT_OBJECT_0, WaitForSingleObject (emulator.process.hProcess, kExitMs), L"MAME exits and the drive is written out");
        }

        std::vector<Byte>  Read (uint32_t first, Byte count, bool verify)
        {
            std::vector<Byte>  data;
            CassoLinkStatus    status;

            AssertSucceeded (host->ReadBlocks (whole, first, count, verify, data, status));
            Assert::AreEqual (count, status.done, std::format (L"blocks from {}", first).c_str());
            Assert::AreEqual ((size_t) count * kBlock, data.size());

            return data;
        }
    };



    static bool  IsRun (const std::string & run)
    {
        if (run != "mame")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_SIDER_EMULATOR to mame to run CassoLink to a Sider in MAME\n");
        }

        return run == "mame";
    }



    //  A fresh folder, and in it the drive: a copy of the reference image.
    static std::filesystem::path  MakeFolder (const char * name)
    {
        std::filesystem::path  folder = std::filesystem::temp_directory_path() / name;

        std::filesystem::remove_all (folder);
        std::filesystem::create_directories (folder);

        return folder;
    }



    static std::vector<Byte>  ReadHostFile (const std::filesystem::path & path)
    {
        std::ifstream  file (path, std::ios::binary);

        return std::vector<Byte> (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
    }



    static std::vector<Byte>  ReadReference()
    {
        std::filesystem::path  path  = std::filesystem::path (__FILE__).parent_path() / "Fixtures" / "Sider" / "default.raw";
        std::vector<Byte>      bytes;

        Assert::IsTrue (std::filesystem::exists (path), TextEncoding::NarrowToWide ("the reference image is at " + path.string()).c_str());

        bytes = ReadHostFile (path);
        Assert::AreEqual ((size_t) kDriveBlocks * kBlock, bytes.size(), L"the reference image is a 20 MB drive");

        return bytes;
    }



    static void  AssertBlocks (const std::vector<Byte> & image, uint32_t first, const std::vector<Byte> & data, const wchar_t * what)
    {
        bool  same = std::equal (data.begin(), data.end(), image.begin() + (ptrdiff_t) ((size_t) first * kBlock));

        Assert::IsTrue (same, std::format (L"{}: blocks from {} are the image's", what, first).c_str());
    }



    //  The whole drive is listed with its blocks, and reads of its first
    //  blocks, a DOS 3.3 volume, the first ProDOS drive, the last block, a
    //  run with verify and a formatted run return the image's bytes. A
    //  block written in the system area is read back, and the drive written
    //  out after MAME ends differs from the image there and nowhere else.
    TEST_METHOD (TheWholeDrive_IsListed_ReadAndWritten_OnASiderInMame)
    {
        std::filesystem::path  folder;
        std::vector<Byte>      image;
        std::vector<Byte>      pattern (kBlock);
        std::vector<Byte>      extracted;
        uint32_t               prodos   = 0;
        size_t                 differ   = 0;
        size_t                 firstAt  = SIZE_MAX;
        size_t                 lastAt   = 0;
        ULONGLONG              began    = GetTickCount64();



        if (!IsRun (EmulatorLink::GetSetting ("CASSO_SIDER_EMULATOR")))
        {
            return;
        }

        image  = ReadReference();
        folder = MakeFolder ("CassoSider");
        prodos = (uint32_t) (image[kProDos1At] | (image[kProDos1At + 1] << 8)) * kBlocksATrack;

        EmulatorLink::WriteHostFile (folder / "drive.raw", image);

        Assert::IsTrue (std::all_of (image.begin() + (ptrdiff_t) (kWrittenBlock * kBlock), image.begin() + (ptrdiff_t) ((kWrittenBlock + 1) * kBlock),
                                     [] (Byte value) { return value == kFormatted || value == 0; }),
                        L"the block to write is formatted and unused");

        for (size_t at = 0; at < kBlock; at++)
        {
            pattern[at] = (Byte) (at * 13 + 5);
        }

        {
            Link  link;

            link.folder = folder;
            link.Start (folder / "drive.raw", folder / "extracted.raw");

            Assert::AreEqual (CassoLinkBlockDevice::kWholeDriveKind, link.whole.kind);
            Assert::AreEqual ((Byte) 7, link.whole.slot);
            Assert::AreEqual ((Byte) 0, link.whole.unit);
            Assert::AreEqual (kDriveBlocks, link.whole.blocks, L"the drive's blocks");

            //  The ROM's STATUS fails until a drive's first read, so the
            //  module reads block 0 of each ProDOS drive to list it.
            Assert::AreEqual ((size_t) 3, link.devices.size(), L"both ProDOS drives are listed ahead of the whole drive");
            Assert::AreEqual ((Byte) 1, link.devices[0].unit);
            Assert::AreEqual ((Byte) 2, link.devices[1].unit);
            Assert::AreEqual ((uint32_t) 4880, link.devices[0].blocks, L"the first ProDOS drive's blocks");
            Assert::AreEqual ((uint32_t) 4880, link.devices[1].blocks, L"the second ProDOS drive's blocks");
            Assert::AreEqual (std::string ("HARD1"), link.devices[0].volume);
            Assert::AreEqual (std::string ("HARD2"), link.devices[1].volume);
            Assert::IsTrue (link.devices[2].isWholeDrive, L"the whole drive is last");

            AssertBlocks (image, 0,                link.Read (0, 1, false), L"block 0");
            AssertBlocks (image, 1,                link.Read (1, 1, false),              L"block 1, sectors 2 and 3");
            AssertBlocks (image, kDosBlock,        link.Read (kDosBlock, 1, false),      L"a DOS 3.3 volume's VTOC");
            AssertBlocks (image, prodos,           link.Read (prodos, 1, false),         L"the first ProDOS drive's first block");
            AssertBlocks (image, kDriveBlocks - 1, link.Read (kDriveBlocks - 1, 1, false), L"the last block");
            AssertBlocks (image, 0,                link.Read (0, link.whole.GetRunCount (0, 255), true), L"a run with verify");
            AssertBlocks (image, 300,              link.Read (300, link.whole.GetRunCount (300, 255), false), L"a formatted run");
            AssertBlocks (image, prodos + 2,       link.Read (prodos + 2, link.whole.GetRunCount (prodos + 2, 255), true), L"a ProDOS directory with verify");

            {
                CassoLinkStatus  status;

                AssertSucceeded (link.host->WriteBlocks (link.whole, kWrittenBlock, pattern, true, status));
                Assert::AreEqual ((Byte) 1, status.done, L"the block is written");
            }

            Assert::IsTrue (link.Read (kWrittenBlock, 1, false) == pattern, L"the block written is read back");

            Logger::WriteMessage (std::format ("Reads and the write took {} s\n", (GetTickCount64() - began) / 1000).c_str());

            link.Quit();
        }

        extracted = ReadHostFile (folder / "extracted.raw");
        Assert::AreEqual (image.size(), extracted.size(), L"the drive written out is the drive's size");

        for (size_t at = 0; at < image.size(); at++)
        {
            if (image[at] != extracted[at])
            {
                differ++;
                firstAt = (std::min) (firstAt, at);
                lastAt  = (std::max) (lastAt, at);
            }
        }

        Logger::WriteMessage (std::format ("{} bytes differ, from {} to {}\n", differ, firstAt, lastAt).c_str());
        Assert::IsTrue (firstAt >= kWrittenBlock * kBlock && lastAt < (kWrittenBlock + 1) * kBlock, L"only the written block differs");
        Assert::IsTrue (std::equal (pattern.begin(), pattern.end(), extracted.begin() + (ptrdiff_t) (kWrittenBlock * kBlock)), L"the drive has the block written");
    }



    //  A blank drive has no Sider table, so its whole drive has no blocks.
    TEST_METHOD (ABlankDrive_HasNoBlocks_OnASiderInMame)
    {
        std::filesystem::path  folder;
        std::vector<Byte>      blank ((size_t) kDriveBlocks * kBlock, 0);



        if (!IsRun (EmulatorLink::GetSetting ("CASSO_SIDER_EMULATOR")))
        {
            return;
        }

        folder = MakeFolder ("CassoSiderBlank");
        EmulatorLink::WriteHostFile (folder / "blank.raw", blank);

        Link  link;

        link.folder = folder;
        link.Start (folder / "blank.raw", std::filesystem::path());

        Assert::AreEqual ((uint32_t) 0, link.whole.blocks, L"the blank drive's blocks");
        Assert::AreEqual ((size_t) 1, link.devices.size(), L"no ProDOS drive is listed for a blank drive");
    }


    //  The report's files, in memory.
    class ReportFiles : public ISiderReportOutput
    {
    public:
        HRESULT  WriteFile (const std::string & name, std::span<const Byte> bytes) override
        {
            files[name].assign (bytes.begin(), bytes.end());

            return S_OK;
        }

        std::map<std::string, std::vector<Byte>>  files;
    };



    static size_t  CountOf (const std::string & text, const std::string & part)
    {
        size_t  count = 0;

        for (size_t at = text.find (part); at != std::string::npos; at = text.find (part, at + part.size()))
        {
            count++;
        }

        return count;
    }



    //  The Sider report on the reference drive: the card's ROM is the known
    //  one, the test drive ready command completes, every partition and
    //  alternate track is read, each saved sector is the image's, and the
    //  drive written out after MAME ends is the image, byte for byte.
    TEST_METHOD (TheReport_ReadsTheCardAndEveryPartition_OnASiderInMame)
    {
        std::filesystem::path          folder;
        std::vector<Byte>              image;
        std::vector<Byte>              extracted;
        ReportFiles                    output;
        SiderReportInfo                info;
        std::vector<SiderReportEntry>  entries;
        std::string                    text;
        size_t                         sectors  = 0;
        size_t                         roms     = 0;
        size_t                         statuses = 0;
        size_t                         senses   = 0;
        bool                           same     = true;



        if (!IsRun (EmulatorLink::GetSetting ("CASSO_SIDER_EMULATOR")))
        {
            return;
        }

        image  = ReadReference();
        folder = MakeFolder ("CassoSiderReport");

        EmulatorLink::WriteHostFile (folder / "drive.raw", image);

        {
            Link  link;

            link.folder = folder;
            link.Start (folder / "drive.raw", folder / "extracted.raw");

            SiderReportLink  reportLink (*link.host);
            SiderReport      report (reportLink, output, info, [] () { return GetTickCount64() / 1000.0; });

            AssertSucceeded (report.Run());

            text = report.GetText();
            Logger::WriteMessage ((text + "\n").c_str());

            Assert::IsTrue (report.HasWholeDrive(), L"the report has the whole-drive unit");
            Assert::AreEqual (kDriveBlocks, report.GetWholeDrive().blocks, L"the unit's blocks");

            link.Quit();
        }

        Assert::IsTrue (text.find ("This is the known Multi-OS ROM.") != std::string::npos, L"the ROM read through the probe is the known ROM");
        Assert::IsTrue (text.find ("the command completed") != std::string::npos, L"test drive ready completes");
        Assert::IsTrue (text.find ("Cylinders: 612") != std::string::npos, L"the table's cylinders");
        Assert::IsTrue (text.find ("Heads: 4") != std::string::npos, L"the table's heads");
        Assert::IsTrue (text.find ("Alternate tracks: 24") != std::string::npos, L"the table's alternate tracks");
        Assert::AreEqual ((size_t) 0, CountOf (text, "couldn't"), L"no step fails");
        Assert::AreEqual ((size_t) 0, CountOf (text, "error $"), L"no read fails");
        Assert::AreEqual ((size_t) 33, CountOf (text, ": found"), L"each of the default drive's partitions is found");
        Assert::AreEqual ((size_t) 24, CountOf (text, ": read"), L"each alternate track is read");

        Assert::IsTrue (output.files.contains (SiderReport::kTextFile) && output.files.contains (SiderReport::kBinaryFile), L"both files are written");
        AssertSucceeded (SiderReport::ReadEntries (output.files[SiderReport::kBinaryFile], entries));

        for (const SiderReportEntry & entry : entries)
        {
            if (entry.tag == SiderReport::kTagSector)
            {
                sectors++;
                same = same && entry.bytes.size() == 256 && (size_t) entry.number * 256 + 256 <= image.size()
                            && std::equal (entry.bytes.begin(), entry.bytes.end(), image.begin() + (ptrdiff_t) ((size_t) entry.number * 256));
            }

            roms     += entry.tag == SiderReport::kTagRom    ? 1 : 0;
            statuses += entry.tag == SiderReport::kTagStatus ? 1 : 0;
            senses   += entry.tag == SiderReport::kTagSense  ? 1 : 0;
        }

        Assert::IsTrue (sectors > 0 && same, L"each saved sector is the image's");
        Assert::AreEqual ((size_t) 1, roms, L"the ROM is saved");
        Assert::AreEqual ((size_t) 1, statuses, L"the status page is saved");
        Assert::AreEqual ((size_t) 0, senses, L"no sense bytes are saved");

        extracted = ReadHostFile (folder / "extracted.raw");
        Assert::IsTrue (extracted == image, L"the drive written out after the report is the image");
    }



    //  The session's activity and packet trace, written to a file as they
    //  arrive.
    struct TraceSink : EmulatorLink::Sink
    {
        std::ofstream  log;
        std::mutex     logLock;

        void  OnActivity (const std::string & text) override
        {
            std::lock_guard<std::mutex>  guard (logLock);

            log << GetTickCount64() << " activity " << text << std::endl;
        }

        void  OnTrace (bool sent, const std::string & text) override
        {
            std::lock_guard<std::mutex>  guard (logLock);

            log << GetTickCount64() << (sent ? " sent " : " received ") << text << std::endl;
        }
    };


    //  Casso Explorer's session to MAME: the universal disk booted past the
    //  Sider's menu, the session connected over MAME's socket and the block
    //  devices listed.
    struct SessionLink
    {
        static constexpr DWORD  kWholeMs = 60 * 60 * 1000;
        static constexpr DWORD  kListMs  = 10 * 60 * 1000;

        std::filesystem::path              folder;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        TraceSink                          sink;
        std::unique_ptr<CassoLinkSession>  session;
        EmulatorLink::Process              emulator;

        void  Start (const std::filesystem::path & drive, const std::filesystem::path & extract)
        {
            LinkShimOptions    options;
            CassoLinkSettings  settings;
            std::vector<Byte>  bootDisk;
            Link               script;
            ULONGLONG          began = 0;
            std::wstring       extra = extract.empty() ? std::wstring() : std::format (L" -ExtractHard \"{}\"", extract.wstring());



            options.baud = kBaud;
            AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, bootDisk));
            EmulatorLink::WriteHostFile (folder / "boot.dsk", bootDisk);

            script.folder = folder;
            script.WriteScript();

            emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", L"-Target IIeSider -Stop");
            emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target IIeSider -Disk1 \"{}\" -HardImage \"{}\" -Port {} -Script \"{}\" -Headless -Unthrottled{}",
                                                                                       (folder / "boot.dsk").wstring(), drive.wstring(), kPort,
                                                                                       (folder / "menu.lua").wstring(), extra)),
                            folder);

            sink.log.open (folder / "session.log");
            settings.name      = "MameSider";
            settings.transport = LinkTransport::Tcp;
            settings.address   = std::format ("127.0.0.1:{}", kPort);
            settings.baud      = kBaud;

            session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
            session->SetConnectTimeout (kConnectMs);
            AssertSucceeded (session->Start (settings));
            Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), L"the Apple boots the universal disk past the Sider's menu and connects");

            began = GetTickCount64();
            EmulatorLink::Finish (sink, session->ListBlockDevices(), kListMs);
            Logger::WriteMessage (std::format ("Listing the block devices took {} s\n", (GetTickCount64() - began) / 1000).c_str());
        }

        //  The listed unit whose first block is the partition's.
        int  FindDrive (const Partition & partition) const
        {
            std::vector<CassoLinkBlockDevice>  devices = session->GetBlockDevices();



            for (size_t each = 0; each < devices.size(); each++)
            {
                if (devices[each].partition != 0 && devices[each].firstBlock == partition.firstBlock)
                {
                    return CassoLinkBlockDevices::kFirstDrive + (int) each;
                }
            }

            Assert::Fail (std::format (L"{} is listed", TextEncoding::NarrowToWide (partition.name)).c_str());
        }

        int  GetWholeDrive() const
        {
            std::vector<CassoLinkBlockDevice>  devices = session->GetBlockDevices();



            for (size_t each = 0; each < devices.size(); each++)
            {
                if (devices[each].isWholeDrive && devices[each].partition == 0)
                {
                    return CassoLinkBlockDevices::kFirstDrive + (int) each;
                }
            }

            Assert::Fail (L"the whole drive is listed");
        }

        //  The session closed and MAME ended through the script's quit file.
        void  Quit()
        {
            session.reset();
            EmulatorLink::WriteHostFile (folder / "quit", std::vector<Byte> { 1 });
            Assert::AreEqual ((DWORD) WAIT_OBJECT_0, WaitForSingleObject (emulator.process.hProcess, kExitMs), L"MAME exits and the drive is written out");
        }
    };



    static std::vector<Partition>  GetPartitions (const std::vector<Byte> & image)
    {
        MemoryBlockStore        store (image);
        std::vector<Partition>  partitions;



        AssertSucceeded (SiderLayout::TryDetect (store, partitions));
        Assert::IsFalse (partitions.empty(), L"the drive has a Sider table");

        return partitions;
    }



    static const Partition &  FindPartition (const std::vector<Partition> & partitions, const std::string & name)
    {
        for (const Partition & partition : partitions)
        {
            if (partition.name == name)
            {
                return partition;
            }
        }

        Assert::Fail (std::format (L"the drive has {}", TextEncoding::NarrowToWide (name)).c_str());
    }



    static std::vector<Byte>  CopyPartition (const std::vector<Byte> & image, const Partition & partition)
    {
        size_t  from = (size_t) partition.firstBlock * kBlock;



        return std::vector<Byte> (image.begin() + (ptrdiff_t) from, image.begin() + (ptrdiff_t) (from + (size_t) partition.blockCount * kBlock));
    }



    //  MAME booted on `drive`, with `disk1` in slot 6 when it isn't empty, and
    //  `keys` typed in turn at each screen of `screens`; returns how many of
    //  the screens appeared before kStageMs.
    static size_t  RunScreens (const std::filesystem::path & folder, const std::filesystem::path & drive, const std::filesystem::path & disk1,
                               const std::vector<std::pair<std::string, std::string>> & screens)
    {
        static constexpr DWORD  kStageMs = 300'000;

        EmulatorLink::Process  emulator;
        std::ofstream          lua (folder / "screens.lua");
        std::wstring           diskArg  = disk1.empty() ? std::wstring() : std::format (L" -Disk1 \"{}\"", disk1.wstring());
        ULONGLONG              deadline = GetTickCount64() + kStageMs;
        size_t                 reached  = 0;



        std::filesystem::remove (folder / "screens.txt");
        std::filesystem::remove (folder / "quit");

        lua << "local quit = [[" << (folder / "quit").string() << "]]\n"
            << "local out = [[" << (folder / "screens.txt").string() << "]]\n"
            << "local screens = {\n";

        for (const auto & [screen, keys] : screens)
        {
            lua << "  { [[" << screen << "]], [[" << keys << "]] },\n";
        }

        lua << "}\n"
            << "local space = manager.machine.devices[':maincpu'].spaces['program']\n"
            << "local frames, next = 0, 1\n"
            << "local function onScreen (text)\n"
            << "  for at = 0x400, 0x7FF - #text do\n"
            << "    local same = true\n"
            << "    for i = 1, #text do\n"
            << "      if (space:read_u8 (at + i - 1) & 0x7F) ~= text:byte (i) then same = false; break end\n"
            << "    end\n"
            << "    if same then return true end\n"
            << "  end\n"
            << "  return false\n"
            << "end\n"
            << "screenHook = emu.add_machine_frame_notifier (function()\n"
            << "  frames = frames + 1\n"
            << "  if frames % 30 ~= 0 then return end\n"
            << "  local screen = screens[next]\n"
            << "  if screen and onScreen (screen[1]) then\n"
            << "    local f = io.open (out, 'a'); f:write ('x\\n'); f:close()\n"
            << "    if #screen[2] > 0 then manager.machine.natkeyboard:post ((screen[2]:gsub ('\\\\r', '\\r'))) end\n"
            << "    next = next + 1\n"
            << "  end\n"
            << "  local file = io.open (quit, 'r')\n"
            << "  if file then file:close(); manager.machine:exit() end\n"
            << "end)\n";
        lua.close();

        emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", L"-Target IIeSider -Stop");
        emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target IIeSider{} -HardImage \"{}\" -Port {} -Script \"{}\" -Headless -Unthrottled",
                                                                                   diskArg, drive.wstring(), kPort, (folder / "screens.lua").wstring())),
                        folder);

        while (reached < screens.size() && GetTickCount64() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPromptMs));
            reached = ReadHostFile (folder / "screens.txt").size() / 2;
        }

        EmulatorLink::WriteHostFile (folder / "quit", std::vector<Byte> { 1 });
        Assert::AreEqual ((DWORD) WAIT_OBJECT_0, WaitForSingleObject (emulator.process.hProcess, kExitMs), L"MAME exits");

        return reached;
    }



    //  Casso Explorer's session lists every partition of MAME's drive. A file
    //  put on DOS 3.3 volume 3 and one on /HARD2 read back, are in the drive
    //  written out after MAME ends, and are listed by CATALOG and CAT when
    //  MAME boots that drive again.
    TEST_METHOD (FilesPutThroughTheSession_AreOnMamesDrive)
    {
        std::filesystem::path   folder;
        std::vector<Byte>       image;
        std::vector<Byte>       extracted;
        std::vector<Partition>  partitions;
        FilePayload             text;
        FilePayload             binary  = EmulatorLink::MakeBinary (1500, 7);
        FilePayload             onDisk;
        size_t                  listed  = 0;



        if (!IsRun (EmulatorLink::GetSetting ("CASSO_SIDER_EMULATOR")))
        {
            return;
        }

        image      = ReadReference();
        folder     = MakeFolder ("CassoSiderLinkFiles");
        partitions = GetPartitions (image);

        EmulatorLink::WriteHostFile (folder / "drive.raw", image);
        EmulatorLink::WriteHostFile (folder / "prodos.dsk", GuestSession::RequireProDosUsersDisk());

        text.bytes.assign (kBlock / 2, 0xA0);
        text.type = Dos33Volume::kTypeText;

        {
            SessionLink                     link;
            std::shared_ptr<LinkOperation>  read;

            link.folder = folder;
            link.Start (folder / "drive.raw", folder / "extracted.raw");

            for (const CassoLinkBlockDevice & device : link.session->GetBlockDevices())
            {
                listed += device.partition != 0 ? 1 : 0;
            }

            Assert::AreEqual (partitions.size(), listed, L"every partition is listed");

            EmulatorLink::Finish (link.sink, link.session->WriteFile (link.FindDrive (FindPartition (partitions, "Volume 3")), FilePath::Parse ("FROMLINK"), text),   kOperationMs);
            EmulatorLink::Finish (link.sink, link.session->WriteFile (link.FindDrive (FindPartition (partitions, "HARD2")),    FilePath::Parse ("FROMLINK"), binary), kOperationMs);

            read = EmulatorLink::Finish (link.sink, link.session->ReadFile (link.FindDrive (FindPartition (partitions, "HARD2")), FilePath::Parse ("FROMLINK")), kOperationMs);
            Assert::IsTrue (read->file.bytes == binary.bytes, L"/HARD2's file is read back through the link");

            link.Quit();
        }

        extracted = ReadHostFile (folder / "extracted.raw");
        Assert::AreEqual (image.size(), extracted.size(), L"the drive written out is the drive's size");

        AssertSucceeded (ProDosVolume (CopyPartition (extracted, FindPartition (partitions, "HARD2"))).Read (FilePath::Parse ("FROMLINK"), onDisk));
        Assert::IsTrue (onDisk.bytes == binary.bytes, L"/HARD2 of the drive written out has the file");

        AssertSucceeded (Dos33Volume (CopyPartition (extracted, FindPartition (partitions, "Volume 3"))).Read (FilePath::Parse ("FROMLINK"), onDisk));
        Assert::IsTrue (onDisk.bytes == text.bytes, L"volume 3 of the drive written out has the file");

        Assert::AreEqual ((size_t) 3, RunScreens (folder, folder / "extracted.raw", std::filesystem::path(),
                                                  { { "MAIN MENU", "3" }, { "YOU ARE NOW IN DOS", "CATALOG,S7,D1,V3\\r" }, { "FROMLINK", "" } }),
                          L"CATALOG lists volume 3's file in MAME");

        Assert::AreEqual ((size_t) 4, RunScreens (folder, folder / "extracted.raw", folder / "prodos.dsk",
                                                  { { "MAIN MENU", "6" }, { "B - APPLESOFT BASIC", "B" }, { "RUN STARTUP", "CAT /HARD2\\r" }, { "FROMLINK", "" } }),
                          L"CAT lists /HARD2's file in MAME");
    }



    //  The whole drive pulled from MAME is the drive MAME started with, and a
    //  pull of DOS 3.3 volume 1 is that partition's bytes. The variant drive
    //  pushed whole is the drive written out after MAME ends, and MAME boots
    //  it to the Sider main menu.
    TEST_METHOD (TheWholeDrive_IsPulledAndPushed_OnASiderInMame)
    {
        static constexpr const char *  kPulled    = "C:\\Images\\Pulled.raw";
        static constexpr const char *  kVolume    = "C:\\Images\\Volume1.do";
        static constexpr const char *  kPushed    = "C:\\Images\\Variant.raw";

        std::filesystem::path   folder;
        std::vector<Byte>       image;
        std::vector<Byte>       variant;
        std::vector<Byte>       extracted;
        std::vector<Partition>  partitions;
        ULONGLONG               began     = 0;



        if (!IsRun (EmulatorLink::GetSetting ("CASSO_SIDER_EMULATOR")))
        {
            return;
        }

        image      = ReadReference();
        variant    = ReadHostFile (std::filesystem::path (__FILE__).parent_path() / "Fixtures" / "Sider" / "variant.raw");
        folder     = MakeFolder ("CassoSiderWhole");
        partitions = GetPartitions (image);

        Assert::AreEqual (image.size(), variant.size(), L"the variant reference image is a 20 MB drive");
        EmulatorLink::WriteHostFile (folder / "drive.raw", image);

        {
            SessionLink  link;
            int          whole = 0;

            link.folder = folder;
            link.Start (folder / "drive.raw", folder / "extracted.raw");

            whole = link.GetWholeDrive();
            began = GetTickCount64();

            EmulatorLink::Finish (link.sink, link.session->ReadBlockDevice (whole, kPulled, false), SessionLink::kWholeMs);
            Logger::WriteMessage (std::format ("The whole-drive pull took {} s\n", (GetTickCount64() - began) / 1000).c_str());
            Assert::IsTrue (link.fileIo.files[kPulled] == image, L"the drive pulled is the drive MAME started with");

            EmulatorLink::Finish (link.sink, link.session->ReadBlockDevice (link.FindDrive (FindPartition (partitions, "Volume 1")), kVolume, false), kOperationMs);
            Assert::IsTrue (link.fileIo.files[kVolume] == CopyPartition (image, FindPartition (partitions, "Volume 1")), L"volume 1 pulled is that partition's bytes");

            link.fileIo.files[kPushed]  = variant;
            link.fileIo.stamps[kPushed] = FileStamp { variant.size(), 1 };
            began                       = GetTickCount64();

            EmulatorLink::Finish (link.sink, link.session->WriteBlockDevice (whole, kPushed, false), SessionLink::kWholeMs);
            Logger::WriteMessage (std::format ("The whole-drive push took {} s\n", (GetTickCount64() - began) / 1000).c_str());

            link.Quit();
        }

        extracted = ReadHostFile (folder / "extracted.raw");
        Assert::IsTrue (extracted == variant, L"the drive written out after the push is the variant drive");

        Assert::AreEqual ((size_t) 1, RunScreens (folder, folder / "extracted.raw", std::filesystem::path(), { { "MAIN MENU", "" } }),
                          L"MAME boots the pushed drive to the Sider main menu");
    }
};
