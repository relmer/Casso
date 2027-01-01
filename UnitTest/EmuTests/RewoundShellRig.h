#pragma once

#include "Pch.h"

#include "Core/AppMessages.h"
#include "Core/MachineCards.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Shell/EmulatorShell.h"
#include "Shell/FloppyMedium.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/ShellDebugger.h"
#include "HResultAssert.h"
#include "resource.h"





namespace RewoundShellRig
{
    using Microsoft::VisualStudio::CppUnitTestFramework::Assert;


    constexpr Byte      kFirstMark   = 0x21;
    constexpr Byte      kSecondMark  = 0x42;
    constexpr Byte      kWrittenMark = 0x63;
    constexpr Byte      kLaterMark   = 0x74;
    constexpr int       kFrames      = 12;


    enum class Drive
    {
        Floppy525,
        HardDisk,
        Floppy35,
        Woz35,
    };





    //  A file's time is later after each write, as on a real drive.
    struct TimedDiskFileIo : public FakeDiskFileIo
    {
        int64_t      now    = 1000;
        bool         isFull = false;    // every write fails, as with a full drive
        std::string  lockedPath;        // writes to this file fail and don't change it, as when another program has it open



        HRESULT Touch (const std::string & path, HRESULT hr)
        {
            if (SUCCEEDED (hr))
            {
                stamps[path].modifiedUnix = ++now;
            }

            return hr;
        }


