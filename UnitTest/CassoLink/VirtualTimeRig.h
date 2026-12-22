#pragma once

#include "Pch.h"

#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStreamFactory.h"
#include "InMemoryCassoLinkFolder.h"
#include "VirtualTimeLine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VirtualTimeRig
//
//  A CassoLink session, as Casso Explorer runs it, on a VirtualTimeLine to an
//  emulated Apple: a //c or a //c Plus on its port 2, or an enhanced //e with
//  a Super Serial Card in slot 2. The Apple runs the shim, and the session
//  loads the program into it. The 5.25-inch disk is in drive 1, and `volume`,
//  when there is one, in a UniDisk 3.5, or in the internal drive of a //c
//  Plus, which must have one. The delays, the faults, and the speed start
//  once the program is loaded, unless the speed is in the options.
//
//  The session's thread runs only inside Await, WaitForLine, and RunFor, so
//  the test reads the sink, the disks, and the machine between them.
//
////////////////////////////////////////////////////////////////////////////////

struct VirtualTimeRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr DWORD     kBaud        = 115200;
    static constexpr int       kDiskSlot    = 6;
    static constexpr int       kUniDiskSlot = 5;
    static constexpr int       kHardSlot    = 7;
    static constexpr uint64_t  kResetCycles = 20'000'000;
    static constexpr uint64_t  kResetSlice  = 10'000;
    static constexpr Word      kBootAddress = 0x0801;
    static constexpr uint64_t  kConnectMs   = 60 * 1000;
    static constexpr uint64_t  kOperationMs = 10 * 60 * 1000;

    //  One page to load, and JMP kBootAddress.
    static constexpr Byte  kBootSector[] = { 0x01, 0x4C, 0x01, 0x08 };

    static constexpr const char *  kFolder     = "C:\\Box";
    static constexpr const char *  kDiskImage  = "C:\\Box\\disk.dsk";
    static constexpr const char *  kVolumePath = "C:\\Disks\\volume.po";

    struct Options
    {
        std::string        machineId;
        std::vector<Byte>  disk;
        std::vector<Byte>  volume;              // with one, kBootSector is put at the start of `disk`
        double             loadSpeed  = 1.0;    // the Apple's speed while the program loads
        bool               skipsPolls = true;   // VirtualTimeLine::SetSkipsPolls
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

        VirtualTimeLine  * line = nullptr;

        HRESULT   ListComPorts (std::vector<std::wstring> & outPorts) override                            { outPorts = { L"COM9" }; return S_OK; }
        HRESULT   ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override         { return E_NOTIMPL; }
        HRESULT   ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override   { return E_NOTIMPL; }
        uint64_t  GetTickMs    () override                                                                { return line->GetTickMs(); }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  shared = std::make_unique<Shared>();



            shared->line = line;
            outStream    = std::move (shared);
            return S_OK;
        }

        //  The line's clock moved forward, with the lock free for the test's
        //  thread to queue an operation.
        void  WaitIdle (std::condition_variable_any &, std::unique_lock<std::mutex> & lock, std::stop_token, DWORD ms, const std::function<bool ()> & isReady) override
        {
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
        std::vector<LinkState>                       states;
        std::vector<std::shared_ptr<LinkOperation>>  done;
        std::vector<std::shared_ptr<LinkOperation>>  queued;
        std::vector<std::string>                     lines;
        std::vector<uint64_t>                        times;
        std::string                                  throughput;
        VirtualTimeLine                            * line = nullptr;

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

        size_t  CountLines (size_t from, const std::string & start) const
        {
            return (size_t) std::count_if (lines.begin() + (ptrdiff_t) (std::min) (from, lines.size()), lines.end(), [&start] (const std::string & text) { return text.starts_with (start); });
        }
    };

    Options                            options;
    FakeDiskFileIo                     machineIo;
    std::unique_ptr<TestMachine>       owned;
    TestMachine                      & machine;
    VirtualTimeLine                    line;
    Streams                            streams;
    InMemoryCassoLinkFolder            folder;
    FakeDiskFileIo                     fileIo;
    Sink                               sink;
    std::unique_ptr<CassoLinkSession>  session;
    bool                               isReady = false;   // the program loaded, and the session connected to it

    explicit VirtualTimeRig (Options withOptions) : options (std::move (withOptions)), owned (MakeMachine()), machine (*owned), line (*owned)
    {
        std::vector<Byte>  shim;
        CassoLinkSettings  settings;
        Word               at = LinkProgram::kShimAddress;



        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();

        if (!options.volume.empty())
        {
            std::ranges::copy (kBootSector, options.disk.begin());
        }

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, options.disk));

        if (!options.volume.empty())
        {
            RunReset();
        }

        AssertSucceeded (LinkProgram::BuildShim (kBaud, shim));

        for (Byte b : shim)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kShimAddress);

        streams.line = &line;
        sink.line    = &line;
        line.SetSpeed (options.loadSpeed);
        line.SetSkipsPolls (options.skipsPolls);

        settings.name      = "Rig";
        settings.transport = LinkTransport::Serial;
        settings.port      = "COM9";
        session            = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);

        AssertSucceeded (session->Start (settings));
        isReady = line.RunUntil ([this] () { return session->GetState() == LinkState::Ready; }, kConnectMs);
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
        bool  isDone = line.RunUntil ([this, operation] () { return std::ranges::find (sink.done, operation) != sink.done.end(); }, kOperationMs);



        RunFor (gapMs);

        return isDone && SUCCEEDED (operation->result);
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

    void  Press (Byte key) { machine.GetRefs().keyboard->PressKey (key); }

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

    //  The machine's disk in drive 1 as it is, in DOS order.
    std::vector<Byte>  ReadMachineDisk()
    {
        std::vector<Byte>  file;



        AssertSucceeded (machine.GetDiskStore().GetImage (kDiskSlot, 0)->Serialize (file));
        return file;
    }

