#pragma once

#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/FaultInjectingByteStream.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/Win32HostNetwork.h"
#include "Seams/Win32TcpStream.h"
#include "Shell/FloppyTurboGovernor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FastGuestRig
//
//  An emulated Apple on a separate thread and a CassoLink session connected
//  to it over loopback TCP, so the two run on separate clocks. The Apple runs
//  as fast as the PC allows, or, when paced, a video frame at a time at 60
//  frames a second, as Casso's Normal speed does. It is paced once the link
//  is ready, and before that when isStartPaced is set.
//
//  An Uthernet II needs a volume: only a machine built with one has Winsock
//  as its card's network.
//
//  Over a serial port, the machine is booted to DOS 3.3 with the fixture in
//  drive 2 and IN#2 typed, and the session bootstraps the program. Over an
//  Uthernet II, the machine boots the link disk, and its card listens on
//  loopback through Winsock.
//
//  With a volume, a 3.5-inch drive has it as a block device: a UniDisk 3.5 on
//  a Liron card in slot 5 of a //e and on the disk port of a //c, and a
//  //c Plus's internal drive. The machine's 5.25-inch disk is then `disk`, in
//  drive 1.
//
//  LineFaults damages a packet the PC sends, or delays the reply to one, and
//  the sink has the session's trace and activity lines, so a test can count
//  the resyncs and resends that follow.
//
////////////////////////////////////////////////////////////////////////////////

