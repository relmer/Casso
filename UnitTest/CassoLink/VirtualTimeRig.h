#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/SscFirmware.h"
#include "../EmuTests/TextScreenScraper.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/FullSend/FullSendProtection.h"
#include "CassoLink/Session/CassoLinkResume.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStreamFactory.h"
#include "EmulatedCassetteAudio.h"
#include "HayesModem.h"
#include "InMemoryCassoLinkFolder.h"
#include "VirtualTimeLine.h"
#include "VirtualTimeUdpStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VirtualTimeRig
//
//  A CassoLink session, as Casso Explorer runs it, on a VirtualTimeLine to an
//  emulated Apple: a //c, a //c Plus, or the hidden //e with a IIgs's serial
//  chip on its port 2, or a ][, a ][ plus, a //e, or an enhanced //e with a
//  Super Serial Card in slot 2. The Apple runs the shim, and the program is put in its memory and started, as the shim
//  starts it once it is loaded. With Start::Load, the session loads it. With
//  Start::Typed, IN#2 is typed at the ROM's BASIC prompt, and the session's
//  bootstrap types the loader. An Apple with slots then has a second Super
//  Serial Card, in slot 7. A loader that starts at the wrong byte skips its read
//  of the slot IN# set, searches the slots from 7 down, and uses that card.
//
//  The 5.25-inch disks are in drives 1 and 2. `volumes` are the disks in the
//  3.5-inch drives: a //c Plus's internal drive, which must have one, and then
//  the drives on its disk port; a //c's disk port; or a card in slot 5. The
//  delays, the faults, and the speed start once the program is loaded, unless
//  the speed is in the options.
//
//  The session's thread runs only inside Await, WaitFor, WaitForLine, and
//  RunFor, so the test reads the sink, the disks, and the machine between them,
//  and can press a key or insert a disk there.
//
//  With Start::Powered, the machine is only built and turned on, for a test that
//  types on it or boots a disk itself and then calls StartSession. The rig's
//  line is then a serial cable to `port`, a modem on that port, the cassette
//  ports, or an Uthernet II on a fake network, each on the one clock. Only a
//  session's thread runs the machine for RunUntil, RunFor and WaitFor, so a
//  call to one of them before StartSession never returns.
//
////////////////////////////////////////////////////////////////////////////////