private:
    //  The firmware's reset, without which a 3.5-inch drive isn't found, and
    //  its boot from drive 1. The boot sector is a jump to itself.
    void  RunReset()
    {
        uint64_t  end = machine.GetCpu()->GetTotalCycles() + kResetCycles;



        while (machine.GetCpu()->GetTotalCycles() < end && machine.GetCpu()->GetPC() != kBootAddress)
        {
            machine.RunCycles (kResetSlice);
        }

        Assert::AreEqual ((int) kBootAddress, (int) machine.GetCpu()->GetPC(), L"the disk in drive 1 boots");
    }

    std::unique_ptr<TestMachine>  MakeMachine()
    {
        std::vector<PortConfig>  ports (1);
        auto                     configure = [] (MachineConfig & config, MachineBuildServices &)
        {
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kHardSlot; });

            for (SlotConfig & slot : config.slots)
            {
                if (slot.device == kpszSuperSerialCardDevice)
                {
                    slot.slot    = VirtualTimeLine::kPort;
                    slot.enabled = true;
                    slot.ports.clear();
                }
            }
        };



        machineIo.files[kVolumePath]  = options.volume;
        machineIo.stamps[kVolumePath] = FileStamp { options.volume.size(), 1 };

        if (options.volume.empty())
        {
            return std::make_unique<TestMachine> (options.machineId, TestMachine::Slots::AsShipped, configure);
        }

        if (options.machineId == "Apple2cPlus")
        {
            ports.resize (2);
            ports[0].name   = "internal";
            ports[0].device = kpszApple35DriveDevice;
            ports[0].image  = kVolumePath;
            ports[1].name   = "disk";
            ports[1].chain.resize (1);
            ports[1].chain[0].device = kpszDiskIicDevice;

            return std::make_unique<TestMachine> (options.machineId, ports, machineIo);
        }

        if (options.machineId == "Apple2c")
        {
            ports[0].name = "disk";
            ports[0].chain.resize (1);
            ports[0].chain[0].device = kpszUniDisk35Device;
            ports[0].chain[0].image  = kVolumePath;

            return std::make_unique<TestMachine> (options.machineId, ports, machineIo);
        }

        ports[0].device = kpszUniDisk35Device;
        ports[0].image  = kVolumePath;

        return std::make_unique<TestMachine> (options.machineId, TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kUniDiskSlot, kpszLironCardDevice, ports } }, machineIo, configure);
    }
};