struct FastGuestRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;

    static constexpr uint64_t  kKeyCycles       = 100'000;
    static constexpr uint64_t  kSliceCycles     = 17'030;
    static constexpr int       kPort            = 2;
    static constexpr uint16_t  kFirstTcpPort    = 19870;
    static constexpr uint16_t  kTcpPortCount    = 30;
    static constexpr uint16_t  kUthernetTcpPort = 19910;
    static constexpr int       kUthernetSlot    = 3;
    static constexpr int       kLironSlot       = 5;
    static constexpr int       kHardDiskSlot    = 7;
    static constexpr DWORD     kDefaultGapMs    = 150;
    static constexpr DWORD     kBootstrapMs     = 5 * 60 * 1000;
    static constexpr DWORD     kUthernetMs      = 60 * 1000;
    static constexpr DWORD     kOperationMs     = 5 * 60 * 1000;
    static constexpr DWORD     kAcceptMs        = 200;

    static constexpr const char *  kComPort    = "COM9";
    static constexpr const char *  kD2Image    = "C:\\Box\\d2.dsk";
    static constexpr const char *  kVolumePath = "C:\\Disks\\volume.po";

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";

    struct Options
    {
        const char         * machineId     = nullptr;
        bool                 isPaced       = false;
        bool                 isUthernet    = false;
        std::vector<Byte>    volume;
        std::vector<Byte>    disk;
        bool                 isStartPaced  = false;   // paced until the link is ready
        bool                 hasFastFloppy = false;   // Maximum speed while a floppy is accessed, as with Casso's fast floppies
    };

    //  A write the PC makes to the line: its length, its first bytes, the
    //  machine's cycles, and the PC's time.
    struct LineWrite
    {
        size_t             count  = 0;
        std::vector<Byte>  head;
        uint64_t           cycles = 0;
        ULONGLONG          ms     = 0;
    };

    struct WriteLog
    {
        static constexpr size_t  kHeadBytes = 8;

        std::mutex              lock;
        std::vector<LineWrite>  writes;

        void  Add (const Byte * data, size_t count, uint64_t cycles)
        {
            std::lock_guard<std::mutex>  guard (lock);

            writes.push_back (LineWrite { count, std::vector<Byte> (data, data + std::min (count, kHeadBytes)), cycles, GetTickCount64() });
        }

        std::vector<LineWrite>  GetWrites()
        {
            std::lock_guard<std::mutex>  guard (lock);

            return writes;
        }
    };

    //  The PC's pauses, set once the bootstrap is done.
    struct Delays
    {
        std::atomic<DWORD>  replyMs { 0 };
        std::atomic<DWORD>  splitMs { 0 };
    };

    //  A fault for the next packet of a command: a byte of it damaged or left
    //  out, or the replies to it not read for a time. Each is used once.
    struct LineFaults
    {
        static constexpr size_t  kCommandAt = 3;

        std::mutex                lock;
        std::optional<LinkFault>  fault;
        Byte                      command = 0;
        DWORD                     delayMs = 0;
        std::atomic<ULONGLONG>    readsAt { 0 };
        std::atomic<int>          applied { 0 };

        void  Damage (Byte onCommand, const char * text)
        {
            std::lock_guard<std::mutex>  guard (lock);
            LinkFault                    parsed;



            AssertSucceeded (LinkFault::ParseOne (text, parsed));
            fault   = parsed;
            command = onCommand;
            delayMs = 0;
        }

        void  DelayReply (Byte onCommand, DWORD ms)
        {
            std::lock_guard<std::mutex>  guard (lock);

            fault.reset();
            command = onCommand;
            delayMs = ms;
        }

        //  The fault for this write, when it is a packet of the command.
        std::optional<LinkFault>  Take (const Byte * data, size_t count)
        {
            std::lock_guard<std::mutex>  guard (lock);
            std::optional<LinkFault>     taken;



            if ((!fault && delayMs == 0) || count <= kCommandAt || data[0] != CassoLinkCodec::kStart || data[kCommandAt] != command)
            {
                return taken;
            }

            readsAt = (delayMs == 0) ? 0 : GetTickCount64() + delayMs;
            delayMs = 0;
            applied++;

            taken.swap (fault);
            return taken;
        }
    };

    //  The PC's end of the TCP line, as Casso Explorer opens it, with the
    //  pauses. A serial line's Close has no effect, so the session can open the
    //  line again; the rig closes the socket.
    struct HostLine : IByteStream
    {
        std::shared_ptr<Win32TcpStream>  inner;
        std::shared_ptr<Delays>          delays;
        std::shared_ptr<WriteLog>        log;
        std::shared_ptr<LineFaults>      faults;
        std::function<void (uint64_t)>   awaitMachine;
        std::function<uint64_t()>        getCycles;
        bool                             wasRead   = false;
        bool                             closesTcp = false;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            HRESULT                    hr      = S_OK;
            size_t                     half    = count / 2;
            DWORD                      replyMs = delays->replyMs.load();
            DWORD                      splitMs = delays->splitMs.load();
            std::optional<LinkFault>   fault;



            if (wasRead && replyMs != 0)
            {
                Sleep (replyMs);
            }

            wasRead = false;
            log->Add (data, count, getCycles());

            fault = faults->Take (data, count);

            if (fault)
            {
                return FaultInjectingByteStream (*inner, *fault, nullptr).Write (data, count);
            }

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
            HRESULT    hr      = S_OK;
            ULONGLONG  now     = GetTickCount64();
            ULONGLONG  readsAt = faults->readsAt.load();
            DWORD      wait    = (now < readsAt) ? (DWORD) (std::min<ULONGLONG>) (timeoutMs, readsAt - now) : 0;



            outRead = 0;

            //  The reply is in the socket, and the read finds nothing until
            //  its time.
            if (now < readsAt)
            {
                Sleep (wait);

                if (GetTickCount64() < readsAt)
                {
                    return S_OK;
                }
            }

            hr      = inner->Read (buffer, capacity, timeoutMs - wait, outRead);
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

        void  Close() override
        {
            if (closesTcp)
            {
                inner->Close();
            }
        }
    };

    struct HostStreams : IByteStreamFactory
    {
        std::shared_ptr<Win32TcpStream>  client;
        std::shared_ptr<Delays>          delays  = std::make_shared<Delays>();
        std::shared_ptr<WriteLog>        log     = std::make_shared<WriteLog>();
        std::shared_ptr<LineFaults>      faults  = std::make_shared<LineFaults>();
        std::function<void (uint64_t)>   awaitMachine;
        std::function<uint64_t()>        getCycles;
        std::atomic<int>                 attempts    { 0 };
        std::atomic<int>                 connections { 0 };
        std::atomic<HRESULT>             lastResult  { S_OK };

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                     { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override  { return E_NOTIMPL; }

        HRESULT  ConnectTcp (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT  hr   = S_OK;
            auto     line = std::make_unique<HostLine>();



            line->inner        = std::make_shared<Win32TcpStream>();
            line->delays       = delays;
            line->log          = log;
            line->faults       = faults;
            line->awaitMachine = awaitMachine;
            line->getCycles    = getCycles;
            line->closesTcp    = true;

            hr         = line->inner->Connect (host, port);
            lastResult = hr;
            attempts++;

            if (SUCCEEDED (hr))
            {
                connections++;
                outStream = std::move (line);
            }

            return hr;
        }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  line = std::make_unique<HostLine>();



            line->inner        = client;
            line->delays       = delays;
            line->log          = log;
            line->faults       = faults;
            line->awaitMachine = awaitMachine;
            line->getCycles    = getCycles;
            outStream          = std::move (line);
            return S_OK;
        }
    };

    //  A session sink with each operation's throughput line, the link's
    //  packets and activity as they come, and a folder for a Full Send that F
    //  starts on the Apple.
    struct RigSink : EmulatorLink::Sink
    {
        static constexpr const char *  kFullSendFolder = "C:\\Box";

        std::string                                   throughput;
        std::vector<std::string>                      lines;
        std::vector<ULONGLONG>                        times;    // when each line came
        std::vector<std::shared_ptr<LinkOperation>>   queued;

        void  AddLine (const std::string & text)
        {
            std::lock_guard<std::mutex>  guard (lock);

            lines.push_back (text);
            times.push_back (GetTickCount64());
            changed.notify_all();
        }

        void  OnTrace    (bool sent, const std::string & text) override { AddLine ((sent ? "> " : "< ") + text); }
        void  OnActivity (const std::string & text) override            { AddLine ("* " + text); }

        bool  TryGetFullSendTarget (std::string & outFolder, std::string & outExtension) override
        {
            outFolder    = kFullSendFolder;
            outExtension = "";
            return true;
        }

        void  OnOperationQueued (const std::shared_ptr<LinkOperation> & operation) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            queued.push_back (operation);
            changed.notify_all();
        }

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

        size_t  CountLines (size_t from, const std::string & start)
        {
            std::vector<std::string>  after = GetLines (from);



            return (size_t) std::ranges::count_if (after, [&start] (const std::string & line) { return line.starts_with (start); });
        }

        bool  WaitForLine (size_t from, const std::string & start, DWORD timeoutMs)
        {
            std::unique_lock<std::mutex>  guard (lock);

            return changed.wait_for (guard, std::chrono::milliseconds (timeoutMs), [&] ()
            {
                return std::any_of (lines.begin() + (ptrdiff_t) std::min (from, lines.size()), lines.end(), [&start] (const std::string & line) { return line.starts_with (start); });
            });
        }

        std::shared_ptr<LinkOperation>  GetLastQueued()
        {
            std::lock_guard<std::mutex>  guard (lock);

            return queued.empty() ? nullptr : queued.back();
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

    //  One operation's outcome, for the log. `speed` is the emulated time over
    //  the wall time while it ran.
    struct Step
    {
        std::string  what;
        ULONGLONG    ms     = 0;
        HRESULT      result = S_OK;
        std::string  message;
        std::string  throughput;
        double       speed  = 0.0;
    };

    std::string                          machineId;
    Options                              options;
    FakeDiskFileIo                       machineIo;
    Win32HostNetwork                     network;
    std::unique_ptr<TestMachine>         owned;
    TestMachine                        & machine;
    std::shared_ptr<Win32TcpStream>      machineEnd;
    HostStreams                          streams;
    InMemoryCassoLinkFolder              folder;
    FakeDiskFileIo                       fileIo;
    RigSink                              sink;
    std::unique_ptr<CassoLinkSession>    session;
    std::jthread                         runner;
    std::atomic<uint64_t>                cycles      { 0 };
    std::atomic<uint64_t>                turboCycles { 0 };
    std::atomic<bool>                    isPacing    { false };
    std::atomic<Byte>                    pressedKey  { 0 };
    FloppyTurboGovernor                  turbo;
    ULONGLONG                            startedMs   = 0;
    std::vector<Step>                    steps;

    explicit FastGuestRig (Options withOptions)
        : machineId (withOptions.machineId),
          options   (std::move (withOptions)),
          owned     (MakeMachine()),
          machine   (*owned)
    {
        isPacing             = options.isStartPaced;
        streams.awaitMachine = [this] (uint64_t microseconds) { AwaitCycles (microseconds); };
        streams.getCycles    = [this] () { return cycles.load(); };

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());

        if (options.isUthernet)
        {
            StartUthernet();
        }
        else
        {
            StartSerial();
        }

        streams.delays->replyMs = GetEnvMs (L"CASSO_FAST_GUEST_REPLY_MS", 0);
        streams.delays->splitMs = GetEnvMs (L"CASSO_FAST_GUEST_SPLIT_MS", 0);
        isPacing                = options.isPaced;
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

        if (machineEnd)
        {
            machineEnd->Close();
        }
    }

    static bool  IsIIc (const std::string & machineId)
    {
        return machineId == "Apple2c" || machineId == "Apple2cPlus";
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

    //  The Super Serial Card in slot 2, turned on, with Apple's firmware, the
    //  Uthernet II turned on when it is the link, and a Disk IIc on a //c's
    //  disk port. With a volume, slot 7 is empty, as its hard disk card would
    //  be another block device.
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
            if (slot.device == "uthernet2" && options.isUthernet)
            {
                slot.enabled = true;
            }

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

        if (!options.volume.empty())
        {
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kHardDiskSlot; });
        }
    }

    std::unique_ptr<TestMachine>  MakeMachine()
    {
        std::vector<PortConfig>  ports;
        PortConfig               internal;
        PortConfig               diskPort;



        if (options.volume.empty())
        {
            return std::make_unique<TestMachine> (machineId, [this] (MachineConfig & config) { Configure (config); });
        }

        machineIo.files[kVolumePath]  = options.volume;
        machineIo.stamps[kVolumePath] = FileStamp { options.volume.size(), 1 };

        internal.name   = "internal";
        internal.device = kpszApple35DriveDevice;
        internal.image  = kVolumePath;
        diskPort.name   = "disk";
        diskPort.chain.resize (1);

        if (machineId == "Apple2cPlus")
        {
            diskPort.chain[0].device = kpszDiskIicDevice;
            return std::make_unique<TestMachine> (machineId, std::vector<PortConfig> { internal, diskPort }, machineIo);
        }

        if (machineId == "Apple2c")
        {
            diskPort.chain[0].device = kpszUniDisk35Device;
            diskPort.chain[0].image  = kVolumePath;
            return std::make_unique<TestMachine> (machineId, std::vector<PortConfig> { diskPort }, machineIo);
        }

        ports.assign (1, PortConfig {});
        ports[0].device = kpszUniDisk35Device;
        ports[0].image  = kVolumePath;

        return std::make_unique<TestMachine> (machineId, TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kLironSlot, kpszLironCardDevice, ports } }, machineIo,
                                              [this] (MachineConfig & config, MachineBuildServices & services)
                                              {
                                                  Configure (config);
                                                  services.hostNetwork = options.isUthernet ? &network : services.hostNetwork;
                                              });
    }

    //  `disk` in drive 1 when the rig has one, or the fixture in drive 2.
    void  MountDisk()
    {
        bool  hasDisk = !options.disk.empty();



        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, hasDisk ? 0 : 1, "", DiskFormat::Dsk, hasDisk ? options.disk : ReadFixture()));
    }

    void  StartMachine()
    {
        cycles    = 0;
        startedMs = GetTickCount64();
        runner    = std::jthread ([this] (std::stop_token stop) { Run (stop); });
    }

    void  StartSerial()
    {
        CassoLinkSettings               settings;
        std::shared_ptr<LinkOperation>  bootstrap;
        ULONGLONG                       began     = 0;



        GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());
        MountDisk();
        OpenLine();
        AssertSucceeded (machine.AttachSerialStream (kPort, machineEnd));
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

    void  StartUthernet()
    {
        CassoLinkSettings  settings;
        LinkShimOptions    shim;
        std::vector<Byte>  boot;
        bool               isReady = false;



        shim.chip            = LinkChip::W5100;
        shim.slot            = kUthernetSlot;
        shim.network.address = { 127, 0, 0, 1 };
        shim.network.port    = kUthernetTcpPort;
        AssertSucceeded (LinkProgram::BuildBootDisk (shim, boot));
        GuestSession::Mount (machine, boot);
        StartMachine();

        settings.name      = "Rig";
        settings.transport = LinkTransport::Uthernet;
        settings.address   = std::format ("127.0.0.1:{}", kUthernetTcpPort);
        session            = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);

        AssertSucceeded (session->Start (settings));
        isReady = sink.WaitForState (LinkState::Ready, kUthernetMs);

        //  The session is idle, so the program isn't reading the disk.
        runner.request_stop();
        runner.join();
        Assert::IsTrue (isReady, Widen ("the link over the Uthernet II is ready. " + DescribeLink()).c_str());
        MountDisk();
        StartMachine();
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

    //  The machine as fast as the PC allows, as at Maximum speed, or, once
    //  isPacing is set, each slice at its place in real time, as CpuManager
    //  does at Normal speed. A slice more than kSlackMs late isn't made up.
    void  Run (std::stop_token stop)
    {
        static constexpr double  kSlackMs = 66.0;
        static constexpr double  kUnitsMs = 10'000.0;   // 100 ns units in a millisecond

        using Clock = std::chrono::steady_clock;

        HANDLE             timer    = CreateWaitableTimerExW (nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        double             sliceMs  = (double) kSliceCycles * 1000.0 / (double) machine.GetConfig().clockSpeed;
        Clock::time_point  began    = Clock::now();
        double             deadline = 0.0;
        double             now      = 0.0;
        LARGE_INTEGER      due      = {};



        while (!stop.stop_requested())
        {
            Byte  key = pressedKey.exchange (0);

            if (key != 0)
            {
                machine.GetRefs().keyboard->PressKey (key);
            }

            machine.RunCycles (kSliceCycles);
            cycles.fetch_add (kSliceCycles, std::memory_order_relaxed);

            if (!isPacing.load (std::memory_order_relaxed) || (options.hasFastFloppy && IsFloppyTurbo()))
            {
                continue;
            }

            now       = std::chrono::duration<double, std::milli> (Clock::now() - began).count();
            deadline += sliceMs;
            deadline  = (deadline < now - kSlackMs) ? now : deadline;

            if (deadline > now)
            {
                due.QuadPart = -(LONGLONG) ((deadline - now) * kUnitsMs) - 1;
                SetWaitableTimer (timer, &due, 0, nullptr, nullptr, FALSE);
                WaitForSingleObject (timer, INFINITE);
            }
        }

        CloseHandle (timer);
    }

    //  Whether the next slice runs at Maximum speed for a floppy access, by
    //  the test EmulatorShell::ApplyLoadTurbo makes after each slice. The
    //  cycles of each such slice are counted.
    bool  IsFloppyTurbo()
    {
        MachineRefs  & refs        = machine.GetRefs();
        uint64_t       now         = *machine.GetCpu()->GetCycleCounterPtr();
        bool           hadActivity = FloppyTurboGovernor::ConsumeActivity (refs.diskControllers, refs.floppy35Drives);
        bool           isTurbo     = false;



        turbo.Observe (hadActivity, now);
        isTurbo = turbo.ShouldRunAtMaximum (true, now, (double) machine.GetConfig().clockSpeed);

        turboCycles.fetch_add (isTurbo ? kSliceCycles : 0, std::memory_order_relaxed);
        return isTurbo;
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

    //  The emulated time over the wall time, since a moment when `fromCycles`
    //  had run.
    double  GetSpeedMultiple (ULONGLONG fromMs, uint64_t fromCycles)
    {
        double  seconds = (double) std::max<ULONGLONG> (GetTickCount64() - fromMs, 1) / 1000.0;



        return (double) (cycles.load() - fromCycles) / ((double) machine.GetConfig().clockSpeed * seconds);
    }

    //  Waits for `operation` and logs its outcome; true when it succeeded.
    bool  Await (const std::string & what, const std::shared_ptr<LinkOperation> & operation, DWORD timeoutMs = kOperationMs)
    {
        ULONGLONG  began      = GetTickCount64();
        uint64_t   fromCycles = cycles.load();
        bool       done       = sink.WaitForDone (operation, timeoutMs);
        double     speed      = GetSpeedMultiple (began, fromCycles);



        steps.push_back (Step { what, GetTickCount64() - began, done ? operation->result : HRESULT_FROM_WIN32 (ERROR_TIMEOUT), operation->message, done ? sink.GetThroughput() : std::string(), speed });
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
                                         GetSpeedMultiple (startedMs, 0));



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

    //  The PC's connections and writes, and the machine's text screen.
    std::string  DescribeLink()
    {
        std::string  text = std::format ("{} connections in {} attempts, the last {:08X}, {} writes, {} cycles",
                                         streams.connections.load(), streams.attempts.load(), (uint32_t) streams.lastResult.load(), streams.log->GetWrites().size(), cycles.load());



        for (const std::string & row : TextScreenScraper::Scrape (machine))
        {
            text += (row.find_first_not_of (' ') == std::string::npos) ? std::string() : "\n" + row;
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
            machine.RunCycles (kKeyCycles);
        }
    }

    std::wstring  Widen (const std::string & text) const
    {
        return TextEncoding::NarrowToWide (machineId + ": " + text);
    }
};