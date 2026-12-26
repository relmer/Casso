#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/ChangePrompt.h"
#include "EmuTests/DeferredDiskIoQueue.h"
#include "EmuTests/RewoundShellRig.h"
#include "Shell/SavedImageLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  UnreachableLiveTests
//
//  A machine behind live whose history can't be replayed up to live. Each
//  disk's file has a later write than the disk in the drive, and stays as it
//  is. The disk in the drive goes to a new file, or stays in memory with an
//  infobar until it does.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UnreachableLiveTests)
{
public:

    TEST_METHOD (ACutHistoryLeavesA525InchDisksFile)      { CheckCut (Drive::Floppy525); }
    TEST_METHOD (ACutHistoryLeavesAHardDisksFile)         { CheckCut (Drive::HardDisk);  }
    TEST_METHOD (ACutHistoryLeavesA35InchDisksFile)       { CheckCut (Drive::Floppy35);  }
    TEST_METHOD (ACutHistoryLeavesAWozDisksFile)          { CheckCut (Drive::Woz35);     }

    TEST_METHOD (AStateLoadIsDeclinedWithA525InchDisk)    { CheckLoad (Drive::Floppy525); }
    TEST_METHOD (AStateLoadIsDeclinedWithAHardDisk)       { CheckLoad (Drive::HardDisk);  }
    TEST_METHOD (AStateLoadIsDeclinedWithA35InchDisk)     { CheckLoad (Drive::Floppy35);  }
    TEST_METHOD (AStateLoadIsDeclinedWithAWozDisk)        { CheckLoad (Drive::Woz35);     }

    TEST_METHOD (AMachineSwitchSavesA525InchDiskBeside)   { CheckSwitch (Drive::Floppy525); }
    TEST_METHOD (AMachineSwitchSavesAHardDiskBeside)      { CheckSwitch (Drive::HardDisk);  }
    TEST_METHOD (AMachineSwitchSavesA35InchDiskBeside)    { CheckSwitch (Drive::Floppy35);  }
    TEST_METHOD (AMachineSwitchSavesAWozDiskBeside)       { CheckSwitch (Drive::Woz35);     }

    TEST_METHOD (AnExitSavesA525InchDiskBeside)           { CheckExit (Drive::Floppy525); }
    TEST_METHOD (AnExitSavesAHardDiskBeside)              { CheckExit (Drive::HardDisk);  }
    TEST_METHOD (AnExitSavesA35InchDiskBeside)            { CheckExit (Drive::Floppy35);  }
    TEST_METHOD (AnExitSavesAWozDiskBeside)               { CheckExit (Drive::Woz35);     }

    TEST_METHOD (APowerCycleLeavesA525InchDisksFile)      { CheckPowerCycle (Drive::Floppy525); }
    TEST_METHOD (APowerCycleLeavesAHardDisksFile)         { CheckPowerCycle (Drive::HardDisk);  }
    TEST_METHOD (APowerCycleLeavesA35InchDisksFile)       { CheckPowerCycle (Drive::Floppy35);  }
    TEST_METHOD (APowerCycleLeavesAWozDisksFile)          { CheckPowerCycle (Drive::Woz35);     }

    TEST_METHOD (AClientsCloseSavesA525InchDiskBeside)    { CheckClientClose (Drive::Floppy525); }
    TEST_METHOD (AClientsCloseSavesAHardDiskBeside)       { CheckClientClose (Drive::HardDisk);  }
    TEST_METHOD (AClientsCloseSavesA35InchDiskBeside)     { CheckClientClose (Drive::Floppy35);  }
    TEST_METHOD (AClientsCloseSavesAWozDiskBeside)        { CheckClientClose (Drive::Woz35);     }

    TEST_METHOD (A525InchDiskThatMatchesStaysOnItsFile)   { CheckMatchingDisk (Drive::Floppy525); }
    TEST_METHOD (AHardDiskThatMatchesStaysOnItsFile)      { CheckMatchingDisk (Drive::HardDisk);  }
    TEST_METHOD (A35InchDiskThatMatchesStaysOnItsFile)    { CheckMatchingDisk (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskThatMatchesStaysOnItsFile)       { CheckMatchingDisk (Drive::Woz35);     }


    TEST_METHOD (AStateLoadsAfterAReturnToLiveCutsTheHistory)
    {
        Rig                rig    (Drive::HardDisk);
        std::vector<Byte>  state  = rig.BuildState();
        uint64_t           before = 0;
        MachineStateError  error;



        before = WriteTwiceAndGoBack (rig, false);
        rig.Run (3 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsTrue   (rig.GetPosition() > before);

        AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
    }


    //  What the declined load's message suggests.
    TEST_METHOD (AStateLoadsAfterGoLive)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            Rig                rig    (kind);
            std::vector<Byte>  state  = rig.BuildState();
            MachineStateError  error;
            HRESULT            hr     = S_OK;



            (void) WriteTwiceAndGoBack (rig, true);

            hr = rig.Load (state, error);
            Assert::IsTrue   (FAILED (hr), L"the load is declined");

            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
            Assert::IsFalse  (rig.GetHistory().IsBehindLive(), L"live, at the last keyframe that loads");
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after Go live");

            AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after the load");
        }
    }


    //  The commands the menus post, where the history can all be replayed.
    TEST_METHOD (TheMenusStateLoadBehindLiveKeepsTheNewestWrite)     { CheckMenuCommand (IDM_FILE_LOAD_STATE,    "C:\\States\\Saved.cassostate"); }
    TEST_METHOD (TheMenusMachineSwitchBehindLiveKeepsTheNewestWrite) { CheckMenuCommand (IDM_FILE_OPEN,          "Apple2c");                        }
    TEST_METHOD (TheMenusPowerCycleBehindLiveKeepsTheNewestWrite)    { CheckMenuCommand (IDM_MACHINE_POWERCYCLE, RigShell::kDiscardHistoryPayload); }


    //  The write is in the file before the machine goes back, so it isn't
    //  lost when the machine can't return to it.
    TEST_METHOD (AWriteNotFlushedYetIsInTheFileBeforeTheMachineGoesBack)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35 })
        {
            Rig       rig    (kind);
            uint64_t  before = 0;



            rig.Run();
            before = rig.GetPosition();
            rig.Run();

            rig.Write (kLaterMark, false);
            rig.Run   (1);
            Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"not flushed yet");

            rig.Seek (before);
            Assert::AreEqual (kFirstMark, rig.ReadDisk());
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        }
    }


    //  Casso can end at any point behind live or after the return to live, and
    //  the file has the newest write at each of them.
    TEST_METHOD (A525InchDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive) { CheckFileBehindLive (Drive::Floppy525); }
    TEST_METHOD (AHardDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive)    { CheckFileBehindLive (Drive::HardDisk);  }
    TEST_METHOD (A35InchDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive)  { CheckFileBehindLive (Drive::Floppy35);  }
    TEST_METHOD (AWozDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive)     { CheckFileBehindLive (Drive::Woz35);     }


    //  No file could be written, so the write is only in the history.
    TEST_METHOD (AWriteInNoFileIsReportedAsLost)
    {
        Rig                         rig    (Drive::HardDisk);
        std::vector<RestoredImage>  images;
        uint64_t                    before = 0;
        HRESULT                     hr     = S_OK;



        rig.GetStorage().SetImageListener ([&images] (const RestoredImage & image) { images.push_back (image); });

        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.io.isFull = true;
        rig.Write (kLaterMark, false);
        rig.Run();

        rig.Seek (before);
        rig.DamageKeyframeAfter (before, true);
        hr = rig.GetHistory().StopRecordingAtLive();
        Assert::IsTrue (FAILED (hr));

        Assert::IsTrue (std::ranges::any_of (images, [&rig] (const RestoredImage & image)
        {
            return image.file == RestoredImageFile::LostInHistory && image.path == rig.GetPath (0);
        }));
    }


    //  The save before the machine goes back is in flight for longer than the
    //  wait for it, and lands in the file after the machine switch's saves
    //  begin. The later write goes to a copy as well, since nothing indicates by
    //  then that the save landed.
    TEST_METHOD (A525InchDisksSaveInFlightIsNotReplacedByAnOlderVersion)
    {
        StuckQueue  queue;
        Rig         rig    (Drive::Floppy525);
        uint64_t    before = 0;
        uint64_t    after  = 0;



        rig.GetStore().SetIoQueue (&queue);

        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark, false);
        rig.Run();
        after = rig.GetPosition();
        rig.Run();

        queue.isStuck = true;
        rig.Seek (before);
        rig.DamageKeyframeAfter (after, true);
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"the save is in flight");

        rig.GetHistory().StopRecording();
        queue.isStuck = false;

        AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"the switch goes ahead");

        for (const std::string & path : GetNewFiles (rig))
        {
            Assert::AreEqual ((path == rig.GetDrivePath()) ? kFirstMark : kLaterMark, rig.ReadFile (path), L"each version has a file");
        }

        Assert::AreEqual    (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
        Assert::AreNotEqual (rig.GetPath (0), rig.GetDrivePath(), L"the disk in the drive is in a new file");
        Assert::AreEqual    (kFirstMark, rig.ReadFile (rig.GetDrivePath()));

        rig.GetStore().SetIoQueue (nullptr);
    }


    TEST_METHOD (TheNoticeHasBothFilesAndTheCause)
    {
        ChangePrompt  prompt = ChangePrompt::ComposeNewerFileReport ("C:\\Disks\\Game.dsk", 0, "C:\\Disks\\Game copy.dsk");



        Assert::AreEqual (std::wstring (L"The Wayback Machine couldn't replay part of its history, and \"Game.dsk\" has later changes than the disk in the drive. The disk in the drive was saved as \"Game copy.dsk\" in the same folder, and no changes were made to \"Game.dsk\"."),
                          ChangePrompt::FormatNewerFile ("C:\\Disks\\Game.dsk", "C:\\Disks\\Game copy.dsk"));

        Assert::IsTrue   (prompt.message.starts_with (ChangePrompt::FormatNewerFile ("C:\\Disks\\Game.dsk", "C:\\Disks\\Game copy.dsk")));
        Assert::AreEqual ((size_t) 1, prompt.answers.size());
    }


