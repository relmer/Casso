#include "Pch.h"

#include "Debugger/Reverse/KeyframeCodec.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/ShellHistoryRig.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/ImageChangeMonitor.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedImageLoader.h"
#include "Config/UserConfigStore.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SavedChangeHistoryTests
{
    using namespace Sony35TestDrive;

    using ShellHistoryTests::kFrameCycles;
    using ShellHistoryTests::kStart;


    static constexpr int           kDiskSlot     = 5;
    static constexpr int           kHardDiskSlot = 7;
    static constexpr size_t        kHardDisk     = 4096 * BlockDeviceMedia::kBlockBytes;
    static constexpr uint32_t      kBlock        = 5;
    static constexpr int           kBudgetMb     = 16;
    static constexpr const char  * kHardDiskPath = "C:\\Disks\\Hard Disk.hdv";
    static constexpr const char  * kFloppyPath   = "C:\\Disks\\Floppy.po";
    static constexpr const char  * kWozDiskPath  = "C:\\Disks\\Floppy.woz";
    static constexpr Byte          kFirstWrite   = 0x51;
    static constexpr Byte          kSecondWrite  = 0x52;



    //  Which drive's file another program changed.
    enum class Drive
    {
        HardDisk,
        Floppy35,
        Woz35,
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Rig
    //
    //  A shell over an enhanced //e running a loop with history on. It has a
    //  hard disk in slot 7 and a 3.5-inch disk in slot 5, on files in memory.
    //  Every block of the file has one byte value, which is also the file's
    //  modification time.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class Rig
    {
    public:
        FakeDiskFileIo                  io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder  { shell->GetMachine(), services };
        Drive                           kind     = Drive::HardDisk;



        Rig (Drive drive, Byte mark, bool isStock = false) : kind (drive)
        {
            static constexpr Byte  kLoop[] = { 0xE8, 0x4C, 0x00, 0x08 };   // INX; JMP $0800
            MachineHost          & machine = shell->GetMachine();
            MachineConfig          config;
            std::string            image   = isStock ? kpszStockImage : GetPath();
            HRESULT                hr      = S_OK;



            SetFile (mark);

            TestMachine::LoadConfig ("Apple2eEnhanced", config);

            config.slots =
            {
                MakeCard (kHardDiskSlot, kpszAppleScsiCardDevice, kpszHd20scDevice,    kind == Drive::HardDisk ? image : std::string()),
                MakeCard (kDiskSlot,     kpszLironCardDevice,     kpszUniDisk35Device, kind != Drive::HardDisk ? image : std::string()),
            };

            machine.GetStorage().SetBlockMediaFileIo (&io);
            machine.GetStorage().SetStockImageFolder ("C:\\Casso\\Disks");
            machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
            machine.SetVideoTiming        (std::make_unique<VideoTiming>());
            machine.SetCurrentMachineName (L"Apple2eEnhanced");
            machine.GetConfig() = config;

            hr = builder.Build (config);
            AssertSucceeded (hr, L"the shell's machine builds");

            machine.PowerCycle();

            for (size_t i = 0; i < sizeof (kLoop); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
            }

            machine.GetCpu()->SetPC (kStart);

            shell->GetDebugger().PrepareFramebuffers();
            shell->GetDisks().Initialize (s_config, s_fileSystem, true);

            Dispatch (IDM_DEBUG_REVERSE_OPTIONS, std::string(), [] (IDebugCommandTarget & target) { target.ApplyReverseOptions (true, kBudgetMb); });
        }



        std::string GetPath() const
        {
            return (kind == Drive::HardDisk) ? kHardDiskPath : (kind == Drive::Woz35) ? kWozDiskPath : kFloppyPath;
        }



        void SetFile (Byte mark)
        {
            size_t             size  = (kind == Drive::HardDisk) ? kHardDisk : kDiskBytes;
            std::vector<Byte>  bytes (size, mark);



            if (kind == Drive::Woz35)
            {
                bytes = Woz35Builder::Build (bytes);
            }

            io.stamps[GetPath()] = FileStamp { bytes.size(), mark };
            io.files[GetPath()]  = std::move (bytes);
        }



        ISavedImageDrive & GetDrive()
        {
            ISavedImageDrive  * drive = shell->GetMachine().GetStorage().FindImageDrive (kind == Drive::HardDisk, GetSlot(), 0);



            Assert::IsNotNull (drive);
            return *drive;
        }



        Sony35Drive & GetSony()
        {
            return *shell->GetMachine().GetStorage().FindFloppy35 (kDiskSlot, 0);
        }



        BlockDeviceMedia & GetMedia()
        {
            return shell->GetMachine().GetRefs().scsiCards[0]->GetTarget (0).GetMedia();
        }



        //  A byte of the disk in the drive: of kBlock of a hard disk, and of
        //  the first block of a 3.5-inch disk.
        Byte ReadDisk()
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, 0);



            if (kind != Drive::HardDisk)
            {
                return ReadMark (GetSony());
            }

            AssertSucceeded (GetMedia().ReadBlock (kBlock, block), L"ReadBlock");
            return block[0];
        }



        //  A write to the hard disk between two instructions, which history
        //  has in a boundary keyframe.
        void WriteHardDisk (Byte mark, bool isFlushed)
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, mark);



            AssertSucceeded (GetMedia().WriteBlock (kBlock, block), L"WriteBlock");

            if (isFlushed)
            {
                AssertSucceeded (GetMedia().Flush(), L"Flush");
            }

            shell->GetMachine().GetDiskStore().NotifyMediaChanged();
        }



        void Dispatch (WORD id, const std::string & payload, DebugCall call = nullptr)
        {
            EmulatorCommand  command;



            command.id      = id;
            command.payload = payload;
            command.call    = std::move (call);

            shell->DispatchCpuCommand (command);
        }



        //  The user's answer to the prompt about the changed file.
        void Answer (ChangeAction action)
        {
            Dispatch (IDM_DISK_RESOLVE_SAVED, std::format ("{} {} 0 {} {}", kind == Drive::HardDisk ? 1 : 0, GetSlot(), (int) action, GetPath()));
        }



        void Run (int frames)
        {
            for (int i = 0; i < frames; i++)
            {
                shell->GetHistory().RecordFrame();
                shell->GetMachine().GetRunner().RunCycles (kFrameCycles);
            }
        }



        void Reverse (ReverseCommand command, uint64_t argument = 0)
        {
            Dispatch (IDM_DEBUG_REVERSE, std::string(), [command, argument] (IDebugCommandTarget & target) { target.RunReverseCommand (command, argument); });
        }



        void Seek (uint64_t position)
        {
            Reverse (ReverseCommand::Seek, position);
            Assert::AreEqual (position, GetPosition(), L"the seek went there");
        }



        ReverseController & GetController()
        {
            return shell->GetHistory().GetReverseHost()->GetController();
        }



        const KeyframeArena & GetArena()      { return GetController().GetKeyframes().GetArena(); }
        uint64_t              GetPosition()   { return shell->GetMachine().GetRunner().GetPosition(); }
        uint64_t              GetOldest()     { return GetController().GetSeeker().GetOldestPosition(); }
        size_t                GetCutCount()   { return GetController().GetSeeker().GetCutCount(); }
        int                   GetSlot() const { return (kind == Drive::HardDisk) ? kHardDiskSlot : kDiskSlot; }



        //  Of the machine's state in a keyframe, which has no file's identity.
        uint64_t GetChecksum()
        {
            StateWriter  writer;
            HRESULT      hr = S_OK;



            writer.SetKeyframe (true);

            hr = shell->GetMachine().GetStateStream().SaveState (writer);
            AssertSucceeded (hr, L"SaveState");

            return KeyframeCodec::ComputeChecksum (writer.GetBytes().data(), writer.GetBytes().size());
        }



        //  The machine as a state file, with its history.
        std::vector<Byte> Save()
        {
            std::vector<Byte>  history;
            std::vector<Byte>  bytes;
            uint64_t           resumeAt = 0;
            MachineStateError  error;



            AssertSucceeded (shell->GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
            Assert::IsFalse (history.empty(), L"the state has history");

            AssertSucceeded (MachineStateFile::Build (shell->GetMachine(), std::vector<Byte>(), history, bytes, error), L"Build");

            return bytes;
        }



        void Load (const std::vector<Byte> & bytes)
        {
            MachineStateError     error;
            MachineStateContents  contents;



            AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");
            AssertSucceeded (shell->ApplyMachineState (contents, error), L"ApplyMachineState");
        }



        bool CanSaveHistory()
        {
            std::vector<Byte>  history;
            uint64_t           resumeAt = 0;



            AssertSucceeded (shell->GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
            return !history.empty();
        }



        //  Runs forward from the past to the live end, where every keyframe on
        //  the way is checked against the machine.
        void ReplayToLive()
        {
            uint64_t  live = GetController().GetSeeker().GetLiveEndPosition();
            size_t    cuts = GetCutCount();



            while (shell->GetHistory().IsBehindLive() && GetPosition() < live)
            {
                shell->GetMachine().GetRunner().StepOne();
            }

            Assert::AreEqual (cuts, GetCutCount(),  L"each keyframe matched");
            Assert::AreEqual (live, GetPosition(), L"at the live end");
            Assert::IsFalse  (shell->GetHistory().IsBehindLive());
        }

    private:

        static inline UserConfigStore     s_config { L"C:\\Casso\\User" };
        static inline InMemoryFileSystem  s_fileSystem;



        static SlotConfig MakeCard (int slot, const char * device, const char * drive, const std::string & image)
        {
            const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (device);
            SlotConfig             card;
            PortConfig             port;



            Assert::IsNotNull (spec);

            port.device   = drive;
            port.image    = image;
            card.slot     = slot;
            card.device   = device;
            card.ports    = { port };
            card.firmware = spec->defaultFirmware;

            TestMachine::ResolveCard ("Apple2eEnhanced", card);

            return card;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SavedChangeHistoryTests
    //
    //  A state is loaded with its history, and another program changed the
    //  file of a disk in it. History goes on through either answer to the
    //  prompt about that.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SavedChangeHistoryTests)
    {
    public:

        static constexpr int  kFramesBefore = 24;
        static constexpr int  kFramesAfter  = 24;


        //  The points in a session that has a state load, the user's answer to
        //  the prompt, and a run after it.
        struct Session
        {
            uint64_t  early     = 0;   // before the state was saved
            uint64_t  earlySum  = 0;
            uint64_t  loaded    = 0;   // where the state was loaded
            uint64_t  before    = 0;   // after the load, before the answer
            uint64_t  beforeSum = 0;
            uint64_t  end       = 0;   // after the answer
            uint64_t  endSum    = 0;
            size_t    writes    = 0;   // files in the folder before the answer
        };


        static Byte GetEarlyMark (Drive kind) { return kind == Drive::HardDisk ? kFirstWrite  : kOldMark; }
        static Byte GetSavedMark (Drive kind) { return kind == Drive::HardDisk ? kSecondWrite : kOldMark; }


        //  The state, saved by another shell. A hard disk is written twice
        //  before the save, on either side of session.early.
        static std::vector<Byte> MakeState (Drive kind, bool isFlushed, Session & session)
        {
            Rig  source (kind, kOldMark);



            source.Run (kFramesBefore / 2);

            if (kind == Drive::HardDisk)
            {
                source.WriteHardDisk (kFirstWrite, isFlushed);
            }

            source.Run (kFramesBefore / 2);
            session.early    = source.GetPosition();
            session.earlySum = source.GetChecksum();
            source.Run (1);

            if (kind == Drive::HardDisk)
            {
                source.WriteHardDisk (kSecondWrite, isFlushed);
            }

            source.Run (kFramesBefore);

            return source.Save();
        }


        //  Loads the state with the file changed, and runs on to the answer.
        static void LoadState (Rig & rig, bool isFlushed, Session & session)
        {
            std::vector<Byte>  state = MakeState (rig.kind, isFlushed, session);



            rig.Load (state);

            session.loaded = rig.GetPosition();
            Assert::IsTrue   (rig.GetOldest() < session.early, L"the state's history is loaded");
            Assert::AreEqual (GetSavedMark (rig.kind), rig.ReadDisk(), L"the state's disk is in the drive");

            rig.Run (kFramesAfter);
            session.before    = rig.GetPosition();
            session.beforeSum = rig.GetChecksum();
            session.writes    = rig.io.files.size();
        }


        //  Dispatch the answer to the prompt and run on. The history from before
        //  is there, and more is added.
        static void AnswerAndRun (Rig & rig, ChangeAction action, Session & session)
        {
            size_t             count   = rig.GetArena().GetCount();
            uint64_t           oldest  = rig.GetOldest();
            std::vector<Byte>  changed = rig.io.files[rig.GetPath()];



            rig.shell->GetMachine().GetRunner().StepOne();
            rig.Answer (action);

            Assert::AreEqual (oldest, rig.GetOldest(), L"history begins where it did");
            Assert::IsTrue   (rig.GetArena().GetCount() >= count, L"with every keyframe");

            rig.Run (kFramesAfter);
            Assert::IsTrue   (rig.GetArena().GetCount() > count, L"recording goes on");
            Assert::AreEqual (oldest, rig.GetOldest());
            Assert::IsTrue   (rig.io.files[rig.GetPath()] == changed, L"the changed file isn't written");

            session.end    = rig.GetPosition();
            session.endSum = rig.GetChecksum();
        }


        //  Goes to each point and back, twice, and then runs forward through
        //  all of history. Each point has its machine and its disk.
        static void CheckTravel (Rig & rig, const Session & session, Byte endMark)
        {
            for (int pass = 0; pass < 2; pass++)
            {
                rig.Seek (session.early);
                Assert::AreEqual (session.earlySum, rig.GetChecksum(), L"the machine before the save");
                Assert::AreEqual (GetEarlyMark (rig.kind), rig.ReadDisk(), L"the disk before the save");

                rig.Seek (session.before);
                Assert::AreEqual (session.beforeSum, rig.GetChecksum(), L"the machine before the answer");
                Assert::AreEqual (GetSavedMark (rig.kind), rig.ReadDisk(), L"the disk before the answer");

                rig.Seek (session.early);
                rig.ReplayToLive();
                Assert::AreEqual (session.end,    rig.GetPosition());
                Assert::AreEqual (session.endSum, rig.GetChecksum(), L"the machine after the answer");
                Assert::AreEqual (endMark, rig.ReadDisk(), L"the disk after the answer");
            }

            rig.Run (kFramesAfter);
            Assert::IsTrue   (rig.GetPosition() > session.end);
            Assert::IsTrue   (rig.shell->GetHistory().IsRecording());
            Assert::AreEqual (endMark, rig.ReadDisk());
        }


        //  The first byte of the 3.5-inch disk in a file.
        static Byte ReadFile (Rig & rig, const std::string & path)
        {
            Sony35Drive        drive (0);
            Byte               mark  = 0;
            FakeDiskFileIo     copy;
            std::wstring       error;



            copy.files[path]  = rig.io.files[path];
            copy.stamps[path] = rig.io.stamps[path];

            AssertSucceeded (drive.Insert (copy, path, {}, error), L"Insert");
            mark = ReadMark (drive);
            AssertSucceeded (drive.Eject(), L"Eject");

            return mark;
        }


        static void AssertKeepingTheDisk (Drive kind)
        {
            Rig          rig     (kind, kNewMark);
            Session      session;
            std::string  path;



            LoadState (rig, true, session);
            Assert::IsTrue (rig.GetDrive().IsInMemory(), L"the disk is in memory until the answer");

            AnswerAndRun (rig, ChangeAction::KeepHeld, session);
            path = rig.GetDrive().GetImagePath();

            Assert::IsFalse     (rig.GetDrive().IsInMemory());
            Assert::AreNotEqual (rig.GetPath(), path, L"the disk is on a new file");
            Assert::AreEqual    (session.writes + 1, rig.io.files.size());

            CheckTravel (rig, session, GetSavedMark (kind));

            Assert::AreEqual (path, rig.GetDrive().GetImagePath(), L"and is on it after the travel");
            Assert::IsFalse  (rig.CanSaveHistory(), L"history has the earlier path");
        }


        static void AssertUsingTheChangedFile (Drive kind)
        {
            Rig      rig     (kind, kNewMark);
            Session  session;



            LoadState (rig, true, session);
            Assert::IsTrue (rig.GetDrive().IsInMemory(), L"the disk is in memory until the answer");

            AnswerAndRun (rig, ChangeAction::ReloadInPlace, session);
            Assert::AreEqual (kNewMark, rig.ReadDisk());

            CheckTravel (rig, session, kNewMark);

            Assert::IsFalse  (rig.GetDrive().IsInMemory());
            Assert::AreEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
            Assert::AreEqual (session.writes, rig.io.files.size(), L"no other file is written");
            Assert::IsFalse  (rig.CanSaveHistory(), L"history has a disk that isn't in the drive");
        }


        //  After the changed file goes in, the machine goes on from before the
        //  load, where the drive has the state's disk, and then switches back.
        static void AssertGoingOnFromBeforeTheChangedFile (Drive kind)
        {
            Rig                          rig      (kind, kNewMark);
            Session                      session;
            ReverseResult                result;
            std::vector<KeyframeBranch>  branches;
            std::vector<Byte>            changed;



            LoadState    (rig, true, session);
            AnswerAndRun (rig, ChangeAction::ReloadInPlace, session);
            changed = rig.io.files[rig.GetPath()];

            rig.Seek (session.early);
            AssertSucceeded (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            rig.Run (kFramesAfter);

            Assert::AreEqual (GetEarlyMark (kind), rig.ReadDisk(), L"the state's disk");
            Assert::IsTrue   (rig.io.files[rig.GetPath()] == changed, L"the state's disk isn't written over the changed file");

            rig.GetArena().GetBranches (branches);
            Assert::AreEqual<size_t> (1, branches.size(), L"the future left behind is a branch");

            AssertSucceeded  (rig.GetController().GetSeeker().SwitchBranch (branches[0].id, result), L"SwitchBranch");
            Assert::AreEqual (kNewMark, rig.ReadDisk(), L"the changed file's disk");
            Assert::AreEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
            Assert::AreEqual (session.endSum, rig.GetChecksum());
            Assert::IsTrue   (rig.io.files[rig.GetPath()] == changed);
        }


        TEST_METHOD (KeepingAHardDiskKeepsHistory)
        {
            AssertKeepingTheDisk (Drive::HardDisk);
        }


        TEST_METHOD (KeepingA35InchDiskKeepsHistory)
        {
            AssertKeepingTheDisk (Drive::Floppy35);
        }


        TEST_METHOD (KeepingAWozDiskKeepsHistory)
        {
            AssertKeepingTheDisk (Drive::Woz35);
        }


        TEST_METHOD (UsingAChangedHardDiskFileKeepsHistory)
        {
            AssertUsingTheChangedFile (Drive::HardDisk);
        }


        TEST_METHOD (UsingAChanged35InchDiskFileKeepsHistory)
        {
            AssertUsingTheChangedFile (Drive::Floppy35);
        }


        TEST_METHOD (UsingAChangedWozFileKeepsHistory)
        {
            AssertUsingTheChangedFile (Drive::Woz35);
        }


        TEST_METHOD (GoingOnFromBeforeAChangedHardDiskFileDoesNotWriteIt)
        {
            AssertGoingOnFromBeforeTheChangedFile (Drive::HardDisk);
        }


        TEST_METHOD (GoingOnFromBeforeAChanged35InchDiskFileDoesNotWriteIt)
        {
            AssertGoingOnFromBeforeTheChangedFile (Drive::Floppy35);
        }


        TEST_METHOD (GoingOnFromBeforeAChangedWozFileDoesNotWriteIt)
        {
            AssertGoingOnFromBeforeTheChangedFile (Drive::Woz35);
        }


        //  A state's hard disk with unflushed writes is on a new file before
        //  the prompt, and its history is from the first one.
        TEST_METHOD (AHardDiskSavedToANewFileAtTheLoadKeepsHistory)
        {
            Rig      rig     (Drive::HardDisk, kNewMark);
            Session  session;



            LoadState (rig, false, session);
            Assert::IsFalse     (rig.GetDrive().IsInMemory());
            Assert::AreNotEqual (rig.GetPath(), rig.GetDrive().GetImagePath());

            AnswerAndRun (rig, ChangeAction::KeepHeld, session);
            Assert::AreEqual (session.writes, rig.io.files.size(), L"the disk is on its new file already");

            CheckTravel (rig, session, kSecondWrite);
        }


        //  The answer arrives with the machine in the past: history forks
        //  there, and the disk change is on the new branch.
        TEST_METHOD (AnAnswerBehindLiveForks)
        {
            for (Drive kind : { Drive::HardDisk, Drive::Floppy35 })
            {
                Rig                          rig      (kind, kNewMark);
                Session                      session;
                std::vector<KeyframeBranch>  branches;
                uint64_t                     oldest   = 0;



                LoadState (rig, true, session);
                oldest = rig.GetOldest();

                rig.Seek   (session.early);
                rig.Answer (ChangeAction::ReloadInPlace);

                rig.GetArena().GetBranches (branches);
                Assert::AreEqual<size_t> (1, branches.size(), L"the future left behind is a branch");
                Assert::AreEqual (session.early, branches[0].forkPosition);
                Assert::AreEqual (oldest, rig.GetOldest());
                Assert::IsFalse  (rig.shell->GetHistory().IsBehindLive());
                Assert::AreEqual (kNewMark, rig.ReadDisk());

                rig.Run  (kFramesAfter);
                rig.Seek (session.early - 1);
                Assert::AreEqual (GetEarlyMark (kind), rig.ReadDisk(), L"the disk before the answer");
                rig.ReplayToLive();
                Assert::AreEqual (kNewMark, rig.ReadDisk(), L"the disk after it");
            }
        }


        //  The changed file is gone by the answer: the state's disk is in the
        //  drive, and history goes on.
        TEST_METHOD (AChangedFileThatDoesNotOpenKeepsHistory)
        {
            for (Drive kind : { Drive::HardDisk, Drive::Floppy35 })
            {
                Rig      rig     (kind, kNewMark);
                Session  session;



                LoadState (rig, true, session);
                rig.io.files.erase  (rig.GetPath());
                rig.io.stamps.erase (rig.GetPath());

                rig.shell->GetMachine().GetRunner().StepOne();

                if (kind == Drive::Floppy35)
                {
                    Command (rig.GetSony(), kCmdMotorOn);
                    rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
                    rig.Run (1);
                }

                rig.Answer (ChangeAction::ReloadInPlace);
                rig.Run    (kFramesAfter);

                session.end    = rig.GetPosition();
                session.endSum = rig.GetChecksum();

                Assert::IsTrue (rig.GetDrive().IsInMemory());
                CheckTravel (rig, session, GetSavedMark (kind));
            }
        }


        //  A 3.5-inch disk has a track that wasn't flushed when it is saved
        //  to its new file. The save flushes the track, and a replay across it
        //  matches.
        TEST_METHOD (KeepingADiskWithAnUnflushedTrackKeepsHistory)
        {
            for (Drive kind : { Drive::Floppy35, Drive::Woz35 })
            {
                Rig      rig     (kind, kNewMark);
                Session  session;



                LoadState (rig, true, session);

                rig.shell->GetMachine().GetRunner().StepOne();
                WriteTrack (rig.GetSony(), kWriteMark, false);
                rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
                rig.Run (1);

                rig.Answer (ChangeAction::KeepHeld);
                rig.Run    (kFramesAfter);
                Assert::AreEqual (kWriteMark, rig.ReadDisk());

                session.end    = rig.GetPosition();
                session.endSum = rig.GetChecksum();

                CheckTravel (rig, session, kWriteMark);
            }
        }


        //  Save As for a disk with a track that wasn't flushed. The file gets
        //  the track, and the machine's state is the same after the save, live
        //  and behind live, so history doesn't fork and a replay across the
        //  save matches.
        TEST_METHOD (SavingADiskWithAnUnflushedTrackAsAFileKeepsHistory)
        {
            for (Drive kind : { Drive::Floppy35, Drive::Woz35 })
            {
                for (bool isBehind : { false, true })
                {
                    Rig          rig   (kind, kOldMark);
                    std::string  path  = (kind == Drive::Woz35) ? "C:\\Disks\\Copy.woz" : "C:\\Disks\\Copy.po";
                    uint64_t     early = 0;
                    uint64_t     saved = 0;
                    uint64_t     sum   = 0;



                    rig.Run (kFramesBefore);
                    early = rig.GetPosition();

                    rig.shell->GetMachine().GetRunner().StepOne();
                    WriteTrack (rig.GetSony(), kWriteMark, false);
                    rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
                    rig.Run (kFramesAfter);
                    saved = rig.GetPosition();
                    sum   = rig.GetChecksum();

                    if (isBehind)
                    {
                        rig.Run  (kFramesAfter);
                        rig.Seek (saved);
                    }

                    rig.Dispatch (IDM_HARDDISK_SAVE_AS, std::format ("0 {} 0 {}", kDiskSlot, path));

                    Assert::AreEqual (path,       rig.GetDrive().GetImagePath());
                    Assert::AreEqual (kWriteMark, ReadFile (rig, path),                        L"the file has the track");
                    Assert::AreEqual (sum,        rig.GetChecksum(),                           L"the machine's state is the same");
                    Assert::AreEqual (isBehind,   rig.shell->GetHistory().IsBehindLive());
                    Assert::AreEqual<size_t> (0,  rig.GetArena().GetBranchCount(),             L"no fork");

                    if (!isBehind)
                    {
                        rig.Run  (kFramesAfter);
                        rig.Seek (early);
                    }

                    rig.ReplayToLive();
                    Assert::AreEqual (kWriteMark, rig.ReadDisk());

                    Command (rig.GetSony(), kCmdMotorOff);
                    Assert::AreEqual (kWriteMark, ReadFile (rig, path), L"and has it after a flush");
                }
            }
        }


        //  A save that fails doesn't change the machine's state either.
        TEST_METHOD (ASaveThatFailsWithAnUnflushedTrackKeepsHistory)
        {
            Rig           rig   (Drive::Floppy35, kOldMark);
            std::wstring  error;
            HRESULT       hr    = S_OK;
            uint64_t      early = 0;
            uint64_t      sum   = 0;



            rig.Run (kFramesBefore);
            early = rig.GetPosition();

            rig.shell->GetMachine().GetRunner().StepOne();
            WriteTrack (rig.GetSony(), kWriteMark, false);
            rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
            rig.Run (1);
            sum = rig.GetChecksum();

            hr = rig.shell->GetMachine().GetStorage().SaveImageAs (false, kDiskSlot, 0, rig.GetPath(), error);
            Assert::IsTrue   (FAILED (hr), L"the disk's path is in use");
            Assert::AreEqual (sum, rig.GetChecksum());

            rig.Run  (kFramesAfter);
            rig.Seek (early);
            rig.ReplayToLive();
        }


        //  The machine's configuration has "stock" for the stock hard disk, and
        //  a file's path after the disk is saved to a new one.
        TEST_METHOD (SavingTheStockHardDiskToANewFileKeepsHistory)
        {
            Rig           rig   (Drive::HardDisk, kOldMark, true);
            std::wstring  error;
            uint64_t      early = 0;



            rig.Run (kFramesBefore);
            early = rig.GetPosition();
            rig.Run (kFramesBefore);

            rig.Seek (early);
            rig.ReplayToLive();

            AssertSucceeded (rig.shell->GetMachine().GetStorage().SaveImageAs (true, kHardDiskSlot, 0, "C:\\Disks\\Copy.hdv", error), L"SaveImageAs");
            rig.Run (kFramesAfter);

            rig.Seek (early);
            rig.ReplayToLive();
            Assert::AreEqual (std::string ("C:\\Disks\\Copy.hdv"), rig.GetDrive().GetImagePath());
        }


        //  A file another program changes while the machine runs has the same
        //  prompt, with the same choices.
        TEST_METHOD (AFileChangedWhileTheMachineRunsKeepsHistory)
        {
            for (Drive kind : { Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
            {
                for (ChangeAction action : { ChangeAction::KeepHeld, ChangeAction::ReloadInPlace })
                {
                    Rig                 rig     (kind, kOldMark);
                    ImageChangeMonitor  monitor (rig.shell->GetMachine().GetStorage());
                    Session             session;
                    uint64_t            start   = rig.GetPosition();
                    bool                isKept  = action == ChangeAction::KeepHeld;



                    if (kind == Drive::HardDisk)
                    {
                        rig.GetMedia().SetReadWhole();
                    }

                    rig.Run (kFramesBefore);
                    session.before = rig.GetPosition();
                    rig.Run (1);

                    AssertSucceeded (rig.GetDrive().Flush(), L"Flush");
                    rig.SetFile   (kNewMark);
                    monitor.Check (ImageChangeMonitor::kPollMs);
                    monitor.Check (ImageChangeMonitor::kPollMs * 2);
                    monitor.Check (ImageChangeMonitor::kPollMs * 3);
                    Assert::IsTrue (rig.GetDrive().IsInMemory(), L"the disk is off the changed file");

                    AnswerAndRun (rig, action, session);

                    Assert::AreEqual (start, rig.GetOldest());
                    rig.Seek (session.before);

                    if (kind != Drive::HardDisk)
                    {
                        Assert::AreEqual (kOldMark, rig.ReadDisk());
                    }

                    rig.ReplayToLive();
                    Assert::AreEqual (session.endSum, rig.GetChecksum());

                    if (!isKept || kind != Drive::HardDisk)
                    {
                        Assert::AreEqual (isKept ? kOldMark : kNewMark, rig.ReadDisk());
                    }
                }
            }
        }
    };
}
