#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/SscFirmware.h"
#include "../EmuTests/TextScreenScraper.h"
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
#include "InMemoryCassoLinkFolder.h"
#include "VirtualTimeLine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VirtualTimeRig
//
//  A CassoLink session, as Casso Explorer runs it, on a VirtualTimeLine to an
//  emulated Apple: a //c or a //c Plus on its port 2, or a ][, a ][ plus, a
//  //e, or an enhanced //e with a Super Serial Card in slot 2. The Apple runs
//  the shim, and the program is put in its memory and started, as the shim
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
    static constexpr uint64_t  kKeyCycles   = 100'000;
    static constexpr Word      kBasicCold   = 0xE000;

    //  An area of memory only a krunch writes to (MemoryMap.md).
    static constexpr Word  kOverlayFirst = 0x4400;
    static constexpr Word  kOverlayEnd   = 0x4700;

    //  One page to load, and JMP kBootAddress.
    static constexpr Byte  kBootSector[] = { 0x01, 0x4C, 0x01, 0x08 };

    static constexpr const char *  kFolder     = "C:\\Box";
    static constexpr const char *  kDiskImage  = "C:\\Box\\disk.dsk";

    //  How the program gets onto the Apple.
    enum class Start
    {
        InMemory,   // put in memory by the rig, with the shim
        Load,       // sent by the session to the shim, which the rig puts in memory
        Typed,      // sent by the session's bootstrap, typed at BASIC's prompt
    };

    struct Options
    {
        std::string                     machineId;
        std::vector<Byte>               disk;                              // drive 1's
        std::vector<Byte>               disk2;                             // drive 2's, which is empty without one
        std::vector<std::vector<Byte>>  volumes;                           // with one, the machine is reset, and a //c Plus's first disk gets kBootSector
        std::string                     device35   = kpszUniDisk35Device;  // the 3.5-inch drives, but for a //c Plus's internal one
        double                          loadSpeed  = 1.0;                  // the Apple's speed until the link is ready
        bool                            skipsPolls = true;                 // VirtualTimeLine::SetSkipsPolls
        Start                           start      = Start::InMemory;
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
        FullSendProtectionChoices                    protection;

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

        FullSendProtectionChoices  GetFullSendProtection() override { return protection; }

        size_t  CountLines (size_t from, const std::string & start) const
        {
            return (size_t) std::count_if (lines.begin() + (ptrdiff_t) (std::min) (from, lines.size()), lines.end(), [&start] (const std::string & text) { return text.starts_with (start); });
        }
    };

    Options                              options;
    std::vector<std::string>             volumePaths;
    FakeDiskFileIo                       machineIo;
    std::unique_ptr<TestMachine>         owned;
    TestMachine                        & machine;
    VirtualTimeLine                      line;
    Streams                              streams;
    InMemoryCassoLinkFolder              folder;
    FakeDiskFileIo                       fileIo;
    Sink                                 sink;
    std::unique_ptr<CassoLinkSession>    session;
    std::shared_ptr<LinkOperation>       bootstrap;           // with Start::Typed
    bool                                 isReady = false;     // the program loaded, and the session connected to it

    explicit VirtualTimeRig (Options withOptions) : options (std::move (withOptions)), owned (MakeMachine()), machine (*owned), line (*owned)
    {
        CassoLinkSettings  settings;



        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();

        if (!options.volumes.empty() && options.start != Start::Typed)
        {
            BootOnce();
        }

        MountDisks();

        if (options.start == Start::Typed)
        {
            TypeInputSlot();
        }
        else
        {
            StartShim();
        }

        if (options.start == Start::InMemory)
        {
            PutProgramInMemory();
        }

        streams.line = &line;
        sink.line    = &line;
        line.SetSpeed (options.loadSpeed);
        line.SetSkipsPolls (options.skipsPolls && !IsIIcPlus());   // a poll takes less time at the //c Plus's fast speed

        settings.name      = "Rig";
        settings.transport = LinkTransport::Serial;
        settings.port      = "COM9";
        session            = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);

        if (options.start == Start::Typed)
        {
            AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));
        }
        else
        {
            AssertSucceeded (session->Start (settings), L"the session starts");
        }

        isReady = line.RunUntil ([this] () { return session->GetState() == LinkState::Ready && (bootstrap == nullptr || IsDone (bootstrap)); }, kConnectMs);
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
        Sony35Drive  * drive   = machine.FindFloppy35 (hasCard ? kUniDiskSlot : 0, (int) index);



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
    //  A path for the volume that no other rig has, as an image can be in the
    //  drive of only one machine at a time.
    static std::string  MakeVolumePath()
    {
        static std::atomic<int>  s_count = 0;



        return std::format ("C:\\Disks\\volume{}.po", ++s_count);
    }

    static Byte  GetOverlayByte (Word at) { return (Byte) ((at * 7) ^ 0x5A); }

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

    void  StartShim()
    {
        std::vector<Byte>  shim;
        Word               at = LinkProgram::kShimAddress;



        AssertSucceeded (LinkProgram::BuildShim (kBaud, shim));

        for (Byte b : shim)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kShimAddress);
    }

    //  BASIC's prompt with no disk booted, and IN#2 typed there, with Ctrl-A
    //  14B after it on a //c's port. The original ][, whose ROM stops at the
    //  monitor, gets BASIC's cold start, and the others Control-Reset while
    //  the drive is on.
    void  TypeInputSlot()
    {
        char  prompt = options.machineId == "Apple2" ? '>' : ']';



        machine.RunCycles (machine.GetConfig().clockSpeed);

        if (options.machineId == "Apple2")
        {
            machine.GetCpu()->SetPC (kBasicCold);
        }
        else
        {
            machine.SoftReset();
        }

        RunMachineUntil ([this, prompt] () { return IsAtPrompt (prompt); }, kPromptLimit, "BASIC's prompt");
        machine.RunCycles (kKeyCycles);
        Type (IsDiskPortOnly() ? "IN#2\r\x01" "14B" : "IN#2\r");
    }

    void  RunMachineUntil (const std::function<bool()> & isMet, uint64_t limit, const char * what)
    {
        bool  isDone = isMet();



        for (uint64_t spent = 0; !isDone && spent < limit; spent += kKeyPoll)
        {
            machine.RunCycles (kKeyPoll);
            isDone = isMet();
        }

        Assert::IsTrue (isDone, TextEncoding::NarrowToWide (options.machineId + ": " + what + GetScreen()).c_str());
    }

    //  Whether the last row with text on it is BASIC's prompt.
    bool  IsAtPrompt (char prompt)
    {
        std::string  last;



        for (const std::string & row : GetRows())
        {
            last = row.find_first_not_of (' ') == std::string::npos ? last : row;
        }

        return !last.empty() && last[0] == prompt;
    }

    void  Type (const std::string & text)
    {
        for (char key : text)
        {
            Press ((Byte) key);
            RunMachineUntil ([this] () { return machine.GetRefs().keyboard->IsStrobeClear(); }, kKeyLimit, "the key is read");
            machine.RunCycles (kKeyCycles);
        }
    }

    //  The shim run until its Ready is sent, and then the program at its
    //  address and started.
    void  PutProgramInMemory()
    {
        static constexpr uint64_t  kSlice = 20'000;
        static constexpr uint64_t  kLimit = 5'000'000;

        std::vector<Byte>  program;
        std::string        errors;
        size_t             sent = 0;
        Word               at   = LinkProgram::kProgramAddress;



        for (uint64_t spent = 0; spent < kLimit && (sent == 0 || line.GetReadableCount() != sent); spent += kSlice)
        {
            sent = line.GetReadableCount();
            machine.RunCycles (kSlice);
        }

        Assert::IsTrue (sent != 0, L"the shim sends its Ready");
        line.DropReceived();

        AssertSucceeded (LinkProgram::AssembleProgram (program, errors));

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
            machine.RunCycles (kResetSlice);
        }

        Assert::AreEqual ((int) kBootAddress, (int) machine.GetCpu()->GetPC(), L"the disk in drive 1 boots");
    }

    //  The Super Serial Card in slot 2, and no hard disk or sound card. The
    //  program doesn't use a sound card, and its timers are slow to emulate.
    static void  ConfigureSerialCard (MachineConfig & config, bool hasFirmware)
    {
        SlotConfig  other;



        std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kHardSlot || slot.slot == kSoundSlot; });

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot    = VirtualTimeLine::kPort;
                slot.enabled = true;
                slot.ports.clear();

                if (hasFirmware)
                {
                    slot.switchesSw1    = SscFirmware::kCommunicationsSw1;
                    slot.switchesSw2    = SscFirmware::kShippedSw2;
                    slot.firmwarePath   = SscFirmware::RequirePath();
                    slot.firmwareStatus = SlotFirmwareStatus::Present;
                    other               = slot;
                    other.slot          = kOtherSlot;
                }
            }
        }

        //  Ahead of the line's card, whose 6551 the line takes as the last one.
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
        bool                          isTyped   = options.start == Start::Typed;
        auto                          configure = [isTyped] (MachineConfig & config, MachineBuildServices &) { ConfigureSerialCard (config, isTyped); };



        //  A //c Plus boots its internal drive.
        if (IsIIcPlus() && !options.volumes.empty())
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
