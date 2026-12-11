#include "Pch.h"

#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderMameTests
//
//  Sider drive images moved between Casso and MAME. A drive SiderWare's
//  installer sets up in Casso boots in MAME to the Sider main menu, and DOS
//  3.3 and ProDOS start from it there; the reference drive, which MAME's
//  install produced, boots in Casso. MAME runs through
//  scripts\EmuTargets\Mame.ps1's IIeSider target, headless, with a Lua
//  script that types keys at the screens listed for it and writes each
//  stage's label to a file when its screen appears. MAME runs unthrottled.
//
//  CASSO_SIDER_EMULATOR set to mame runs it; with it unset, nothing is run.
//  The SiderWare disks and the reference drive are in
//  ScenarioTests\Fixtures\Sider, which git doesn't track.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderMameTests)
{
public:

    static constexpr const char *  kDrivePath     = "C:\\disks\\sider.raw";
    static constexpr int           kSlot          = 7;
    static constexpr int           kDiskSlot      = 6;
    static constexpr int           kDiskDrive     = 0;
    static constexpr uint16_t      kPort          = 19807;
    static constexpr size_t        kBlockBytes    = 512;
    static constexpr uint64_t      kSlice         = 200'000ULL;
    static constexpr uint64_t      kKeyCycles     = 2'000'000ULL;
    static constexpr uint64_t      kMenuCycles    = 40'000'000ULL;
    static constexpr uint64_t      kBootCycles    = 80'000'000ULL;
    static constexpr uint64_t      kStepCycles    = 20'000'000ULL;
    static constexpr uint64_t      kScreenCycles  = 60'000'000ULL;
    static constexpr uint64_t      kInstallCycles = 3'000'000'000ULL;
    static constexpr DWORD         kStageMs       = 300'000;
    static constexpr DWORD         kPollMs        = 1000;
    static constexpr DWORD         kExitMs        = 120'000;


    static bool IsRun()
    {
        bool  run = EmulatorLink::GetSetting ("CASSO_SIDER_EMULATOR") == "mame";



        if (!run)
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_SIDER_EMULATOR to mame to move Sider drives between Casso and MAME\n");
        }

        return run;
    }


    static std::vector<Byte> ReadHostFile (const std::filesystem::path & path)
    {
        std::ifstream  file (path, std::ios::binary);



        return std::vector<Byte> (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
    }


    static std::vector<Byte> ReadFixture (const char * name)
    {
        std::filesystem::path  path = std::filesystem::path (__FILE__).parent_path() / "Fixtures" / "Sider" / name;



        Assert::IsTrue (std::filesystem::exists (path), TextEncoding::NarrowToWide ("the fixture is at " + path.string()).c_str());

        return ReadHostFile (path);
    }


    static std::filesystem::path MakeFolder (const char * name)
    {
        std::filesystem::path  folder = std::filesystem::temp_directory_path() / name;



        std::filesystem::remove_all (folder);
        std::filesystem::create_directories (folder);

        return folder;
    }


    static std::vector<std::string> GetRows (MachineHost & host)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (host, rows);

        return rows;
    }


    static bool RunUntilScreenShows (MachineHost & host, const std::string & needle, uint64_t cycleCap)
    {
        uint64_t  spent    = 0;
        bool      onScreen = false;



        while (!onScreen && spent < cycleCap)
        {
            spent   += host.GetRunner().RunCycles (kSlice);
            onScreen = GuestSession::AnyRowContains (GetRows (host), needle);
        }

        return onScreen;
    }


    static void Send (MachineHost & host, const std::string & keys, uint64_t cycles)
    {
        constexpr int  kTries = 50;
        HRESULT        hr     = E_FAIL;



        for (char key : keys)
        {
            hr = E_FAIL;

            for (int i = 0; i < kTries && FAILED (hr); i++)
            {
                hr = KeystrokeInjector::InjectKey (host, key == '\n' ? KeystrokeInjector::kAppleReturn : (Byte) key, kKeyCycles);
            }

            AssertSucceeded (hr);
        }

        host.GetRunner().RunCycles (cycles);
    }


    //  A blank 20 MB drive set up in Casso by the unmodified installer and
    //  DOS 3.3 support disk, with the installer's default partitions.
    static std::vector<Byte> InstallInCasso()
    {
        std::vector<Byte>        installer = ReadFixture ("SIDERWARE_INSTALLATION_UTILS.dsk");
        std::vector<Byte>        support   = ReadFixture ("SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk");
        std::vector<PortConfig>  ports (1);
        FakeDiskFileIo           io;



        io.files[kDrivePath]  = std::vector<Byte> ((size_t) BlockDeviceMedia::kSider20MbBlocks * kBlockBytes, 0);
        io.stamps[kDrivePath] = FileStamp { io.files[kDrivePath].size(), 1 };
        ports[0].device       = kpszSider20Device;
        ports[0].image        = kDrivePath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kSlot, kpszSiderCardDevice, ports } }, io);

        GuestSession::Mount (machine, installer);
        machine.GetRunner().RunCycles (kMenuCycles);
        Send (machine, "C600G\n", kMenuCycles);
        Assert::IsTrue (RunUntilScreenShows (machine, "Press RETURN to continue", kMenuCycles), L"the installer's introduction");

        for (const std::string & keys : { std::string ("\n"), std::string ("\n"), std::string ("1\n"), std::string ("2\n"), std::string ("I"), std::string ("Y\n") })
        {
            Send (machine, keys, kScreenCycles);
        }

        for (int i = 0; i < 8 && !GuestSession::AnyRowContains (GetRows (machine), "SUPPORT UTILITY"); i++)
        {
            Send (machine, "\n", kStepCycles);
        }

        Assert::IsTrue (RunUntilScreenShows (machine, "SUPPORT UTILITY", kInstallCycles), L"the prompt for the DOS 3.3 support disk");
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, kDiskDrive, "support.dsk", DiskFormat::Dsk, support));
        Send (machine, "GO\n", kStepCycles);
        Assert::IsTrue (RunUntilScreenShows (machine, "INSERT THE 'BACKUP", kInstallCycles), L"the install finishes");

        return io.files[kDrivePath];
    }


    //  A screen MAME's script waits for, the keys it types there and the
    //  label it writes to stages.txt.
    struct Stage
    {
        const char *  screen;
        const char *  keys;
        const char *  label;
    };


    //  A Lua script that, at each screen in `stages`, writes the stage's
    //  label to stages.txt and types its keys, in order. MAME exits when a
    //  file called quit appears in the folder.
    static void WriteScript (const std::filesystem::path & folder, const std::vector<Stage> & stages)
    {
        std::ofstream  lua (folder / "stages.lua");



        lua << "local quit = [[" << (folder / "quit").string() << "]]\n"
            << "local out = [[" << (folder / "stages.txt").string() << "]]\n"
            << "local stages = {\n";

        for (const Stage & stage : stages)
        {
            lua << "  { [[" << stage.screen << "]], [[" << stage.keys << "]], [[" << stage.label << "]] },\n";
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
            << "stageHook = emu.add_machine_frame_notifier (function()\n"
            << "  frames = frames + 1\n"
            << "  if frames % 30 ~= 0 then return end\n"
            << "  local stage = stages[next]\n"
            << "  if stage and onScreen (stage[1]) then\n"
            << "    local f = io.open (out, 'a'); f:write (stage[3] .. '\\n'); f:close()\n"
            << "    if #stage[2] > 0 then manager.machine.natkeyboard:post ((stage[2]:gsub ('\\\\r', '\\r'))) end\n"
            << "    next = next + 1\n"
            << "  end\n"
            << "  local file = io.open (quit, 'r')\n"
            << "  if file then file:close(); manager.machine:exit() end\n"
            << "end)\n";
    }


    //  The labels MAME's script wrote, after MAME ran `drive` with `disk1`
    //  in slot 6 until the last stage or kStageMs.
    static std::vector<std::string> RunInMame (const std::filesystem::path & folder, const std::filesystem::path & drive, const std::filesystem::path & disk1, const std::vector<Stage> & stages)
    {
        EmulatorLink::Process     emulator;
        std::vector<std::string>  labels;
        std::wstring              diskArg  = disk1.empty() ? std::wstring() : std::format (L" -Disk1 \"{}\"", disk1.wstring());
        ULONGLONG                 deadline = GetTickCount64() + kStageMs;
        std::string               line;
        std::ifstream             file;



        std::filesystem::remove (folder / "stages.txt");
        std::filesystem::remove (folder / "quit");
        WriteScript (folder, stages);

        emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", L"-Target IIeSider -Stop");
        emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target IIeSider{} -HardImage \"{}\" -Port {} -Script \"{}\" -Headless -Unthrottled",
                                                                                   diskArg, drive.wstring(), kPort, (folder / "stages.lua").wstring())),
                        folder);

        while (labels.size() < stages.size() && GetTickCount64() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));

            file.open (folder / "stages.txt");
            labels.clear();

            while (std::getline (file, line))
            {
                labels.push_back (line);
            }

            file.close();
            file.clear();
        }

        EmulatorLink::WriteHostFile (folder / "quit", std::vector<Byte> { 1 });
        Assert::AreEqual ((DWORD) WAIT_OBJECT_0, WaitForSingleObject (emulator.process.hProcess, kExitMs), L"MAME exits");

        return labels;
    }


    static void AssertEveryStageWritten (const std::vector<std::string> & labels, const std::vector<Stage> & stages)
    {
        for (size_t i = 0; i < stages.size(); i++)
        {
            Assert::IsTrue (i < labels.size(), TextEncoding::NarrowToWide (std::string ("the screen appears in MAME: ") + stages[i].label).c_str());
        }
    }


    //  (a) A DRIVE SET UP IN CASSO boots in MAME to the Sider main menu, and
    //  DOS 3.3 started from the menu catalogs volume 3. ProDOS, started from
    //  the ProDOS Users Disk through the menu's slot 6 choice, catalogs
    //  /HARD1 on the drive.
    TEST_METHOD (CassoInstall_BootsInMame)
    {
        std::filesystem::path  folder;
        std::vector<Stage>     dos;
        std::vector<Stage>     prodos;



        if (!IsRun())
        {
            return;
        }

        folder = MakeFolder ("CassoSiderInterchange");
        EmulatorLink::WriteHostFile (folder / "casso.raw", InstallInCasso());
        EmulatorLink::WriteHostFile (folder / "prodos.dsk", GuestSession::RequireProDosUsersDisk());

        dos = { { "MAIN MENU",          "3",                    "the Sider main menu" },
                { "YOU ARE NOW IN DOS", "CATALOG,S7,D1,V3\\r",  "DOS 3.3 from the drive" },
                { "DISK VOLUME 003",    "",                     "volume 3's catalog" } };

        AssertEveryStageWritten (RunInMame (folder, folder / "casso.raw", std::filesystem::path(), dos), dos);

        prodos = { { "MAIN MENU",             "6",              "the Sider main menu" },
                   { "B - APPLESOFT BASIC",   "B",              "the ProDOS Users Disk's menu" },
                   { "RUN STARTUP",           "CAT /HARD1\\r",  "BASIC.SYSTEM" },
                   { "BLOCKS FREE",           "",               "/HARD1's catalog" } };

        AssertEveryStageWritten (RunInMame (folder, folder / "casso.raw", folder / "prodos.dsk", prodos), prodos);
    }


    //  A one-line Applesoft program, `10 PRINT "<text>"`, tokenized for $0801.
    static std::vector<Byte> MakeBasicProgram (const std::string & text)
    {
        constexpr Word     kStart = 0x0801;
        constexpr Byte     kPrint = 0xBA;
        std::vector<Byte>  line   = { 0x0A, 0x00, kPrint, '"' };
        std::vector<Byte>  program;
        Word               next   = 0;



        line.insert (line.end(), text.begin(), text.end());
        line.push_back ('"');
        line.push_back (0x00);

        next = (Word) (kStart + 2 + line.size());

        program.push_back ((Byte) (next & 0xFF));
        program.push_back ((Byte) (next >> 8));
        program.insert (program.end(), line.begin(), line.end());
        program.push_back (0x00);
        program.push_back (0x00);

        return program;
    }


    //  The volume number in a DOS 3.3 partition's name, "Volume 3".
    static int GetVolumeNumber (const std::string & name)
    {
        size_t  space = name.rfind (' ');



        Assert::IsTrue (space != std::string::npos, TextEncoding::NarrowToWide ("a volume number in " + name).c_str());

        return std::stoi (name.substr (space + 1));
    }


    static void WriteFile (DiskOperations & ops, const std::string & partition, const std::string & name, const FilePayload & payload)
    {
        DiskOperations::Result  result = ops.WritePayload (partition, name, payload);



        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (partition + " " + name + ": " + result.message).c_str());
    }


    //  (c) FILES ADDED BY CASSO EXPLORER's disk operations to a small DOS 3.3
    //  volume, a large one and /HARD1 of a copy of the reference drive are
    //  listed in MAME by CATALOG and CAT with their types and sizes, and each
    //  BASIC file loads and lists. Volume 1 is passed over, since its catalog
    //  of the installer's utilities fills the screen.
    TEST_METHOD (FilesAddedByCasso_AreListedAndLoadInMame)
    {
        std::filesystem::path        folder;
        std::string                  drive;
        std::vector<Byte>            bytes;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind        = PartitionLayoutKind::None;
        Win32DiskFileIo              disk;
        FilePayload                  binary;
        FilePayload                  dosBasic;
        FilePayload                  proDosBasic;
        int                          smallVolume = 0;
        int                          largeVolume = 0;
        bool                         wroteHard1  = false;
        std::string                  catSmall;
        std::string                  catLarge;
        std::string                  loadLarge;
        std::vector<Stage>           dos;
        std::vector<Stage>           prodos;



        if (!IsRun())
        {
            return;
        }

        folder = MakeFolder ("CassoSiderFiles");
        drive  = (folder / "drive.sider").string();
        EmulatorLink::WriteHostFile (drive, ReadFixture ("default.raw"));
        EmulatorLink::WriteHostFile (folder / "prodos.dsk", GuestSession::RequireProDosUsersDisk());

        ContainerDiskFileIo  io (disk);
        DiskOperations       ops (io);

        binary.bytes.resize (600);

        for (size_t i = 0; i < binary.bytes.size(); i++)
        {
            binary.bytes[i] = (Byte) (i * 7);
        }

        binary.loadAddress         = 0x2000;
        binary.hasLoadAddress      = true;
        dosBasic.bytes             = MakeBasicProgram ("FROM CASSO");
        dosBasic.type              = Dos33Volume::kTypeApplesoft;
        proDosBasic.bytes          = MakeBasicProgram ("FROM PRODOS");
        proDosBasic.type           = ProDosVolume::kTypeBasic;
        proDosBasic.loadAddress    = 0x0801;
        proDosBasic.hasLoadAddress = true;

        AssertSucceeded (disk.ReadAllBytes (drive, bytes));
        AssertSucceeded (PartitionAccess::List (bytes, drive, kind, entries));

        for (const PartitionEntry & entry : entries)
        {
            const Partition &  partition = entry.partition;
            std::string        path      = drive + ContainerPath::kPathSeparator + entry.step;
            bool               isDos     = partition.volumeKind == VolumeKind::Dos33;
            bool               isLarge   = isDos && partition.blockCount > PascalVolume::kUnitCount;

            if (isDos && !isLarge && smallVolume == 0 && partition.name != "Volume 1")
            {
                smallVolume = GetVolumeNumber (partition.name);
                binary.type = Dos33Volume::kTypeBinary;
                WriteFile (ops, path, "SMALLBIN", binary);
                WriteFile (ops, path, "SMALLBAS", dosBasic);
            }
            else if (isLarge && largeVolume == 0)
            {
                largeVolume = GetVolumeNumber (partition.name);
                binary.type = Dos33Volume::kTypeBinary;
                WriteFile (ops, path, "LARGEBIN", binary);
                WriteFile (ops, path, "LARGEBAS", dosBasic);
            }
            else if (partition.volumeKind == VolumeKind::ProDos && entry.volumeName == "HARD1")
            {
                binary.type = ProDosVolume::kTypeBinary;
                WriteFile (ops, path, "PRODBIN", binary);
                WriteFile (ops, path, "PRODBAS", proDosBasic);
                wroteHard1 = true;
            }
        }

        Assert::IsTrue (smallVolume != 0 && largeVolume != 0 && wroteHard1, L"the drive has a small DOS 3.3 volume, a large one and /HARD1");

        //  CATALOG lists a binary file of 604 bytes in 4 sectors with its
        //  track and sector list, and the 17-byte program in 2.
        catSmall  = std::format ("CATALOG,S7,D1,V{}\\r", smallVolume);
        catLarge  = std::format ("CATALOG,S7,D1,V{}\\r", largeVolume);
        loadLarge = std::format ("LOAD LARGEBAS,S7,D1,V{}\\rLIST\\r", largeVolume);
        dos       = { { "MAIN MENU",          "3",                 "the Sider main menu" },
                      { "YOU ARE NOW IN DOS", catSmall.c_str(),    "DOS 3.3 from the drive" },
                      { "B 004 SMALLBIN",     "",                  "the small volume's binary file" },
                      { "A 002 SMALLBAS",     catLarge.c_str(),    "the small volume's BASIC file" },
                      { "B 004 LARGEBIN",     "",                  "the large volume's binary file" },
                      { "A 002 LARGEBAS",     loadLarge.c_str(),   "the large volume's BASIC file" },
                      { "PRINT \"FROM CASSO\"", "",                "the large volume's BASIC file lists" } };

        AssertEveryStageWritten (RunInMame (folder, drive, std::filesystem::path(), dos), dos);

        prodos = { { "MAIN MENU",              "6",                                   "the Sider main menu" },
                   { "B - APPLESOFT BASIC",    "B",                                   "the ProDOS Users Disk's menu" },
                   { "RUN STARTUP",            "CAT /HARD1\\r",                       "BASIC.SYSTEM" },
                   { "PRODBIN",                "",                                    "/HARD1's binary file" },
                   { "PRODBAS",                "LOAD /HARD1/PRODBAS\\rLIST\\r",       "/HARD1's BASIC file" },
                   { "PRINT \"FROM PRODOS\"",  "",                                    "/HARD1's BASIC file lists" } };

        AssertEveryStageWritten (RunInMame (folder, drive, folder / "prodos.dsk", prodos), prodos);
    }


    //  (b) THE REFERENCE DRIVE, which SiderWare's installer set up in MAME,
    //  boots in Casso to the Sider main menu, and DOS 3.3 starts from it.
    TEST_METHOD (MameInstall_BootsInCasso)
    {
        std::vector<PortConfig>  ports (1);
        FakeDiskFileIo           io;



        if (!IsRun())
        {
            return;
        }

        io.files[kDrivePath]  = ReadFixture ("default.raw");
        io.stamps[kDrivePath] = FileStamp { io.files[kDrivePath].size(), 1 };
        ports[0].device       = kpszSider20Device;
        ports[0].image        = kDrivePath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kSlot, kpszSiderCardDevice, ports } }, io);

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        Assert::IsTrue (RunUntilScreenShows (machine, "CHOOSE ONE OF THE ABOVE", kMenuCycles), L"the Sider main menu");
        AssertSucceeded (KeystrokeInjector::InjectKey (machine, '3'));
        Assert::IsTrue (RunUntilScreenShows (machine, "YOU ARE NOW IN DOS", kBootCycles), L"DOS 3.3 from the drive");
    }
};