        HRESULT WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) override
        {
            failNextWrite = isFull;
            return (path == lockedPath) ? HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION) : Touch (path, FakeDiskFileIo::WriteAllBytes (path, bytes));
        }


        HRESULT WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override
        {
            failNextWrite = isFull || path == lockedPath;
            return Touch (path, FakeDiskFileIo::WriteAt (path, offset, bytes));
        }


        HRESULT ReplaceAtomically (const std::string & tempPath, const std::string & targetPath) override
        {
            failNextReplace = targetPath == lockedPath;
            return Touch (targetPath, FakeDiskFileIo::ReplaceAtomically (tempPath, targetPath));
        }
    };


    struct RigShell : public EmulatorShell
    {
        using EmulatorShell::GetInspectorHostForTest;
        using EmulatorShell::HasPendingCommandsForTest;
        using EmulatorShell::m_inspectorEditsFn;
        using EmulatorShell::m_inspectorEnableFn;
        using EmulatorShell::PublishInspectorWhilePaused;
        using EmulatorShell::RequestExitForTest;
        using EmulatorShell::SetMainWindowForTest;

        //  For the menu's load command, in place of a state file.
        std::vector<Byte>  state;
        HRESULT            hrCommand     = E_PENDING;

        int                settingsSaves = 0;



        //  In place of the machine's settings file.
        void SaveMachineSettings (const std::function<void (SettingsPanelState &)> &) override
        {
            settingsSaves++;
        }


        void LoadMachineState (const std::filesystem::path &) override
        {
            MachineStateError               error;
            std::vector<MachineCardChange>  changes;



            hrCommand = LoadMachineStateBytes (state, error, changes);
        }


        //  The saves a switch makes before it replaces the machine. The rest
        //  reads the machine's config from a file.
        HRESULT SwitchMachine (const std::wstring &) override
        {
            hrCommand = SaveBeforeSwitch (true);
            return hrCommand;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Rig
    //
    //  A shell over an Enhanced //e that runs a loop with history on. It has a
    //  disk of `kind` in a drive, on a file in memory, and a second file. Every
    //  byte of a file made here is its mark.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct Rig
    {
        static constexpr Word      kStart        = 0x0800;
        static constexpr uint64_t  kFrameCycles  = 17'030;
        static constexpr int       kBudgetMb     = 16;
        static constexpr int       kFloppy525Bay = 6;
        static constexpr int       kFloppy35Slot = 5;
        static constexpr int       kHardDiskSlot = 7;
        static constexpr size_t    kHardDisk     = 4096 * BlockDeviceMedia::kBlockBytes;

        Drive                       kind;
        TimedDiskFileIo             io;
        std::unique_ptr<RigShell>   shell    = std::make_unique<RigShell>();
        MachineBuildServices        services;
        MachineBuilder              builder  { shell->GetMachine(), services };



        //  With `files`, those are the files, as for a Casso started later.
        explicit Rig (Drive theKind, const TimedDiskFileIo * files = nullptr, const std::vector<SlotConfig> & extraCards = {}) : kind (theKind)
        {
            MachineHost    & machine = shell->GetMachine();
            MachineConfig    config;



            SetFile (GetPath (0), kFirstMark);
            SetFile (GetPath (1), kSecondMark);

            if (files != nullptr)
            {
                io.files  = files->files;
                io.stamps = files->stamps;
                io.now    = files->now;
            }

            LoadConfig (config);
            config.slots.insert (config.slots.end(), extraCards.begin(), extraCards.end());

            machine.GetStorage().SetBlockMediaFileIo (&io);
            machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
            machine.SetVideoTiming        (std::make_unique<VideoTiming>());
            machine.SetCurrentMachineName (L"Apple2eEnhanced");
            machine.GetConfig() = config;

            AssertSucceeded (builder.Build (config), L"the shell's machine builds");

            machine.PowerCycle();
            shell->GetDebugger().PrepareFramebuffers();

            PutStoreOnFiles();

            if (kind == Drive::Floppy525)
            {
                AssertSucceeded (GetStore().Mount (kFloppy525Bay, 0, GetPath (0)), L"Mount");
            }

            StartHistory();
        }


        void LoadConfig (MachineConfig & outConfig)
        {
            TestMachine::LoadConfig ("Apple2eEnhanced", outConfig);

            std::erase_if (outConfig.slots, [] (const SlotConfig & entry) { return entry.slot != kFloppy525Bay; });

            outConfig.slots.push_back (MakeCard (kHardDiskSlot, kpszAppleScsiCardDevice, kpszHd20scDevice,    kind == Drive::HardDisk ? GetPath (0) : std::string()));
            outConfig.slots.push_back (MakeCard (kFloppy35Slot, kpszLironCardDevice,     kpszUniDisk35Device, IsFloppy35()            ? GetPath (0) : std::string()));
        }


        void PutStoreOnFiles()
        {
            GetStore().SetImageReader ([this] (const std::string & path, std::vector<Byte> & bytes) { return io.ReadAllBytes (path, bytes); });
            GetStore().SetFileIo      (&io);
            GetStore().SetFlushSink   ([this] (const std::string & path, const std::vector<Byte> & bytes) { return io.WriteAllBytes (path, bytes); });

            GetStore().SetIdentityReader ([this] (const std::string & path)
            {
                ImageIdentity  identity;
                HRESULT        hr       = io.Stat (path, identity.stamp);



                identity.recorded = SUCCEEDED (hr);
                return identity;
            });
        }


        //  A loop with no soft switch in it, and history on.
        void StartHistory()
        {
            static constexpr Byte  kLoop[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

            MachineHost          & machine = shell->GetMachine();
            EmulatorCommand        options;



            for (size_t i = 0; i < sizeof (kLoop); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
            }

            machine.GetCpu()->SetPC (kStart);

            options.id   = IDM_DEBUG_REVERSE_OPTIONS;
            options.call = [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); };
            shell->DispatchCpuCommand (options);
        }


        bool              IsFloppy35  () const  { return kind == Drive::Floppy35 || kind == Drive::Woz35; }
        DiskImageStore  & GetStore    ()        { return shell->GetMachine().GetDiskStore(); }
        MachineStorage  & GetStorage  ()        { return shell->GetMachine().GetStorage(); }
        ShellHistory    & GetHistory  ()        { return shell->GetDebugger().GetHistory(); }
        uint64_t          GetPosition ()        { return shell->GetMachine().GetRunner().GetPosition(); }


        //  The shell's history has no access that isn't const, and a damaged
        //  keyframe can't be made without it.
        KeyframeStore & GetKeyframes()
        {
            return const_cast<ReverseHost *> (GetHistory().GetReverseHost())->GetController().GetKeyframes();
        }


        //  Changes the first keyframe after `position` and drops the ones after
        //  it. One that is cut short doesn't load. Any other one loads, and a
        //  replay that gets to it doesn't match it.
        void DamageKeyframeAfter (uint64_t position, bool isCutShort)
        {
            KeyframeStore      & store = GetKeyframes();
            KeyframeInfo         info;
            std::vector<Byte>    state;
            size_t               index = 0;



            AssertSucceeded (store.WaitForPending(), L"WaitForPending");

            while (index < store.GetArena().GetCount() && store.GetArena().GetInfo (index).position <= position)
            {
                index++;
            }

            Assert::IsTrue (index > 0 && index < store.GetArena().GetCount(), L"a keyframe after the position, and one before it");

            info = store.GetArena().GetInfo (index);
            AssertSucceeded (store.Restore (index, state), L"Restore");

            if (isCutShort)
            {
                state.resize (state.size() / 2);
            }
            else
            {
                state[state.size() / 4] ^= 0x5A;
            }

            AssertSucceeded (store.DropAfterPosition (info.position - 1), L"DropAfterPosition");
            AssertSucceeded (store.Add (info.position, info.cycle, info.journalIndex, state), L"Add");
        }


        //  Damages every stored keyframe, so a cut fails when it reads one again.
        void DamageEveryKeyframe()
        {
            KeyframeStore  & store = GetKeyframes();



            AssertSucceeded (store.WaitForPending(), L"WaitForPending");

            for (size_t i = 0; i < store.GetArena().GetCount(); i++)
            {
                KeyframeCodec::Packed  packed = store.GetArena().GetPacked (i);

                memset (const_cast<Byte *> (packed.data), 0xFF, packed.packedBytes);
            }
        }


        std::string GetPath (int index) const
        {
            static constexpr const char  * s_kExtensions[] = { ".dsk", ".hdv", ".po", ".woz" };



            return std::format ("C:\\Disks\\Disk {}{}", index + 1, s_kExtensions[(size_t) kind]);
        }


        void SetFile (const std::string & path, Byte mark)
        {
            size_t             size  = (kind == Drive::HardDisk)  ? kHardDisk
                                     : (kind == Drive::Floppy525) ? (size_t) NibbleFormat::kImageByteSize
                                                                  : Sony35TestDrive::kDiskBytes;
            std::vector<Byte>  bytes (size, mark);



            if (kind == Drive::Woz35)
            {
                bytes = Woz35Builder::Build (bytes);
            }

            io.stamps[path] = FileStamp { bytes.size(), mark };
            io.files[path]  = std::move (bytes);
        }


        ISavedImageDrive & GetImageDrive()
        {
            ISavedImageDrive  * drive = GetStorage().FindImageDrive (kind == Drive::HardDisk, kind == Drive::HardDisk ? kHardDiskSlot : kFloppy35Slot, 0);



            Assert::IsNotNull (drive);
            return *drive;
        }


        BlockDeviceMedia  & GetMedia () { return dynamic_cast<BlockDeviceMedia &> (GetImageDrive()); }
        Sony35Drive       & GetSony  () { return dynamic_cast<Sony35Drive &> (GetImageDrive()); }


        std::string GetDrivePath()
        {
            return (kind == Drive::Floppy525) ? GetStore().GetSourcePath (kFloppy525Bay, 0) : GetImageDrive().GetImagePath();
        }


        //  The first byte of the disk in the drive.
        Byte ReadDisk()
        {
            std::vector<Byte>  bytes (BlockDeviceMedia::kBlockBytes, 0);



            if (IsFloppy35())
            {
                return Sony35TestDrive::ReadMark (GetSony());
            }

            if (kind == Drive::Floppy525)
            {
                AssertSucceeded (GetStore().GetImage (kFloppy525Bay, 0)->Serialize (bytes), L"Serialize");
            }
            else
            {
                AssertSucceeded (GetMedia().ReadBlock (0, bytes), L"ReadBlock");
            }

            return bytes.at (0);
        }


        //  The byte ReadDisk returns, of the disk in a file.
        Byte ReadFile (const std::string & path)
        {
            Sony35Drive     drive (0);
            FakeDiskFileIo  copy;
            std::wstring    error;



            if (!IsFloppy35())
            {
                return io.files.at (path).at (0);
            }

            copy.files[path]  = io.files.at (path);
            copy.stamps[path] = io.stamps.at (path);

            AssertSucceeded (drive.Insert (copy, path, {}, error), L"Insert");
            return Sony35TestDrive::ReadMark (drive);
        }


        //  The guest's write to the disk in the drive, between two instructions,
        //  which history has in a boundary keyframe.
        void Write (Byte mark, bool isSaved = true)
        {
            WriteUnrecorded (mark, isSaved);
            GetStore().NotifyMediaChanged();
        }


        //  A write with nothing in the history for it, so a replay doesn't have
        //  it.
        void WriteUnrecorded (Byte mark, bool isSaved = true)
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, mark);



            if (IsFloppy35())
            {
                Sony35TestDrive::WriteTrack (GetSony(), mark, isSaved);
            }
            else if (kind == Drive::HardDisk)
            {
                AssertSucceeded (GetMedia().WriteBlock (0, block), L"WriteBlock");
            }
            else
            {
                WriteTrack525 (mark);
            }

            if (isSaved)
            {
                Flush();
            }
        }


        void WriteTrack525 (Byte mark)
        {
            DiskImage    written;
            DiskImage  * image   = GetStore().GetImage (kFloppy525Bay, 0);



            AssertSucceeded (Nibblizer::NibblizeDsk (std::vector<Byte> (NibbleFormat::kImageByteSize, mark), written), L"NibblizeDsk");
            Assert::AreEqual (written.GetTrackBitCount (0), image->GetTrackBitCount (0));

            for (size_t bit = 0; bit < written.GetTrackBitCount (0); bit++)
            {
                image->WriteBit (0, bit, written.ReadBit (0, bit));
            }
        }


        //  The flush when a drive's motor stops or a command ends.
        void Flush()
        {
            HRESULT  hr = (kind == Drive::Floppy525) ? GetStore().GetFlusher().FlushAllUnlessHeld() : GetImageDrive().Flush();



            AssertSucceeded (hr, L"Flush");
        }


        //  Another file put in the drive.
        void Insert (const std::string & path)
        {
            HRESULT         hr = S_OK;
            MountDiagnosis  diagnosis;
            std::wstring    error;



            if (kind == Drive::HardDisk)
            {
                hr = GetStorage().AttachHardDisk (kHardDiskSlot, 0, path, error);
            }
            else if (IsFloppy35())
            {
                hr = GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, kFloppy35Slot, 0, path, diagnosis, error);
            }
            else
            {
                hr = GetStorage().InsertFloppy (FloppyMedium::FiveQuarterInch, kFloppy525Bay, 0, path, diagnosis, error);
            }

            AssertSucceeded  (hr, error.c_str());
            Assert::AreEqual (path, GetDrivePath());
        }


        void Eject()
        {
            if (kind == Drive::Floppy525)
            {
                GetStore().Eject (kFloppy525Bay, 0);
            }
            else
            {
                AssertSucceeded (GetStorage().EjectFloppy35 (kFloppy35Slot, 0), L"EjectFloppy35");
            }
        }


        void Run (int frames = kFrames)
        {
            for (int i = 0; i < frames; i++)
            {
                GetHistory().RecordFrame();
                shell->GetMachine().GetRunner().RunCycles (kFrameCycles);
            }
        }


        void Seek (uint64_t position)
        {
            GetHistory().RunCommand (ReverseCommand::Seek, position);
            Assert::AreEqual (position, GetPosition(), (L"the seek went there. Cut: " + TextEncoding::Utf8ToWide (GetHistory().GetReverseHost()->GetController().GetSeeker().GetLastDivergence())).c_str());
        }


        //  The machine goes on from its point in history, as after a yes to the
        //  question about the history after it.
        void GoOn()
        {
            Assert::IsTrue  (GetHistory().IsBehindLive());
            AssertSucceeded (shell->GetDebugger().DivergeHistory(), L"DivergeHistory");
            Assert::IsFalse (GetHistory().IsBehindLive());
        }


        void Dispatch (WORD id, const std::string & payload = std::string())
        {
            EmulatorCommand  command;



            command.id      = id;
            command.payload = payload;
            shell->DispatchCpuCommand (command);
        }


        std::vector<Byte> BuildState()
        {
            std::vector<Byte>  bytes;
            MachineStateError  error;



            AssertSucceeded (MachineStateFile::Build (shell->GetMachine(), bytes, error), L"Build");
            return bytes;
        }


        HRESULT Load (const std::vector<Byte> & state, MachineStateError & outError)
        {
            std::vector<MachineCardChange>  changes;



            return shell->LoadMachineStateBytes (state, outError, changes);
        }


        static SlotConfig MakeCard (int slotNumber, const char * device, const char * drive, const std::string & image)
        {
            const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (device);
            SlotConfig             slot;
            PortConfig             port;



            Assert::IsNotNull (spec);

            port.device   = drive;
            port.image    = image;
            slot.slot     = slotNumber;
            slot.device   = device;
            slot.ports    = { port };
            slot.firmware = spec->defaultFirmware;

            TestMachine::ResolveCard ("Apple2eEnhanced", slot);
            return slot;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  NoticeWindow
    //
    //  A message-only window that the shell posts its notices to.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct NoticeWindow
    {
        RigShell  & shell;
        HWND        window = CreateWindowExW (0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);



        explicit NoticeWindow (RigShell & theShell) : shell (theShell)
        {
            Assert::IsNotNull (window);
            shell.SetMainWindowForTest (window);
        }


        ~NoticeWindow()
        {
            (void) TakeNotices();
            shell.SetMainWindowForTest (nullptr);
            DestroyWindow (window);
        }


        NoticeWindow             (const NoticeWindow &) = delete;
        NoticeWindow & operator= (const NoticeWindow &) = delete;


        std::vector<std::wstring> TakeNotices()
        {
            static constexpr UINT      kNotice = (UINT) AppMessage::ShellShowNotice;
            MSG                        message = {};
            std::vector<std::wstring>  notices;



            while (PeekMessageW (&message, window, kNotice, kNotice, PM_REMOVE))
            {
                std::unique_ptr<std::wstring>  text (reinterpret_cast<std::wstring *> (message.lParam));

                notices.push_back (*text);
            }

            return notices;
        }
    };
}
