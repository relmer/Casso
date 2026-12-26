#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/ExitRequest.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/SavedDiskRig.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Shell/ImageChangeMonitor.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace RewoundDiskFileTests
{
    using namespace SavedDiskRig;
    using namespace Sony35TestDrive;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RewoundDiskFileTests
    //
    //  The machine is at a point in history from before a guest's write to a
    //  hard disk or a 3.5-inch disk. The disk's file has the write, or gets it
    //  when the disk is saved, and never the disk's earlier contents.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (RewoundDiskFileTests)
    {
    public:

        static constexpr int  kFrames = 12;


        //  The guest writes the disk twice, with `start` before the writes and
        //  `early` between them. The second write is in the file if isSaved.
        struct Session
        {
            uint64_t  start = 0;
            uint64_t  early = 0;
        };


        static void WriteTwice (Rig & rig, bool isSaved, Session & session)
        {
            rig.Run   (kFrames);
            session.start = rig.GetPosition();

            rig.Run   (1);
            rig.Write (kFirstWrite, true);
            rig.Run   (kFrames);
            session.early = rig.GetPosition();

            rig.Run   (kFrames);
            rig.Write (kSecondWrite, isSaved);
            rig.Run   (1);

            Assert::AreEqual (isSaved ? kSecondWrite : kFirstWrite, rig.ReadFile (rig.GetPath()), L"the file before the rewind");
        }


        static void Rewind (Rig & rig, const Session & session)
        {
            rig.Seek (session.early);

            Assert::IsTrue   (rig.shell->GetHistory().IsBehindLive());
            Assert::AreEqual (kFirstWrite, rig.ReadDisk(), L"the disk has its earlier contents");
        }


        //  The guest flushes the disk where the machine is in history, and in a
        //  replay of its first write.
        static void AssertAReplayedFlushLeavesTheFileAlone (Drive kind)
        {
            for (bool isSaved : { true, false })
            {
                Rig                rig    (kind, kOldMark);
                Session            session;
                std::vector<Byte>  before;



                WriteTwice (rig, isSaved, session);
                Rewind     (rig, session);
                before = rig.io.files[rig.GetPath()];
                Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"the write is in the file before the machine goes back");

                rig.shell->GetMachine().GetRunner().StepOne();
                Assert::IsTrue (rig.shell->GetHistory().IsBehindLive());

                FlushAsTheGuest (rig);
                Assert::IsTrue (rig.io.files[rig.GetPath()] == before, L"after a flush");

                ReplayTheFirstWrite (rig, session);
                Assert::IsTrue (rig.io.files[rig.GetPath()] == before, L"after a write and a flush");

                rig.Seek    (session.early);
                rig.Reverse (ReverseCommand::GoLive);
                Assert::IsFalse  (rig.shell->GetHistory().IsBehindLive());
                Assert::AreEqual (kSecondWrite, rig.ReadDisk(), L"the disk at live");

                FlushAsTheGuest (rig);
                Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"a flush at live writes the disk");
            }
        }


        //  The guest makes its first write again in a replay, and flushes it.
        //  History isn't notified of a replayed write.
        static void ReplayTheFirstWrite (Rig & rig, const Session & session)
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, kFirstWrite);



            rig.Seek (session.start);
            rig.shell->GetMachine().GetRunner().StepOne();

            if (rig.kind == Drive::HardDisk)
            {
                AssertSucceeded (rig.GetMedia().WriteBlock (kBlock, block), L"WriteBlock");
            }
            else
            {
                WriteTrack (rig.GetSony(), kFirstWrite, false);
            }

            FlushAsTheGuest (rig);
        }


        //  The file has a later write than the disk, so the disk goes to memory
        //  or to a new file once the machine goes on from there.
        static void AssertGoingOnLeavesTheFileAlone (Drive kind)
        {
            Rig      rig     (kind, kOldMark);
            Session  session;



            WriteTwice          (rig, true, session);
            ReplayTheFirstWrite (rig, session);
            Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"behind live");

            AssertSucceeded (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            FlushAsTheGuest (rig);
            FlushEveryDisk  (rig);
            Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"live");
            Assert::AreEqual (kFirstWrite,  rig.ReadDisk());
            Assert::IsTrue   (rig.GetDrive().IsInMemory() || rig.GetDrive().GetImagePath() != rig.GetPath(), L"the disk is off its file");
        }


        //  The saves of a machine that is closed, switched or power cycled.
        enum class Save
        {
            Close,
            Switch,
            PowerCycle,
            ClientsExit,
        };


        static void SaveTheDisks (Rig & rig, Save save)
        {
            std::vector<MachineStorage::UnsavedImage>  unsaved;
            ExitOutcome                                outcome;



            switch (save)
            {
                case Save::Close:
                    rig.shell->GetHistory().StopRecordingAtLive();
                    rig.shell->GetDisks().FlushImagesAtExit (ImageFlush::File, unsaved);
                    break;

                case Save::Switch:
                    AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");
                    break;

                case Save::PowerCycle:
                    rig.Dispatch (IDM_MACHINE_POWERCYCLE, EmulatorShell::kDiscardHistoryPayload);
                    AssertSucceeded (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");
                    break;

                case Save::ClientsExit:
                    outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Copy });
                    Assert::IsTrue (outcome.IsClosing());
                    Assert::IsTrue (rig.shell->GetHistory().IsBehindLive(), L"the machine is where it was in history");
                    break;
            }

            Assert::IsTrue (unsaved.empty());
        }


        static void AssertSavesWriteTheLiveDisk (Drive kind, std::initializer_list<bool> isSavedBefore = { true, false })
        {
            for (Save save : { Save::Close, Save::Switch, Save::PowerCycle, Save::ClientsExit })
            {
                for (bool isSaved : isSavedBefore)
                {
                    Rig           rig     (kind, kOldMark);
                    Session       session;
                    std::wstring  message = std::format (L"save {}, {}", (int) save, isSaved ? L"in the file before" : L"not in the file before");



                    WriteTwice   (rig, isSaved, session);
                    Rewind       (rig, session);
                    SaveTheDisks (rig, save);

                    Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), message.c_str());
                }
            }
        }


        static std::vector<Byte> BuildState (Rig & rig, bool hasHistory)
        {
            std::vector<Byte>  bytes;
            MachineStateError  error;



            if (hasHistory)
            {
                return rig.Save();
            }

            AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), bytes, error), L"Build");
            return bytes;
        }


        static void LoadAsACommand (Rig & rig, const std::vector<Byte> & state)
        {
            MachineStateError               error;
            std::vector<MachineCardChange>  changes;
            HRESULT                         hr       = rig.shell->LoadMachineStateBytes (state, error, changes);



            AssertSucceeded (hr, TextEncoding::Utf8ToWide (error.detail).c_str());
        }


        //  The state is from before either write. Its disk has other contents
        //  than the file, which another program could have written, so the disk
        //  is in memory until the user answers the prompt.
        static void AssertALoadLeavesTheFileAlone (Drive kind, bool isSaved)
        {
            for (bool hasHistory : { false, true })
            {
                for (bool isRunning : { false, true })
                {
                    Rig                rig     (kind, kOldMark);
                    Session            session;
                    std::vector<Byte>  state;
                    std::wstring       message = std::format (L"{} history, {}", hasHistory ? L"with" : L"without", isRunning ? L"running" : L"paused");



                    rig.Run (1);
                    state = BuildState (rig, hasHistory);

                    WriteTwice (rig, isSaved, session);
                    Rewind     (rig, session);

                    if (isRunning)
                    {
                        rig.shell->GetMachine().GetRunner().StepOne();
                    }

                    LoadAsACommand (rig, state);

                    Assert::AreEqual (kOldMark,     rig.ReadDisk(),                 L"the state's disk is in the drive");
                    Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), message.c_str());

                    FlushAsTheGuest (rig);
                    rig.Run         (1);
                    Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"after a flush");
                }
            }
        }


        //  A replay doesn't match a keyframe, so history ends at the one before
        //  it and the machine is live there.
        static void RunABadReplay (Rig & rig)
        {
            constexpr Word  kPoked = 0x0900;
            size_t          cuts   = rig.GetCutCount();



            rig.shell->GetMachine().GetRunner().StepOne();
            rig.shell->GetMachine().GetMemoryBus().WriteByte (kPoked, 0x5A);

            while (rig.shell->GetHistory().IsBehindLive())
            {
                rig.shell->GetMachine().GetRunner().StepOne();
            }

            Assert::AreEqual (cuts + 1, rig.GetCutCount(), L"a keyframe didn't match");
        }


        //  The disk is older than its file where history ends, so it is off the
        //  file from then on.
        static void AssertABadReplayLeavesTheFileAlone (Drive kind)
        {
            Rig                                        rig     (kind, kOldMark);
            Session                                    session;
            std::vector<MachineStorage::UnsavedImage>  unsaved;



            WriteTwice       (rig, true, session);
            Rewind           (rig, session);
            RunABadReplay    (rig);
            Assert::AreEqual (kFirstWrite, rig.ReadDisk());

            AssertSucceeded  (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");
            AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll");
            Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"after a flush");

            rig.Run          (1);
            rig.Write        (kLaterWrite, true);
            Assert::AreEqual (kLaterWrite,  rig.ReadDisk());
            Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), L"after the guest's next write");
        }


        //  The live end's keyframe can't be loaded, so the machine can't move
        //  back to live.
        static void BreakTheLiveEnd (Rig & rig)
        {
            KeyframeStore      & store   = rig.GetController().GetKeyframes();
            EmuCpu             * cpu     = rig.shell->GetMachine().GetCpu();
            size_t               journal = rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex();
            StateWriter          writer;
            std::vector<Byte>    state;



            rig.shell->GetMachine().GetRunner().StepOne();
            writer.SetKeyframe (true);

            AssertSucceeded (rig.shell->GetMachine().GetStateStream().SaveState (writer), L"SaveState");
            state = writer.TakeBytes();
            std::fill_n (state.begin(), 16, (Byte) 0xFF);

            AssertSucceeded (store.Add (rig.GetPosition(), cpu->GetHistoryCycles(), journal, state), L"Add");
        }


        //  The machine can't move to live, and a command that replaces it, or
        //  the close, comes after. The disk's earlier contents don't go over the
        //  later ones in its file.
        static void AssertAFailedMoveToLiveLeavesTheFileAlone (Drive kind)
        {
            constexpr WORD  kClientsExit = 0;



            for (WORD id : std::initializer_list<WORD> { IDM_FILE_LOAD_STATE, IDM_FILE_OPEN, IDM_MACHINE_POWERCYCLE, IDM_FILE_EXIT, kClientsExit })
            {
                Rig                                        rig     (kind, kOldMark);
                Session                                    session;
                std::vector<Byte>                          state;
                std::vector<MachineStorage::UnsavedImage>  unsaved;
                std::wstring                               message = std::format (L"command {}", id);
                MachineStateError                          error;
                std::vector<MachineCardChange>             changes;
                HRESULT                                    hr      = S_OK;



                rig.Run (1);
                state = BuildState (rig, false);

                WriteTwice      (rig, true, session);
                BreakTheLiveEnd (rig);
                Rewind          (rig, session);

                switch (id)
                {
                    case IDM_FILE_LOAD_STATE:
                        hr = rig.shell->LoadMachineStateBytes (state, error, changes);
                        Assert::IsTrue   (FAILED (hr), L"nothing is loaded");
                        Assert::AreEqual (session.early, rig.GetPosition(), L"the machine is where it was");
                        break;

                    case IDM_FILE_OPEN:
                        AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");
                        break;

                    case IDM_MACHINE_POWERCYCLE:
                        rig.Dispatch (id, EmulatorShell::kDiscardHistoryPayload);
                        break;

                    case IDM_FILE_EXIT:
                        hr = rig.shell->GetHistory().StopRecordingAtLive();
                        Assert::IsTrue (FAILED (hr), L"the machine isn't at live");
                        rig.shell->GetDisks().FlushImagesAtExit (ImageFlush::File, unsaved);
                        break;

                    default:
                        Assert::IsTrue (rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Copy }).IsClosing());
                        break;
                }

                Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), message.c_str());

                AssertSucceeded  (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");

                if (!rig.shell->GetHistory().IsBehindLive())
                {
                    AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll");
                }

                Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), (message + L", after a flush").c_str());
            }
        }


        //  A disk inserted and then written, with the write not flushed. The
        //  machine goes on from before the insert, and never goes back to the
        //  branch with the disk.
        static void AssertGoingOnBeforeAnInsertKeepsAnUnflushedWrite (Drive kind)
        {
            Rig          rig    (kind, kOldMark);
            std::string  other  = GetOtherPath (kind);
            uint64_t     before = 0;



            rig.SetFile (other, kNewMark);
            rig.Run     (kFrames);
            before = rig.GetPosition();

            rig.Run    (kFrames);
            rig.Insert (other);
            rig.Run    (kFrames);
            rig.Write  (kSecondWrite, false);
            rig.Run    (1);
            Assert::AreEqual (kNewMark, rig.ReadFile (other), L"not flushed yet");

            rig.Seek         (before);
            Assert::AreEqual (kOldMark, rig.ReadDisk());

            AssertSucceeded  (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            rig.Run          (kFrames);
            Assert::AreEqual (kSecondWrite, rig.ReadFile (other));
            Assert::AreEqual (kOldMark,     rig.ReadFile (rig.GetPath()), L"the disk in the drive");
        }


        //  The write is flushed when the machine goes back from live, and the
        //  history has no input for that. A replay up to live matches every
        //  keyframe there.
        static void AssertAnUnflushedWriteReplaysToLive (Drive kind)
        {
            for (int framesAfter : { 0, 1, kFrames })
            {
                Rig           rig     (kind, kOldMark);
                uint64_t      before  = 0;
                size_t        cuts    = 0;
                std::wstring  message = std::format (L"{} frames after the write", framesAfter);



                rig.Run (kFrames);
                before = rig.GetPosition();
                rig.Run (kFrames);

                rig.Write (kSecondWrite, false);
                rig.Run   (framesAfter);
                cuts = rig.GetCutCount();

                rig.Seek         (before);
                rig.ReplayToLive();
                Assert::AreEqual (kSecondWrite, rig.ReadDisk(), message.c_str());

                rig.Seek         (before);
                rig.Reverse      (ReverseCommand::GoLive);
                Assert::AreEqual (kSecondWrite, rig.ReadDisk(), message.c_str());
                Assert::AreEqual (cuts, rig.GetCutCount(), message.c_str());
            }
        }

        //  The disk has its file's contents where history ends, so the guest's
        //  next write goes to the file.
        static void AssertABadReplayWritesADiskThatMatches (Drive kind)
        {
            Rig       rig   (kind, kOldMark);
            uint64_t  early = 0;



            rig.Run   (1);
            rig.Write (kFirstWrite, true);
            rig.Run   (kFrames);
            early = rig.GetPosition();
            rig.Run   (kFrames);

            rig.Seek      (early);
            RunABadReplay (rig);
            Assert::AreEqual (kFirstWrite, rig.ReadDisk());

            rig.Run   (1);
            rig.Write (kLaterWrite, true);
            Assert::AreEqual (kLaterWrite, rig.ReadFile (rig.GetPath()));
        }


        //  History ends before a disk was put in the drive. The drive had that
        //  disk's earlier contents during the rewind, and its file has the later
        //  ones.
        static void AssertABadReplayBeforeAnInsertLeavesTheFileAlone (Drive kind)
        {
            Rig                rig     (kind, kOldMark);
            std::string        other   = GetOtherPath (kind);
            uint64_t           early   = 0;
            uint64_t           between = 0;
            std::vector<Byte>  before;



            rig.SetFile (other, kNewMark);
            rig.Run     (kFrames);
            early = rig.GetPosition();
            rig.Run     (kFrames);

            rig.Insert (other);
            rig.Run    (1);
            rig.Write  (kFirstWrite, true);
            rig.Run    (kFrames);
            between = rig.GetPosition();
            rig.Run    (1);
            rig.Write  (kSecondWrite, true);
            rig.Run    (1);
            before = rig.io.files[other];

            rig.Seek         (between);
            Assert::AreEqual (kFirstWrite, rig.ReadDisk());
            rig.Seek         (early);
            RunABadReplay    (rig);

            Assert::AreEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
            Assert::IsTrue   (rig.io.files[other] == before, L"the file has the later write");
            Assert::IsFalse  (BlockDeviceMedia::IsPathAttached (rig.io, other), L"and isn't open");
        }


        //  A command from the menus, with the fork that is queued ahead of it.
        static void RunFromTheMenus (Rig & rig, WORD id, const std::vector<Byte> & state)
        {
            std::string                                payload = (id == IDM_MACHINE_POWERCYCLE) ? EmulatorShell::kDiscardHistoryPayload : "";
            std::vector<MachineStorage::UnsavedImage>  unsaved;



            if (DivergenceGate::IsCutFirst (id, payload))
            {
                rig.Dispatch (IDM_DEBUG_DIVERGE, std::string());
            }

            switch (id)
            {
                case IDM_FILE_LOAD_STATE:  LoadAsACommand  (rig, state);                                              break;
                case IDM_FILE_OPEN:        AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch"); break;
                default:                   rig.Dispatch    (id, payload);                                             break;
            }

            AssertSucceeded (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");
            AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll");
        }


        //  A state load, a machine switch, and a power cycle that discards the
        //  history.
        static void AssertAMenuCommandSavesTheLiveDisk (Drive kind)
        {
            for (WORD id : { IDM_FILE_LOAD_STATE, IDM_FILE_OPEN, IDM_MACHINE_POWERCYCLE })
            {
                for (bool isSaved : { true, false })
                {
                    Rig                rig     (kind, kOldMark);
                    Session            session;
                    std::vector<Byte>  state;
                    std::wstring       message = std::format (L"command {}, {}", id, isSaved ? L"in the file before" : L"not in the file before");



                    rig.Run (1);
                    state = BuildState (rig, false);

                    WriteTwice      (rig, isSaved, session);
                    Rewind          (rig, session);
                    RunFromTheMenus (rig, id, state);

                    Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), message.c_str());
                }
            }
        }

        //  The state is of the live end, and the disk goes on its file.
        static void AssertALoadOfTheLiveStateHasTheWrite (Drive kind)
        {
            Rig                rig     (kind, kOldMark);
            Session            session;
            std::vector<Byte>  state;



            WriteTwice (rig, true, session);
            state = BuildState (rig, false);
            rig.Run    (kFrames);
            Rewind     (rig, session);

            LoadAsACommand (rig, state);

            Assert::AreEqual (kSecondWrite, rig.ReadDisk());
            Assert::IsFalse  (rig.GetDrive().IsInMemory());

            FlushAsTheGuest (rig);
            Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()));
        }


        //  Another disk is in the drive at live, and the disk with the writes is
        //  in it where the state is loaded.
        static void AssertALoadBeforeASwapLeavesTheFileAlone (Drive kind)
        {
            for (bool hasHistory : { false, true })
            {
                Rig                rig     (kind, kOldMark);
                Session            session;
                std::vector<Byte>  state;



                rig.SetFile (GetOtherPath (kind), kNewMark);
                rig.Run     (1);
                state = BuildState (rig, hasHistory);

                WriteTwice (rig, true, session);
                rig.Insert (GetOtherPath (kind));
                rig.Run    (kFrames);
                Rewind     (rig, session);

                LoadAsACommand (rig, state);

                Assert::AreEqual (kOldMark,     rig.ReadDisk());
                Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()),           hasHistory ? L"with history" : L"without history");
                Assert::AreEqual (kNewMark,     rig.ReadFile (GetOtherPath (rig.kind)), L"the other disk");
            }
        }


        //  A disk inserted and then written. The machine moves back to between
        //  the two, then to before the insert, and goes on from there, so the
        //  disk isn't in the drive.
        static void AssertGoingOnBeforeAnInsertLeavesTheFileAlone (Drive kind)
        {
            Rig          rig     (kind, kOldMark);
            std::string  other   = GetOtherPath (kind);
            uint64_t     before  = 0;
            uint64_t     between = 0;



            rig.SetFile (other, kNewMark);
            rig.Run     (kFrames);
            before = rig.GetPosition();

            rig.Run    (kFrames);
            rig.Insert (other);
            rig.Run    (kFrames);
            between = rig.GetPosition();

            rig.Run   (kFrames);
            rig.Write (kSecondWrite, true);
            rig.Run   (kFrames);
            Assert::AreEqual (kSecondWrite, rig.ReadFile (other));

            rig.Seek (between);
            Assert::AreEqual (kNewMark, rig.ReadDisk());

            rig.Seek (before);
            Assert::AreEqual (kOldMark, rig.ReadDisk());

            AssertSucceeded  (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            Assert::AreEqual (kSecondWrite, rig.ReadFile (other));
        }


        //  An eject behind live is a change, so history forks there. The file
        //  has the later write, and the disk as it is at that point goes to a
        //  new file. A hard disk has no eject, so another image goes in the
        //  drive.
        static void AssertAnEjectSavesTheDiskBeside (Drive kind)
        {
            for (bool isSaved : { true, false })
            {
                Rig      rig     (kind, kOldMark);
                Session  session;
                auto     before  = rig.io.files;



                rig.SetFile (GetOtherPath (kind), kNewMark);
                WriteTwice  (rig, isSaved, session);
                Rewind      (rig, session);
                before = rig.io.files;

                if (kind == Drive::HardDisk)
                {
                    rig.Insert (GetOtherPath (kind));
                }
                else
                {
                    rig.Eject();
                }

                Assert::IsFalse  (rig.shell->GetHistory().IsBehindLive());
                Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()), isSaved ? L"the later write was saved" : L"the later write wasn't saved");
                Assert::AreEqual (before.size() + 1, rig.io.files.size(), L"one new file");

                for (const auto & [path, bytes] : rig.io.files)
                {
                    if (!before.contains (path))
                    {
                        Assert::AreEqual (kFirstWrite, rig.ReadFile (path), L"the disk at the fork");
                    }
                }
            }
        }


        //  Another program changes the disk's file. If isAnswered, the user
        //  picks "Keep your current version" at live, and otherwise the exit
        //  saves the disk to its new file.
        static void AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive kind, bool isAnswered)
        {
            Rig                rig     (kind, kOldMark);
            Session            session;
            std::vector<Byte>  changed;
            std::string        path;



            WriteTwice (rig, isAnswered, session);

            if (isAnswered)
            {
                ImageChangeMonitor  monitor (rig.shell->GetMachine().GetStorage());



                rig.SetFile   (kNewMark);
                monitor.Check (ImageChangeMonitor::kPollMs);
                monitor.Check (ImageChangeMonitor::kPollMs * 2);
                monitor.Check (ImageChangeMonitor::kPollMs * 3);
                Assert::IsTrue (rig.GetDrive().IsInMemory(), L"the disk is off the changed file");

                rig.Answer (ChangeAction::KeepHeld);
                Assert::AreNotEqual (rig.GetPath(), rig.GetDrive().GetImagePath(), L"the disk is on a new file");

                rig.Run   (kFrames);
                rig.Write (kLaterWrite, false);
                rig.Run   (kFrames);
            }
            else
            {
                rig.SetFile (kNewMark);
            }

            changed = rig.io.files[rig.GetPath()];
            Rewind (rig, session);

            SaveTheDisks (rig, Save::ClientsExit);
            path = rig.GetDrive().GetImagePath();

            Assert::AreNotEqual (rig.GetPath(), path, L"behind live");
            Assert::AreEqual    (isAnswered ? kLaterWrite : kSecondWrite, rig.ReadFile (path), L"the new file has the live contents");
            Assert::IsTrue      (rig.io.files[rig.GetPath()] == changed, L"the changed file isn't written");

            rig.Reverse (ReverseCommand::GoLive);
            Assert::AreEqual (path, rig.GetDrive().GetImagePath(), L"at live");
            Assert::AreEqual (isAnswered ? kLaterWrite : kSecondWrite, rig.ReadDisk());

            SaveTheDisks (rig, Save::Close);
            Assert::AreEqual (isAnswered ? kLaterWrite : kSecondWrite, rig.ReadFile (path), L"after the last save");
            Assert::IsTrue   (rig.io.files[rig.GetPath()] == changed, L"the changed file isn't written at the last save");
        }


        //  History has one branch other than the active path.
        static void SwitchBranch (Rig & rig)
        {
            std::vector<KeyframeBranch>  branches;



            rig.GetArena().GetBranches (branches);
            Assert::AreEqual ((size_t) 1, branches.size());

            rig.Reverse     (ReverseCommand::SwitchBranch, branches[0].id);
            Assert::IsFalse (rig.shell->GetHistory().IsBehindLive());
        }


        //  The machine goes on from a point in history, so there are two
        //  branches, and the active one starts here.
        static uint64_t ForkHistory (Rig & rig)
        {
            uint64_t  fork = 0;



            rig.Run (kFrames);
            fork = rig.GetPosition();
            rig.Run (kFrames);

            rig.Seek (fork);
            AssertSucceeded (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            rig.Run (kFrames);

            return fork;
        }


        static void FlushEveryDisk (Rig & rig)
        {
            std::vector<MachineStorage::UnsavedImage>  unsaved;



            AssertSucceeded (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");
            AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll");
        }


        //  A disk inserted and then written in one branch, with the write not
        //  flushed. The other branch doesn't have the disk.
        static void AssertASwitchKeepsAnUnflushedWrite (Drive kind)
        {
            for (int framesAfter : { 0, kFrames })
            {
                Rig           rig     (kind, kOldMark);
                std::string   other   = GetOtherPath (kind);
                size_t        cuts    = 0;
                uint64_t      fork    = 0;
                std::wstring  message = std::format (L"{} frames after the write", framesAfter);



                rig.SetFile (other, kNewMark);
                fork = ForkHistory (rig);

                rig.Insert (other);
                rig.Run    (kFrames);
                rig.Write  (kSecondWrite, false);
                rig.Run    (framesAfter);
                cuts = rig.GetCutCount();
                Assert::AreEqual (kNewMark, rig.ReadFile (other), L"not flushed yet");

                SwitchBranch     (rig);
                Assert::AreEqual (kOldMark,     rig.ReadDisk());
                Assert::AreEqual (kSecondWrite, rig.ReadFile (other), message.c_str());

                rig.Run          (kFrames);
                FlushEveryDisk   (rig);
                Assert::AreEqual (kSecondWrite, rig.ReadFile (other),         L"after a flush");
                Assert::AreEqual (kOldMark,     rig.ReadFile (rig.GetPath()), L"the disk in the drive");

                SwitchBranch     (rig);
                Assert::AreEqual (kSecondWrite, rig.ReadDisk(), L"back in the branch with the write");

                rig.Seek         (fork);
                rig.ReplayToLive();
                Assert::AreEqual (kSecondWrite, rig.ReadDisk(),    message.c_str());
                Assert::AreEqual (cuts,         rig.GetCutCount(), message.c_str());
            }
        }


        //  Both branches have the disk, and one has a write to it that isn't
        //  flushed. The write is in the file after a switch back.
        static void AssertASwitchBackHasAnUnflushedWrite (Drive kind)
        {
            Rig       rig  (kind, kOldMark);
            uint64_t  fork = ForkHistory (rig);
            size_t    cuts = 0;



            rig.Write (kSecondWrite, false);
            rig.Run   (1);
            cuts = rig.GetCutCount();

            SwitchBranch     (rig);
            Assert::AreEqual (kOldMark, rig.ReadDisk());
            rig.Run          (kFrames);

            SwitchBranch     (rig);
            Assert::AreEqual (kSecondWrite, rig.ReadDisk());
            FlushEveryDisk   (rig);
            Assert::AreEqual (kSecondWrite, rig.ReadFile (rig.GetPath()));

            rig.Seek         (fork);
            rig.ReplayToLive();
            Assert::AreEqual (kSecondWrite, rig.ReadDisk());
            Assert::AreEqual (cuts,         rig.GetCutCount());
        }


        //  A disk inserted and then written in one branch. The machine is
        //  between the two when it switches to the branch without the disk.
        static void AssertASwitchBehindLiveLeavesTheFileAlone (Drive kind)
        {
            for (bool isSaved : { true, false })
            {
                Rig           rig     (kind, kOldMark);
                std::string   other   = GetOtherPath (kind);
                uint64_t      between = 0;
                std::wstring  message = isSaved ? L"in the file before" : L"not in the file before";



                rig.SetFile (other, kNewMark);
                (void) ForkHistory (rig);

                rig.Insert (other);
                rig.Run    (kFrames);
                between = rig.GetPosition();
                rig.Run    (kFrames);
                rig.Write  (kSecondWrite, isSaved);
                rig.Run    (1);

                rig.Seek         (between);
                Assert::AreEqual (kNewMark, rig.ReadDisk());

                SwitchBranch     (rig);
                Assert::AreEqual (kOldMark,     rig.ReadDisk());
                Assert::AreEqual (kSecondWrite, rig.ReadFile (other), message.c_str());

                rig.Run          (kFrames);
                FlushEveryDisk   (rig);
                Assert::AreEqual (kSecondWrite, rig.ReadFile (other),         message.c_str());
                Assert::AreEqual (kOldMark,     rig.ReadFile (rig.GetPath()), L"the disk in the drive");
            }
        }


        TEST_METHOD (AFlushOfAHardDiskInAReplayWritesNoFile)
        {
            AssertAReplayedFlushLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (AFlushOfA35InchDiskInAReplayWritesNoFile)
        {
            AssertAReplayedFlushLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (AFlushOfAWozDiskInAReplayWritesNoFile)
        {
            AssertAReplayedFlushLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (GoingOnFromThePastLeavesAHardDisksFile)
        {
            AssertGoingOnLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (GoingOnFromThePastLeavesA35InchDisksFile)
        {
            AssertGoingOnLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (GoingOnFromThePastLeavesAWozDisksFile)
        {
            AssertGoingOnLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (EachSaveBehindLiveWritesTheLiveHardDisk)
        {
            AssertSavesWriteTheLiveDisk (Drive::HardDisk);
        }


        TEST_METHOD (EachSaveBehindLiveWritesTheLive35InchDisk)
        {
            AssertSavesWriteTheLiveDisk (Drive::Floppy35);
        }


        TEST_METHOD (EachSaveBehindLiveWritesTheLiveWozDisk)
        {
            AssertSavesWriteTheLiveDisk (Drive::Woz35, { true });
        }


        TEST_METHOD (EachSaveBehindLiveHasAnUnflushedWriteToTheWozDisk)
        {
            AssertSavesWriteTheLiveDisk (Drive::Woz35, { false });
        }


        TEST_METHOD (AFailedMoveToLiveLeavesAHardDisksFileAlone)
        {
            AssertAFailedMoveToLiveLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (AFailedMoveToLiveLeavesA35InchDisksFileAlone)
        {
            AssertAFailedMoveToLiveLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (AFailedMoveToLiveLeavesAWozDisksFileAlone)
        {
            AssertAFailedMoveToLiveLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (AFailedMoveToLiveLeavesA525InchDisksFileAlone)
        {
            AssertAFailedMoveToLiveLeavesTheFileAlone (Drive::Floppy525);
        }


        TEST_METHOD (ABadReplayLeavesAHardDisksFileAlone)
        {
            AssertABadReplayLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (ABadReplayLeavesA35InchDisksFileAlone)
        {
            AssertABadReplayLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (ABadReplayLeavesAWozDisksFileAlone)
        {
            AssertABadReplayLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (ABadReplayLeavesA525InchDisksFileAlone)
        {
            AssertABadReplayLeavesTheFileAlone (Drive::Floppy525);
        }


        TEST_METHOD (ABadReplayLeavesAMatchingHardDiskOnItsFile)
        {
            AssertABadReplayWritesADiskThatMatches (Drive::HardDisk);
        }


        TEST_METHOD (ABadReplayLeavesAMatching35InchDiskOnItsFile)
        {
            AssertABadReplayWritesADiskThatMatches (Drive::Floppy35);
        }


        TEST_METHOD (ABadReplayLeavesAMatchingWozDiskOnItsFile)
        {
            AssertABadReplayWritesADiskThatMatches (Drive::Woz35);
        }


        TEST_METHOD (ABadReplayLeavesAMatching525InchDiskOnItsFile)
        {
            AssertABadReplayWritesADiskThatMatches (Drive::Floppy525);
        }


        TEST_METHOD (ABadReplayBeforeAnInsertLeavesAHardDisksFileAlone)
        {
            AssertABadReplayBeforeAnInsertLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (ABadReplayBeforeAnInsertLeavesA35InchDisksFileAlone)
        {
            AssertABadReplayBeforeAnInsertLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (ABadReplayBeforeAnInsertLeavesAWozDisksFileAlone)
        {
            AssertABadReplayBeforeAnInsertLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (AMenuCommandBehindLiveSavesTheLiveHardDisk)
        {
            AssertAMenuCommandSavesTheLiveDisk (Drive::HardDisk);
        }


        TEST_METHOD (AMenuCommandBehindLiveSavesTheLive35InchDisk)
        {
            AssertAMenuCommandSavesTheLiveDisk (Drive::Floppy35);
        }


        TEST_METHOD (AMenuCommandBehindLiveSavesTheLiveWozDisk)
        {
            AssertAMenuCommandSavesTheLiveDisk (Drive::Woz35);
        }


        TEST_METHOD (AMenuCommandBehindLiveSavesTheLive525InchDisk)
        {
            AssertAMenuCommandSavesTheLiveDisk (Drive::Floppy525);
        }


        TEST_METHOD (ALoadBehindLiveLeavesAHardDisksFileAlone)
        {
            AssertALoadLeavesTheFileAlone (Drive::HardDisk, true);
        }


        TEST_METHOD (ALoadBehindLiveLeavesA35InchDisksFileAlone)
        {
            AssertALoadLeavesTheFileAlone (Drive::Floppy35, true);
        }


        TEST_METHOD (ALoadBehindLiveLeavesAWozDisksFileAlone)
        {
            AssertALoadLeavesTheFileAlone (Drive::Woz35, true);
        }


        TEST_METHOD (ALoadBehindLiveSavesTheLiveHardDisk)
        {
            AssertALoadLeavesTheFileAlone (Drive::HardDisk, false);
        }


        TEST_METHOD (ALoadBehindLiveSavesTheLive35InchDisk)
        {
            AssertALoadLeavesTheFileAlone (Drive::Floppy35, false);
        }


        TEST_METHOD (ALoadBehindLiveSavesTheLiveWozDisk)
        {
            AssertALoadLeavesTheFileAlone (Drive::Woz35, false);
        }


        TEST_METHOD (ALoadOfTheLiveStateHasTheHardDisk)
        {
            AssertALoadOfTheLiveStateHasTheWrite (Drive::HardDisk);
        }


        TEST_METHOD (ALoadOfTheLiveStateHasThe35InchDisk)
        {
            AssertALoadOfTheLiveStateHasTheWrite (Drive::Floppy35);
        }


        TEST_METHOD (ALoadOfTheLiveStateHasTheWozDisk)
        {
            AssertALoadOfTheLiveStateHasTheWrite (Drive::Woz35);
        }


        TEST_METHOD (ALoadBeforeASwapLeavesAHardDisksFileAlone)
        {
            AssertALoadBeforeASwapLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (ALoadBeforeASwapLeavesA35InchDisksFileAlone)
        {
            AssertALoadBeforeASwapLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (ALoadBeforeASwapLeavesAWozDisksFileAlone)
        {
            AssertALoadBeforeASwapLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (ALoadBeforeASwapLeavesA525InchDisksFileAlone)
        {
            AssertALoadBeforeASwapLeavesTheFileAlone (Drive::Floppy525);
        }


        TEST_METHOD (GoingOnBeforeAnInsertLeavesAHardDisksFileAlone)
        {
            AssertGoingOnBeforeAnInsertLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (GoingOnBeforeAnInsertLeavesA35InchDisksFileAlone)
        {
            AssertGoingOnBeforeAnInsertLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (GoingOnBeforeAnInsertLeavesAWozDisksFileAlone)
        {
            AssertGoingOnBeforeAnInsertLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (GoingOnBeforeAnInsertLeavesA525InchDisksFileAlone)
        {
            AssertGoingOnBeforeAnInsertLeavesTheFileAlone (Drive::Floppy525);
        }


        TEST_METHOD (GoingOnBeforeAnInsertKeepsAnUnflushedWriteToAHardDisk)
        {
            AssertGoingOnBeforeAnInsertKeepsAnUnflushedWrite (Drive::HardDisk);
        }


        TEST_METHOD (GoingOnBeforeAnInsertKeepsAnUnflushedWriteToA35InchDisk)
        {
            AssertGoingOnBeforeAnInsertKeepsAnUnflushedWrite (Drive::Floppy35);
        }


        TEST_METHOD (GoingOnBeforeAnInsertKeepsAnUnflushedWriteToAWozDisk)
        {
            AssertGoingOnBeforeAnInsertKeepsAnUnflushedWrite (Drive::Woz35);
        }


        TEST_METHOD (GoingOnBeforeAnInsertKeepsAnUnflushedWriteToA525InchDisk)
        {
            AssertGoingOnBeforeAnInsertKeepsAnUnflushedWrite (Drive::Floppy525);
        }


        TEST_METHOD (AnUnflushedWriteToAHardDiskReplaysToLive)
        {
            AssertAnUnflushedWriteReplaysToLive (Drive::HardDisk);
        }


        TEST_METHOD (AnUnflushedWriteToA35InchDiskReplaysToLive)
        {
            AssertAnUnflushedWriteReplaysToLive (Drive::Floppy35);
        }


        TEST_METHOD (AnUnflushedWriteToAWozDiskReplaysToLive)
        {
            AssertAnUnflushedWriteReplaysToLive (Drive::Woz35);
        }


        TEST_METHOD (AnUnflushedWriteToA525InchDiskReplaysToLive)
        {
            AssertAnUnflushedWriteReplaysToLive (Drive::Floppy525);
        }


        TEST_METHOD (ASwapBehindLiveSavesTheHardDiskBeside)
        {
            AssertAnEjectSavesTheDiskBeside (Drive::HardDisk);
        }


        TEST_METHOD (AnEjectBehindLiveSavesThe35InchDiskBeside)
        {
            AssertAnEjectSavesTheDiskBeside (Drive::Floppy35);
        }


        TEST_METHOD (AnEjectBehindLiveSavesTheWozDiskBeside)
        {
            AssertAnEjectSavesTheDiskBeside (Drive::Woz35);
        }


        TEST_METHOD (AnEjectBehindLiveSavesThe525InchDiskBeside)
        {
            AssertAnEjectSavesTheDiskBeside (Drive::Floppy525);
        }


        TEST_METHOD (AClientsExitLeavesAKeptHardDiskOnItsNewFile)
        {
            AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive::HardDisk, true);
        }


        TEST_METHOD (AClientsExitLeavesAKept35InchDiskOnItsNewFile)
        {
            AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive::Floppy35, true);
        }


        TEST_METHOD (AClientsExitLeavesAKeptWozDiskOnItsNewFile)
        {
            AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive::Woz35, true);
        }


        TEST_METHOD (AClientsExitSavesAHardDiskToANewFile)
        {
            AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive::HardDisk, false);
        }


        TEST_METHOD (AClientsExitSavesA35InchDiskToANewFile)
        {
            AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive::Floppy35, false);
        }


        TEST_METHOD (AClientsExitSavesAWozDiskToANewFile)
        {
            AssertAClientsExitLeavesTheDiskOnItsNewFile (Drive::Woz35, false);
        }


        TEST_METHOD (ASwitchKeepsAnUnflushedWriteToAHardDisk)
        {
            AssertASwitchKeepsAnUnflushedWrite (Drive::HardDisk);
        }


        TEST_METHOD (ASwitchKeepsAnUnflushedWriteToA35InchDisk)
        {
            AssertASwitchKeepsAnUnflushedWrite (Drive::Floppy35);
        }


        TEST_METHOD (ASwitchKeepsAnUnflushedWriteToAWozDisk)
        {
            AssertASwitchKeepsAnUnflushedWrite (Drive::Woz35);
        }


        TEST_METHOD (ASwitchKeepsAnUnflushedWriteToA525InchDisk)
        {
            AssertASwitchKeepsAnUnflushedWrite (Drive::Floppy525);
        }


        TEST_METHOD (ASwitchBackHasAnUnflushedWriteToAHardDisk)
        {
            AssertASwitchBackHasAnUnflushedWrite (Drive::HardDisk);
        }


        TEST_METHOD (ASwitchBackHasAnUnflushedWriteToA35InchDisk)
        {
            AssertASwitchBackHasAnUnflushedWrite (Drive::Floppy35);
        }


        TEST_METHOD (ASwitchBackHasAnUnflushedWriteToAWozDisk)
        {
            AssertASwitchBackHasAnUnflushedWrite (Drive::Woz35);
        }


        TEST_METHOD (ASwitchBackHasAnUnflushedWriteToA525InchDisk)
        {
            AssertASwitchBackHasAnUnflushedWrite (Drive::Floppy525);
        }


        TEST_METHOD (ASwitchBehindLiveLeavesAHardDisksFileAlone)
        {
            AssertASwitchBehindLiveLeavesTheFileAlone (Drive::HardDisk);
        }


        TEST_METHOD (ASwitchBehindLiveLeavesA35InchDisksFileAlone)
        {
            AssertASwitchBehindLiveLeavesTheFileAlone (Drive::Floppy35);
        }


        TEST_METHOD (ASwitchBehindLiveLeavesAWozDisksFileAlone)
        {
            AssertASwitchBehindLiveLeavesTheFileAlone (Drive::Woz35);
        }


        TEST_METHOD (ASwitchBehindLiveLeavesA525InchDisksFileAlone)
        {
            AssertASwitchBehindLiveLeavesTheFileAlone (Drive::Floppy525);
        }
    };
}