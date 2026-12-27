#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FastGuestRig.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Core/Prng.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Seams/Win32ByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkThroughputTests
//
//  The link's KB/s each way and its line-busy share on MAME's IIgs, on its
//  modem port at 115,200 baud, for a whole 5.25-inch disk read, and an 800K
//  volume written and read as blocks. The disks' bytes are pseudo-random, so
//  no packet is shortened by the protocol's runs. Each read is compared with
//  the image written. MAME fails the read-back check of a 5.25-inch write, so
//  its 5.25-inch disk is only read.
//
//  A real Apple's figures, for a 5.25-inch disk, are measured the same way with
//  one on a serial port.
//
//  The figures of Casso's machines are computed in guest time by the unit
//  tests of UnitTest/CassoLink/CassoLinkGuestThroughputTests.cpp.
//
//  On demand only, one at a time, since they time the PC as well.
//  scripts/LinkThroughput.ps1 runs them and writes the table. Each figure is
//  a line of the test's output and of the file CASSO_LINK_THROUGHPUT_LOG is
//  set to:
//
//      THROUGHPUT|machine|transport|speed|operation|multiple of 1 MHz|result|the session's log line
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkThroughputTests)
{
public:

    static constexpr uint16_t  kMamePort        = 19806;
    static constexpr DWORD     kBaud            = 115200;
    static constexpr DWORD     kConnectMs       = 4 * 60 * 1000;
    static constexpr DWORD     kOperationMs     = 12 * 60 * 1000;
    static constexpr size_t    kDiskBytes       = 143'360;
    static constexpr size_t    kBlockBytes      = 512;
    static constexpr size_t    kFirstDataBlock  = 64;

    static constexpr const char *  kSerial      = "Serial, 115,200 baud";
    static constexpr const char *  kVolumeName  = "SPEEDTEST";
    static constexpr const char *  kDiskWritten = "C:\\Box\\disk-written.dsk";
    static constexpr const char *  kDiskRead    = "C:\\Box\\disk-read.dsk";
    static constexpr const char *  kBlksWritten = "C:\\Box\\volume-written.po";
    static constexpr const char *  kBlksRead    = "C:\\Box\\volume-read.po";

    //  The row a figure is for, and whether each of the run's operations has
    //  succeeded.
    struct Run
    {
        std::string  machine;
        std::string  transport;
        std::string  speed;
        bool         isPassed = true;
        std::string  failures;
    };

    static std::vector<Byte>  MakeRandom (size_t size, uint64_t seed)
    {
        std::vector<Byte>  bytes (size);
        Prng               random (seed);



        for (Byte & each : bytes)
        {
            each = random.NextByte();
        }

        return bytes;
    }

    //  An 800K ProDOS volume whose free blocks are pseudo-random.
    static std::vector<Byte>  MakeVolume (uint64_t seed)
    {
        std::vector<Byte>  volume (BlockBootBuilder::k800KBlocks * kBlockBytes, 0);
        std::vector<Byte>  data = MakeRandom (volume.size() - kFirstDataBlock * kBlockBytes, seed);



        AssertSucceeded (ProDosSkeleton::Write (volume, kVolumeName));
        std::copy (data.begin(), data.end(), volume.begin() + kFirstDataBlock * kBlockBytes);
        return volume;
    }

    static void  Log (const std::string & text)
    {
        std::string  path = EmulatorLink::GetSetting ("CASSO_LINK_THROUGHPUT_LOG");



        Logger::WriteMessage (text.c_str());

        if (!path.empty())
        {
            std::ofstream  out (path, std::ios::app);

            out << text;
        }
    }

    //  One operation's line. The multiple is 0, as MAME's speed isn't measured.
    static void  LogFigure (Run & run, const std::string & operation, HRESULT result, const std::string & message, const std::string & throughput)
    {
        std::string  outcome = SUCCEEDED (result) ? std::string ("ok") : std::format ("failed ({:08X} {})", (uint32_t) result, message);



        if (FAILED (result))
        {
            run.isPassed  = false;
            run.failures += std::format ("{}: {}\n", operation, outcome);
        }

        Log (std::format ("THROUGHPUT|{}|{}|{}|{}|0.0|{}|{}\n", run.machine, run.transport, run.speed, operation, outcome, throughput));
    }

    //  The first unit whose volume is kVolumeName, or -1.
    static int  FindVolume (const CassoLinkSession & session)
    {
        std::vector<CassoLinkBlockDevice>  devices = session.GetBlockDevices();



        for (size_t each = 0; each < devices.size(); each++)
        {
            if (devices[each].volume == kVolumeName)
            {
                return CassoLinkBlockDevices::kFirstDrive + (int) each;
            }
        }

        return -1;
    }

    static void  AddImage (FakeDiskFileIo & fileIo, const char * path, const std::vector<Byte> & image)
    {
        fileIo.files[path]  = image;
        fileIo.stamps[path] = FileStamp { image.size(), 1 };
    }

    //  An operation waited on and its line logged.
    static void  Measure (Run & run, FastGuestRig::RigSink & sink, FakeDiskFileIo & fileIo, const std::string & operation, const std::shared_ptr<LinkOperation> & pending,
                          const char * readPath = nullptr, const std::vector<Byte> * original = nullptr)
    {
        HRESULT  result = S_OK;



        Assert::IsTrue (sink.WaitForDone (pending, kOperationMs), TextEncoding::NarrowToWide (std::format ("{} finishes; it stopped at {}%", operation, pending->progress.load())).c_str());
        result = pending->result;

        if (SUCCEEDED (result) && original != nullptr && fileIo.files[readPath] != *original)
        {
            result = HRESULT_FROM_WIN32 (ERROR_CRC);
        }

        LogFigure (run, operation, result, pending->message, sink.GetThroughput());
    }

    //  MAME's IIgs on its modem port, whose socket the session connects to. With
    //  `is35`, the 800K boot disk and the volume are in the 3.5-inch drives;
    //  otherwise the boot disk and a disk to read are in the 5.25-inch drives.
    static void  RunMame (bool isUnthrottled, bool is35)
    {
        Run                                run      { "MAME IIgs", kSerial, isUnthrottled ? "Unthrottled" : "Normal" };
        std::filesystem::path              folder   = std::filesystem::temp_directory_path() / "CassoLinkThroughput";
        std::vector<Byte>                  written  = MakeVolume (2);
        std::vector<Byte>                  mounted  = is35 ? MakeVolume (3) : MakeRandom (kDiskBytes, 4);
        const wchar_t                    * bootName = is35 ? L"boot.po"   : L"boot.dsk";
        const wchar_t                    * dataName = is35 ? L"volume.po" : L"disk.dsk";
        std::vector<Byte>                  boot;
        LinkShimOptions                    options;
        CassoLinkSettings                  settings;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        FastGuestRig::RigSink              sink;
        std::unique_ptr<CassoLinkSession>  session;
        EmulatorLink::Process              emulator;
        int                                drive    = -1;



        options.baud = kBaud;

        if (is35)
        {
            AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, boot));
        }
        else
        {
            AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, boot));
        }

        std::filesystem::create_directories (folder);
        EmulatorLink::WriteHostFile (folder / bootName, boot);
        EmulatorLink::WriteHostFile (folder / dataName, mounted);
        AddImage (fileIo, kBlksWritten, written);

        settings.name      = "Throughput";
        settings.transport = LinkTransport::Tcp;
        settings.address   = std::format ("127.0.0.1:{}", kMamePort);
        settings.baud      = kBaud;

        emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", L"-Target IIgsModem -Stop");
        emulator.Start (EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target IIgsModem -Disk1 \"{}\" -Disk2 \"{}\" -Port {} -Baud {} -Listen -Headless{}{}",
                                                                                   (folder / bootName).wstring(), (folder / dataName).wstring(), kMamePort, kBaud,
                                                                                   is35 ? L" -Disks35" : L"", isUnthrottled ? L" -Unthrottled" : L"")),
                        folder);

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), L"MAME's IIgs connects");

        if (is35)
        {
            EmulatorLink::Finish (sink, session->ListBlockDevices(), kOperationMs);
            drive = FindVolume (*session);
            Assert::IsTrue (drive >= 0, L"the 800K volume is listed");

            Measure (run, sink, fileIo, "Write 800K blocks", session->WriteBlockDevice (drive, kBlksWritten, false));
            Measure (run, sink, fileIo, "Read 800K blocks",  session->ReadBlockDevice (drive, kBlksRead, false), kBlksRead, &written);
        }
        else
        {
            Measure (run, sink, fileIo, "Read 5.25 disk", session->ReadDisk (2, kDiskRead, false), kDiskRead, &mounted);
        }

        session.reset();
        Assert::IsTrue (run.isPassed, TextEncoding::NarrowToWide (run.failures).c_str());
    }

    //  A real Apple on the serial port CASSO_LINK_PORT, with CassoLink running
    //  on it. It erases the disk in drive CASSO_LINK_DRIVE: a pseudo-random
    //  disk is written there, read back, and compared.
    TEST_METHOD (OnDemand_RealApple_Throughput_525)
    {
        std::string                        port    = EmulatorLink::GetSetting ("CASSO_LINK_PORT");
        std::string                        setting = EmulatorLink::GetSetting ("CASSO_LINK_DRIVE");
        Run                                run     { "Real //c", kSerial, "Normal" };
        std::vector<Byte>                  disk    = MakeRandom (kDiskBytes, 5);
        int                                drive   = 0;
        CassoLinkSettings                  settings;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        FastGuestRig::RigSink              sink;
        std::unique_ptr<CassoLinkSession>  session;



        Assert::IsTrue (!port.empty() && !setting.empty(), L"CASSO_LINK_PORT and CASSO_LINK_DRIVE are set");

        drive = std::stoi (setting);
        AddImage (fileIo, kDiskWritten, disk);

        settings.name      = "Throughput";
        settings.transport = LinkTransport::Serial;
        settings.port      = port;
        settings.baud      = kBaud;

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), L"the Apple connects");

        Measure (run, sink, fileIo, "Write 5.25 disk", session->WriteDisk (drive, kDiskWritten));
        Measure (run, sink, fileIo, "Read 5.25 disk",  session->ReadDisk (drive, kDiskRead, false), kDiskRead, &disk);

        session.reset();
        Assert::IsTrue (run.isPassed, TextEncoding::NarrowToWide (run.failures).c_str());
    }


    TEST_METHOD (OnDemand_Throughput_MameIIgs_525_Normal)            { RunMame (false, false); }
    TEST_METHOD (OnDemand_Throughput_MameIIgs_35_Normal)             { RunMame (false, true);  }
    TEST_METHOD (OnDemand_Throughput_MameIIgs_525_Unthrottled)       { RunMame (true,  false); }
    TEST_METHOD (OnDemand_Throughput_MameIIgs_35_Unthrottled)        { RunMame (true,  true);  }
};