struct VirtualTimeRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr DWORD     kBaud        = 115200;
    static constexpr int       kDiskSlot    = 6;
    static constexpr int       kUniDiskSlot = 5;
    static constexpr int       kHardSlot    = 7;
    static constexpr int       kOtherSlot   = 7;
    static constexpr int       kSoundSlot   = 4;
    static constexpr uint64_t  kResetCycles = 20'000'000;
    static constexpr uint64_t  kResetSlice  = 10'000;
    static constexpr Word      kBootAddress = 0x0801;
    static constexpr uint64_t  kConnectMs   = 60 * 1000;
    static constexpr uint64_t  kOperationMs = 10 * 60 * 1000;
    static constexpr uint64_t  kWaitStepMs  = 20;
    static constexpr uint64_t  kPromptLimit = 20'000'000;
    static constexpr uint64_t  kKeyLimit    = 2'000'000;
    static constexpr uint64_t  kKeyPoll     = 1'000;
    static constexpr uint64_t  kKeyCycles   = 20'000;
    static constexpr Word      kBasicCold   = 0xE000;

    static constexpr uint64_t  kModemMs     = 30 * 1000;
    static constexpr uint64_t  kListenMs    = 60 * 1000;
    static constexpr uint64_t  kUsPerMs     = VirtualTimeLine::kUsPerMs;
    static constexpr uint16_t  kPeerPort    = 50000;

    //  An area of memory only a krunch writes to (MemoryMap.md).
    static constexpr Word  kOverlayFirst = 0x4400;
    static constexpr Word  kOverlayEnd   = 0x4700;

    //  One page to load, and JMP kBootAddress.
    static constexpr Byte  kBootSector[] = { 0x01, 0x4C, 0x01, 0x08 };

    static constexpr const char *  kUthernetDevice = "uthernet2";

    static constexpr const char *  kFolder     = "C:\\Box";
    static constexpr const char *  kDiskImage  = "C:\\Box\\disk.dsk";

    //  How the program gets onto the Apple.
    enum class Start
    {
        InMemory,   // put in memory by the rig, with the shim
        Load,       // sent by the session to the shim, which the rig puts in memory
        Typed,      // sent by the session's bootstrap, typed at BASIC's prompt
        Loaded,     // put in memory as with InMemory, and the session is up to the test
        Powered,    // turned on, and the rest is up to the test
    };

    //  What the session's stream is connected to.
    enum class Medium
    {
        Serial,     // a cable to `port`
        Modem,      // a Hayes modem on `port`, which the session listens for
        Cassette,   // the cassette ports, at 1 MHz only
        Network,    // an Uthernet II in `uthernetSlot`
    };

    struct Options
    {
        std::string                       machineId;
        std::vector<Byte>                 disk;   // drive 1's
        std::vector<Byte>                 disk2;   // drive 2's, which is empty without one
        std::vector<std::vector<Byte>>    volumes;   // with one, the machine is reset, and a //c Plus's first disk gets kBootSector, but not with Start::Powered
        bool                              hasDiskCard  = true;   // a Disk II's card in slot 6, on a machine with slots
        bool                              hasOtherCard = true;   // the second Super Serial Card, with Start::Typed or Powered
        std::string                       device35     = kpszUniDisk35Device;   // the 3.5-inch drives, but for a //c Plus's internal one
        double                            loadSpeed    = 1.0;   // the Apple's speed until the link is ready
        bool                              skipsPolls   = true;   // VirtualTimeLine::SetSkipsPolls
        Start                             start        = Start::InMemory;
        Medium                            medium       = Medium::Serial;
        int                               port         = VirtualTimeLine::kPort;   // the Super Serial Card's slot, or a //c's port
        int                               uthernetSlot = 3;
        DWORD                             mostBaud     = 0;       // the fastest speed the PC's port opens at, or 0 for any
        DWORD                             cableBaud    = 0;       // the fastest speed the cable passes, or 0 for any
        bool                              isDsrOff     = false;   // the port's DSR input reads not ready
        std::optional<CassoLinkSettings>  settings;   // the session's, in place of a serial connection on COM9
        std::vector<Byte>                 program;   // with Start::InMemory or Loaded, in place of the current program
        bool                              atPrompt     = false;   // BASIC is started before the shim, so the program's end returns to it
    };

    //  Lines the session opens on the rig's line. Closing one leaves the line
    //  up, so the session can open it again.
    struct Streams : IByteStreamFactory
    {
        struct Shared : IByteStream
        {
            VirtualTimeLine  * line = nullptr;

            HRESULT   Write            (const Byte * data, size_t count) override                                    { return line->Write (data, count); }
            HRESULT   Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override  { return line->Read (buffer, capacity, timeoutMs, outRead); }
            size_t    GetReadableCount () override                                                                   { return line->GetReadableCount(); }
            bool      IsClosed         () const override                                                             { return line->IsClosed(); }
            void      Close            () override                                                                   { }
            uint64_t  GetTickMs        () override                                                                   { return line->GetTickMs(); }
            uint64_t  GetTickUs        () override                                                                   { return line->GetTickUs(); }
            bool      IsClockedByReads () const override                                                             { return true; }
            void      Pause            (uint64_t us) override                                                        { line->Pause (us); }
        };

        //  The PC's end of a TCP connection the Uthernet II accepted.
        struct Socket : IByteStream
        {
            VirtualTimeLine                   * line = nullptr;
            std::shared_ptr<FakeSocketState>    state;

            HRESULT  Write (const Byte * data, size_t count) override
            {
                state->inbound.insert (state->inbound.end(), data, data + count);
                return S_OK;
            }

            //  A read with no timeout moves the clock one step, as the
            //  serial line's does.
            HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
            {
                HRESULT   hr       = S_OK;
                uint64_t  deadline = line->GetTickUs() + (std::max) ((uint64_t) timeoutMs * kUsPerMs, VirtualTimeLine::kStepUs);
                bool      isLost   = false;



                while (state->sent.empty() && !IsClosed() && line->GetTickUs() < deadline)
                {
                    line->WaitIdle ((std::min) (deadline - line->GetTickUs(), kUsPerMs));
                }

                outRead = (std::min) (capacity, state->sent.size());
                std::copy_n (state->sent.begin(), outRead, buffer);
                state->sent.erase (state->sent.begin(), state->sent.begin() + (ptrdiff_t) outRead);

                isLost = outRead == 0 && IsClosed();
                CBREx (!isLost, HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE));

            Error:
                return hr;
            }

            size_t    GetReadableCount () override        { return state->sent.size(); }
            bool      IsClosed         () const override  { return line->IsClosed() || state->destroyed || state->shutdownSent; }
            void      Close            () override        { state->inboundEof = true; }
            uint64_t  GetTickMs        () override        { return line->GetTickMs(); }
            uint64_t  GetTickUs        () override        { return line->GetTickUs(); }
            bool      IsClockedByReads () const override  { return true; }
            void      Pause            (uint64_t us) override { line->Pause (us); }
        };

        VirtualTimeLine  * line       = nullptr;
        TestMachine      * machine    = nullptr;
        HayesModem       * modem      = nullptr;   // with Medium::Modem
        FakeHostNetwork  * network    = nullptr;   // with Medium::Network
        Medium             medium     = Medium::Serial;
        DWORD              mostBaud   = 0;         // the fastest speed the PC's port opens at, or 0 for any
        bool               hasSpeeds  = false;     // each end reads at its speed
        std::string        connectedTo;
        uint16_t           listenPort = 0;

        HRESULT   ListComPorts (std::vector<std::wstring> & outPorts) override  { outPorts = { L"COM9" }; return S_OK; }
        uint64_t  GetTickMs    () override                                      { return line->GetTickMs(); }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings & settings, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT  hr      = S_OK;
            auto     shared  = std::make_unique<Shared>();
            bool     isCable = medium == Medium::Serial;



            CBREx (isCable, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));
            CBREx (mostBaud == 0 || settings.baud <= mostBaud, E_INVALIDARG);

            if (hasSpeeds)
            {
                line->OpenAt (settings.baud);
            }

            shared->line = line;
            outStream    = std::move (shared);

        Error:
            return hr;
        }

        //  The connection from the modem, once it connects, as a listening
        //  socket returns one.
        HRESULT  ListenTcp (uint16_t port, LinkTransport, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT  hr     = S_OK;
            auto     shared = std::make_unique<Shared>();



            listenPort = port;
            CBREx (modem != nullptr, E_NOTIMPL);

            modem->RunUntilConnected ([this] () { line->WaitIdle (kUsPerMs); }, kModemMs);
            CBREx (modem->isConnected, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

            shared->line = line;
            outStream    = std::move (shared);

        Error:
            return hr;
        }

        //  A connection to the Uthernet II, once it listens on the port.
        HRESULT  ConnectTcp (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT                           hr       = S_OK;
            auto                              socket   = std::make_unique<Socket>();
            std::shared_ptr<FakeSocketState>  listener;



            connectedTo = std::format ("{}:{}", host, port);
            CBREx (network != nullptr, E_NOTIMPL);

            listener = FindListener (port);

            for (uint64_t spent = 0; listener == nullptr && spent < kListenMs && !line->IsClosed(); spent++)
            {
                line->WaitIdle (kUsPerMs);
                listener = FindListener (port);
            }

            CBREx (listener != nullptr, HRESULT_FROM_WIN32 (ERROR_CONNECTION_REFUSED));

            socket->line  = line;
            socket->state = network->OfferConnection (listener, HostEndpoint { FakeHostNetwork::kLoopback, kPeerPort });
            outStream     = std::move (socket);

        Error:
            return hr;
        }

        //  The PC's UDP server, which the Uthernet II's datagrams arrive at.
        HRESULT  OpenUdpServer (uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT                                hr     = S_OK;
            std::unique_ptr<VirtualTimeUdpStream>  server;



            CBREx (network != nullptr, E_NOTIMPL);

            server = std::make_unique<VirtualTimeUdpStream> (*line, *network, port);
            hr     = UdpServerByteStream::Open (*network, nullptr, port, server->listener);
            CHR (hr);

            outStream = std::move (server);

        Error:
            return hr;
        }

        std::shared_ptr<FakeSocketState>  FindListener (uint16_t port) const
        {
            std::shared_ptr<FakeSocketState>  found = network->FindBound (HostSocketKind::Tcp, port);



            return found != nullptr && found->listening && !found->destroyed ? found : nullptr;
        }

        HRESULT  OpenCassette (const std::wstring &, const std::wstring &, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT                                 hr      = S_OK;
            std::shared_ptr<EmulatedCassetteAudio>  audio;
            bool                                    isAudio = medium == Medium::Cassette;



            CBREx (isAudio, E_NOTIMPL);

            audio = std::make_shared<EmulatedCassetteAudio> (*machine);
            audio->SetWait ([this] (uint64_t us) { line->WaitIdle (us); });
            outStream = std::make_unique<DualCassetteByteStream> (audio);

        Error:
            return hr;
        }

        //  The line's clock moved forward, with the lock free for the test's
        //  thread to queue an operation. With the line cut, no time passes, and
        //  the wait ends only on a request or a stop.
        void  WaitIdle (std::condition_variable_any & condition, std::unique_lock<std::mutex> & lock, std::stop_token stop, DWORD ms, const std::function<bool ()> & isReady) override
        {
            if (line->IsClosed())
            {
                condition.wait_for (lock, stop, std::chrono::milliseconds (ms), isReady);
                return;
            }

            for (DWORD spent = 0; spent < ms && !isReady(); spent++)
            {
                lock.unlock();
                line->WaitIdle (VirtualTimeLine::kUsPerMs);
                lock.lock();
            }
        }
    };

    //  The session's operations, states, and trace: each packet the PC sent as
    //  "> text" and received as "< text", and each activity line as "* text".
    struct Sink : ICassoLinkSessionSink
    {
        std::vector<LinkState>                         states;
        std::vector<std::shared_ptr<LinkOperation>>    done;
        std::vector<std::shared_ptr<LinkOperation>>    queued;
        std::vector<std::string>                       lines;
        std::vector<uint64_t>                          times;
        std::string                                    throughput;
        VirtualTimeLine                              * line        = nullptr;
        FullSendProtectionChoices                      protection;
        bool                                           savingReads = false;   // a capture's raw reads are saved beside its image

        void  AddLine (const std::string & text) { lines.push_back (text); times.push_back (line->GetTickMs()); }

        void  OnStateChanged    (LinkState state) override                                   { states.push_back (state); }
        void  OnProgress        (const std::shared_ptr<LinkOperation> &) override            { }
        void  OnDone            (const std::shared_ptr<LinkOperation> & operation) override  { done.push_back (operation); }
        void  OnOperationQueued (const std::shared_ptr<LinkOperation> & operation) override  { queued.push_back (operation); }
        void  OnTrace           (bool sent, const std::string & text) override               { AddLine ((sent ? "> " : "< ") + text); }
        void  OnActivity        (const std::string & text) override                          { AddLine ("* " + text); }
        void  OnThroughput      (const std::string & text) override                          { throughput = text; }

        bool  TryGetFullSendTarget (std::string & outFolder, std::string & outExtension) override
        {
            outFolder    = kFolder;
            outExtension = "";
            return true;
        }

        FullSendProtectionChoices  GetFullSendProtection () override { return protection; }
        bool                       HasFullSendReadsOn    () override { return savingReads; }

        size_t  CountLines (size_t from, const std::string & start) const
        {
            return (size_t) std::count_if (lines.begin() + (ptrdiff_t) (std::min) (from, lines.size()), lines.end(), [&start] (const std::string & text) { return text.starts_with (start); });
        }
    };

    //  Ends the line at the end of a scope. A session's thread that is parked
    //  at the line never ends, so a test with a session in an object declared
    //  after the rig, such as a CassoLinkConnections, declares one of these
    //  after that object.
    struct LineRelease
    {
        VirtualTimeLine  & line;

        ~LineRelease() { line.Release(); }
    };

    Options                              options;
    FakeHostNetwork                      network;             // ahead of the machine, whose card closes its sockets
    std::vector<std::string>             volumePaths;
    FakeDiskFileIo                       machineIo;
    std::unique_ptr<TestMachine>         owned;
    TestMachine                        & machine;
    VirtualTimeLine                      line;
    Streams                              streams;
    HayesModem                           modem;
    InMemoryCassoLinkFolder              folder;
    FakeDiskFileIo                       fileIo;
    Sink                                 sink;
    std::unique_ptr<CassoLinkSession>    session;
    std::shared_ptr<LinkOperation>       bootstrap;           // with Start::Typed
    bool                                 isReady = false;     // the program loaded, and the session connected to it

    explicit VirtualTimeRig (Options withOptions) : options (std::move (withOptions)), owned (MakeMachine()), machine (*owned), line (*owned, GetLinePort())
    {
        Assert::IsTrue (options.medium != Medium::Cassette || options.loadSpeed == 1.0, L"cassette audio has the Apple's speed");

        machine.EnsureVideoTiming();
        ConnectStreams();
        PowerOn();

        if (!options.volumes.empty() && options.start != Start::Typed && options.start != Start::Powered)
        {
            BootOnce();
        }

        MountDisks();

        if (options.start == Start::Typed)
        {
            TypeInputSlot();
        }
        else if (options.start != Start::Powered)
        {
            if (options.atPrompt)
            {
                ReachPrompt();
            }

            StartShim();
        }

        if (options.start == Start::InMemory || options.start == Start::Loaded)
        {
            PutProgramInMemory();
        }

        line.SetSpeed (options.loadSpeed);
        line.SetSkipsPolls (options.skipsPolls && !IsIIcPlus() && !IsGs());   // a poll takes less time at their fast speeds

        if (options.start != Start::Powered && options.start != Start::Loaded)
        {
            StartSession (options.start == Start::Typed);
        }
    }

    //  Starts the session, with its bootstrap when `withBootstrap` is set, and
    //  runs until the link is ready and the bootstrap has ended, which sets
    //  isReady. A bootstrap that failed ends the wait.
    void  StartSession (bool withBootstrap, uint64_t limitMs = kConnectMs)
    {
        CassoLinkSettings  settings = GetSettings();



        session = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);

        if (withBootstrap)
        {
            AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));
        }
        else
        {
            AssertSucceeded (session->Start (settings), L"the session starts");
        }

        line.RunUntil ([this] () { return HasFailed() || IsLinkReady(); }, limitMs);
        isReady = IsLinkReady();
    }

    //  The PC gone from this moment, as when Casso Explorer's process ends: no
    //  byte is sent, and the session is stopped. The line's Advance then runs
    //  the machine.
    void  CutPc()
    {
        line.Cut();
        session->Stop();
    }

    //  The session of CutPc started again, and run until the link is ready,
    //  which sets isReady.
    void  ConnectAgain (uint64_t limitMs = kConnectMs)
    {
        line.Connect();
        AssertSucceeded (session->Start (GetSettings()), L"the session starts again");
        line.RunUntil ([this] () { return IsLinkReady(); }, limitMs);
        isReady = IsLinkReady();
    }

    //  Turns the machine on, or off and on.
    void  PowerOn()
    {
        machine.PowerCycle();

        if (options.isDsrOff)
        {
            line.GetChip()->SetModemInputs (true, false, true);
        }
    }

    //  Turns the machine on with this 5.25-inch disk in drive 1. The disk boots
    //  as the line's clock moves.
    void  BootDisk (const std::vector<Byte> & disk, DiskFormat format = DiskFormat::Dsk)
    {
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", format, disk), L"drive 1's disk");
        PowerOn();
    }

    //  BASIC's prompt on a machine just turned on with no disk. The original
    //  ][, whose ROM stops at the monitor, gets BASIC's cold start, and the
    //  others Control-Reset while the drive is on.
    void  ReachPrompt()
    {
        machine.GetRunner().RunCycles (machine.GetConfig().clockSpeed);

        if (options.machineId == "Apple2")
        {
            machine.GetCpu()->SetPC (kBasicCold);
        }
        else
        {
            machine.SoftReset();
        }

        RunMachineUntil ([this] () { return IsAtPrompt(); }, kPromptLimit, "BASIC's prompt");
        machine.GetRunner().RunCycles (kKeyCycles);
    }

    //  Whether the last row with text on it is BASIC's prompt.
    bool  IsAtPrompt()
    {
        char         prompt = options.machineId == "Apple2" ? '>' : ']';
        std::string  last;



        for (const std::string & row : GetRows())
        {
            last = row.find_first_not_of (' ') == std::string::npos ? last : row;
        }

        return !last.empty() && last[0] == prompt;
    }

    //  Types keys, each read by the Apple before the next. What the Apple sent
    //  a modem is read after each.
    void  Type (const std::string & text)
    {
        for (char key : text)
        {
            Press ((Byte) key);
            RunMachineUntil ([this] () { return machine.GetRefs().keyboard->IsStrobeClear(); }, kKeyLimit, "the key is read");
            machine.GetRunner().RunCycles (kKeyCycles);

            if (options.medium == Medium::Modem)
            {
                modem.Pump();
            }
        }
    }

    //  Runs the machine until the modem the Apple dialed on connects.
    void  AwaitDial()
    {
        modem.RunUntilConnected ([this] () { machine.GetRunner().RunCycles (kKeyPoll); }, kPromptLimit / kKeyPoll);
        Assert::IsTrue (modem.isConnected, TextEncoding::NarrowToWide (options.machineId + ": the modem connects" + GetScreen()).c_str());
    }

    //  The line closes first, so an operation under way ends.
    ~VirtualTimeRig()
    {
        line.Release();
        session.reset();
    }

    //  Runs until the operation ends, then for `gapMs`, and returns whether it
    //  succeeded.
    bool  Await (const std::shared_ptr<LinkOperation> & operation, uint64_t gapMs = 0)
    {
        bool  isDone = line.RunUntil ([this, operation] () { return IsDone (operation); }, kOperationMs);



        RunFor (gapMs);

        return isDone && SUCCEEDED (operation->result);
    }

    bool  IsDone (const std::shared_ptr<LinkOperation> & operation) const { return std::ranges::find (sink.done, operation) != sink.done.end(); }

    //  Runs until `isMet`, which is called on this thread with the session's
    //  thread parked, once each kWaitStepMs.
    bool  WaitFor (const std::function<bool()> & isMet, uint64_t limitMs)
    {
        bool  isDone = isMet();



        for (uint64_t spent = 0; !isDone && spent < limitMs; spent += kWaitStepMs)
        {
            RunFor (kWaitStepMs);
            isDone = isMet();
        }

        return isDone;
    }

    //  Runs two Apples by turns, kWaitStepMs each until its operation ends, and
    //  returns whether both succeeded.
    static bool  AwaitBoth (VirtualTimeRig & first, const std::shared_ptr<LinkOperation> & a, VirtualTimeRig & second, const std::shared_ptr<LinkOperation> & b)
    {
        bool  isDone = false;



        for (uint64_t spent = 0; !isDone && spent < kOperationMs; spent += kWaitStepMs)
        {
            first.RunFor  (first.IsDone (a)  ? 0 : kWaitStepMs);
            second.RunFor (second.IsDone (b) ? 0 : kWaitStepMs);
            isDone = first.IsDone (a) && second.IsDone (b);
        }

        return isDone && SUCCEEDED (a->result) && SUCCEEDED (b->result);
    }

    void  RunFor (uint64_t ms)
    {
        if (ms != 0)
        {
            line.RunUntil ([] () { return false; }, ms);
        }
    }

    //  Runs until a trace line from `from` on begins with `start`.
    bool  WaitForLine (size_t from, const std::string & start, uint64_t limitMs)
    {
        size_t  next = from;



        return line.RunUntil ([this, &start, &next] ()
        {
            while (next < sink.lines.size() && !sink.lines[next].starts_with (start))
            {
                next++;
            }

            return next < sink.lines.size();
        }, limitMs);
    }

    //  Whether the machine has a IIgs's CPU clock and serial chip.
    bool  IsGs() const { return options.machineId == "Apple2eGs"; }

    void  Press (Byte key) { machine.GetRefs().keyboard->PressKey (key); }

    //  The text screen's rows.
    std::vector<std::string>  GetRows() { return TextScreenScraper::Scrape (machine); }

    std::string  GetScreen()
    {
        std::string  text;



        for (const std::string & row : GetRows())
        {
            text += "\n|" + row + "|";
        }

        return text;
    }

    //  A pattern in the overlay area, and whether it is all there.
    void  FillOverlay()
    {
        for (Word at = kOverlayFirst; at < kOverlayEnd; at++)
        {
            machine.GetMemoryBus().WriteByte (at, GetOverlayByte (at));
        }
    }

    bool  IsOverlayFilled()
    {
        bool  isFilled = true;



        for (Word at = kOverlayFirst; at < kOverlayEnd; at++)
        {
            isFilled = isFilled && machine.GetMemoryBus().ReadByte (at) == GetOverlayByte (at);
        }

        return isFilled;
    }

    //  The 3.5-inch drive with `volumes`' disk `index` in it at the start.
    Sony35Drive &  GetDrive35 (size_t index)
    {
        bool           hasCard = !IsDiskPortOnly();
        Sony35Drive  * drive   = machine.GetStorage().FindFloppy35 (hasCard ? kUniDiskSlot : 0, (int) index);



        Assert::IsNotNull (drive, L"a 3.5-inch drive");
        return *drive;
    }

    //  A disk put in an empty 3.5-inch drive.
    void  InsertVolume (size_t index, const std::vector<Byte> & volume)
    {
        std::string   path = MakeVolumePath();
        std::wstring  error;



        AddVolume (path, volume);
        AssertSucceeded (GetDrive35 (index).Insert (machineIo, path, WriteProtectInfo(), error), error.c_str());
    }

    //  The disk in a 3.5-inch drive as it is.
    std::vector<Byte>  ReadMachineVolume (size_t index)
    {
        Sony35Drive  & drive = GetDrive35 (index);



        AssertSucceeded (drive.Flush());
        return machineIo.files.at (drive.GetImagePath());
    }

    //  A ProDOS volume for a 3.5-inch drive: one that is only formatted, or
    //  one with a file, and with a pattern in its blocks past the file's, so
    //  a block that doesn't arrive differs from one that is zero.
    static std::vector<Byte>  MakeVolume (const std::string & name, size_t blocks, bool isBlank = false)
    {
        static constexpr size_t  kPatternStart = 100 * (size_t) ProDosSkeleton::kBlockByteSize;
        static constexpr size_t  kFileBytes    = 1500;

        std::vector<Byte>  image (blocks * ProDosSkeleton::kBlockByteSize, 0);
        std::vector<Byte>  written;
        FilePayload        payload;



        AssertSucceeded (ProDosSkeleton::Write (image, name), L"a formatted volume");

        if (isBlank)
        {
            return image;
        }

        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        for (size_t i = 0; i < kFileBytes; i++)
        {
            payload.bytes.push_back ((Byte) (5 + i * 13));
        }

        AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("HELLO"), payload, written), L"a file on the volume");

        for (size_t i = kPatternStart; i < written.size(); i++)
        {
            written[i] = (Byte) (i * 13 + i / ProDosSkeleton::kBlockByteSize);
        }

        return written;
    }

    //  A DOS 3.3 disk that is only formatted.
    static std::vector<Byte>  MakeBlankDos33()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (Dos33Skeleton::Write (image, 254), L"a formatted DOS 3.3 disk");
        return image;
    }

    //  A DOS 3.3 disk with files on it.
    static std::vector<Byte>  ReadDos33Fixture()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }

    //  The files of a read of `device` that ended before block `next`, as the
    //  session saves them: `disk`'s blocks up to there, zeros after, and the
    //  record. A read with `resume` set starts at `next`.
    void  AddPartialRead (const CassoLinkBlockDevice & device, const std::string & imagePath, const std::vector<Byte> & disk, uint32_t next)
    {
        static constexpr size_t  kBlock = (size_t) ProDosSkeleton::kBlockByteSize;

        CassoLinkResumeRecord  record;
        std::vector<Byte>      partial = disk;
        std::string            text;
        std::string            path    = CassoLinkResume::GetPartialPath (imagePath);



        record.slot              = device.slot;
        record.unit              = device.unit;
        record.blockCount        = device.blocks;
        record.volumeName        = device.volume;
        record.direction         = CassoLinkResumeRecord::kRead;
        record.lastVerifiedBlock = (int64_t) next - 1;
        record.imagePath         = imagePath;

        AssertSucceeded (CassoLinkResume::HashDirectory (std::span<const Byte> (disk).subspan (CassoLinkResume::kDirectoryFirst * kBlock, CassoLinkResume::kDirectoryCount * kBlock), record.directoryHash));
        std::fill (partial.begin() + (ptrdiff_t) (next * kBlock), partial.end(), (Byte) 0);

        text                 = CassoLinkResume::Format (record);
        fileIo.files[path]   = partial;
        fileIo.stamps[path]  = FileStamp { partial.size(), 1 };
        path                 = CassoLinkResume::GetRecordPath (imagePath);
        fileIo.files[path]   = std::vector<Byte> (text.begin(), text.end());
        fileIo.stamps[path]  = FileStamp { text.size(), 1 };
    }

    //  The trace from `from` on: the lines near each resync and resend, and
    //  the last lines, each with its virtual time.
    std::string  Describe (size_t from) const
    {
        static constexpr size_t  kLastLines = 25;
        static constexpr size_t  kNear      = 6;

        std::set<size_t>  shown;
        std::string       text = "\n";



        for (size_t i = from; i < sink.lines.size(); i++)
        {
            if (sink.lines[i] == "> Resync" || sink.lines[i].starts_with ("* Resent") || i + kLastLines >= sink.lines.size())
            {
                for (size_t at = i - (std::min) (i, kNear); at < (std::min) (i + kNear, sink.lines.size()); at++)
                {
                    shown.insert (at);
                }
            }
        }

        for (size_t i : shown)
        {
            text += std::format ("{} {} ms {}\n", i, sink.times[i], sink.lines[i]);
        }

        return text;
    }

    //  `sectors` of a track of an image in DOS order, by the numbers in their
    //  address fields.
    static std::vector<Byte>  GetSectors (const std::vector<Byte> & image, size_t track, std::span<const Byte> sectors)
    {
        std::vector<Byte>  data;



        for (Byte sector : sectors)
        {
            size_t  logical = (size_t) SectorInterleave::GetDosFileIndexForPhysicalSector (sector);
            size_t  at      = (track * NibbleFormat::kSectorsPerTrack + logical) * NibbleFormat::kSectorByteSize;

            data.insert (data.end(), image.begin() + (ptrdiff_t) at, image.begin() + (ptrdiff_t) (at + NibbleFormat::kSectorByteSize));
        }

        return data;
    }

    //  The machine's 5.25-inch disk as it is, in DOS order.
    std::vector<Byte>  ReadMachineDisk (int drive = 1)
    {
        std::vector<Byte>  file;



        AssertSucceeded (machine.GetDiskStore().GetImage (kDiskSlot, drive - 1)->Serialize (file));
        return file;
    }

