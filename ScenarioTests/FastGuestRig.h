#pragma once

#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineLoan.h"
#include "TestMachine.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/Win32TcpStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FastGuestRig
//
//  An emulated Apple on a separate thread and a CassoLink session connected
//  to it over loopback TCP, so the two run on separate clocks. The Apple runs
//  as fast as the PC allows. The machine is booted to DOS 3.3 with the fixture
//  in drive 2 and IN#2 typed, and the session bootstraps the program.
//
//  The PC's delays start once the bootstrap is done: a pause before each write
//  that follows a read, one between the halves of each write, and one between
//  operations. UnitTest/CassoLink/VirtualTimeRig.h has the same delays on a
//  virtual clock.
//
////////////////////////////////////////////////////////////////////////////////

struct FastGuestRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr uint64_t  kKeyCycles       = 100'000;
    static constexpr uint64_t  kSliceCycles     = 17'030;
    static constexpr int       kPort            = 2;
    static constexpr uint16_t  kFirstTcpPort    = 19870;
    static constexpr uint16_t  kTcpPortCount    = 30;
    static constexpr DWORD     kGapMs           = 150;
    static constexpr DWORD     kBootstrapMs     = 5 * 60 * 1000;
    static constexpr DWORD     kOperationMs     = 5 * 60 * 1000;
    static constexpr DWORD     kAcceptMs        = 200;

    static constexpr const char *  kComPort    = "COM9";
    static constexpr const char *  kD2Image    = "C:\\Box\\d2.dsk";

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";

    //  The PC's pauses, set once the bootstrap is done.
    struct Delays
    {
        std::atomic<DWORD>  replyMs { 0 };
        std::atomic<DWORD>  splitMs { 0 };
    };

    //  The PC's end of the TCP line, as Casso Explorer opens it, with the
    //  pauses. Its Close has no effect, so the session can open the line again;
    //  the rig closes the socket.
    struct HostLine : IByteStream
    {
        std::shared_ptr<Win32TcpStream>  inner;
        std::shared_ptr<Delays>          delays;
        std::function<void (uint64_t)>   awaitMachine;
        bool                             wasRead = false;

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

        //  The pause in the PC's time and in the machine's. The machine runs a
        //  frame at a time, so characters typed in the PC's time alone arrive
        //  together and overrun its port.
        void  Pause (uint64_t microseconds) override
        {
            IByteStream::Pause (microseconds);
            awaitMachine (microseconds);
        }

        size_t  GetReadableCount() override { return inner->GetReadableCount(); }

        bool  IsClosed() const override { return inner->IsClosed(); }

        void  Close() override { }
    };

    struct HostStreams : IByteStreamFactory
    {
        std::shared_ptr<Win32TcpStream>  client;
        std::shared_ptr<Delays>          delays  = std::make_shared<Delays>();
        std::function<void (uint64_t)>   awaitMachine;

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                          { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override       { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  line = std::make_unique<HostLine>();



            line->inner        = client;
            line->delays       = delays;
            line->awaitMachine = awaitMachine;
            outStream          = std::move (line);
            return S_OK;
        }
    };

    //  A session sink with each operation's throughput line, and the link's
    //  packets and activity as they come.
    struct RigSink : EmulatorLink::Sink
    {
        std::string               throughput;
        std::vector<std::string>  lines;

        void  AddLine (const std::string & text)
        {
            std::lock_guard<std::mutex>  guard (lock);

            lines.push_back (text);
            changed.notify_all();
        }

        void  OnTrace    (bool sent, const std::string & text) override { AddLine ((sent ? "> " : "< ") + text); }
        void  OnActivity (const std::string & text) override            { AddLine ("* " + text); }

        size_t  GetLineCount()
        {
            std::lock_guard<std::mutex>  guard (lock);

            return lines.size();
        }

        std::vector<std::string>  GetLines (size_t from)
        {
            std::lock_guard<std::mutex>  guard (lock);

            return std::vector<std::string> (lines.begin() + (ptrdiff_t) std::min (from, lines.size()), lines.end());
        }

        void  OnThroughput (const std::string & text) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            throughput = text;
        }

        std::string  GetThroughput()
        {
            std::lock_guard<std::mutex>  guard (lock);

            return throughput;
        }
    };

    //  One operation's outcome, for a failure's text.
    struct Step
    {
        std::string  what;
        ULONGLONG    ms     = 0;
        HRESULT      result = S_OK;
        std::string  message;
    };

    std::string                          machineId;
    std::unique_ptr<TestMachine>         owned;
    TestMachine                        & machine;
    std::shared_ptr<Win32TcpStream>      machineEnd;
    HostStreams                          streams;
    InMemoryCassoLinkFolder              folder;
    FakeDiskFileIo                       fileIo;
    RigSink                              sink;
    std::unique_ptr<CassoLinkSession>    session;
    std::optional<MachineLoan>           loan;                // to runner, until it ends
    std::jthread                         runner;
    std::atomic<uint64_t>                cycles    { 0 };
    ULONGLONG                            startedMs = 0;
    std::vector<Step>                    steps;

    FastGuestRig (const char * id, DWORD replyMs, DWORD splitMs) : machineId (id), owned (MakeMachine()), machine (*owned)
    {
        streams.awaitMachine = [this] (uint64_t microseconds) { AwaitCycles (microseconds); };

        machine.EnsureVideoTiming();

        StartSerial();

        streams.delays->replyMs = replyMs;
        streams.delays->splitMs = splitMs;
    }

    //  The line closes first, so an operation under way ends, then the
    //  session, then the machine's thread.
    ~FastGuestRig()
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

        loan.reset();

        if (machineEnd)
        {
            machineEnd->Close();
        }
    }

    static bool  IsIIc (const std::string & machineId)
    {
        return machineId == "Apple2c";
    }

    //  The Super Serial Card in slot 2, turned on, with Apple's firmware, and a
    //  Disk IIc on a //c's disk port.
    void  Configure (MachineConfig & config) const
    {
        std::filesystem::path  firmware = PathResolver::GetDataFolder() / L"Devices" / L"SuperSerialCard" / L"SSC.rom";



        for (PortConfig & port : config.ports)
        {
            if (port.name == "disk")
            {
                port.device = kpszDiskIicDevice;
            }
        }

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice && !IsIIc (machineId))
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

    std::unique_ptr<TestMachine>  MakeMachine()
    {
        return std::make_unique<TestMachine> (machineId, [this] (MachineConfig & config) { Configure (config); });
    }

    void  StartMachine()
    {
        cycles    = 0;
        startedMs = GetTickCount64();
        loan.emplace (machine);
        runner    = std::jthread ([this] (std::stop_token stop) { Run (stop); });
    }

    void  StartSerial()
    {
        CassoLinkSettings               settings;
        std::shared_ptr<LinkOperation>  bootstrap;
        ULONGLONG                       began     = 0;



        GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "", DiskFormat::Dsk, ReadFixture()));
        OpenLine();
        AssertSucceeded (machine.GetConnectors().AttachSerialStream (kPort, machineEnd));
        Type ("IN#2\r");

        if (IsIIc (machineId))
        {
            Type ("\x01" "14B");
        }

        StartMachine();

        settings.name      = "Rig";
        settings.transport = LinkTransport::Serial;
        settings.port      = kComPort;
        session            = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
        began              = GetTickCount64();

        AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));
        Assert::IsTrue (sink.WaitForDone (bootstrap, kBootstrapMs), Widen ("the bootstrap finishes").c_str());
        steps.push_back (Step { "bootstrap", GetTickCount64() - began, bootstrap->result, bootstrap->message });
        Assert::IsTrue (SUCCEEDED (bootstrap->result), Widen (std::format ("the bootstrap: {:08X} {}", (uint32_t) bootstrap->result, bootstrap->message)).c_str());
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
        MachineLoan::ClaimForThisThread (machine);

        while (!stop.stop_requested())
        {
            machine.GetRunner().RunCycles (kSliceCycles);
            cycles.fetch_add (kSliceCycles, std::memory_order_relaxed);
        }
    }

    //  Waits until the machine has run for `microseconds` of its time.
    void  AwaitCycles (uint64_t microseconds)
    {
        uint64_t  until = cycles.load() + microseconds * machine.GetConfig().clockSpeed / 1'000'000;



        while (cycles.load() < until && runner.joinable())
        {
            std::this_thread::yield();
        }
    }

    //  Waits for `operation` and adds its outcome to the steps; true when it succeeded.
    bool  Await (const std::string & what, const std::shared_ptr<LinkOperation> & operation, DWORD timeoutMs = kOperationMs)
    {
        ULONGLONG  began = GetTickCount64();
        bool       done  = sink.WaitForDone (operation, timeoutMs);



        steps.push_back (Step { what, GetTickCount64() - began, done ? operation->result : HRESULT_FROM_WIN32 (ERROR_TIMEOUT), operation->message });
        Sleep (kGapMs);
        return done && SUCCEEDED (operation->result);
    }

    std::string  Report()
    {
        double       seconds = (double) std::max<ULONGLONG> (GetTickCount64() - startedMs, 1) / 1000.0;
        std::string  text    = std::format ("{} reply {} ms, split {} ms, gap {} ms, speed x{:.1f}\n",
                                            machineId,
                                            streams.delays->replyMs.load(),
                                            streams.delays->splitMs.load(),
                                            kGapMs,
                                            (double) cycles.load() / ((double) machine.GetConfig().clockSpeed * seconds));



        for (const Step & step : steps)
        {
            text += std::format ("  {:<10} {:>7} ms  {:08X}  {}\n", step.what, step.ms, (uint32_t) step.result, step.message);
        }

        return text;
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
            machine.GetRunner().RunCycles (kKeyCycles);
        }
    }

    std::wstring  Widen (const std::string & text) const
    {
        return TextEncoding::NarrowToWide (machineId + ": " + text);
    }
};