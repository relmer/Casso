#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FastGuestRig.h"
#include "FakeDiskFileIo.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Seams/Win32ByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkMame35Tests
//
//  CassoLink from 3.5-inch drives in MAME (T1474, T1476): the 800K
//  universal boot disk is in the first 3.5-inch drive, an 800K ProDOS volume
//  with a file is in the second, and the 5.25-inch drives are empty. The
//  Apple boots the universal disk from its block 0 loader and connects. The
//  volume is listed as a block device, cataloged, and read through the link
//  to an image identical to the one mounted. MAME's //c Plus lists only its
//  internal drive, so there the boot disk is read back.
//
//  CASSO_35_EMULATOR selects the machine; with it unset, nothing is run.
//
//  - "iicplus" runs MAME's apple2cp, with the modem port's socket listening
//    and a TCP serial connection to it, which prompts until the universal
//    disk sends its Ready.
//  - "iigs" runs MAME's apple2gs with the modem port on a socket to a Wi-Fi
//    modem connection, which listens, and the universal disk dials it.
//  - "iie" runs MAME's apple2ee with a Super Serial Card in slot 2 and the
//    Apple II 3.5" Disk Controller Card in slot 7, with a TCP serial
//    connection to the card's socket.
//
//  Each runs through scripts\EmuTargets\Mame.ps1 with -Disks35. MAME runs at
//  the machine's speed, or as fast as the PC allows with
//  CASSO_35_UNTHROTTLED set.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkMame35Tests)
{
public:

    static constexpr uint16_t  kPort       = 19804;
    static constexpr DWORD     kBaud       = 9600;
    static constexpr DWORD     kConnectMs  = 240'000;
    static constexpr DWORD     kVolumeMs   = 600'000;
    static constexpr DWORD     kFileMs     = 180'000;
    static constexpr size_t    kBlocks     = BlockBootBuilder::k800KBlocks;



    //  Mame.ps1's switch for the speed CASSO_35_UNTHROTTLED selects.
    static std::wstring  GetSpeedSwitch()
    {
        return EmulatorLink::GetSetting ("CASSO_35_UNTHROTTLED").empty() ? L"" : L" -Unthrottled";
    }



    TEST_METHOD (The800KUniversalDisk_BootsFrom35_AndReadsTheOtherDrive)
    {
        std::string                        run       = EmulatorLink::GetSetting ("CASSO_35_EMULATOR");
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "Casso35";
        bool                               isPlus    = run == "iicplus";
        bool                               isIIe     = run == "iie";
        bool                               isTcp     = isPlus || isIIe;
        LinkShimOptions                    options;
        std::vector<Byte>                  bootDisk;
        std::vector<Byte>                  blank (kBlocks * BlockBootBuilder::kBlockSize, 0);
        std::vector<Byte>                  volume;
        FilePayload                        onDisk    = EmulatorLink::MakeBinary (1500, 9);
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        CassoLinkSettings                  settings;
        EmulatorLink::Process              emulator;
        const wchar_t                    * target    = isPlus ? L"IIcPlus" : isIIe ? L"IIeSuperDrive" : L"IIgsModem";
        int                                drive     = -1;
        std::string                        listed;



        if (!isTcp && run != "iigs")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_35_EMULATOR to iicplus, iigs or iie to run CassoLink from 3.5-inch drives in MAME\n");
            return;
        }

        options.baud = kBaud;
        options.dial = isTcp ? std::string() : std::format ("ATDT127.0.0.1:{}", kPort);
        AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, kBlocks, bootDisk));
        AssertSucceeded (ProDosSkeleton::Write (blank, "DRIVETWO"));
        AssertSucceeded (ProDosVolume (blank).Write (FilePath::Parse ("HELLO"), onDisk, volume));

        std::filesystem::create_directories (folder);
        EmulatorLink::WriteHostFile (folder / "boot.po", bootDisk);
        EmulatorLink::WriteHostFile (folder / "volume.po", volume);

        settings.name      = "Mame35";
        settings.transport = isTcp ? LinkTransport::Tcp : LinkTransport::WifiModem;
        settings.address   = std::format ("127.0.0.1:{}", kPort);
        settings.baud      = kBaud;

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);

        //  A Wi-Fi modem connection listens before MAME starts; a TCP serial
        //  connection to MAME's socket starts once MAME runs.
        if (!isTcp)
        {
            AssertSucceeded (session->Start (settings));
        }

        emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target {} -Stop", target));
        emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target {} -Disk1 \"{}\" -Disk2 \"{}\" -Port {} -Disks35 -Headless{}", target,
                                                                                   (folder / "boot.po").wstring(), (folder / "volume.po").wstring(), kPort, GetSpeedSwitch())),
                        folder);

        if (isTcp)
        {
            AssertSucceeded (session->Start (settings));
        }

        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), L"the Apple boots the 800K universal disk and connects");

        EmulatorLink::Finish (sink, session->ListBlockDevices(), kFileMs);

        std::vector<CassoLinkBlockDevice>  devices = session->GetBlockDevices();

        for (size_t each = 0; each < devices.size(); each++)
        {
            listed += std::format (" [s{} u{} {} blocks '{}']", devices[each].slot, devices[each].unit, devices[each].blocks, devices[each].volume);

            if (devices[each].volume == "DRIVETWO")
            {
                drive = CassoLinkBlockDevices::kFirstDrive + (int) each;
            }
        }

        Logger::WriteMessage (("Block devices:" + listed + "\n").c_str());

        //  MAME's //c Plus has the internal drive as its one SmartPort unit, so
        //  there the boot drive is read back instead.
        if (isPlus)
        {
            Assert::AreEqual<size_t> (1, devices.size(), TextEncoding::NarrowToWide ("the internal drive is listed:" + listed).c_str());

            EmulatorLink::Finish (sink, session->ReadBlockDevice (CassoLinkBlockDevices::kFirstDrive, "C:\\blocks\\boot.po", false), kVolumeMs);
            Assert::IsTrue (fileIo.files["C:\\blocks\\boot.po"] == bootDisk, L"the boot drive read through the link is the boot disk");
        }
        else
        {
            Assert::IsTrue (drive >= 0, TextEncoding::NarrowToWide ("the 800K volume is listed:" + listed).c_str());

            auto  catalog = EmulatorLink::Finish (sink, session->Enumerate (drive, FilePath()), kFileMs);

            Assert::IsTrue (EmulatorLink::GetNames (catalog->listing) == std::vector<std::string> { "HELLO" }, L"the volume lists HELLO");

            EmulatorLink::Finish (sink, session->ReadBlockDevice (drive, "C:\\blocks\\volume.po", false), kVolumeMs);
            Assert::IsTrue (fileIo.files["C:\\blocks\\volume.po"] == volume, L"the volume read through the link is the one mounted");
        }

        session.reset();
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



    //  A Full Send on MAME's IIgs (T1474): Space at the entry screen sends
    //  both 3.5-inch drives' disks, and each is ejected after it is sent.
    //  Once both drives are empty, a Lua script puts a third 800K disk in the
    //  second drive, and the Full Send sends it with no key. Q at the next
    //  pause ends it. Each of the three disks has an image in the folder.
    TEST_METHOD (AFullSend_EjectsEach35Disk_AndSendsTheOneInserted_OnAnAppleIIgs)
    {
        if (EmulatorLink::GetSetting ("CASSO_35_EMULATOR") != "iigs")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_35_EMULATOR to iigs to run a Full Send from 3.5-inch drives in MAME\n");
            return;
        }

        RunFullSend ("iigs");
    }



    //  The same on MAME's //c Plus (T1474), which has one 3.5-inch drive: the
    //  boot disk is sent and ejected, and the second disk is put in that drive
    //  and sent.
    TEST_METHOD (AFullSend_EjectsThe35Disk_AndSendsTheOneInserted_OnAnAppleIIcPlus)
    {
        if (EmulatorLink::GetSetting ("CASSO_35_EMULATOR") != "iicplus")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_35_EMULATOR to iicplus to run a Full Send from the 3.5-inch drive in MAME\n");
            return;
        }

        RunFullSend ("iicplus");
    }



    //  The same on MAME's //e with the Apple II 3.5" Disk Controller Card
    //  (T1474).
    TEST_METHOD (AFullSend_EjectsEach35Disk_AndSendsTheOneInserted_OnAnAppleIIeWithTheCard)
    {
        if (EmulatorLink::GetSetting ("CASSO_35_EMULATOR") != "iie")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_35_EMULATOR to iie to run a Full Send from the 3.5-inch card's drives in MAME\n");
            return;
        }

        RunFullSend ("iie");
    }



    static void  RunFullSend (const std::string & run)
    {
        static constexpr DWORD         kSendMs    = 20 * 60 * 1000;
        static constexpr DWORD         kPollMs    = 1000;
        static constexpr size_t        kLastLines = 60;
        static constexpr const char *  kFolder    = "C:\\Box";

        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "Casso35";
        LinkShimOptions                    options;
        std::vector<Byte>                  bootDisk;
        std::vector<Byte>                  blank (kBlocks * BlockBootBuilder::kBlockSize, 0);
        std::vector<Byte>                  volume;
        std::vector<Byte>                  later;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        FastGuestRig::RigSink              sink;
        std::unique_ptr<CassoLinkSession>  session;
        CassoLinkSettings                  settings;
        EmulatorLink::Process              emulator;
        std::shared_ptr<LinkOperation>     send;
        FullSendSnapshot                   snapshot;
        ULONGLONG                          deadline  = 0;
        std::string                        saved;
        bool                               isPlus    = run == "iicplus";
        bool                               isIIe     = run == "iie";
        bool                               isTcp     = isPlus || isIIe;
        const wchar_t                    * target    = isPlus ? L"IIcPlus" : isIIe ? L"IIeSuperDrive" : L"IIgsModem";
        const char                       * first     = "flop3";
        const char                       * second    = isPlus ? "" : "flop4";
        size_t                             expected  = isPlus ? 2 : 3;



        options.baud = kBaud;
        options.dial = isTcp ? std::string() : std::format ("ATDT127.0.0.1:{}", kPort);
        AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, kBlocks, bootDisk));
        AssertSucceeded (ProDosSkeleton::Write (blank, "DRIVETWO"));
        AssertSucceeded (ProDosVolume (blank).Write (FilePath::Parse ("HELLO"), EmulatorLink::MakeBinary (1500, 9), volume));
        std::fill (blank.begin(), blank.end(), (Byte) 0);
        AssertSucceeded (ProDosSkeleton::Write (blank, "LATER"));
        AssertSucceeded (ProDosVolume (blank).Write (FilePath::Parse ("HELLO"), EmulatorLink::MakeBinary (2500, 4), later));

        std::filesystem::create_directories (folder);
        EmulatorLink::WriteHostFile (folder / "boot.po",   bootDisk);
        EmulatorLink::WriteHostFile (folder / "volume.po", volume);
        EmulatorLink::WriteHostFile (folder / "later.po",  later);

        //  Once both 3.5-inch drives have had a disk and are empty, the third
        //  disk is put in the second drive. A drive reads empty partway through
        //  the Apple's eject, and a disk inserted then is ejected too, so the
        //  insert comes only after both drives read empty for 5 seconds. If the
        //  drive reads empty within 10 seconds of the insert, the disk is put in
        //  again.
        {
            std::ofstream  lua (folder / "insert.lua");

            lua << "local path = [[" << (folder / "later.po").string() << "]]\n"
                << "local first, second = '" << first << "', '" << second << "'\n"
                << "local target = (second == '') and first or second\n"
                << "local drives, had = {}, {}\n"
                << "local emptySince, insertedAt = nil, nil\n"
                << "for tag, image in pairs (manager.machine.images) do\n"
                << "  if image.brief_instance_name == first or image.brief_instance_name == second then drives[#drives + 1] = image end\n"
                << "end\n"
                << "local frames = 0\n"
                << "insertHook = emu.add_machine_frame_notifier (function()\n"
                << "  frames = frames + 1\n"
                << "  if frames % 120 == 0 then manager.machine.video:snapshot() end\n"
                << "  local now = emu.time()\n"
                << "  local empty = true\n"
                << "  local targetEmpty = true\n"
                << "  for i, image in ipairs (drives) do\n"
                << "    if image.exists then had[i] = true; empty = false end\n"
                << "    if image.exists and image.brief_instance_name == target then targetEmpty = false end\n"
                << "  end\n"
                << "  if insertedAt then\n"
                << "    if now - insertedAt < 10 and targetEmpty then insertedAt = nil; emptySince = nil end\n"
                << "    return\n"
                << "  end\n"
                << "  local all = true\n"
                << "  for i = 1, #drives do\n"
                << "    if not had[i] then all = false end\n"
                << "  end\n"
                << "  if not (empty and all) then emptySince = nil; return end\n"
                << "  if not emptySince then emptySince = now end\n"
                << "  if now - emptySince < 5 then return end\n"
                << "  for i, image in ipairs (drives) do\n"
                << "    if image.brief_instance_name == target then image:load (path) end\n"
                << "  end\n"
                << "  insertedAt = now\n"
                << "end)\n";
        }

        settings.name      = "Mame35";
        settings.transport = isTcp ? LinkTransport::Tcp : LinkTransport::WifiModem;
        settings.address   = std::format ("127.0.0.1:{}", kPort);
        settings.baud      = kBaud;

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);

        //  A Wi-Fi modem connection listens before MAME starts; a TCP serial
        //  connection to MAME's socket starts once MAME runs.
        if (!isTcp)
        {
            AssertSucceeded (session->Start (settings));
        }

        emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target {} -Stop", target));
        emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target {} -Disk1 \"{}\" -Disk2 \"{}\" -Port {} -Disks35 -Script \"{}\" -Headless{}", target,
                                                                                   (folder / "boot.po").wstring(), (folder / "volume.po").wstring(), kPort,
                                                                                   (folder / "insert.lua").wstring(), GetSpeedSwitch())),
                        folder);

        if (isTcp)
        {
            AssertSucceeded (session->Start (settings));
        }

        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), L"the Apple boots the 800K universal disk and connects");

        send = session->FullSend (kFolder, "", "");
        session->PressFullSendKey (CassoLinkCodec::kKeySpace);

        deadline = GetTickCount64() + kSendMs;

        do
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));
            snapshot = session->GetFullSendStatus().GetSnapshot();
        }
        while (snapshot.disks.size() < expected && GetTickCount64() < deadline && !sink.WaitForDone (send, 0));

        for (const auto & [path, bytes] : fileIo.files)
        {
            saved += std::format ("\n  {} ({} bytes)", path, bytes.size());
        }

        Logger::WriteMessage (("Saved:" + saved + "\n").c_str());

        //  The link's last packets, for a send that ends early.
        if (snapshot.disks.size() < expected)
        {
            size_t  count = sink.GetLineCount();



            for (const std::string & line : sink.GetLines (count - std::min (count, kLastLines)))
            {
                Logger::WriteMessage ((line + "\n").c_str());
            }
        }

        Assert::AreEqual<size_t> (expected, snapshot.disks.size(), TextEncoding::NarrowToWide (std::format ("each disk is sent, the last on its insert; {:08X} {}; saved:{}", (uint32_t) send->result, send->message, saved)).c_str());

        session->PressFullSendKey (CassoLinkCodec::kKeyQuit);
        Assert::IsTrue (sink.WaitForDone (send, kFileMs), L"Q ends the Full Send");
        Assert::IsTrue (send->message.find (std::format ("{} sent", expected)) != std::string::npos, TextEncoding::NarrowToWide (send->message).c_str());

        for (const std::vector<Byte> * disk : isPlus ? std::vector<const std::vector<Byte> *> { &bootDisk, &later } : std::vector<const std::vector<Byte> *> { &bootDisk, &volume, &later })
        {
            bool  isSent = std::any_of (fileIo.files.begin(), fileIo.files.end(), [disk] (const auto & entry) { return IsImageOf (entry.second, *disk); });

            Assert::IsTrue (isSent, TextEncoding::NarrowToWide ("an image of each disk; saved:" + saved).c_str());
        }

        session.reset();
    }
};
