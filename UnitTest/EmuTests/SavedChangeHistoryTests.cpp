#include "Pch.h"

#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/SavedDiskRig.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/ImageChangeMonitor.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedImageLoader.h"
#include "Devices/Disk/UnsavedDiskReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SavedChangeHistoryTests
{
    using namespace SavedDiskRig;
    using namespace Sony35TestDrive;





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
        static constexpr int  kEjectFrames  = 60;


        //  5.25-inch image files in memory, for more than one machine.
        struct Files525
        {
            std::map<std::string, std::vector<Byte>>  bytes;
            std::map<std::string, int64_t>            stamps;



            void Install (DiskImageStore & store)
            {
                store.SetImageReader ([this] (const std::string & path, std::vector<Byte> & outBytes)
                {
                    outBytes = bytes[path];
                    return outBytes.empty() ? E_FAIL : S_OK;
                });

                store.SetFlushSink ([this] (const std::string & path, const std::vector<Byte> & written)
                {
                    bytes[path] = written;
                    stamps[path]++;
                    return S_OK;
                });

                store.SetIdentityReader ([this] (const std::string & path)
                {
                    ImageIdentity  identity;



                    identity.recorded           = true;
                    identity.stamp.sizeBytes    = bytes[path].size();
                    identity.stamp.modifiedUnix = stamps[path];

                    return identity;
                });
            }
        };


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



            RunToSave (source, isFlushed, session);

            return source.Save();
        }


        static void RunToSave (Rig & source, bool isFlushed, Session & session)
        {
            source.Run (kFramesBefore / 2);

            if (source.kind == Drive::HardDisk)
            {
                source.WriteHardDisk (kFirstWrite, isFlushed);
            }

            source.Run (kFramesBefore / 2);
            session.early    = source.GetPosition();
            session.earlySum = source.GetChecksum();
            source.Run (1);

            if (source.kind == Drive::HardDisk)
            {
                source.WriteHardDisk (kSecondWrite, isFlushed);
            }

            source.Run (kFramesBefore);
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


        //  On a temporary machine, the state's disk is in memory after its
        //  history is loaded, and is saved to a new file only once the guest
        //  writes to it.
        static void AssertATemporaryMachinesDiskIsInMemory (Drive kind)
        {
            static constexpr const char               * kLaunchPath = "C:\\Disks\\Launch image";
            Rig                                         source      (kind, kOldMark);
            FakeDiskFileIo                              folder;
            Session                                     session;
            std::vector<Byte>                           state;
            std::vector<MachineStorage::UnsavedImage>   unsaved;



            RunToSave (source, true, session);
            state = source.Save();

            source.SetFile (kLaunchPath, kOtherMark);
            folder.files  = source.io.files;
            folder.stamps = source.io.stamps;

            Rig  rig (kind, kOldMark, kLaunchPath, &folder);

            rig.shell->GetMachine().GetConfig().isTemporary = true;
            rig.Load (state);

            Assert::IsTrue   (rig.GetOldest() < session.early, L"the state's history is loaded");
            Assert::AreEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
            Assert::IsTrue   (rig.GetDrive().IsInMemory(), L"after the load");

            AssertSucceeded  (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
            Assert::AreEqual (folder.files.size(), rig.io.files.size(), L"the guest wrote nothing, so there is no new file");

            rig.Run          (1);
            rig.Write        (kLaterWrite, false);
            AssertSucceeded  (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages after a write");
            Assert::AreEqual (folder.files.size() + 1, rig.io.files.size(), L"the write is in a new file");
            Assert::IsTrue   (rig.io.files[rig.GetPath()] == folder.files[rig.GetPath()], L"the state's file isn't written");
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


        //  The state saved again after the answer, with its history, and
        //  loaded into another machine with the same files. The history from
        //  before the answer is there, with the disk of each point. Going on
        //  from before it, the disk is written, and the changed file isn't.
        static void AssertSavedAfterTheAnswer (Drive kind, ChangeAction action)
        {
            Rig                          rig      (kind, kNewMark);
            Rig                          target   (kind, kOtherMark);
            Session                      session;
            ReverseResult                result;
            std::vector<KeyframeBranch>  branches;
            std::vector<Byte>            state;
            std::vector<Byte>            changed;
            std::string                  path;
            size_t                       files    = 0;
            Byte                         endMark  = (action == ChangeAction::KeepHeld) ? GetSavedMark (kind) : kNewMark;



            LoadState    (rig, true, session);
            AnswerAndRun (rig, action, session);

            state   = rig.Save();
            path    = rig.GetDrive().GetImagePath();
            changed = rig.io.files[rig.GetPath()];
            files   = rig.io.files.size();

            target.io.files  = rig.io.files;
            target.io.stamps = rig.io.stamps;
            target.Load (state);

            Assert::AreEqual (rig.GetOldest(),   target.GetOldest(),                 L"all of history is loaded");
            Assert::AreEqual (session.end,       target.GetPosition());
            Assert::AreEqual (session.endSum,    target.GetChecksum());
            Assert::AreEqual (path,              target.GetDrive().GetImagePath());
            Assert::IsFalse  (target.GetDrive().IsInMemory());

            CheckTravel (target, session, endMark);

            Assert::AreEqual (path,  target.GetDrive().GetImagePath());
            Assert::AreEqual (files, target.io.files.size(), L"no other file is written");

            target.GoOnFrom (session.early);
            target.Run      (kFramesAfter);

            Assert::AreEqual (kLaterWrite, target.ReadDisk());
            Assert::IsTrue   (target.io.files[target.GetPath()] == changed, L"the changed file isn't written");

            target.Seek (session.early);
            Assert::AreEqual (GetEarlyMark (kind), target.ReadDisk());

            target.GetArena().GetBranches (branches);
            AssertSucceeded  (target.GetController().GetSeeker().SwitchBranch (branches[0].id, result), L"SwitchBranch");
            Assert::AreEqual (endMark, target.ReadDisk());
            Assert::AreEqual (path, target.GetDrive().GetImagePath());
            Assert::IsTrue   (target.io.files[target.GetPath()] == changed);

            Assert::IsFalse  (target.Save().empty(), L"and is saved again");
        }


        //  The machine's settings have the disk's new file after either answer.
        //  A machine started with them has that file, and a state saved after
        //  the answer loads into it with its history.
        static void AssertTheNextStartHasTheDisk (Drive kind, ChangeAction action)
        {
            Rig                rig     (kind, kNewMark);
            Session            session;
            std::vector<Byte>  state;
            std::string        path;
            Byte               endMark = (action == ChangeAction::KeepHeld) ? GetSavedMark (kind) : kNewMark;



            LoadState (rig, true, session);
            Assert::AreEqual (rig.GetPath(), rig.shell->GetSavedImage (kDiskSlot));

            AnswerAndRun (rig, action, session);
            path  = rig.GetDrive().GetImagePath();
            state = rig.Save();
            Assert::AreEqual (path, rig.shell->GetSavedImage (kDiskSlot), L"the settings have the disk's file");

            Rig  target (kind, kOtherMark, path, &rig.io);

            Assert::AreEqual (path,    target.GetDrive().GetImagePath());
            Assert::AreEqual (endMark, target.ReadDisk(), L"a start without the state has the disk");

            target.Load (state);
            Assert::AreEqual (rig.GetOldest(), target.GetOldest(), L"all of history is loaded");
            Assert::AreEqual (session.endSum,  target.GetChecksum());
            Assert::AreEqual (path,            target.GetDrive().GetImagePath());

            CheckTravel (target, session, endMark);
        }


        //  A disk swapped for another from the menu, and the state saved with
        //  history and loaded into another machine. With isChanged, another
        //  program changed the first disk's file before the load, and it is
        //  put in the drive from the menu after.
        static void AssertASwapIsSaved (Drive kind, bool isChanged)
        {
            Rig                rig     (kind, kOldMark);
            Rig                target  (kind, kOtherMark);
            Session            session;
            std::string        other   = GetOtherPath (kind);
            std::vector<Byte>  state;
            std::vector<Byte>  changed;



            rig.SetFile (other, kNewMark);

            RunToSave (rig, true, session);
            session.before    = rig.GetPosition();
            session.beforeSum = rig.GetChecksum();

            rig.shell->GetMachine().GetRunner().StepOne();
            rig.Insert (other);
            rig.Run    (kFramesAfter);
            session.end    = rig.GetPosition();
            session.endSum = rig.GetChecksum();
            state          = rig.Save();

            target.io.files  = rig.io.files;
            target.io.stamps = rig.io.stamps;

            if (isChanged)
            {
                target.SetFile (kOtherMark);
                changed = target.io.files[target.GetPath()];
            }

            target.Load (state);
            Assert::AreEqual (rig.GetOldest(), target.GetOldest(), L"all of history is loaded");
            Assert::AreEqual (other, target.GetDrive().GetImagePath());

            CheckTravel (target, session, kNewMark);

            if (isChanged)
            {
                target.Insert (target.GetPath());
                target.Run    (1);
                Assert::AreEqual (kOtherMark, target.ReadDisk());
            }

            target.GoOnFrom (session.early);
            target.Run      (1);
            Assert::AreEqual (kLaterWrite, target.ReadDisk());

            if (isChanged)
            {
                Assert::IsTrue (target.io.files[target.GetPath()] == changed, L"the changed file isn't written");
            }
            else if (kind == Drive::HardDisk)
            {
                Assert::AreEqual (kSecondWrite, target.ReadFile (target.GetPath()), L"the file has a later write than the disk");
                Assert::IsTrue   (target.GetDrive().IsInMemory(), L"the disk is off its file");
            }
            else
            {
                Assert::AreEqual (target.GetPath(), target.GetDrive().GetImagePath());
                Assert::IsFalse  (target.GetDrive().IsInMemory(), L"the disk is on its file");
            }

            Assert::IsTrue (target.io.files[other] == rig.io.files[other], L"the other disk isn't written");
        }


        TEST_METHOD (ATemporaryMachineHasAHardDiskWithHistoryOnlyInMemory)
        {
            AssertATemporaryMachinesDiskIsInMemory (Drive::HardDisk);
        }


        TEST_METHOD (ATemporaryMachineHasA35InchDiskWithHistoryOnlyInMemory)
        {
            AssertATemporaryMachinesDiskIsInMemory (Drive::Floppy35);
        }


        TEST_METHOD (ATemporaryMachineHasAWozDiskWithHistoryOnlyInMemory)
        {
            AssertATemporaryMachinesDiskIsInMemory (Drive::Woz35);
        }


        TEST_METHOD (TheNextStartHasAKept35InchDisk)
        {
            AssertTheNextStartHasTheDisk (Drive::Floppy35, ChangeAction::KeepHeld);
        }


        TEST_METHOD (TheNextStartHasAKeptWozDisk)
        {
            AssertTheNextStartHasTheDisk (Drive::Woz35, ChangeAction::KeepHeld);
        }


        TEST_METHOD (TheNextStartHasAChanged35InchDiskFile)
        {
            AssertTheNextStartHasTheDisk (Drive::Floppy35, ChangeAction::ReloadInPlace);
        }


        //  A disk with writes the changed file doesn't have is on a new file
        //  before the prompt, and the settings have the changed file after the
        //  user picks it.
        TEST_METHOD (TheSettingsHaveTheChangedFileAfterADiskIsSavedBesideIt)
        {
            Rig            rig   (Drive::Floppy35, kNewMark);
            RestoredImage  image;



            rig.SetFile (GetOtherPath (rig.kind), kOldMark);

            image.isHardDisk = false;
            image.slot       = kDiskSlot;
            image.path       = rig.GetPath();
            image.newPath    = GetOtherPath (rig.kind);
            image.file       = RestoredImageFile::Changed;

            rig.shell->GetDisks().ReportRestoredImages ({ image });
            Assert::AreEqual (image.newPath, rig.shell->GetSavedImage (kDiskSlot));

            rig.Insert (image.newPath);
            rig.Answer (ChangeAction::ReloadInPlace);
            Assert::AreEqual (rig.GetPath(), rig.shell->GetSavedImage (kDiskSlot));
        }


        //  A 5.25-inch disk whose file changed is saved to a new file. A replay
        //  across that matches, and so does one in a machine that starts with
        //  the new file and loads the state.
        TEST_METHOD (HistoryIsSavedAfterA525InchDiskMovesToANewFile)
        {
            constexpr int       kFloppySlot = 6;
            const std::string   kPath       = "C:\\Disks\\Floppy.dsk";
            Files525            files;
            Rig                 rig         (Drive::HardDisk, kOldMark);
            Rig                 target      (Drive::HardDisk, kOldMark);
            DiskImageStore    & store       = rig.shell->GetMachine().GetDiskStore();
            DiskImageStore    & other       = target.shell->GetMachine().GetDiskStore();
            DiskImage         * disk        = nullptr;
            uint64_t            early       = 0;
            uint64_t            earlySum    = 0;
            uint64_t            endSum      = 0;
            std::string         path;
            std::vector<Byte>   state;



            files.bytes[kPath] = std::vector<Byte> (DiskImage::kDos33ImageSize, kOldMark);
            files.Install (store);
            files.Install (other);

            AssertSucceeded (store.Mount (kFloppySlot, 0, kPath), L"Mount");
            rig.Run (kFramesBefore);
            early    = rig.GetPosition();
            earlySum = rig.GetChecksum();

            rig.shell->GetMachine().GetRunner().StepOne();
            disk = store.GetImage (kFloppySlot, 0);
            disk->WriteBit (0, 0, disk->ReadBit (0, 0) ^ 1);
            store.NotifyMediaChanged();
            rig.Run (1);

            files.bytes[kPath] = std::vector<Byte> (DiskImage::kDos33ImageSize, kNewMark);
            files.stamps[kPath]++;
            AssertSucceeded (store.GetFlusher().Flush (kFloppySlot, 0), L"Flush");

            path = store.GetSourcePath (kFloppySlot, 0);
            Assert::AreNotEqual (kPath, path, L"the disk is on a new file");

            rig.Run (kFramesAfter);
            endSum = rig.GetChecksum();

            rig.Seek (early);
            Assert::AreEqual (earlySum, rig.GetChecksum());
            rig.ReplayToLive();
            Assert::AreEqual (endSum, rig.GetChecksum());

            state = rig.Save();
            AssertSucceeded (other.Mount (kFloppySlot, 0, path), L"Mount");
            target.Load (state);

            Assert::AreEqual (path,            other.GetSourcePath (kFloppySlot, 0));
            Assert::AreEqual (rig.GetOldest(), target.GetOldest(), L"all of history is loaded");

            target.Seek (early);
            Assert::AreEqual (earlySum, target.GetChecksum());
            target.ReplayToLive();
            Assert::AreEqual (endSum, target.GetChecksum());
        }


        //  The user inserted another disk from the menu, which the settings
        //  don't have. That disk's new file isn't saved in them either.
        TEST_METHOD (AnInsertedDisksNewFileIsNotSavedInTheSettings)
        {
            Rig          rig  (Drive::Floppy35, kOldMark);
            std::string  copy = "C:\\Disks\\Copy.po";



            rig.SetFile  (GetOtherPath (rig.kind), kNewMark);
            rig.Insert   (GetOtherPath (rig.kind));
            rig.SaveAs   (copy);

            Assert::AreEqual (copy,          rig.GetDrive().GetImagePath());
            Assert::AreEqual (rig.GetPath(), rig.shell->GetSavedImage (kDiskSlot));
        }


        TEST_METHOD (A35InchDiskSavedAsAFileIsSavedInTheSettings)
        {
            Rig          rig  (Drive::Floppy35, kOldMark);
            std::string  copy = "C:\\Disks\\Copy.po";



            rig.SaveAs   (copy);
            Assert::AreEqual (copy, rig.shell->GetSavedImage (kDiskSlot));
        }


        //  At exit, a disk whose file changed is saved to a new file, by a
        //  debugger client's exit too.
        TEST_METHOD (A35InchDiskSavedAtExitIsSavedInTheSettings)
        {
            for (bool isClient : { false, true })
            {
                Rig                                        rig     (Drive::Floppy35, kOldMark);
                std::vector<MachineStorage::UnsavedImage>  unsaved;
                std::vector<UnsavedDiskReport>             reports;
                size_t                                     notices = 0;



                rig.shell->SetExitReport ([&notices] (const std::wstring &) { notices++; });

                WriteTrack  (rig.GetSony(), kWriteMark, false);
                rig.SetFile (kNewMark);

                if (isClient)
                {
                    rig.shell->GetDisks().SaveForClientClose (UnsavedDisksChoice::Copy, reports);
                }
                else
                {
                    rig.shell->GetDisks().FlushImagesAtExit (ImageFlush::Writes, unsaved);
                }

                Assert::IsTrue      (unsaved.empty());
                Assert::AreEqual    (isClient ? (size_t) 0 : (size_t) 1, notices);
                Assert::AreNotEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
                Assert::AreEqual    (rig.GetDrive().GetImagePath(), rig.shell->GetSavedImage (kDiskSlot));
            }
        }


        TEST_METHOD (HistoryIsSavedAfterKeepingAHardDisk)
        {
            AssertSavedAfterTheAnswer (Drive::HardDisk, ChangeAction::KeepHeld);
        }


        TEST_METHOD (HistoryIsSavedAfterKeepingA35InchDisk)
        {
            AssertSavedAfterTheAnswer (Drive::Floppy35, ChangeAction::KeepHeld);
        }


        TEST_METHOD (HistoryIsSavedAfterKeepingAWozDisk)
        {
            AssertSavedAfterTheAnswer (Drive::Woz35, ChangeAction::KeepHeld);
        }


        TEST_METHOD (HistoryIsSavedAfterUsingAChangedHardDiskFile)
        {
            AssertSavedAfterTheAnswer (Drive::HardDisk, ChangeAction::ReloadInPlace);
        }


        TEST_METHOD (HistoryIsSavedAfterUsingAChanged35InchDiskFile)
        {
            AssertSavedAfterTheAnswer (Drive::Floppy35, ChangeAction::ReloadInPlace);
        }


        TEST_METHOD (HistoryIsSavedAfterUsingAChangedWozFile)
        {
            AssertSavedAfterTheAnswer (Drive::Woz35, ChangeAction::ReloadInPlace);
        }


        TEST_METHOD (HistoryIsSavedAfterAHardDiskSwap)
        {
            AssertASwapIsSaved (Drive::HardDisk, false);
        }


        TEST_METHOD (HistoryIsSavedAfterA35InchDiskSwap)
        {
            AssertASwapIsSaved (Drive::Floppy35, false);
        }


        TEST_METHOD (HistoryIsSavedAfterAWozDiskSwap)
        {
            AssertASwapIsSaved (Drive::Woz35, false);
        }


        TEST_METHOD (ASwappedOutHardDiskIsNotWrittenOverAChangedFile)
        {
            AssertASwapIsSaved (Drive::HardDisk, true);
        }


        TEST_METHOD (ASwappedOut35InchDiskIsNotWrittenOverAChangedFile)
        {
            AssertASwapIsSaved (Drive::Floppy35, true);
        }


        TEST_METHOD (ASwappedOutWozDiskIsNotWrittenOverAChangedFile)
        {
            AssertASwapIsSaved (Drive::Woz35, true);
        }


        //  A 3.5-inch disk ejected during the history, and the drive empty when
        //  the state is saved.
        TEST_METHOD (HistoryIsSavedAfterA35InchDiskIsEjected)
        {
            Rig                rig    (Drive::Floppy35, kOldMark);
            Rig                target (Drive::Floppy35, kOldMark);
            uint64_t           early  = 0;
            std::vector<Byte>  state;



            rig.Run (kFramesBefore);
            early = rig.GetPosition();

            rig.shell->GetMachine().GetRunner().StepOne();
            rig.Dispatch (IDM_FLOPPY35_EJECT, std::format ("{} 0", kDiskSlot));
            rig.Run (kFramesAfter);
            state = rig.Save();

            target.Load (state);
            Assert::IsFalse  (target.GetSony().HasDisk());

            target.Seek (early);
            Assert::AreEqual (kOldMark, target.ReadDisk());
            Assert::AreEqual (target.GetPath(), target.GetDrive().GetImagePath());

            target.ReplayToLive();
            Assert::IsFalse  (target.GetSony().HasDisk());
        }


        //  A drive's saved history with a part missing, or for another disk, is
        //  bad data, and the drive is as it was.
        TEST_METHOD (ADamaged35InchDriveHistoryIsBadData)
        {
            constexpr uint64_t    kUnknownId = 99;
            Rig                   rig     (Drive::Floppy35, kOldMark);
            MachineStorage      & storage = rig.shell->GetMachine().GetStorage();
            std::vector<Byte>     partial (BlockDeviceMedia::kBlockBytes, 0);
            uint64_t              sum     = 0;
            SavedImageHistory     images;
            SavedImageHistory     damaged;
            auto                  assertBad = [&storage, &damaged] (const wchar_t * what)
            {
                Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), storage.RestoreImageHistory (1, 1, damaged), what);
            };



            rig.Run (kFramesBefore);
            rig.shell->GetMachine().GetRunner().StepOne();
            rig.SetFile (GetOtherPath (rig.kind), kNewMark);
            rig.Insert  (GetOtherPath (rig.kind));
            sum = rig.GetChecksum();

            AssertSucceeded  (storage.SaveImageHistory (std::vector<uint64_t> { rig.GetArena().GetInfo (0).id }, images), L"SaveImageHistory");
            Assert::AreEqual<size_t> (1, images.floppies35[0].retained.size());

            damaged = images;
            damaged.floppies35[0].keyframeIds[0] = kUnknownId;
            assertBad (L"a keyframe's disk isn't there");

            damaged = images;
            damaged.floppies35[0].retained[0].mediaId = damaged.floppies35[0].mediaId;
            assertBad (L"two disks have one number");

            damaged = images;
            damaged.floppies35[0].paths.clear();
            assertBad (L"the disk in the drive has no path");

            damaged = images;
            AssertSucceeded (PackedImage::Pack (partial, damaged.floppies35[0].retained[0].image), L"Pack");
            assertBad (L"the image isn't a disk's size");

            damaged.floppies35[0].retained[0].isWoz = true;
            assertBad (L"the image isn't a WOZ file");

            Assert::AreEqual (sum, rig.GetChecksum());
            Assert::AreEqual<size_t> (1, rig.GetSony().GetHistoryCount());
        }


        //  A 3.5-inch disk written during the history, which has the disk from
        //  before the write and from after it.
        TEST_METHOD (HistoryIsSavedWithAWritten35InchDisk)
        {
            for (Drive kind : { Drive::Floppy35, Drive::Woz35 })
            {
                Rig                rig    (kind, kOldMark);
                Rig                target (kind, kOtherMark);
                uint64_t           early  = 0;
                std::vector<Byte>  state;



                rig.Run (kFramesBefore);
                early = rig.GetPosition();

                rig.shell->GetMachine().GetRunner().StepOne();
                WriteTrack (rig.GetSony(), kWriteMark);
                rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
                rig.Run (kFramesAfter);
                state = rig.Save();

                target.io.files  = rig.io.files;
                target.io.stamps = rig.io.stamps;
                target.Load (state);
                Assert::AreEqual (kWriteMark, target.ReadDisk());

                target.Seek (early);
                Assert::AreEqual (kOldMark, target.ReadDisk());

                target.ReplayToLive();
                Assert::AreEqual (kWriteMark, target.ReadDisk());

                target.GoOnFrom (early);
                Assert::AreEqual (kLaterWrite, target.ReadDisk());
                Assert::AreEqual (kWriteMark,  target.ReadFile (target.GetPath()), L"the file has the disk with the write");
            }
        }


        //  The disk's new file is changed too, by the next load, which saves
        //  the disk to another one: history has the disk under its first path.
        TEST_METHOD (HistoryLoadsWithADiskThatMovesAgain)
        {
            Rig                rig     (Drive::HardDisk, kNewMark);
            Rig                target  (Drive::HardDisk, kOtherMark);
            Session            session;
            std::string        path;
            std::vector<Byte>  state;



            LoadState    (rig, true, session);
            AnswerAndRun (rig, ChangeAction::KeepHeld, session);

            rig.shell->GetMachine().GetRunner().StepOne();
            rig.WriteHardDisk (kLaterWrite, false);
            rig.Run (1);
            session.end    = rig.GetPosition();
            session.endSum = rig.GetChecksum();
            state          = rig.Save();
            path           = rig.GetDrive().GetImagePath();

            target.io.files  = rig.io.files;
            target.io.stamps = rig.io.stamps;
            target.SetFile (path, kOtherMark);
            target.Load    (state);

            Assert::AreNotEqual (path, target.GetDrive().GetImagePath());
            Assert::AreEqual    (target.GetPath(), target.GetMedia().GetFirstPath());
            CheckTravel (target, session, kLaterWrite);
        }


        //  A history section with the version before this one isn't loaded, and
        //  the state is.
        TEST_METHOD (HistoryOfTheEarlierVersionIsNotLoaded)
        {
            Rig                rig     (Drive::HardDisk, kNewMark);
            Rig                target  (Drive::HardDisk, kOtherMark);
            Session            session;
            std::vector<Byte>  state;



            LoadState    (rig, true, session);
            AnswerAndRun (rig, ChangeAction::ReloadInPlace, session);
            state = rig.Save (true);

            target.io.files  = rig.io.files;
            target.io.stamps = rig.io.stamps;
            target.Load (state);

            Assert::AreEqual (rig.shell->GetMachine().GetCpu()->GetX(), target.shell->GetMachine().GetCpu()->GetX(), L"the state is loaded");
            Assert::AreEqual (kNewMark, target.ReadDisk());
            Assert::AreEqual (target.GetPosition(), target.GetOldest(), L"history begins at the load");
            Assert::IsTrue   (target.shell->GetHistory().IsRecording());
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
        //  to its new file. A replay across the save matches.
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

                //  The seek flushes the track before it stores the live end.
                rig.shell->GetMachine().GetStorage().FlushBeforeHistory();
                session.end    = rig.GetPosition();
                session.endSum = rig.GetChecksum();

                CheckTravel (rig, session, kWriteMark);
            }
        }


        //  Save As for a disk with a track that wasn't flushed. The file gets
        //  the track, and the machine's state is the same after the save, so
        //  history doesn't fork and a replay across the save matches. Behind
        //  live, nothing is saved.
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

                    rig.SaveAs   (path);

                    if (isBehind)
                    {
                        Assert::AreEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
                        Assert::IsFalse  (rig.io.files.contains (path), L"nothing is saved behind live");
                    }
                    else
                    {
                        Assert::AreEqual (path,       rig.GetDrive().GetImagePath());
                        Assert::AreEqual (kWriteMark, rig.ReadFile (path), L"the file has the track");
                    }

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
                    Assert::AreEqual (kWriteMark, rig.ReadFile (isBehind ? rig.GetPath() : path), L"after a flush");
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
            Rig           rig   (Drive::HardDisk, kOldMark, kpszStockImage);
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
                    Assert::AreEqual (kOldMark, rig.ReadDisk());

                    rig.ReplayToLive();
                    Assert::AreEqual (session.endSum, rig.GetChecksum());
                    Assert::AreEqual (isKept ? kOldMark : kNewMark, rig.ReadDisk());
                }
            }
        }


        //  The load reports the changed file, and the start of history after
        //  it doesn't report it again. Once the changed file is in, the disk
        //  from before it is reported when the machine goes on with that disk.
        TEST_METHOD (AChangedHardDiskFileIsReportedOnce)
        {
            Rig                         rig      (Drive::HardDisk, kNewMark);
            MachineStorage            & storage  = rig.shell->GetMachine().GetStorage();
            Session                     session;
            std::vector<HRESULT>        returned;
            std::vector<RestoredImage>  images;



            storage.SetHardDiskReturnListener ([&returned] (int, int, const std::string &, HRESULT hr) { returned.push_back (hr); });

            LoadState (rig, true, session);
            storage.SetImageListener ([&images] (const RestoredImage & image) { images.push_back (image); });

            rig.Answer (ChangeAction::ReloadInPlace);
            rig.Run    (1);
            Assert::AreEqual<size_t> (0, returned.size() + images.size(), L"after the answer");

            rig.Seek (session.early);
            AssertSucceeded (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            Assert::AreEqual<size_t> (1, images.size(),   L"after going on from before the answer");
            Assert::AreEqual<size_t> (0, returned.size(), L"not a second time");
            Assert::IsTrue           (images[0].isInMemory);
            Assert::AreEqual         (rig.GetPath(), images[0].path);
        }


        //  With no answer to the prompt, another disk goes in the drive. The
        //  state's disk is in no file, so it is saved to a new one first.
        TEST_METHOD (AStateDiskInMemoryIsSavedBeforeAnotherReplacesIt)
        {
            for (Drive kind : { Drive::HardDisk, Drive::Floppy35 })
            {
                Rig                rig     (kind, kNewMark);
                Session            session;
                std::vector<Byte>  changed;



                rig.SetFile (GetOtherPath (kind), kOtherMark);

                LoadState (rig, true, session);
                changed = rig.io.files[rig.GetPath()];

                rig.shell->GetMachine().GetRunner().StepOne();
                rig.Insert (GetOtherPath (kind));
                rig.Run    (kFramesAfter);

                session.end    = rig.GetPosition();
                session.endSum = rig.GetChecksum();

                Assert::AreEqual (session.writes + 1, rig.io.files.size(), L"the state's disk is in a new file");
                Assert::IsTrue   (rig.io.files[rig.GetPath()] == changed,  L"the changed file isn't written");

                CheckTravel (rig, session, kOtherMark);
            }
        }


        //  A 3.5-inch disk that can't be saved stays in the drive when the user
        //  or the guest ejects it, with its unflushed track on the disk. A
        //  replay across the eject matches.
        static void CheckFailedEject (bool isGuest)
        {
            Rig      rig     (Drive::Floppy35, kNewMark);
            Session  session;



            LoadState (rig, true, session);

            rig.shell->GetMachine().GetRunner().StepOne();
            WriteTrack (rig.GetSony(), kWriteMark, false);
            rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
            rig.Run (1);

            rig.io.failNextWrite = true;

            if (isGuest)
            {
                Command (rig.GetSony(), kCmdEject);
                rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
            }
            else
            {
                rig.Dispatch (IDM_FLOPPY35_EJECT, std::format ("{} 0", kDiskSlot));
            }

            rig.Run (kEjectFrames);

            Assert::IsFalse (rig.io.failNextWrite, L"the save failed");
            Assert::IsTrue  (rig.GetSony().HasDisk());

            session.end    = rig.GetPosition();
            session.endSum = rig.GetChecksum();

            CheckTravel (rig, session, kWriteMark);
        }


        TEST_METHOD (AFailedEjectByTheUserKeepsHistory)
        {
            CheckFailedEject (false);
        }


        TEST_METHOD (AFailedEjectByTheGuestKeepsHistory)
        {
            CheckFailedEject (true);
        }


        //  After a flush fails, the monitor flushes the disk again while the
        //  guest is writing the next track. A replay across it matches.
        TEST_METHOD (AFlushRepeatedByTheMonitorKeepsHistory)
        {
            Rig                 rig     (Drive::Floppy35, kOldMark);
            ImageChangeMonitor  monitor (rig.shell->GetMachine().GetStorage());
            uint64_t            early   = 0;



            rig.Run (kFramesBefore);
            early = rig.GetPosition();

            rig.shell->GetMachine().GetRunner().StepOne();
            rig.io.failNextWrite = true;
            WriteTrack (rig.GetSony(), kWriteMark);
            WriteTrack (rig.GetSony(), kLaterWrite, false);
            rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
            rig.Run (1);

            Assert::IsTrue (rig.GetDrive().HasFlushFailed());
            monitor.Check (ImageChangeMonitor::kPollMs);
            monitor.Check (ImageChangeMonitor::kPollMs * 2);
            Assert::IsFalse  (rig.GetDrive().HasFlushFailed());
            Assert::AreEqual (kLaterWrite, rig.ReadFile (rig.GetPath()));

            rig.Run  (kFramesAfter);
            rig.Seek (early);
            rig.ReplayToLive();
            Assert::AreEqual (kLaterWrite, rig.ReadDisk());
        }


        //  A debugger client's exit flushes the disks, and Casso is left open
        //  for one that can't be saved. A replay across it matches.
        TEST_METHOD (AClientsExitThatFailsKeepsHistory)
        {
            Rig          rig     (Drive::Floppy35, kOldMark);
            uint64_t     early   = 0;
            ExitOutcome  outcome;



            rig.Run (kFramesBefore);
            early = rig.GetPosition();

            rig.shell->GetMachine().GetRunner().StepOne();
            WriteTrack (rig.GetSony(), kWriteMark, false);
            rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
            rig.Run (1);

            rig.io.failNextWrite = true;
            outcome              = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Fail });

            Assert::IsFalse (outcome.IsClosing(), L"Casso is open");
            Assert::IsFalse (rig.io.failNextWrite, L"the save failed");

            rig.Run  (kFramesAfter);
            rig.Seek (early);
            rig.ReplayToLive();
            Assert::AreEqual (kWriteMark, rig.ReadDisk());
        }


        //  At exit the history is saved, recording stops, and the disks are
        //  flushed before the state is saved. The disk has an unflushed track
        //  in the history, and a flushed one in the state.
        TEST_METHOD (HistoryLoadsAfterADiskIsFlushedAtExit)
        {
            Rig                                        rig      (Drive::Floppy35, kOldMark);
            Rig                                        target   (Drive::Floppy35, kOtherMark);
            uint64_t                                   early    = 0;
            uint64_t                                   resumeAt = 0;
            std::vector<Byte>                          history;
            std::vector<Byte>                          state;
            std::vector<MachineStorage::UnsavedImage>  unsaved;
            MachineStateError                          error;



            rig.Run (kFramesBefore);
            early = rig.GetPosition();

            rig.shell->GetMachine().GetRunner().StepOne();
            WriteTrack (rig.GetSony(), kWriteMark, false);
            rig.shell->GetMachine().GetDiskStore().NotifyMediaChanged();
            rig.Run (1);

            AssertSucceeded (rig.shell->GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
            rig.shell->GetHistory().StopRecording();
            AssertSucceeded (rig.shell->GetMachine().GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");
            AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), std::vector<Byte>(), history, state, error), L"Build");

            target.io.files  = rig.io.files;
            target.io.stamps = rig.io.stamps;
            target.Load (state);
            Assert::IsTrue (target.GetOldest() < early, L"the state's history is loaded");

            target.Run  (kFramesAfter);
            target.Seek (early);
            target.ReplayToLive();
            Assert::AreEqual (kWriteMark, target.ReadDisk());
        }
    };
}