private:
    //  The session's settings: the options', or a serial connection on COM9, or
    //  one to the Uthernet II of MakeShimOptions.
    CassoLinkSettings  GetSettings() const
    {
        CassoLinkSettings  settings;



        settings.name      = "Rig";
        settings.transport = IsNetwork() ? LinkTransport::Uthernet : LinkTransport::Serial;
        settings.port      = "COM9";
        settings.address   = IsNetwork() ? std::format ("127.0.0.1:{}", MakeShimOptions().network.port) : "";

        return options.settings.value_or (settings);
    }

    //  A path for the volume that no other rig has, as an image can be in the
    //  drive of only one machine at a time.
    static std::string  MakeVolumePath()
    {
        static std::atomic<int>  s_count = 0;



        return std::format ("C:\\Disks\\volume{}.po", ++s_count);
    }

    static Byte  GetOverlayByte (Word at) { return (Byte) ((at * 7) ^ 0x5A); }

    bool  IsNetwork      () const { return options.medium == Medium::Network; }
    bool  IsIIcPlus      () const { return options.machineId == "Apple2cPlus"; }
    bool  IsDiskPortOnly () const { return IsIIcPlus() || options.machineId == "Apple2c"; }

    void  AddVolume (const std::string & path, const std::vector<Byte> & volume)
    {
        machineIo.files[path]  = volume;
        machineIo.stamps[path] = FileStamp { volume.size(), 1 };
    }

    //  The 5.25-inch disks in their drives. A //c Plus with two 3.5-inch
    //  drives has no other.
    void  MountDisks()
    {
        if (!options.disk.empty())
        {
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, options.disk), L"drive 1's disk");
        }

        if (!options.disk2.empty())
        {
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, options.disk2), L"drive 2's disk");
        }
    }

    //  The machine reset with a disk in drive 1 that is only a boot sector.
    void  BootOnce()
    {
        std::vector<Byte>  boot (NibbleFormat::kImageByteSize, 0);



        std::ranges::copy (kBootSector, boot.begin());

        if (!options.disk.empty())
        {
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, boot), L"the boot disk");
        }

        RunReset();
    }

    LinkShimOptions  MakeShimOptions() const
    {
        LinkShimOptions  shim;



        shim.baud = kBaud;

        if (IsNetwork())
        {
            shim.chip            = LinkChip::W5100;
            shim.slot            = options.uthernetSlot;
            shim.network.address = { 127, 0, 0, 1 };
        }

        return shim;
    }

    void  StartShim()
    {
        std::vector<Byte>  shim;
        Word               at = LinkProgram::kShimAddress;



        AssertSucceeded (LinkProgram::BuildShim (MakeShimOptions(), shim));

        for (Byte b : shim)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kShimAddress);
    }

    //  The factory's line, and what is at the other end of it.
    void  ConnectStreams()
    {
        streams.line      = &line;
        streams.machine   = &machine;
        streams.medium    = options.medium;
        streams.mostBaud  = options.mostBaud;
        streams.hasSpeeds = IsGs();
        streams.modem     = options.medium == Medium::Modem   ? &modem   : nullptr;
        streams.network   = options.medium == Medium::Network ? &network : nullptr;
        modem.line        = line.GetEnd();
        sink.line         = &line;

        line.SetCableBaud (options.cableBaud);
    }

    int  GetLinePort() const
    {
        bool  isSerial = options.medium == Medium::Serial || options.medium == Medium::Modem;



        return isSerial ? options.port : VirtualTimeLine::kNoPort;
    }

    bool  IsLinkReady () const { return session->GetState() == LinkState::Ready && (bootstrap == nullptr || IsDone (bootstrap)); }
    bool  HasFailed   () const { return bootstrap != nullptr && IsDone (bootstrap) && FAILED (bootstrap->result); }

    //  IN#2 typed at BASIC's prompt with no disk booted, with Ctrl-A 14B after
    //  it on a //c's port.
    void  TypeInputSlot()
    {
        ReachPrompt();
        Type (IsDiskPortOnly() ? "IN#2\r\x01" "14B" : "IN#2\r");
    }

    void  RunMachineUntil (const std::function<bool()> & isMet, uint64_t limit, const char * what)
    {
        bool  isDone = isMet();



        for (uint64_t spent = 0; !isDone && spent < limit; spent += kKeyPoll)
        {
            machine.GetRunner().RunCycles (kKeyPoll);
            isDone = isMet();
        }

        Assert::IsTrue (isDone, TextEncoding::NarrowToWide (options.machineId + ": " + what + GetScreen()).c_str());
    }

    //  The shim run until its Ready is sent, or on an Uthernet II, until it
    //  listens, and then the program at its address and started.
    void  PutProgramInMemory()
    {
        static constexpr uint64_t  kSlice = 20'000;
        static constexpr uint64_t  kLimit = 5'000'000;

        std::vector<Byte>  program;
        std::string        errors;
        size_t             sent = 0;
        Word               at   = LinkProgram::kProgramAddress;



        if (IsNetwork())
        {
            RunMachineUntil ([this] () { return streams.FindListener (MakeShimOptions().network.port) != nullptr; }, kLimit, "the shim listens");
        }

        for (uint64_t spent = 0; !IsNetwork() && spent < kLimit && (sent == 0 || line.GetReadableCount() != sent); spent += kSlice)
        {
            sent = line.GetReadableCount();
            machine.GetRunner().RunCycles (kSlice);
        }

        Assert::IsTrue (sent != 0 || IsNetwork(), L"the shim sends its Ready");
        line.DropReceived();

        AssertSucceeded (LinkProgram::AssembleProgram (program, errors, MakeShimOptions().chip));

        if (!options.program.empty())
        {
            program = options.program;
        }

        for (Byte b : program)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kProgramAddress);
    }

    //  The firmware's reset, without which a 3.5-inch drive isn't found, and
    //  its boot from drive 1. The boot sector is a jump to itself.
    void  RunReset()
    {
        uint64_t  end = machine.GetCpu()->GetTotalCycles() + kResetCycles;



        while (machine.GetCpu()->GetTotalCycles() < end && machine.GetCpu()->GetPC() != kBootAddress)
        {
            machine.GetRunner().RunCycles (kResetSlice);
        }

        Assert::AreEqual ((int) kBootAddress, (int) machine.GetCpu()->GetPC(), L"the disk in drive 1 boots");
    }

    //  The machine's cards for the medium, and no hard disk or sound card. The
    //  program doesn't use a sound card, and its timers are slow to emulate.
    void  ConfigureCards (MachineConfig & config, MachineBuildServices & services)
    {
        std::erase_if (config.slots, [this] (const SlotConfig & slot) { return slot.slot == kHardSlot || slot.slot == kSoundSlot || (slot.slot == kDiskSlot && !options.hasDiskCard); });

        switch (options.medium)
        {
            case Medium::Serial:
            case Medium::Modem:
                ConfigureSerialCard (config, options.port, options.start == Start::Typed || options.start == Start::Powered, options.hasOtherCard);
                break;

            case Medium::Cassette:
                std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot != kDiskSlot; });
                break;

            case Medium::Network:
                ConfigureUthernet (config, options.uthernetSlot);
                services.hostNetwork = &network;
                break;
        }
    }

    static void  ConfigureUthernet (MachineConfig & config, int inSlot)
    {
        std::erase_if (config.slots, [inSlot] (const SlotConfig & slot) { return slot.slot == inSlot && slot.device != kUthernetDevice; });

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kUthernetDevice)
            {
                slot.slot    = inSlot;
                slot.enabled = true;
            }
        }
    }

    //  The Super Serial Card in `inSlot`, and with the firmware and `hasOther`, a
    //  second one in slot 7.
    static void  ConfigureSerialCard (MachineConfig & config, int inSlot, bool hasFirmware, bool hasOther)
    {
        SlotConfig  other;



        std::erase_if (config.slots, [inSlot] (const SlotConfig & slot) { return slot.slot == inSlot && slot.device != kpszSuperSerialCardDevice; });

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot    = inSlot;
                slot.enabled = true;
                slot.ports.clear();

                if (hasFirmware)
                {
                    slot.switchesSw1    = SscFirmware::kCommunicationsSw1;
                    slot.switchesSw2    = SscFirmware::kShippedSw2;
                    slot.firmwarePath   = SscFirmware::RequirePath();
                    slot.firmwareStatus = SlotFirmwareStatus::Present;
                    other               = slot;
                    other.slot          = hasOther ? kOtherSlot : 0;
                }
            }
        }

        if (other.slot != 0)
        {
            config.slots.insert (config.slots.begin(), other);
        }
    }

    //  The machine with its 3.5-inch drives, on its disk port or on a card,
    //  and with the Super Serial Card's firmware when IN#2 runs it.
    std::unique_ptr<TestMachine>  MakeMachine()
    {
        std::vector<PortConfig>       drives;
        std::vector<PortConfig>       ports;
        std::unique_ptr<TestMachine>  made;
        auto                          configure = [this] (MachineConfig & config, MachineBuildServices & services) { ConfigureCards (config, services); };



        //  A //c Plus boots its internal drive.
        if (IsIIcPlus() && !options.volumes.empty() && options.start != Start::Powered)
        {
            std::ranges::copy (kBootSector, options.volumes.front().begin());
        }

        for (const std::vector<Byte> & volume : options.volumes)
        {
            PortConfig  drive;

            volumePaths.push_back (MakeVolumePath());
            AddVolume (volumePaths.back(), volume);

            drive.device = IsIIcPlus() && drives.empty() ? kpszApple35DriveDevice : options.device35;
            drive.image  = volumePaths.back();
            drives.push_back (drive);
        }

        if (drives.empty())
        {
            made = std::make_unique<TestMachine> (options.machineId, TestMachine::Slots::AsShipped, configure);
        }
        else if (IsDiskPortOnly())
        {
            ports = MakeDiskPort (drives);
            made  = std::make_unique<TestMachine> (options.machineId, ports, machineIo);
        }
        else
        {
            const char  * card = options.device35 == kpszApple35DriveDevice ? kpszApple35CardDevice : kpszLironCardDevice;

            made = std::make_unique<TestMachine> (options.machineId, TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kUniDiskSlot, card, drives } }, machineIo, configure);
        }

        return made;
    }

    //  A //c's or a //c Plus's ports with the 3.5-inch drives. A //c Plus with
    //  only its internal one has a Disk IIc on its disk port.
    std::vector<PortConfig>  MakeDiskPort (std::vector<PortConfig> drives)
    {
        std::vector<PortConfig>  ports;
        PortConfig               diskIIc;
        PortConfig               diskPort;



        if (IsIIcPlus())
        {
            ports.push_back (drives.front());
            ports.back().name = "internal";
            drives.erase (drives.begin());
        }

        if (drives.empty())
        {
            diskIIc.device = kpszDiskIicDevice;
            drives.push_back (diskIIc);
        }

        diskPort.name = "disk";
        diskPort.chain.resize (drives.size());

        for (size_t i = 0; i < drives.size(); i++)
        {
            diskPort.chain[i].device = drives[i].device;
            diskPort.chain[i].image  = drives[i].image;
        }

        ports.push_back (diskPort);
        return ports;
    }
};