private:

    //  A queue whose work does not run in a wait while it is stuck.
    struct StuckQueue : public DeferredDiskIoQueue
    {
        bool     isStuck = false;

        HRESULT  WaitUntil (const std::function<bool()> & isDone, DWORD timeoutMs) override
        {
            return isStuck ? HRESULT_FROM_WIN32 (ERROR_TIMEOUT) : DeferredDiskIoQueue::WaitUntil (isDone, timeoutMs);
        }
    };


    //  The disk is written twice, and its file has both writes. The machine
    //  goes back to before the first one. A keyframe between the writes, or
    //  the one after them, is damaged.
    static uint64_t WriteTwiceAndGoBack (Rig & rig, bool isLoadBroken)
    {
        uint64_t  before  = 0;
        uint64_t  between = 0;
        uint64_t  after   = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kWrittenMark);
        rig.Run();
        between = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark);
        rig.Run();
        after = rig.GetPosition();
        rig.Run();

        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the writes are in the file");

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        rig.DamageKeyframeAfter (isLoadBroken ? after : between, isLoadBroken);
        return before;
    }


    //  The files other than the rig's two.
    static std::vector<std::string> GetNewFiles (const Rig & rig)
    {
        std::vector<std::string>  paths;



        for (const auto & [path, bytes] : rig.io.files)
        {
            if (path != rig.GetPath (0) && path != rig.GetPath (1))
            {
                paths.push_back (path);
            }
        }

        return paths;
    }


    //  The disk's first file has the later write, and one new file has the
    //  contents of the disk in the drive.
    static void AssertSavedBeside (Rig & rig, Byte mark)
    {
        std::vector<std::string>  files = GetNewFiles (rig);



        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
        Assert::AreEqual ((size_t) 1, files.size(), L"one new file");
        Assert::AreEqual (mark, rig.ReadFile (files.front()), L"the new file has the disk in the drive");
        Assert::AreEqual (files.front(), rig.GetDrivePath());
    }


    //  The machine runs on from the past, up to the keyframe that doesn't
    //  match, and is live at the last good one.
    static void CheckCut (Drive kind)
    {
        Rig                         rig     (kind);
        std::vector<RestoredImage>  images;
        std::vector<std::wstring>   notices;
        std::string                 newPath;
        std::wstring                error;
        MountDiagnosis              diagnosis;



        rig.GetStorage().SetImageListener    ([&images] (const RestoredImage & image) { images.push_back (image); });
        rig.GetStore().SetChangeReportSink   ([&notices] (int, int, const ChangePrompt & notice) { notices.push_back (notice.message); });

        (void) WriteTwiceAndGoBack (rig, false);

        rig.Run (3 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive(), L"the history is cut");
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");

        if (kind == Drive::Floppy525)
        {
            Assert::AreEqual ((size_t) 1, notices.size());
        }
        else
        {
            Assert::IsTrue   (rig.GetImageDrive().IsInMemory());
            Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
            Assert::AreEqual ((size_t) 1, images.size());
            Assert::IsTrue   (images.front().file == RestoredImageFile::FileNewer && images.front().isInMemory);

            rig.Insert (rig.GetPath (1));
            Assert::AreEqual (kSecondMark, rig.ReadDisk());
            Assert::AreEqual ((size_t) 1, GetNewFiles (rig).size());
            Assert::AreEqual (kWrittenMark, rig.ReadFile (GetNewFiles (rig).front()), L"the replaced disk is in a new file");
            Assert::AreEqual (kLaterMark,   rig.ReadFile (rig.GetPath (0)));
            return;
        }

        AssertSavedBeside (rig, kWrittenMark);
    }


    //  The disk has its file's contents where the history is cut, so the next
    //  write goes to the file.
    static void CheckMatchingDisk (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();
        before = rig.GetPosition();
        rig.Run   (2 * kFrames);

        rig.Seek (before);
        rig.DamageKeyframeAfter (before, false);
        rig.Run  (3 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());

        rig.Write (kLaterMark);
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    static void CheckLoad (Drive kind)
    {
        Rig                rig    (kind);
        std::vector<Byte>  state  = rig.BuildState();
        uint64_t           before = WriteTwiceAndGoBack (rig, true);
        size_t             count  = rig.GetKeyframes().GetArena().GetCount();
        MachineStateError  error;
        HRESULT            hr     = rig.Load (state, error);



        Assert::IsTrue   (FAILED (hr), L"the load is declined");
        Assert::AreEqual (std::string ("history not replayed"), error.label);

        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (before,      rig.GetPosition());
        Assert::AreEqual (count,       rig.GetKeyframes().GetArena().GetCount(), L"the history is all there");
        Assert::AreEqual (kFirstMark,  rig.ReadDisk());
        Assert::AreEqual (kLaterMark,  rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual ((size_t) 0,  GetNewFiles (rig).size());
    }


    static void CheckFileBehindLive (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark, false);
        rig.Run   (1);
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"not flushed yet");

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after the step back");

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a flush behind live");

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after Go live, ahead of a flush");
    }


    static void CheckMenuCommand (WORD id, const std::string & payload)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            for (bool isFlushed : { true, false })
            {
                Rig       rig    (kind);
                uint64_t  before = 0;



                rig.shell->state = rig.BuildState();

                rig.Run();
                before = rig.GetPosition();
                rig.Run();

                rig.Write (kLaterMark, isFlushed);
                rig.Run   (1);
                rig.Seek  (before);
                Assert::AreEqual (kFirstMark, rig.ReadDisk());

                rig.Dispatch (id, payload);
                Assert::IsFalse  (rig.GetHistory().IsBehindLive());

                if (id != IDM_MACHINE_POWERCYCLE)
                {
                    AssertSucceeded (rig.shell->hrCommand, L"the command");
                }

                rig.Flush();
                Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
                Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
            }
        }
    }


    static void CheckSwitch (Drive kind)
    {
        Rig  rig (kind);



        (void) WriteTwiceAndGoBack (rig, true);

        AssertSucceeded   (rig.shell->SaveBeforeSwitch (true), L"the switch goes ahead");
        AssertSavedBeside (rig, kFirstMark);
    }


    static void CheckExit (Drive kind)
    {
        Rig                        rig     (kind);
        std::vector<std::wstring>  reports;



        (void) WriteTwiceAndGoBack (rig, true);

        rig.shell->GetMachine().GetConfig().isTemporary = true;
        rig.shell->SetExitReport ([&reports] (const std::wstring & text) { reports.push_back (text); });

        rig.shell->StopHistoryAtExit();
        rig.shell->SaveAtExit();
        AssertSucceeded   (rig.GetStore().GetFlusher().FlushAllForShutdown(), L"FlushAllForShutdown");

        AssertSavedBeside (rig, kFirstMark);
        Assert::AreEqual  ((size_t) 1, reports.size());
        Assert::AreEqual  (ChangePrompt::FormatNewerFile (rig.GetPath (0), rig.GetDrivePath()), reports.front());
    }


    static void CheckPowerCycle (Drive kind)
    {
        Rig  rig (kind);



        (void) WriteTwiceAndGoBack (rig, true);

        rig.Dispatch (IDM_MACHINE_POWERCYCLE, RigShell::kDiscardHistoryPayload);
        rig.Run      (1);
        rig.Flush();

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
    }


    static void CheckClientClose (Drive kind)
    {
        for (UnsavedDisksChoice choice : { UnsavedDisksChoice::Copy, UnsavedDisksChoice::Discard, UnsavedDisksChoice::Fail })
        {
            Rig          rig     (kind);
            uint64_t     before  = WriteTwiceAndGoBack (rig, true);
            ExitOutcome  outcome = rig.shell->SaveBeforeClientClose (choice);



            if (choice == UnsavedDisksChoice::Copy)
            {
                AssertSavedBeside (rig, kFirstMark);
                Assert::IsTrue    (outcome.problem.empty());
                Assert::AreEqual  ((size_t) 1, outcome.lines.size());
                Assert::AreEqual  (std::format ("\"{}\" was saved as \"{}\".", rig.GetPath (0), rig.GetDrivePath()), outcome.lines.front());
                continue;
            }

            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
            Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());

            if (choice == UnsavedDisksChoice::Discard)
            {
                Assert::IsTrue   (outcome.problem.empty());
                Assert::AreEqual (std::format ("The changes to \"{}\" weren't saved.", rig.GetPath (0)), outcome.lines.front());
            }
            else
            {
                Assert::IsFalse  (outcome.problem.empty());
                Assert::IsTrue   (rig.GetHistory().IsBehindLive(), L"the machine is where it was in history");
                Assert::AreEqual (before, rig.GetPosition());
            }
        }
    }
};
