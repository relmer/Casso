#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/HostFileVersions.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/ReverseSessionRig.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "HResultAssert.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/CpuManager.h"
#include "Shell/SavedImageLoader.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Floppy35HistoryTests
//
//  3.5-inch disk changes under reverse execution: each is posted as the menus
//  post it, journaled, and applied to the machine. A rewind to before it has
//  the disk from then in the drive, and a replay across it ends with the live
//  run's machine.
//
////////////////////////////////////////////////////////////////////////////////

namespace Floppy35HistoryTests
{
    using namespace Sony35TestDrive;


    static constexpr int          kSlot         = 5;
    static constexpr uint64_t     kRunCycles    = 60000;



    //  The UniDisk 3.5 interface card in slot 5 with two drives, the first
    //  with the old disk.
    static TestMachine::BlockCard  MakeCard (const std::string & image = kOldPath)
    {
        TestMachine::BlockCard  card;



        card.slot   = kSlot;
        card.device = kpszLironCardDevice;
        card.ports.assign (2, PortConfig {});

        for (PortConfig & port : card.ports)
        {
            port.device = kpszUniDisk35Device;
        }

        card.ports[0].image = image;

        return card;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Session
    //
    //  An enhanced //e recording history, with the UniDisk card and the
    //  disks' files in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct Session
    {
        FakeDiskFileIo                      io;
        std::unique_ptr<TestMachine>        machine;
        std::unique_ptr<ReverseController>  controller;
        int                                 lost = 0;
        std::string                         movedFrom;
        std::string                         movedTo;

        Session()
        {
            HRESULT  hr = S_OK;



            AddFile (io, kOldPath, kOldMark);
            AddFile (io, kNewPath, kNewMark);

            machine    = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, std::vector<TestMachine::BlockCard> { MakeCard() }, io);
            controller = std::make_unique<ReverseController> (*machine);

            machine->GetStorage().SetImageListener ([this] (const RestoredImage & image)
            {
                lost += image.isInMemory ? 1 : 0;

                if (!image.newPath.empty())
                {
                    Assert::IsTrue   (image.file == RestoredImageFile::Changed && image.isInDrive, L"the prompt is about the disk in the drive");
                    Assert::AreEqual (kSlot, image.slot);

                    movedFrom = image.path;
                    movedTo   = image.newPath;
                }
            });

            hr = controller->Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");
        }

        Sony35Drive &  GetDrive (int drive = 0)
        {
            return *machine->GetStorage().FindFloppy35 (kSlot, drive);
        }

        uint64_t  GetPosition()
        {
            return machine->GetRunner().GetPosition();
        }

        void  Run()
        {
            machine->GetRunner().RunCycles (kRunCycles);
        }

        //  Journals a command and applies it, as the CPU thread does.
        void  Post (const EmulatorCommand & cmd)
        {
            InputRecord     input;
            MountDiagnosis  diagnosis;
            std::wstring    error;
            HRESULT         hr       = S_OK;



            Assert::IsTrue (CpuCommandDispatcher::TryGetJournalInput (cmd, input, &machine->GetStorage()), L"the command is journaled");
            machine->GetHostInput().Record (input.kind, input.value, input.detail, input.payload);

            if (input.kind == InputKind::Floppy35Mount)
            {
                hr = machine->GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, kSlot, input.value, input.payload, diagnosis, error);
            }
            else
            {
                hr = machine->GetStorage().EjectFloppy35 (kSlot, input.value);
            }

            AssertSucceeded (hr, L"the command");
        }

        void  Seek (uint64_t position)
        {
            ReverseResult  result;
            HRESULT        hr     = controller->GetSeeker().SeekToPosition (position, result);



            AssertSucceeded (hr, L"SeekToPosition");
            Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
            Assert::AreEqual (position, GetPosition());
        }

        //  The end of history is the machine's position from here on.
        void  GoLive()
        {
            HRESULT  hr = controller->GetSeeker().OnMachineChanged();



            AssertSucceeded (hr, L"OnMachineChanged");
        }

