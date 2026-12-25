#include "Pch.h"

#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "EmuTests/DeferredDiskIoQueue.h"
#include "EmuTests/RewoundShellRig.h"
#include "Shell/ImageChangeMonitor.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundHostChangeTests
//
//  A change to the disk in the drive that the guest didn't make, with the
//  machine then taken back past it and to live again. A replay has the change
//  only from a keyframe taken when it was made.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundHostChangeTests)
{
public:

    static constexpr Byte  kOutsideMark = 0x18;


    TEST_METHOD (GoLiveHasAReloaded525InchDisk)
    {
        Rig  rig (Drive::Floppy525);



        CheckKept        (rig, [] (Rig & each) { Reload525 (each); });
        Assert::AreEqual (kOutsideMark, rig.ReadDisk());
    }


    TEST_METHOD (GoLiveHasA525InchDiskReloadedByAnAnswer)
    {
        Rig  rig (Drive::Floppy525);



        CheckKept        (rig, [] (Rig & each) { Answer525 (each, ChangeAction::ReloadInPlace); });
        Assert::AreEqual (kOutsideMark, rig.ReadDisk());
    }


    TEST_METHOD (GoLiveHasA525InchDiskKeptByAnAnswer)
    {
        Rig  rig (Drive::Floppy525);



        CheckKept        (rig, [] (Rig & each) { Answer525 (each, ChangeAction::KeepHeld); });
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
    }


    TEST_METHOD (GoLiveHasAReloadedHardDisk)        { CheckReload (Drive::HardDisk); }
    TEST_METHOD (GoLiveHasAReloaded35InchDisk)      { CheckReload (Drive::Floppy35); }
    TEST_METHOD (GoLiveHasAReloadedWozDisk)         { CheckReload (Drive::Woz35);    }

    TEST_METHOD (GoLiveHasAKeptHardDisk)            { CheckSavedBeside (Drive::HardDisk); }
    TEST_METHOD (GoLiveHasAKept35InchDisk)          { CheckSavedBeside (Drive::Floppy35); }
    TEST_METHOD (GoLiveHasAKeptWozDisk)             { CheckSavedBeside (Drive::Woz35);    }

    TEST_METHOD (GoLiveHasAHardDiskSavedAs)         { CheckSaveAs (Drive::HardDisk); }
    TEST_METHOD (GoLiveHasA35InchDiskSavedAs)       { CheckSaveAs (Drive::Floppy35); }
    TEST_METHOD (GoLiveHasAWozDiskSavedAs)          { CheckSaveAs (Drive::Woz35);    }


    //  The drive is protected only when the disk's save is over, frames after
    //  the command.
    TEST_METHOD (GoLiveHasAProtectSetAfterASlowSave)
    {
        Rig                  rig   (Drive::Floppy525);
        DeferredDiskIoQueue  queue;



        rig.GetStore().SetIoQueue (&queue);

        CheckKept (rig, [&queue] (Rig & each)
        {
            each.WriteUnrecorded              (kLaterMark, false);
            each.GetStore().NotifyMediaChanged();
            each.Dispatch                     (IDM_DISK_WRITEPROTECT1, "1");
            each.Run();
            Assert::IsFalse                   (IsProtected (each), L"the save isn't over");
            queue.RunAll();
            Assert::IsTrue                    (IsProtected (each));
        });

        Assert::IsTrue            (IsProtected (rig));
        rig.GetStore().SetIoQueue (nullptr);
    }


    //  The guest has no disk in the drive while the save for an eject runs, and
    //  the disk is back in the drive after a save that failed.
    TEST_METHOD (ADiskBackInTheDriveIsInTheHistory)
    {
        Rig                  rig    (Drive::Floppy525);
        DeferredDiskIoQueue  queue;
        size_t               index  = 0;
        uint64_t             back   = 0;



        rig.GetStore().SetIoQueue (&queue);
        rig.WriteUnrecorded       (kLaterMark, false);
        rig.GetStore().NotifyMediaChanged();
        rig.Run();

        rig.io.isFull = true;
        rig.GetStore().Eject      (Rig::kFloppy525Bay, 0, nullptr);
        rig.Run();
        queue.RunAll();
        back = rig.GetPosition();
        Assert::IsTrue            (rig.GetStore().IsMounted (Rig::kFloppy525Bay, 0), L"the save failed");
        rig.Run                   (1);
        AssertSucceeded           (rig.GetKeyframes().WaitForPending(), L"WaitForPending");
        Assert::IsTrue            (rig.GetKeyframes().GetArena().TryFindByPosition (back, index));
        Assert::AreEqual          (back, rig.GetKeyframes().GetArena().GetInfo (index).position, L"a keyframe when the disk is back");
        rig.GetStore().SetIoQueue (nullptr);
    }


private:

    static size_t GetCutCount (Rig & rig)
    {
        return rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount();
    }


    static bool IsProtected (Rig & rig)
    {
        return rig.GetStore().GetImage (Rig::kFloppy525Bay, 0)->GetWriteProtectInfo().userSetting;
    }


    //  The disk is back at the live end with no history cut, whether the
    //  machine goes back past the change or to a point after it.
    static void CheckKept (Rig & rig, const std::function<void (Rig &)> & change)
    {
        uint64_t  before = 0;
        uint64_t  after  = 0;
        uint64_t  live   = 0;
        Byte      mark   = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        change (rig);
        rig.Run();
        after = rig.GetPosition();
        rig.Run();
        live = rig.GetPosition();
        mark = rig.ReadDisk();

        for (uint64_t point : { live - 1, before, after })
        {
            rig.Seek         (point);
            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
            Assert::AreEqual ((size_t) 0, GetCutCount (rig), L"no history was cut");
            Assert::AreEqual (live, rig.GetPosition());
            Assert::AreEqual (mark, rig.ReadDisk());
        }

        //  A replay of every frame, which each keyframe on the way is checked
        //  against.
        rig.Seek (before);

        while (rig.GetHistory().IsBehindLive() && rig.GetPosition() < live)
        {
            rig.Run (1);
        }

        Assert::AreEqual ((size_t) 0, GetCutCount (rig), L"the replay matched every keyframe");
        Assert::IsTrue   (rig.GetPosition() >= live);
        Assert::AreEqual (mark, rig.ReadDisk());
    }


    static void ChangeOutside (Rig & rig)
    {
        rig.SetFile (rig.GetPath (0), kOutsideMark);
        rig.io.stamps[rig.GetPath (0)].modifiedUnix = ++rig.io.now;
    }


    static void Settle525 (Rig & rig, ExternalChangeIntent intent)
    {
        int64_t  now = 0;



        rig.GetStore().SetClock ([&now] () { return now; });
        ChangeOutside (rig);
        rig.GetStore().GetChangeMonitor().NoteExternalChange (rig.GetPath (0), intent);
        now += MountedImageState::kQuietPeriodMs;
        rig.GetStore().GetChangeMonitor().ApplyPendingReload();
        rig.GetStore().SetClock ([] () { return MountedImageState::kQuietPeriodMs; });
    }


    static void Reload525 (Rig & rig)
    {
        Settle525        (rig, ExternalChangeIntent::ReloadInPlace);
        Assert::AreEqual (kOutsideMark, rig.ReadDisk());
    }


    static void Answer525 (Rig & rig, ChangeAction answer)
    {
        uint64_t  question = 0;



        rig.GetStore().SetAskSink ([&question] (int, int, const ChangePrompt & prompt) { question = prompt.questionId; return true; });
        Settle525        (rig, ExternalChangeIntent::Unstated);
        Assert::IsTrue   (question != 0, L"a question");
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        rig.GetStore().GetChangeActions().ResolvePendingChange (Rig::kFloppy525Bay, 0, question, answer);
        rig.GetStore().SetAskSink (nullptr);
    }


    //  The changed file is found, and the disk is in memory until the answer.
    static void FindChange (Rig & rig)
    {
        ImageChangeMonitor  monitor (rig.GetStorage());



        ChangeOutside (rig);

        for (int64_t now : { ImageChangeMonitor::kPollMs, 2 * ImageChangeMonitor::kPollMs, 3 * ImageChangeMonitor::kPollMs })
        {
            monitor.Check (now);
        }

        Assert::IsTrue (rig.GetImageDrive().IsInMemory(), L"the change was found");
        rig.Run();
    }


    static int GetSlot (const Rig & rig)
    {
        return rig.kind == Drive::HardDisk ? Rig::kHardDiskSlot : Rig::kFloppy35Slot;
    }


    static void CheckReload (Drive kind)
    {
        Rig  rig (kind);



        CheckKept (rig, [] (Rig & each)
        {
            std::wstring  error;



            FindChange      (each);
            AssertSucceeded (each.GetStorage().ReloadImage (each.kind == Drive::HardDisk, GetSlot (each), 0, each.GetPath (0), error), L"ReloadImage");
        });

        Assert::AreEqual (kOutsideMark, rig.ReadDisk());
    }


    static void CheckSavedBeside (Drive kind)
    {
        Rig  rig (kind);



        CheckKept (rig, [] (Rig & each)
        {
            std::string  saved;



            FindChange      (each);
            AssertSucceeded (each.GetImageDrive().SaveBesideFile (each.io, saved), L"SaveBesideFile");
            each.GetStorage().MatchHardDiskImages();
        });

        Assert::AreEqual (kFirstMark, rig.ReadDisk());
    }


    static void CheckSaveAs (Drive kind)
    {
        Rig  rig (kind);



        CheckKept (rig, [] (Rig & each)
        {
            std::wstring  error;
            std::string   path = std::format ("C:\\Disks\\Saved{}", std::filesystem::path (each.GetPath (0)).extension().string());



            FindChange      (each);
            AssertSucceeded (each.GetStorage().SaveImageAs (each.kind == Drive::HardDisk, GetSlot (each), 0, path, error), L"SaveImageAs");
        });

        Assert::AreEqual (kFirstMark, rig.ReadDisk());
    }
};
