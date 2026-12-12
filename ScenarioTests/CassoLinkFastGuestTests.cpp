#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/Win32TcpStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFastGuestTests
//
//  The link as it runs between Casso Explorer and a Casso at Maximum speed:
//  the Apple runs on a separate thread as fast as the PC allows, its serial
//  port listening on loopback TCP, and the session connects to it, so the two
//  run on separate clocks. The PC pauses between operations and, optionally,
//  before each reply, and can split each write in two, as a slow PC or a
//  socket may.
//
//  On demand only. The pauses, in milliseconds, come from the environment,
//  and the reply and split pauses start once the bootstrap is done:
//
//      CASSO_FAST_GUEST_GAP_MS     between operations (default 150)
//      CASSO_FAST_GUEST_REPLY_MS   before each write that follows a read
//      CASSO_FAST_GUEST_SPLIT_MS   between the halves of each write
//      CASSO_FAST_GUEST_LOG        a file each run's timings are appended to
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkFastGuestTests)
{
public:

    static constexpr uint64_t  kKeyCycles     = 100'000;
    static constexpr uint64_t  kSliceCycles   = 17'030;
    static constexpr int       kPort          = 2;
    static constexpr uint16_t  kFirstTcpPort  = 19870;
    static constexpr uint16_t  kTcpPortCount  = 30;
    static constexpr DWORD     kDefaultGapMs  = 150;
    static constexpr DWORD     kBootstrapMs   = 5 * 60 * 1000;
    static constexpr DWORD     kOperationMs   = 5 * 60 * 1000;
    static constexpr DWORD     kAcceptMs      = 200;

    static constexpr const char *  kComPort    = "COM9";
    static constexpr const char *  kD2Image    = "C:\\Box\\d2.dsk";

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";

    static bool  IsIIc (const std::string & machineId)
    {
        return machineId == "Apple2c";
    }

    static DWORD  GetEnvMs (const wchar_t * name, DWORD fallback)
    {
        wchar_t  buffer[32] = {};



        if (GetEnvironmentVariableW (name, buffer, ARRAYSIZE (buffer)) == 0)
        {
            return fallback;
        }

        return (DWORD) _wtoi (buffer);
    }

    //  The card in slot 2, turned on, with Apple's firmware, and a Disk IIc
    //  on a //c's disk port.
    static void  Configure (MachineConfig & config, const std::string & machineId)
    {
        std::filesystem::path  firmware = PathResolver::GetDataFolder() / L"Devices" / L"SuperSerialCard" / L"SSC.rom";



        for (PortConfig & port : config.ports)
        {
            if (port.name == "disk")
            {
                port.device = kpszDiskIicDevice;
            }
        }

        if (IsIIc (machineId))
        {
            return;
        }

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

    //  The PC's pauses, set once the bootstrap is done.
    struct Delays
    {
        std::atomic<DWORD>  replyMs { 0 };
        std::atomic<DWORD>  splitMs { 0 };
    };

    //  The PC's end of the TCP line, as Casso Explorer opens it, with the
    //  pauses. Close has no effect, so the session can open the line again;
    //  the rig closes the socket.
    struct HostLine : IByteStream
    {
        std::shared_ptr<Win32TcpStream>  inner;
        std::shared_ptr<Delays>          delays;
        bool                             wasRead  = false;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            HRESULT  hr      = S_OK;
            size_t   half    = count / 2;
            DWORD    replyMs = delays->replyMs.load();
            DWORD    splitMs = delays->splitMs.load();



            if (wasRead && replyMs != 0)
            {
                Sleep (replyMs);
            }

            wasRead = false;

            if (splitMs == 0 || half == 0)
            {
                return inner->Write (data, count);
            }

            hr = inner->Write (data, half);

            if (SUCCEEDED (hr))
            {
                Sleep (splitMs);
                hr = inner->Write (data + half, count - half);
            }

            return hr;
        }

        HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
        {
            HRESULT  hr = inner->Read (buffer, capacity, timeoutMs, outRead);



            wasRead = wasRead || (SUCCEEDED (hr) && outRead != 0);
            return hr;
        }

        size_t  GetReadableCount() override { return inner->GetReadableCount(); }
        bool    IsClosed() const override   { return inner->IsClosed(); }
        void    Close() override            { }
    };

    struct HostStreams : IByteStreamFactory
    {
        std::shared_ptr<Win32TcpStream>  client;
        std::shared_ptr<Delays>          delays  = std::make_shared<Delays>();

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                                  { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override               { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override          { return E_NOTIMPL; }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  line = std::make_unique<HostLine>();



            line->inner  = client;
            line->delays = delays;
            outStream    = std::move (line);
            return S_OK;
        }
    };

    //  One operation's outcome, for the log.
    struct Step
    {
        std::string  what;
        ULONGLONG    ms     = 0;
        HRESULT      result = S_OK;
        std::string  message;
    };

    //  The machine booted to DOS 3.3 with the fixture in drive 2 and IN#2
    //  typed, running on a separate thread, and a session bootstrapped onto it.
    struct Rig
    {
        std::string                          machineId;
        std::unique_ptr<TestMachine>         owned;
        TestMachine                        & machine;
        std::vector<Byte>                    disk;
        std::shared_ptr<Win32TcpStream>      machineEnd;
        HostStreams                          streams;
        InMemoryCassoLinkFolder              folder;
        FakeDiskFileIo                       fileIo;
        EmulatorLink::Sink                   sink;
        std::unique_ptr<CassoLinkSession>    session;
        std::jthread                         runner;
        std::atomic<uint64_t>                cycles     { 0 };
        ULONGLONG                            startedMs  = 0;
        std::vector<Step>                    steps;

        explicit Rig (const char * id)
            : machineId (id),
              owned     (std::make_unique<TestMachine> (id, [id] (MachineConfig & config) { Configure (config, id); })),
              machine   (*owned),
              disk      (ReadFixture())
        {
            CassoLinkSettings               settings;
            std::shared_ptr<LinkOperation>  bootstrap;
            ULONGLONG                       began     = 0;



            machine.SetVideoTiming (std::make_unique<VideoTiming>());
            machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
            GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "", DiskFormat::Dsk, disk));

            OpenLine();
            AssertSucceeded (machine.AttachSerialStream (kPort, machineEnd));
            Type ("IN#2\r");

            if (IsIIc (machineId))
            {
                Type ("\x01" "14B");
            }

            startedMs = GetTickCount64();
            runner    = std::jthread ([this] (std::stop_token stop) { Run (stop); });

            settings.name      = "Rig";
            settings.transport = LinkTransport::Serial;
            settings.port      = kComPort;
            session            = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
            began              = GetTickCount64();

            AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));
            Assert::IsTrue (sink.WaitForDone (bootstrap, kBootstrapMs), Widen ("the bootstrap finishes").c_str());
            steps.push_back (Step { "bootstrap", GetTickCount64() - began, bootstrap->result, bootstrap->message });
            Assert::IsTrue (SUCCEEDED (bootstrap->result), Widen (std::format ("the bootstrap: {:08X} {}", (uint32_t) bootstrap->result, bootstrap->message)).c_str());

            streams.delays->replyMs = GetEnvMs (L"CASSO_FAST_GUEST_REPLY_MS", 0);
            streams.delays->splitMs = GetEnvMs (L"CASSO_FAST_GUEST_SPLIT_MS", 0);
        }

        //  The line closes first, so an operation under way ends, then the
        //  session, then the machine's thread.
        ~Rig()
        {
            if (streams.client)
            {
                streams.client->Close();
            }

            session.reset();
            runner.request_stop();

            if (runner.joinable())
            {
                runner.join();
            }

            if (machineEnd)
            {
                machineEnd->Close();
            }
        }

        //  The machine's port listens on the first free loopback port in the
        //  range, and the PC's end connects to it.
        void  OpenLine()
        {
            HRESULT  hr = E_FAIL;



            for (uint16_t each = 0; each < kTcpPortCount && FAILED (hr); each++)
            {
                machineEnd = std::make_shared<Win32TcpStream>();
                machineEnd->SetDropWhenFull (true);
                hr = machineEnd->Listen (ByteStreamSettings::kLoopbackAddress, (uint16_t) (kFirstTcpPort + each));

                if (SUCCEEDED (hr))
                {
                    streams.client = std::make_shared<Win32TcpStream>();
                    hr             = streams.client->Connect (ByteStreamSettings::kLoopbackAddress, (uint16_t) (kFirstTcpPort + each));
                }
            }

            AssertSucceeded (hr);

            //  A byte the machine sends before the listener accepts is
            //  dropped.
            Sleep (kAcceptMs);
        }

        //  The machine as fast as the PC allows, as at Maximum speed.
        void  Run (std::stop_token stop)
        {
            while (!stop.stop_requested())
            {
                machine.RunCycles (kSliceCycles);
                cycles.fetch_add (kSliceCycles, std::memory_order_relaxed);
            }
        }

        //  The emulated time over the wall time since the thread started.
        double  GetSpeedMultiple()
        {
            double  seconds = (double) (GetTickCount64() - startedMs) / 1000.0;



            return (double) cycles.load() / ((double) machine.GetConfig().clockSpeed * seconds);
        }

        //  Waits for `operation` and logs its outcome; true when it succeeded.
        bool  Await (const std::string & what, const std::shared_ptr<LinkOperation> & operation)
        {
            ULONGLONG  began = GetTickCount64();
            bool       done  = sink.WaitForDone (operation, kOperationMs);



            steps.push_back (Step { what, GetTickCount64() - began, done ? operation->result : HRESULT_FROM_WIN32 (ERROR_TIMEOUT), operation->message });
            Sleep (GetEnvMs (L"CASSO_FAST_GUEST_GAP_MS", kDefaultGapMs));
            return done && SUCCEEDED (operation->result);
        }

        std::string  Report()
        {
            std::string  text = std::format ("{} reply {} ms, split {} ms, gap {} ms, speed x{:.1f}\n",
                                             machineId,
                                             streams.delays->replyMs.load(),
                                             streams.delays->splitMs.load(),
                                             GetEnvMs (L"CASSO_FAST_GUEST_GAP_MS", kDefaultGapMs),
                                             GetSpeedMultiple());



            for (const Step & step : steps)
            {
                text += std::format ("  {:<10} {:>7} ms  {:08X}  {}\n", step.what, step.ms, (uint32_t) step.result, step.message);
            }

            return text;
        }

        void  Log (const std::string & text)
        {
            wchar_t  path[MAX_PATH] = {};



            Logger::WriteMessage (text.c_str());

            if (GetEnvironmentVariableW (L"CASSO_FAST_GUEST_LOG", path, MAX_PATH) != 0)
            {
                std::ofstream  out (path, std::ios::app);

                out << text;
            }
        }

        static std::vector<Byte>  ReadFixture()
        {
            FixtureProvider       fixtures;
            std::vector<uint8_t>  bytes;



            AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
            return std::vector<Byte> (bytes.begin(), bytes.end());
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
    };



    //  Drive 2's catalog, a file read, a file written and read back, and the
    //  whole disk read, each operation waited on and logged.
    static void  RunOperations (const char * machineId)
    {
        Rig                       rig    (machineId);
        FilePayload               copied = EmulatorLink::MakeBinary (3000, 5);
        std::vector<std::string>  names;
        bool                      passed = true;
        std::string               report;



        copied.type = Dos33Volume::kTypeBinary;

        auto  catalog = rig.session->Enumerate (2, FilePath());

        passed = rig.Await ("catalog", catalog) && passed;
        names  = EmulatorLink::GetNames (catalog->listing);

        if (!names.empty())
        {
            passed = rig.Await ("get", rig.session->ReadFile (2, FilePath::Parse (names[0]))) && passed;
        }

        passed = rig.Await ("put", rig.session->WriteFile (2, FilePath::Parse ("COPIED"), copied)) && passed;

        auto  back = rig.session->ReadFile (2, FilePath::Parse ("COPIED"));

        passed = rig.Await ("get back", back) && passed;
        passed = passed && back->file.bytes == copied.bytes;
        passed = rig.Await ("delete", rig.session->Delete (2, FilePath::Parse ("COPIED"))) && passed;
        passed = rig.Await ("read disk", rig.session->ReadDisk (2, kD2Image, false)) && passed;
        passed = passed && rig.fileIo.files.contains (kD2Image);

        report = rig.Report();
        rig.Log (report);
        Assert::IsTrue (passed, TextEncoding::NarrowToWide (report).c_str());
    }

    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2eEnhanced) { RunOperations ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2c)         { RunOperations ("Apple2c"); }
};