        //  The one branch left behind is the active path after this.
        void  SwitchToOtherBranch()
        {
            std::vector<KeyframeBranch>  branches;
            ReverseResult                result;
            HRESULT                      hr = S_OK;



            controller->GetKeyframes().GetArena().GetBranches (branches);
            Assert::AreEqual<size_t> (1, branches.size(), L"a branch left behind");

            hr = controller->GetSeeker().SwitchBranch (branches[0].id, result);
            AssertSucceeded (hr, L"SwitchBranch");
            Assert::IsTrue  (result.outcome == ReverseOutcome::Moved);
        }





        //  Runs, posts the command and runs on; then rewinds to before the
        //  command and replays to the end, twice. The machine at each end is
        //  the live run's. Returns the position before the command.
        uint64_t  RunAcross (const EmulatorCommand & cmd)
        {
            uint64_t  before    = 0;
            uint64_t  beforeSum = 0;
            uint64_t  end       = 0;
            uint64_t  endSum    = 0;



            Run();
            before    = GetPosition();
            beforeSum = ReverseSessionRig::Checksum (*machine);
            machine->GetRunner().StepOne();

            Post (cmd);

            Run();
            end    = GetPosition();
            endSum = ReverseSessionRig::Checksum (*machine);

            for (int pass = 0; pass < 2; pass++)
            {
                Seek (before);
                Assert::AreEqual (beforeSum, ReverseSessionRig::Checksum (*machine), L"the machine before the command");

                Seek (end);
                Assert::AreEqual (endSum, ReverseSessionRig::Checksum (*machine), L"the machine after the command");
            }

            return before;
        }
    };





    TEST_CLASS (Floppy35HistoryTests)
    {
    public:

        TEST_METHOD (AReplayAcrossAnInsertHasEachSidesDisk)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kNewPath });



            Assert::AreEqual (std::string (kNewPath), session.GetDrive().GetImagePath());
            Assert::AreEqual (kNewMark, ReadMark (session.GetDrive()));

            session.Seek (before);
            Assert::AreEqual (std::string (kOldPath), session.GetDrive().GetImagePath());
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));
        }


        TEST_METHOD (AReplayAcrossAnEjectHasTheDiskBeforeIt)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_EJECT, "5 0" });



            Assert::IsFalse (session.GetDrive().HasDisk());

            session.Seek (before);
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));
        }


        TEST_METHOD (AReplayAcrossAnInsertInAnEmptyDrive)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_INSERT, std::string ("5 1 ") + kNewPath });



            Assert::AreEqual (kNewMark, ReadMark (session.GetDrive (1)));

            session.Seek (before);
            Assert::IsFalse (session.GetDrive (1).HasDisk());
        }


        //  THE SAME PATH WITH OTHER CONTENTS is another disk: each side of the
        //  insert has the contents from then.
        TEST_METHOD (AFileChangedBetweenTwoInsertsIsTwoDisks)
        {
            Session   session;
            uint64_t  before  = 0;
            uint64_t  end     = 0;



            session.Run();
            before = session.GetPosition();
            session.machine->GetRunner().StepOne();

            session.Post ({ IDM_FLOPPY35_EJECT, "5 0" });
            session.Run();

            AddFile (session.io, kOldPath, kNewMark);
            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kOldPath });
            session.Run();
            end = session.GetPosition();

            session.Seek (before);
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));

            session.Seek (end);
            Assert::AreEqual (kNewMark, ReadMark (session.GetDrive()));
        }


        //  GOING ON FROM BEFORE AN EJECT, the disk is on its file again: a
        //  later write is in the file.
        TEST_METHOD (GoingOnFromBeforeAnEjectWritesTheFile)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_EJECT, "5 0" });



            session.Seek (before);
            session.GoLive();

            Assert::AreEqual (0, session.lost, L"the file opened");
            Assert::AreEqual (kOldMark, session.io.files[kOldPath][0]);

            WriteTrack (session.GetDrive(), kWriteMark);
            Assert::AreEqual (kWriteMark, session.io.files[kOldPath][0]);
        }


        //  A write after the point the machine goes on from is not on the disk.
        //  Its file has the write, so the disk is in memory.
        TEST_METHOD (GoingOnFromBeforeAWriteAndAnEjectLeavesTheFile)
        {
            Session   session;
            uint64_t  before  = 0;



            session.Run();
            before = session.GetPosition();
            session.machine->GetRunner().StepOne();

            WriteTrack (session.GetDrive(), kWriteMark);
            session.machine->GetDiskStore().NotifyMediaChanged();
            session.Run();
            session.Post ({ IDM_FLOPPY35_EJECT, "5 0" });
            session.Run();
            Assert::AreEqual (kWriteMark, session.io.files[kOldPath][0]);

            session.Seek (before);
            session.GoLive();

            Assert::AreEqual (1, session.lost, L"the disk in memory is reported");
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));
            Assert::AreEqual (kWriteMark, session.io.files[kOldPath][0]);
        }


        //  A FILE ANOTHER PROGRAM CHANGED AFTER THE EJECT isn't written. The
        //  disk goes to a new file beside it, which its writes are in, and a
        //  rewind to before the eject has the disk.
        TEST_METHOD (GoingOnWithAFileChangedOutsideCassoSavesTheDiskBesideIt)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_EJECT, "5 0" });
            uint64_t  end     = 0;



            session.Seek (before);
            AddFile (session.io, kOldPath, kNewMark);
            session.io.stamps[kOldPath].modifiedUnix++;
            session.GoLive();

            Assert::AreEqual (0, session.lost);
            Assert::AreEqual (kNewMark, session.io.files[kOldPath][0], L"the other program's file");
            Assert::AreEqual (std::string (kOldPath), session.movedFrom);
            Assert::IsTrue   (session.movedTo.starts_with ("old.") && session.movedTo.ends_with (".po"));
            Assert::AreEqual (session.movedTo, session.GetDrive().GetImagePath());
            Assert::AreEqual (kDiskBytes, session.io.files[session.movedTo].size());
            Assert::AreEqual (kOldMark, session.io.files[session.movedTo][0]);
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));

            session.Run();
            end = session.GetPosition();
            session.Seek (before);
            session.Seek (end);

            WriteTrack (session.GetDrive(), kWriteMark);
            Assert::AreEqual (kWriteMark, session.io.files[session.movedTo][0]);
            Assert::AreEqual (kNewMark, session.io.files[kOldPath][0]);
        }


        //  A file with a later time and the disk's contents is the disk's file.
        TEST_METHOD (GoingOnWithAFileSavedAgainWithTheSameContentsUsesIt)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_EJECT, "5 0" });



            session.Seek (before);
            session.io.stamps[kOldPath].modifiedUnix++;
            session.GoLive();

            Assert::AreEqual (std::string(), session.movedTo);
            Assert::AreEqual (std::string (kOldPath), session.GetDrive().GetImagePath());

            WriteTrack (session.GetDrive(), kWriteMark);
            Assert::AreEqual (kWriteMark, session.io.files[kOldPath][0]);
        }


        //  A file changed between an eject and a second insert of it has the
        //  other program's contents, before the first eject too.
        TEST_METHOD (GoingOnFromBeforeAnEjectAndAnInsertOfTheChangedFileLeavesIt)
        {
            Session   session;
            uint64_t  before  = 0;



            session.Run();
            before = session.GetPosition();
            session.machine->GetRunner().StepOne();
            session.Post ({ IDM_FLOPPY35_EJECT, "5 0" });

            AddFile (session.io, kOldPath, kNewMark);
            session.io.stamps[kOldPath].modifiedUnix++;
            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kOldPath });
            session.Run();
            session.Post ({ IDM_FLOPPY35_EJECT, "5 0" });
            session.Run();

            session.Seek (before);
            session.GoLive();

            Assert::AreEqual (kNewMark, session.io.files[kOldPath][0]);
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));
            Assert::AreEqual (1, session.lost, L"the disk in memory is reported");
        }


        //  The version goes up only for a change that isn't Casso's.
        TEST_METHOD (AFilesVersionChangesWithAnotherProgramsWrites)
        {
            FakeDiskFileIo    io;
            HostFileVersions  versions;
            uint64_t          first    = 0;
            uint64_t          second   = 0;



            AddFile (io, kOldPath, kOldMark);
            first = versions.Open (io, kOldPath);

            io.stamps[kOldPath].modifiedUnix++;
            io.stamps["OLD.PO"] = io.stamps[kOldPath];
            versions.Close (io, kOldPath, false);
            Assert::IsTrue  (versions.IsCurrent (io, kOldPath, first), L"Casso's write");
            Assert::IsTrue  (versions.IsCurrent (io, "OLD.PO", first), L"a path in another case");

            io.stamps[kOldPath].modifiedUnix++;
            Assert::IsFalse (versions.IsCurrent (io, kOldPath, first), L"another program's write");

            second = versions.Open (io, kOldPath);
            versions.Close (io, kOldPath, true);
            Assert::IsFalse (versions.IsCurrent (io, kOldPath, second), L"another program's write to an open file");
        }


        //  With its file gone, the disk is in memory and is reported.
        TEST_METHOD (GoingOnWithTheFileGoneReportsTheDisk)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_EJECT, "5 0" });



            session.Seek (before);
            session.io.files.erase  (kOldPath);
            session.io.stamps.erase (kOldPath);
            session.GoLive();

            Assert::AreEqual (1, session.lost);
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));
        }


        //  A disk that moved to the other drive is in the first one before the
        //  move, and goes on from there on its file.
        TEST_METHOD (GoingOnFromBeforeAMoveBetweenDrivesHasTheDiskInTheFirst)
        {
            Session   session;
            uint64_t  before  = session.RunAcross ({ IDM_FLOPPY35_INSERT, std::string ("5 1 ") + kOldPath });



            Assert::IsFalse (session.GetDrive (0).HasDisk());
            Assert::IsTrue  (session.GetDrive (1).HasDisk());

            session.Seek (before);
            Assert::IsTrue  (session.GetDrive (0).HasDisk());
            Assert::IsFalse (session.GetDrive (1).HasDisk());

            session.GoLive();
            Assert::AreEqual (0, session.lost, L"the second drive released the file");

            WriteTrack (session.GetDrive (0), kWriteMark);
            Assert::AreEqual (kWriteMark, session.io.files[kOldPath][0]);
        }


        //  A SWITCH TO A BRANCH puts its disk in the drive, on its file, with
        //  the writes made there.
        TEST_METHOD (ASwitchPutsBackTheBranchsDisk)
        {
            Session   session;
            uint64_t  before  = 0;



            session.Run();
            before = session.GetPosition();
            session.machine->GetRunner().StepOne();

            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kNewPath });
            session.Run();
            WriteTrack (session.GetDrive(), kWriteMark);
            session.machine->GetDiskStore().NotifyMediaChanged();
            session.Run();

            session.Seek (before);
            session.GoLive();
            session.Run();
            Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));

            for (int pass = 0; pass < 2; pass++)
            {
                session.SwitchToOtherBranch();
                Assert::AreEqual (std::string (kNewPath), session.GetDrive().GetImagePath());
                Assert::AreEqual (kWriteMark, ReadMark (session.GetDrive()));
                Assert::AreEqual (kWriteMark, session.io.files[kNewPath][0]);

                session.SwitchToOtherBranch();
                Assert::AreEqual (std::string (kOldPath), session.GetDrive().GetImagePath());
                Assert::AreEqual (kOldMark, ReadMark (session.GetDrive()));
            }

            Assert::AreEqual (0, session.lost, L"each disk is on its file");
        }


        //  A disk is inserted, the machine goes live before that, and another
        //  program changes the disk's file: before the machine goes live, with
        //  the disk on the file, or after. Then a switch back to the disk.
        static void  AssertSwitchSavesBesideFile (const std::string & path, const std::vector<Byte> & disk, const std::vector<Byte> & changed, bool isBeforeLeaving)
        {
            Session      session;
            uint64_t     before = 0;
            std::string  copy;



            session.io.files[path]  = disk;
            session.io.stamps[path] = FileStamp { disk.size(), 1 };

            session.Run();
            before = session.GetPosition();
            session.machine->GetRunner().StepOne();
            session.Post ({ IDM_FLOPPY35_INSERT, "5 0 " + path });
            session.Run();
            session.Seek (before);

            if (!isBeforeLeaving)
            {
                session.GoLive();
            }

            session.io.files[path]  = changed;
            session.io.stamps[path] = FileStamp { changed.size(), 2 };

            if (isBeforeLeaving)
            {
                session.GoLive();
            }

            session.Run();
            session.SwitchToOtherBranch();
            copy = session.movedTo;

            Assert::AreEqual (0, session.lost);
            Assert::AreEqual (path, session.movedFrom);
            Assert::AreEqual (copy, session.GetDrive().GetImagePath());
            Assert::AreEqual (kNewMark, ReadMark (session.GetDrive()));
            Assert::IsTrue   (session.io.files[path] == changed, L"the other program's file");

            session.SwitchToOtherBranch();
            Assert::AreEqual (std::string (kOldPath), session.GetDrive().GetImagePath());

            session.SwitchToOtherBranch();
            Assert::AreEqual (copy, session.GetDrive().GetImagePath(), L"the disk is on the new file");
            Assert::AreEqual (kNewMark, ReadMark (session.GetDrive()));
            Assert::IsTrue   (session.io.files[path] == changed, L"the other program's file after two more switches");
        }


        //  A BRANCH'S FILE ANOTHER PROGRAM CHANGED isn't written when the
        //  branch is switched to: its disk goes to a new file. A block image is
        //  read from its file, so a change made with the disk on the file is a
        //  change to the disk, and only a WOZ image is tested with one.
        TEST_METHOD (ASwitchWithABlockFileChangedOutsideCassoSavesTheDiskBesideIt)
        {
            std::vector<Byte>  disk    (kDiskBytes, kNewMark);
            std::vector<Byte>  changed (kDiskBytes, kWriteMark);



            AssertSwitchSavesBesideFile (kNewPath, disk, changed, false);
        }


        TEST_METHOD (ASwitchWithAWozFileChangedOutsideCassoSavesTheDiskBesideIt)
        {
            std::vector<Byte>  disk    (kDiskBytes, kNewMark);
            std::vector<Byte>  changed (kDiskBytes, kWriteMark);



            AssertSwitchSavesBesideFile (kWozPath, Woz35Builder::Build (disk), Woz35Builder::Build (changed), false);
        }


        TEST_METHOD (ASwitchWithAWozFileChangedWhileTheDiskWasOnItSavesTheDiskBesideIt)
        {
            std::vector<Byte>  disk    (kDiskBytes, kNewMark);
            std::vector<Byte>  changed (kDiskBytes, kWriteMark);



            AssertSwitchSavesBesideFile (kWozPath, Woz35Builder::Build (disk), Woz35Builder::Build (changed), true);
        }


        //  A replay on a second machine loads a state from before the insert.
        TEST_METHOD (AReplayMachineLoadsAStateFromBeforeAnInsert)
        {
            Session                        session;
            TestMachine                    replay  ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeCard ("") }, session.io);
            StateWriter                    before;
            std::vector<ReplayBlockMedia>  copies;
            std::vector<ReplayBlockMedia>  mounted;
            Sony35Drive                  * target  = replay.GetStorage().FindFloppy35 (kSlot, 0);
            HRESULT                        hr      = S_OK;



            before.SetKeyframe (true);
            hr = session.GetDrive().SaveState (before);
            AssertSucceeded (hr, L"SaveState");

            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kNewPath });

            hr = session.machine->GetStorage().CopyReplayMedia (copies);
            AssertSucceeded (hr, L"CopyReplayMedia");

            hr = replay.GetStorage().MountReplayMedia (copies, mounted);
            AssertSucceeded (hr, L"MountReplayMedia");
            Assert::AreEqual (kNewMark, ReadMark (*target));

            StateReader  reader (before.GetBytes());

            hr = target->LoadState (reader);
            AssertSucceeded (hr, L"LoadState");
            Assert::AreEqual (kOldMark, ReadMark (*target));
        }


        //  A disk that left is released once history is past it, and when
        //  recording stops.
        TEST_METHOD (ADiskThatLeftIsReleasedWithItsHistory)
        {
            Session                session;
            std::vector<uint64_t>  ids;



            session.Run();
            session.Post ({ IDM_FLOPPY35_EJECT, "5 0" });
            session.Run();
            Assert::AreEqual<size_t> (1, session.GetDrive().GetHistoryCount());
            Assert::AreEqual (kDiskBytes, session.machine->GetStorage().GetImageHistoryBytes(), L"it counts toward the budget");

            session.controller->GetKeyframes().GetArena().CollectIds (ids);
            session.machine->GetStorage().PruneRetainedImages (ids);
            Assert::AreEqual<size_t> (1, session.GetDrive().GetHistoryCount());

            session.machine->GetStorage().PruneRetainedImages (std::span<const uint64_t> (&ids.back(), 1));
            Assert::AreEqual<size_t> (0, session.GetDrive().GetHistoryCount());

            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kNewPath });
            session.Run();
            session.Post ({ IDM_FLOPPY35_EJECT, "5 0" });
            Assert::AreEqual<size_t> (1, session.GetDrive().GetHistoryCount());

            session.controller->Stop();
            Assert::AreEqual<size_t> (0, session.GetDrive().GetHistoryCount());
        }


        //  THE GUEST'S EJECT COMMAND puts the disk in the history too. A WOZ
        //  image comes back with the tracks it had.
        TEST_METHOD (AGuestsEjectOfAWozDiskLoadsBack)
        {
            FakeDiskFileIo     io;
            Sony35Drive        drive    (0);
            StateWriter        written;
            StateWriter        empty;
            std::wstring       error;
            std::string        newPath;
            uint64_t           position = 10;
            HRESULT            hr       = S_OK;



            io.files[kWozPath]  = Woz35Builder::Build (std::vector<Byte> (kDiskBytes, kOldMark));
            io.stamps[kWozPath] = FileStamp { io.files[kWozPath].size(), 1 };
            drive.SetPositionSource ([&position] { return std::optional<uint64_t> (position); });

            hr = drive.Insert (io, kWozPath, {}, error);
            AssertSucceeded (hr, L"Insert");
            WriteTrack (drive, kWriteMark);

            written.SetKeyframe (true);
            hr = drive.SaveState (written);
            AssertSucceeded (hr, L"SaveState");

            Command (drive, kCmdEject);
            drive.Advance (kSecondNs);
            Assert::IsFalse (drive.HasDisk());

            empty.SetKeyframe (true);
            hr = drive.SaveState (empty);
            AssertSucceeded (hr, L"SaveState");

            StateReader  back    (written.GetBytes());
            StateReader  forward (empty.GetBytes());

            hr = drive.LoadState (back);
            AssertSucceeded (hr, L"LoadState");
            Assert::AreEqual (kWriteMark, ReadMark (drive));

            hr = drive.ReturnToFile (io, newPath);
            AssertSucceeded (hr, L"ReturnToFile");
            Assert::AreEqual (std::string(), newPath);
            Assert::AreEqual (kWriteMark, ReadMark (drive));

            hr = drive.LoadState (forward);
            AssertSucceeded (hr, L"LoadState");
            Assert::IsFalse (drive.HasDisk());
        }


        //  A guest's track doesn't begin where a track made from the disk's
        //  sectors does. After a flush the drive reads the second one, as a
        //  machine loaded from a snapshot does.
        TEST_METHOD (AFlushedTrackReadsAsItDoesFromASnapshot)   { CheckFlushedTrack (false); }
        TEST_METHOD (ATrackFlushedDuringAWriteReadsTheSameToo)  { CheckFlushedTrack (true);  }


        //  Save As with a track that isn't flushed: the drive has the write
        //  after the save, and the next flush puts it in the file.
        TEST_METHOD (AnUnflushedTrackIsInTheDriveAfterSaveAs)
        {
            FakeDiskFileIo  io;
            Sony35Drive     drive (0);
            std::wstring    error;



            AddFile         (io, kOldPath, kOldMark);
            AssertSucceeded (drive.Insert (io, kOldPath, WriteProtectInfo {}, error), error.c_str());
            WriteTrack      (drive, kWriteMark, false);
            (void) drive.ReadCell (0);

            AssertSucceeded  (drive.SaveToFile (io, kNewPath, error), L"SaveToFile");
            Assert::AreEqual (kWriteMark, ReadMark (drive));

            AssertSucceeded  (drive.Flush(), L"Flush");
            Assert::AreEqual (kWriteMark, ReadMark (drive));
            Assert::AreEqual (kWriteMark, io.files[kNewPath][0]);
        }


        static void CheckFlushedTrack (bool isWriting)
        {
            constexpr size_t   kOffset = 1000;
            FakeDiskFileIo     io;
            Sony35Drive        drive   (0);
            Sony35Drive        loaded  (0);
            ReplayBlockMedia   copy;
            StateWriter        writer;
            std::wstring       error;
            size_t             i       = 0;
            std::vector<Byte>  live;
            std::vector<Byte>  replayed;



            AddFile         (io, kOldPath, kOldMark);
            AssertSucceeded (drive.Insert (io, kOldPath, WriteProtectInfo {}, error), error.c_str());

            drive.SetEnabled (true);
            Command          (drive, kCmdMotorOn);
            drive.Advance    (kSecondNs);

            for (i = 0; i < kOffset; i++)
            {
                (void) drive.ReadCell (0);
            }

            WriteTrack      (drive, kWriteMark, false);

            if (!isWriting)
            {
                (void) drive.ReadCell (0);
            }

            Assert::AreEqual (isWriting, drive.IsWriting());
            AssertSucceeded  (drive.Flush(), L"Flush");

            writer.SetKeyframe (true);
            AssertSucceeded (drive.CopyForReplay     (copy),   L"CopyForReplay");
            AssertSucceeded (loaded.MountReplayCopy  (copy),   L"MountReplayCopy");
            AssertSucceeded (drive.SaveState         (writer), L"SaveState");

            StateReader  state (writer.GetBytes());

            AssertSucceeded (loaded.LoadState (state), L"LoadState");

            for (i = 0; i < Gcr35Track::GetTrackBits (0); i++)
            {
                live.push_back     (drive.ReadCell  (0));
                replayed.push_back (loaded.ReadCell (0));
            }

            Assert::IsTrue   (live == replayed, L"the same bits");
            Assert::AreEqual (kWriteMark, ReadMark (drive));
        }


        //  A WOZ image another program changed after the eject isn't written,
        //  and a state with the first path loads on the new file.
        TEST_METHOD (AWozFileChangedOutsideCassoIsNotWritten)
        {
            FakeDiskFileIo     io;
            Sony35Drive        drive    (0);
            StateWriter        written;
            std::wstring       error;
            std::string        newPath;
            std::vector<Byte>  changed  = Woz35Builder::Build (std::vector<Byte> (kDiskBytes, kNewMark));
            HRESULT            hr       = S_OK;



            io.files[kWozPath]  = Woz35Builder::Build (std::vector<Byte> (kDiskBytes, kOldMark));
            io.stamps[kWozPath] = FileStamp { io.files[kWozPath].size(), 1 };
            drive.SetPositionSource ([] { return std::optional<uint64_t> (1); });

            hr = drive.Insert (io, kWozPath, {}, error);
            AssertSucceeded (hr, L"Insert");

            written.SetKeyframe (true);
            hr = drive.SaveState (written);
            AssertSucceeded (hr, L"SaveState");

            hr = drive.Eject();
            AssertSucceeded (hr, L"Eject");

            io.files[kWozPath] = changed;
            io.stamps[kWozPath].modifiedUnix++;

            StateReader  back  (written.GetBytes());
            StateReader  again (written.GetBytes());

            hr = drive.LoadState (back);
            AssertSucceeded (hr, L"LoadState");

            hr = drive.ReturnToFile (io, newPath);
            AssertSucceeded (hr, L"ReturnToFile");
            Assert::IsTrue   (io.files[kWozPath] == changed, L"the other program's file");
            Assert::IsTrue   (newPath.starts_with ("disk.") && newPath.ends_with (".woz"));
            Assert::AreEqual (newPath, drive.GetImagePath());

            hr = drive.LoadState (again);
            AssertSucceeded (hr, L"LoadState");
            Assert::AreEqual (kOldMark, ReadMark (drive));

            WriteTrack (drive, kWriteMark);
            Assert::IsTrue (io.files[kWozPath] == changed, L"the other program's file after a write");
        }
    };
}
