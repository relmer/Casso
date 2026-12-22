#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/WozRealSpeedTag.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "SharedImageRig.h"
#include "DeferredDiskIoQueue.h"
#include "FluxTestImages.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedImageTests
//
//  A disk image changed by something else while the emulator has it open:
//  the watch and identity taken at mount, one file in two drives, and bay
//  changes.
//
////////////////////////////////////////////////////////////////////////////////




TEST_CLASS (SharedImageTests)
{
public:

    static constexpr int           kSlot      = SharedImageRig::kSlot;
    static constexpr int           kDrive     = SharedImageRig::kDrive;
    static constexpr const char *  kDirectory = SharedImageRig::kDirectory;
    static constexpr const char *  kImagePath = SharedImageRig::kImagePath;

    TEST_METHOD (MountRecordsAnIdentityAndTakesUpAWatch)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        Assert::IsTrue (rig.store.GetSharedState (kSlot, kDrive)->GetIdentity().recorded,
                        L"nothing can answer 'has this changed' without one");
        Assert::IsTrue (rig.store.GetSharedState (kSlot, kDrive)->IsWatching());
        Assert::AreEqual ((size_t) 1, rig.watcher.watched.size());
        Assert::IsTrue (rig.watcher.watched[0] == std::string (kDirectory),
                        L"the directory, not the file: a rename over the image "
                        L"would take a file watch out with it");
    }



    //  A WOZ whose write-protect flag the store can patch: ordinary bytes,
    //  nothing damaged, mounted from a path so the bay records an identity.
    static vector<Byte> MakeWoz()
    {
        DiskImage     src;
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        vector<Byte>  woz;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, src));
        src.SetSourceFormat (DiskFormat::Woz);
        AssertSucceeded (WozLoader::Serialize (src, woz));

        return woz;
    }



    TEST_METHOD (WriteProtectingAWozIsNotReportedAsAChangeFromOutside)
    {
        //  The store wrote this file itself, at the user's request, so the
        //  identity it watches has to move with it. It did not, and the next
        //  poll found bytes that disagreed with the mount-time identity and
        //  reported the disk as changed outside Casso -- over a change made
        //  from the Disk menu two seconds earlier.
        SharedImageRig          rig;
        std::string  wozPath = "C:\\work\\Loader.woz";



        rig.files[wozPath] = MakeWoz();
        rig.Stamp (wozPath);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive, wozPath));
        AssertSucceeded (rig.store.GetFlusher().SetImageWriteProtect (kSlot, kDrive, true));

        rig.FireAndSettle (wozPath);

        Assert::AreEqual ((size_t) 0, rig.reports.size(),
            L"the user's own write-protect must not come back as somebody else's edit");
        Assert::AreEqual ((size_t) 0, rig.questions.size(),
            L"and it must not raise the question either");
    }



    TEST_METHOD (SettingRealSpeedOnAWozIsNotReportedAsAChangeFromOutside)
    {
        SharedImageRig  rig;
        std::string     wozPath = "C:\\work\\Loader.woz";
        bool            isOn    = false;



        rig.files[wozPath] = MakeWoz();
        rig.Stamp (wozPath);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive, wozPath));

        //  With unsaved guest writes, a change from outside raises the question.
        rig.store.GetImage (kSlot, kDrive)->WriteBit (0, 0, 1);

        AssertSucceeded (rig.store.GetFlusher().SetImageRealSpeed (kSlot, kDrive, true));

        rig.FireAndSettle (wozPath);

        Assert::IsTrue (WozRealSpeedTag::TryRead (rig.files[wozPath], isOn) && isOn, L"the key is in the file");
        Assert::AreEqual ((size_t) 0, rig.reports.size(), L"Casso's write is not somebody else's edit");
        Assert::AreEqual ((size_t) 0, rig.questions.size(), L"and it must not raise the question");
    }



    TEST_METHOD (EjectDropsTheWatchAndTheIdentity)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.Eject (kSlot, kDrive);

        Assert::AreEqual ((size_t) 0, rig.watcher.watched.size());
        Assert::AreEqual ((size_t) 1, rig.watcher.unwatched.size());
        Assert::IsFalse (rig.store.GetSharedState (kSlot, kDrive)->GetIdentity().recorded);
    }



    //  After a mount fails over a disk, that disk is in the drive, its folder
    //  is watched and its identity is set: the watched set is the mounted
    //  bays' folders.
    TEST_METHOD (AFailedMountOverADiskKeepsItsFolderWatched)
    {
        SharedImageRig                rig;
        std::vector<Byte>  junk (0x10, 0);
        HRESULT            hrMount = S_OK;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        hrMount = rig.store.MountFromBytes (kSlot, kDrive, "C:\\elsewhere\\junk.dsk", DiskFormat::Dsk, junk);

        Assert::IsTrue  (FAILED (hrMount));
        Assert::IsTrue  (rig.store.IsMounted (kSlot, kDrive), L"the disk is in the drive");
        Assert::IsTrue  (rig.watcher.watched == std::vector<std::string> { kDirectory }, L"and its folder is the one watched");
        Assert::AreEqual ((size_t) 0, rig.watcher.unwatched.size());
        Assert::IsTrue  (rig.store.GetSharedState (kSlot, kDrive)->GetIdentity().recorded, L"with its identity");
    }



    //  A disk from another folder mounted over the bay's disk moves the watch
    //  to the new folder.
    TEST_METHOD (ARemountFromAnotherFolderMovesTheWatch)
    {
        SharedImageRig          rig;
        std::string  other = "C:\\other\\Data.dsk";



        rig.WriteImage (kImagePath, 0x11);
        rig.WriteImage (other,      0x22);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, other));

        Assert::AreEqual ((size_t) 1, rig.watcher.watched.size());
        Assert::IsTrue (rig.watcher.watched[0] == std::string ("C:\\other"), L"only the new folder is watched");
        Assert::AreEqual ((size_t) 1, rig.watcher.unwatched.size());
        Assert::IsTrue (rig.watcher.unwatched[0] == std::string (kDirectory), L"the old folder's watch is dropped");
    }



    TEST_METHOD (AWatchIsKeptWhileAnotherBayStillNeedsItsDirectory)
    {
        SharedImageRig          rig;
        std::string  second = "C:\\work\\Data.dsk";



        rig.WriteImage (kImagePath, 0x11);
        rig.WriteImage (second,     0x22);

        AssertSucceeded (rig.store.Mount (kSlot, 0, kImagePath));
        AssertSucceeded (rig.store.Mount (kSlot, 1, second));

        rig.store.Eject (kSlot, 0);

        //  A boot disk and a work disk built by one script sit in one folder,
        //  and ejecting the first must not blind the second.
        Assert::AreEqual ((size_t) 1, rig.watcher.watched.size());
        Assert::AreEqual ((size_t) 0, rig.watcher.unwatched.size());
    }

    //  ONE FILE, ONE DRIVE. Two bays on one file each hold their own copy of
    //  the disk, and a flush writes the whole image -- so from the guest's
    //  first write each drive overwrites whatever the other saved. One
    //  external change raises the conflict twice and puts two dialogs up.
    TEST_METHOD (AFileAlreadyInADriveIsRefusedByTheOther)
    {
        SharedImageRig  rig;
        MountDiagnosis  diagnosis;
        HRESULT         hr        = S_OK;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        hr = rig.store.Mount (kSlot, kDrive + 1, kImagePath, diagnosis);

        Assert::IsTrue (FAILED (hr), L"the second drive refuses it");
        Assert::IsTrue (diagnosis.failure == MountFailure::AlreadyMounted);
        Assert::AreEqual (kDrive, diagnosis.occupiedDrive,
                          L"and specifies which drive has it");
        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive + 1));

        //  The message specifies which drive has it rather than leaving the
        //  reader to look in both.
        Assert::IsTrue (diagnosis.Describe().find ("drive 1") != std::string::npos);
    }


    //  A //c with nothing on its disk port has no drive 2, so a disk put
    //  there would never be read.
    TEST_METHOD (ABayWithNoDriveFailsTheMount)
    {
        SharedImageRig  rig;
        MountDiagnosis  diagnosis;
        HRESULT         hr        = S_OK;



        rig.WriteImage (kImagePath, 0x11);
        rig.store.SetDriveAttached (kSlot, kDrive, false);

        hr = rig.store.Mount (kSlot, kDrive, kImagePath, diagnosis);

        Assert::IsTrue  (FAILED (hr));
        Assert::IsTrue  (diagnosis.failure == MountFailure::NoDrive);
        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive));
        Assert::AreEqual (std::wstring (L"Drive " + std::to_wstring (kDrive + 1) + L" is not configured on this machine"),
                          diagnosis.FormatSentence (L"This file"));

        rig.store.SetDriveAttached (kSlot, kDrive, true);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
    }



    //  AND PUTTING THE SAME FILE BACK INTO THE SAME DRIVE IS NOT THAT. A
    //  machine switch and a reload both re-mount, so the bay being mounted
    //  into is the one bay the check does not look at.
    TEST_METHOD (AReMountOfTheSameFileIntoItsOwnDriveStillWorks)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath),
                         L"the same file back into the drive that has it");

        Assert::IsTrue (rig.store.IsMounted (kSlot, kDrive));
        Assert::AreEqual ((ptrdiff_t) 1, std::count (rig.watcher.watched.begin(), rig.watcher.watched.end(), std::string (kDirectory)),
                          L"one watch on the folder");
        Assert::IsTrue (rig.store.GetSharedState (kSlot, kDrive)->IsWatching(), L"and the bay is watched");
    }



    //  AND THE DRIVE IT LEFT IS FREE AGAIN.
    TEST_METHOD (EjectingAFileLetsTheOtherDriveTakeIt)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.Eject (kSlot, kDrive);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive + 1, kImagePath));

        Assert::IsTrue (rig.store.IsMounted (kSlot, kDrive + 1));
    }



    TEST_METHOD (TwoSpellingsOfOnePathReachTheSameBayAndAnotherFileReachesNone)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        //  What a watcher reports and what a mount recorded rarely match as
        //  strings.
        rig.store.GetChangeMonitor().NoteExternalChange ("c:/WORK/loader.dsk", ExternalChangeIntent::Unstated);
        rig.store.GetChangeMonitor().ApplyPendingReload();
        Assert::IsTrue (rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen);

        rig.store.GetSharedState (kSlot, kDrive);
        rig.store.Eject (kSlot, kDrive);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetChangeMonitor().NoteExternalChange ("C:\\work\\Something Else.dsk", ExternalChangeIntent::Unstated);
        rig.store.GetChangeMonitor().ApplyPendingReload();
        Assert::IsFalse (rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen,
                         L"a directory watch reports every file under it");
    }



    //  THE ONE SIGNAL EVERY PATH FIRES. The shell turns a bay change into the
    //  drive door, its sounds, the debug event and the controller pointer, in
    //  one handler -- so every path that can move a disk has to announce it,
    //  and each announces the right kind. A pick-up is a Swap (door opens and
    //  closes), a mount is an Insert (door closes), and both a user eject and
    //  a vanished file are an Eject (door opens).
    //  THE RIGS ARE ON THE HEAP, not the stack. Each one carries a
    //  DiskImageStore and two maps, and five of them in one frame come to
    //  about seventeen kilobytes, which trips C6262 -- an error here, since CI
    //  builds with CodeAnalysisTreatWarningsAsErrors. Scoping them separately
    //  does not help: the analyzer measures the frame, not the live set.
    TEST_METHOD (EveryBayChangeIsAnnouncedWithItsKind)
    {
        using BayChange = BayChange;



        //  Mount -> Inserted.
        {
            auto  rig = std::make_unique<SharedImageRig>();

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

            Assert::AreEqual ((size_t) 1, rig->bayChanges.size());
            Assert::IsTrue (rig->bayChanges[0] == BayChange::Inserted);
        }

        //  Pick-up of an external change -> Swapped.
        {
            auto  rig = std::make_unique<SharedImageRig>();

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

            rig->WriteImage (kImagePath, 0x22);
            rig->FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);

            Assert::AreEqual ((size_t) 2, rig->bayChanges.size());
            Assert::IsTrue (rig->bayChanges[1] == BayChange::Swapped);
        }

        //  User eject -> OutOfDrive, then Ejected after the save.
        {
            auto  rig = std::make_unique<SharedImageRig>();

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
            rig->store.Eject (kSlot, kDrive);

            Assert::AreEqual ((size_t) 3, rig->bayChanges.size());
            Assert::IsTrue (rig->bayChanges[1] == BayChange::OutOfDrive);
            Assert::IsTrue (rig->bayChanges[2] == BayChange::Ejected);
        }

        //  A file that vanished, then the drive emptied -> Ejected.
        {
            auto  rig = std::make_unique<SharedImageRig>();

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

            rig->files.erase (kImagePath);
            rig->Stamp (kImagePath);
            rig->FireAndSettle (kImagePath);

            rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::Discard);

            Assert::IsTrue (!rig->bayChanges.empty());
            Assert::IsTrue (rig->bayChanges.back() == BayChange::Ejected);
        }

        //  Keeping the disk during a conflict moves its file but leaves the
        //  disk in the drive, so it is NOT a bay change -- no door, no sound.
        {
            auto  rig = std::make_unique<SharedImageRig>();

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

            rig->WriteImage (kImagePath, 0x22);
            rig->FireAndSettle (kImagePath);
            rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::KeepHeld);

            //  One Inserted from the mount, and nothing from the keep.
            Assert::AreEqual ((size_t) 1, rig->bayChanges.size());
            Assert::IsTrue (rig->bayChanges[0] == BayChange::Inserted);
        }

        //  A mount from bytes -> Inserted.
        {
            auto  rig = std::make_unique<SharedImageRig>();

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.MountFromBytes (kSlot, kDrive, kImagePath, DiskFormat::Dsk, rig->files[kImagePath]));

            Assert::AreEqual ((size_t) 1, rig->bayChanges.size());
            Assert::IsTrue (rig->bayChanges[0] == BayChange::Inserted);
        }

        //  After a failed remount the mounted disk is in the bay, so there is
        //  no bay change.
        {
            auto               rig      = std::make_unique<SharedImageRig>();
            std::vector<Byte>  junk (0x10, 0);
            HRESULT            hrMount  = S_OK;

            rig->WriteImage (kImagePath, 0x11);
            AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

            hrMount = rig->store.MountFromBytes (kSlot, kDrive, "junk.dsk", DiskFormat::Dsk, junk);

            Assert::IsTrue (FAILED (hrMount));
            Assert::AreEqual ((size_t) 1, rig->bayChanges.size());
            Assert::IsTrue (rig->store.IsMounted (kSlot, kDrive));
        }
    }



    TEST_METHOD (ADirectoryThatCannotBeWatchedDegradesRatherThanFailing)
    {
        SharedImageRig  rig;
        HRESULT         hrFlush = S_OK;



        rig.watcher.failWatch = true;
        rig.WriteImage (kImagePath, 0x11);

        //  A network share or a synchronizing folder is exactly the case that
        //  produces this, and it must not stop a disk being mounted.
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        Assert::IsFalse (rig.store.GetSharedState (kSlot, kDrive)->IsWatching());

        //  The guarantee is the check made before every write, and it still
        //  holds with no notification at all: the flush finds the change
        //  itself and keeps the version it is about to displace.
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(),
                          L"nothing was lost for want of a notification");
        IGNORE_RETURN_VALUE (hrFlush, S_OK);
    }



    TEST_METHOD (AnIntentForAnImageNobodyHasMountedIsNotAnError)
    {
        SharedImageRig  rig;



        //  The writer cannot know whether anything is running, and a build
        //  script must behave the same either way.
        rig.store.GetChangeMonitor().NoteExternalChange ("C:\\elsewhere\\Nothing.dsk", ExternalChangeIntent::Restart);
        rig.store.GetChangeMonitor().ApplyPendingReload();

        Assert::AreEqual (0, rig.restarts);
        Assert::AreEqual ((size_t) 0, rig.reports.size());
    }



    //  Reverse execution keeps the disk a reload takes out, and a seek back
    //  across the reload puts it in the drive again. The change that reload
    //  took up is over, so the next quiet moment leaves that disk where it is
    //  rather than reloading the file a second time.
    TEST_METHOD (ADiskPutBackFromBeforeAReloadIsNotReloadedAgain)
    {
        SharedImageRig  rig;
        uint64_t        position = 0;
        uint64_t        outgoing = 0;
        bool            changed  = false;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.SetPositionSource (&position);
        rig.store.SetMediaRetention (true);

        outgoing = rig.store.GetMediaId (kSlot, kDrive);

        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);

        Assert::AreNotEqual<uint64_t> (outgoing, rig.store.GetMediaId (kSlot, kDrive), L"the reload took the file up");
        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"and was reported");

        AssertSucceeded (rig.store.SeatMedia (kSlot, kDrive, outgoing, changed));

        rig.nowMs += MountedImageState::kQuietPeriodMs;
        rig.store.GetChangeMonitor().ApplyPendingReload();

        Assert::AreEqual<uint64_t> (outgoing, rig.store.GetMediaId (kSlot, kDrive), L"the disk put back is still in the drive");
        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"and nothing was reloaded or reported again");
        Assert::IsFalse (rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen, L"no change is pending");
    }


    //  A reload over the guest's writes saves them to a copy first. A seek
    //  back across that reload puts the guest's disk in the drive again, and
    //  its next flush meets the same changed file: that conflict goes to a
    //  copy of its own, and the copy the reload wrote stays as it was.
    TEST_METHOD (ADiskPutBackFromBeforeAConflictingReloadKeepsTheCopyThatReloadWrote)
    {
        SharedImageRig  rig;
        uint64_t        position       = 0;
        uint64_t        outgoing       = 0;
        bool            changed        = false;
        std::string     firstCopy;
        vector<Byte>    firstCopyBytes;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.SetPositionSource (&position);
        rig.store.SetMediaRetention (true);

        outgoing = rig.store.GetMediaId (kSlot, kDrive);

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"the reload saved the guest's writes to a copy");
        Assert::AreNotEqual<uint64_t> (outgoing, rig.store.GetMediaId (kSlot, kDrive), L"and took the file up");

        firstCopy      = rig.PreservedPaths()[0];
        firstCopyBytes = rig.files[firstCopy];

        AssertSucceeded (rig.store.SeatMedia (kSlot, kDrive, outgoing, changed));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[1] = 0x6E;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual ((size_t) 2, rig.PreservedPaths().size(), L"the flush saved the disk put back to a copy");
        Assert::AreNotEqual (firstCopy, rig.PreservedPaths()[1], L"of its own");
        Assert::IsTrue (firstCopyBytes == rig.files[firstCopy], L"and the reload's copy holds what the reload wrote");
    }



    //  After a disk is mounted over another, the old disk's folder is watched
    //  while another drive has a disk from it.
    TEST_METHOD (MountingOverADiskKeepsAFolderAnotherDriveStillNeeds)
    {
        SharedImageRig          rig;
        std::string  sibling = "C:\\work\\Other.dsk";
        std::string  moved   = "C:\\elsewhere\\New.dsk";



        rig.WriteImage (kImagePath, 0x11);
        rig.WriteImage (sibling, 0x22);
        rig.WriteImage (moved, 0x33);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive,     kImagePath));
        AssertSucceeded (rig.store.Mount (kSlot, kDrive + 1, sibling));
        AssertSucceeded (rig.store.Mount (kSlot, kDrive,     moved));

        Assert::IsTrue (std::find (rig.watcher.watched.begin(), rig.watcher.watched.end(), std::string (kDirectory)) != rig.watcher.watched.end(),
                        L"the folder of the other drive's disk is watched");
        Assert::IsTrue (rig.store.GetSharedState (kSlot, kDrive + 1)->IsWatching(), L"and that drive is watched");
    }



    //  AND THE REFUSAL IS PUT AS A QUESTION, the same one the watcher side
    //  puts. Which end notices the collision first is timing the user cannot
    //  see, and it used to decide whether they were offered somewhere else to
    //  put the disk or merely told the write had not happened.
    //  A watcher thread only puts the change in the inbox. The bay gets it when
    //  the thread that has the store applies what is pending.
    TEST_METHOD (AChangeNotedOffTheOwnerReachesTheBayOnlyWhenApplied)
    {
        SharedImageRig  rig;
        bool            isSeenBeforeApply = true;
        bool            isSeenAfterApply  = false;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        {
            std::thread  watcher ([&rig] { rig.store.GetChangeMonitor().NoteExternalChange (kImagePath, ExternalChangeIntent::Unstated); });

            watcher.join();
        }

        isSeenBeforeApply = rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen;

        rig.store.GetChangeMonitor().ApplyPendingReload();

        isSeenAfterApply = rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen;

        Assert::IsFalse (isSeenBeforeApply, L"the watcher thread touched no bay");
        Assert::IsTrue  (isSeenAfterApply,  L"the owning thread recorded the change in the bay");
    }



    //  An insert while an eject waits for its answer is declined: the disk's
    //  writes are in no file, so the disk is in the drive, and the answer
    //  finishes the eject.
    TEST_METHOD (AnInsertWhileAnEjectWaitsOnItsAnswerLeavesTheDiskInTheDrive)
    {
        SharedImageRig          rig;
        std::string  otherPath = "C:\\elsewhere\\Other.dsk";
        DiskImage  * image     = nullptr;
        HRESULT      hrMount   = S_OK;



        rig.WriteImage (kImagePath, 0x11);
        rig.WriteImage (otherPath, 0x44);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        image = rig.store.GetImage (kSlot, kDrive);
        image->GetTrackBitsForWrite (0)[0] = 0x7F;
        image->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;

        rig.store.Eject (kSlot, kDrive);
        hrMount = rig.store.Mount (kSlot, kDrive, otherPath);

        Assert::IsTrue (FAILED (hrMount), L"the insert is declined");
        Assert::IsTrue (rig.store.GetImage (kSlot, kDrive) == image, L"the disk is in the drive");
        Assert::IsTrue (image->IsDirty(), L"with the guest's writes");
        Assert::AreEqual ((size_t) 1, rig.questions.size(), L"and the eject's question is the only one");

        rig.store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::Discard, "");

        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive), L"the answer finishes the eject");
    }



    //  The guest has written to the disk and another program has changed its
    //  file, so the reload is a conflict, and the copy of the guest's version
    //  runs other completions while it is written. An eject posted after the
    //  reload empties the bay, and every question raised is about the disk's
    //  file, never about an empty bay.
    TEST_METHOD (AnEjectDuringAConflictsCopyEmptiesTheBayAndNoQuestionIsAboutAnEmptyBay)
    {
        auto                 rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        DiskImage          * image    = nullptr;
        bool                 ejected  = false;



        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
        rig->store.SetIoQueue (&queue);

        image = rig->store.GetImage (kSlot, kDrive);
        image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));

        rig->WriteImage (kImagePath, 0x22);
        rig->FireAndSettle (kImagePath);
        rig->store.Eject (kSlot, kDrive, [&ejected] (bool isEjected) { ejected = isEjected; });
        queue.RunAll();

        Assert::IsTrue  (ejected, L"the eject empties the bay");
        Assert::IsFalse (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");

        for (const ChangePrompt & question : rig->questions)
        {
            Assert::IsTrue (question.message.find (L"Loader.dsk") != std::wstring::npos, L"each question is about the disk's file");
        }

        rig->store.SetIoQueue (nullptr);
    }



    //  A KeepHeld answer writes the disk's copy, and other completions run
    //  while it is written. A mount of another disk posted after the answer
    //  puts that disk in the drive then, and the new disk is not moved onto
    //  the copy.
    TEST_METHOD (AMountCompletedInsideAKeepAnswersCopyIsOnItsOwnFile)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.dsk";

        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        HRESULT              mounted = E_PENDING;



        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

        rig->WriteImage (kImagePath, 0x22);
        rig->FireAndSettle (kImagePath);
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"an unexplained change is a question");

        rig->WriteImage (kOther, 0x33);
        rig->store.SetIoQueue (&queue);

        rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::KeepHeld);
        rig->store.Mount (kSlot, kDrive, kOther, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        queue.RunAll();

        AssertSucceeded  (mounted, L"the other disk is mounted");
        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"on the file it was mounted from");

        rig->store.SetIoQueue (nullptr);
    }



    //  A question about one disk is on screen when another disk goes in the
    //  same drive and gets a question too. The answer to the first
    //  question is about the first disk, so it is dropped, and the second
    //  question is outstanding.
    TEST_METHOD (AnAnswerAboutTheDiskThatLeftTheDriveIsDropped)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.dsk";

        auto  rig = std::make_unique<SharedImageRig>();



        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

        rig->WriteImage (kImagePath, 0x22);
        rig->FireAndSettle (kImagePath);
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"the first disk's question");

        rig->WriteImage (kOther, 0x33);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kOther));

        rig->WriteImage (kOther, 0x44);
        rig->FireAndSettle (kOther);
        Assert::AreEqual ((size_t) 2, rig->questions.size(), L"the second disk's question");

        rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::KeepHeld, std::string(), kImagePath);

        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the second disk's file");
        Assert::IsTrue   (rig->PreservedPaths().empty(), L"no copy is written");
        Assert::IsTrue   (rig->store.GetSharedState (kSlot, kDrive)->IsAskOutstanding(), L"the second question is outstanding");
    }



    //  A KeepHeld answer whose copy cannot be written puts a question. When
    //  the shell could not put it on screen, the bay has no question
    //  outstanding, so the next change to the file is acted on.
    TEST_METHOD (AQuestionNotDeliveredAfterAFailedKeepIsNotOutstanding)
    {
        auto  rig = std::make_unique<SharedImageRig>();



        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

        rig->WriteImage (kImagePath, 0x22);
        rig->FireAndSettle (kImagePath);

        rig->refusePreserve  = true;
        rig->askSinkDelivers = false;
        rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::KeepHeld);

        Assert::IsFalse (rig->store.GetSharedState (kSlot, kDrive)->IsAskOutstanding(), L"no question is outstanding");
    }



    //  A disk ejected while a question about it is on screen is retained for
    //  reverse execution. Put back in the drive, it has no question
    //  outstanding, since no dialog is up for it.
    TEST_METHOD (ARetainedDiskPutBackHasNoQuestionOutstanding)
    {
        auto      rig     = std::make_unique<SharedImageRig>();
        uint64_t  mediaId = 0;
        bool      changed = false;



        rig->store.SetMediaRetention (true);
        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
        mediaId = rig->store.GetImage (kSlot, kDrive)->GetImageId();

        rig->WriteImage (kImagePath, 0x22);
        rig->FireAndSettle (kImagePath);
        Assert::IsTrue (rig->store.GetSharedState (kSlot, kDrive)->IsAskOutstanding(), L"the question is up");

        rig->store.Eject (kSlot, kDrive);
        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, mediaId, changed), L"SeatMedia");

        Assert::IsTrue  (changed, L"the disk is back in the bay");
        Assert::IsFalse (rig->store.GetSharedState (kSlot, kDrive)->IsAskOutstanding(), L"with no question outstanding");
    }



    //  The question raised again after a failed save is the lost-file
    //  question, so a Save as answer to it saves the disk.
    TEST_METHOD (ASaveAfterAFailedOneSavesTheLostDisk)
    {
        SharedImageRig          rig;
        std::string  chosen = "C:\\elsewhere\\Rescued.dsk";



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.files.erase (kImagePath);
        rig.Stamp (kImagePath);
        rig.FireAndSettle (kImagePath);

        rig.refusePreserve = true;
        rig.store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

        rig.refusePreserve = false;
        rig.store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

        Assert::AreEqual ((size_t) 2, rig.questions.size(), L"the question is raised again after the failed save");
        Assert::IsTrue   (rig.files.count (chosen) != 0, L"and the second answer saves the disk");
        Assert::AreEqual (chosen, rig.store.GetSourcePath (kSlot, kDrive), L"which is in the drive, on that file");
    }



    //  The recovery record and both save-failure reports are per mount.
    TEST_METHOD (RecoveryRecord_IsClearedByMountAndEject)
    {
        MountedImageState  state;
        ImageIdentity      identity;



        state.Mount (identity);
        state.SetRecovery ("C:\\work\\Loader.recovered.woz", 7, { 1, 2 }, identity);
        state.MarkSaveFailureReported ("C:\\work\\Loader.recovered.woz");
        state.MarkSaveFailureReported (std::string());

        state.Eject();

        Assert::IsTrue (state.GetRecoveryPath().empty(), L"after an eject there is no copy");
        Assert::IsFalse (state.IsRecoveryCurrent (7, { 1, 2 }));
        Assert::IsFalse (state.IsSaveFailureReported(), L"and both reports");

        state.SetRecovery ("C:\\work\\Loader.recovered.woz", 7, { 1, 2 }, identity);
        state.MarkSaveFailureReported (std::string());

        state.Mount (identity);

        Assert::IsTrue (state.GetRecoveryPath().empty(), L"a mount starts with no copy");
        Assert::IsFalse (state.IsSaveFailureReported(), L"and no report");
    }



    //  A copy is news once per path, and a failure with no copy once.
    TEST_METHOD (SaveFailureReport_IsNewsOncePerPathAndOncePerPlainFailure)
    {
        MountedImageState  state;



        state.Mount (ImageIdentity());

        Assert::IsTrue (state.ShouldReportSaveFailure (std::string()), L"a first plain failure is reported");
        state.MarkSaveFailureReported (std::string());
        Assert::IsFalse (state.ShouldReportSaveFailure (std::string()), L"a second is not");
        Assert::IsTrue (state.IsPlainFailureReported());

        Assert::IsTrue (state.ShouldReportSaveFailure ("C:\\work\\Loader.recovered.woz"), L"a first copy is reported");
        state.MarkSaveFailureReported ("C:\\work\\Loader.recovered.woz");
        Assert::IsFalse (state.ShouldReportSaveFailure ("C:\\work\\Loader.recovered.woz"), L"the same copy is not");
        Assert::IsTrue (state.ShouldReportSaveFailure ("C:\\work\\Loader.recovered.1.woz"), L"a copy at another path is");

        state.ClearRecovery();

        Assert::IsTrue (state.ShouldReportSaveFailure (std::string()), L"after a save, a failure is news again");
        Assert::IsFalse (state.IsSaveFailureReported());
    }



    //  The copy is current only for the image it was written from, with the
    //  same track generations.
    TEST_METHOD (RecoveryRecord_IsCurrentOnlyForTheSameImageAndGenerations)
    {
        MountedImageState  state;



        state.Mount (ImageIdentity());
        state.SetRecovery ("C:\\work\\Loader.recovered.woz", 7, { 1, 2, 3 }, ImageIdentity());

        Assert::IsTrue  (state.IsRecoveryCurrent (7, { 1, 2, 3 }), L"the same image, with no track written");
        Assert::IsFalse (state.IsRecoveryCurrent (8, { 1, 2, 3 }), L"another image");
        Assert::IsFalse (state.IsRecoveryCurrent (7, { 1, 2, 4 }), L"a track written since");

        state.ClearRecovery();

        Assert::IsFalse (state.IsRecoveryCurrent (7, { 1, 2, 3 }), L"no copy after a save");
    }



    //  Breaks the checksum of the first address field on track 0, so the track
    //  no longer decodes and a sector format cannot store the disk.
    static void BreakAddressChecksum (DiskImage & image)
    {
        vector<Byte> &  bits = image.GetTrackBitsForWrite (0);
        size_t          i    = 0;
        bool            done = false;



        for (i = 0; i + 10 < bits.size() && !done; i++)
        {
            if (bits[i] == 0xD5 && bits[i + 1] == 0xAA && bits[i + 2] == 0x96)
            {
                bits[i + 9]  = 0xAA;
                bits[i + 10] = 0xAA;
                done         = true;
            }
        }

        Assert::IsTrue (done, L"track 0 has an address field");
    }



    //  A WOZ with a bit track at quarter track 0 and a flux track at quarter
    //  track 4, the flux track's bits all `fill`.
    static vector<Byte> MakeFluxWoz (Byte fill)
    {
        static constexpr size_t  kBits = 51200;

        WozSyntheticTrack  bitTrack;
        WozSyntheticTrack  fluxTrack;
        vector<Byte>       bits ((kBits + 7) / 8, fill);
        vector<Byte>       image;
        HRESULT            hr = S_OK;



        bitTrack.data.assign ((kBits + 7) / 8, 0xFF);
        bitTrack.bitCount      = kBits;
        bitTrack.quarterTracks = { 0 };

        fluxTrack.data          = FluxTestImages::BitsToNominalFlux (bits, kBits);
        fluxTrack.isFlux        = true;
        fluxTrack.quarterTracks = { 4 };

        hr = WozLoader::BuildSyntheticV21 ({ bitTrack, fluxTrack }, image);
        Assert::IsTrue (SUCCEEDED (hr), L"the flux WOZ builds");

        return image;
    }



    //  Puts the engine in write mode with a byte loaded and shifts it out for
    //  a while, so a flux write is open afterward.
    static void WriteSome (Disk2NibbleEngine & eng, uint32_t cycles)
    {
        eng.SetWriteMode     (true);
        eng.SetShiftLoadMode (true);
        eng.WriteLatch       (0xD5);
        eng.Tick             (8);
        eng.SetShiftLoadMode (false);
        eng.Tick             (cycles);
    }



    //  The flux track of `bytes`, loaded.
    static vector<Byte> FluxTrackOf (const vector<Byte> & bytes)
    {
        DiskImage  disk;
        HRESULT    hr = S_OK;



        hr = WozLoader::Load (bytes, disk);
        Assert::IsTrue (SUCCEEDED (hr), L"the WOZ loads");

        return disk.GetFluxTrack (1).GetBytes();
    }


    //  The drive follows the bay, as DiskManager rebinds the controller on
    //  every bay change.
    static void BindEngineToBay (SharedImageRig & rig, Disk2NibbleEngine & eng)
    {
        rig.store.SetBayChangeSink ([&rig, &eng] (int, int, BayChange change)
        {
            rig.bayChanges.push_back (change);
            eng.SetDiskImage (rig.store.GetImage (kSlot, kDrive));
        });
    }



    //  A reload replaces the session the copy was taken from, so the next
    //  copy is a new file and the first one is left as it was.
    TEST_METHOD (AReloadAfterARecoveryCopy_StartsANewCopyRatherThanOverwritingIt)
    {
        SharedImageRig  rig;
        vector<Byte>    firstCopy;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        BreakAddressChecksum (*rig.store.GetImage (kSlot, kDrive));
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        rig.store.GetFlusher().FlushAll();
        Assert::IsTrue (rig.files.contains ("C:\\work\\Loader.recovered.woz"), L"the first copy");
        firstCopy = rig.files["C:\\work\\Loader.recovered.woz"];

        //  The user discards the session's writes, which reloads the file.
        rig.WriteImage (kImagePath, 0x22);
        AssertSucceeded (rig.store.DiscardHeldWrites());

        BreakAddressChecksum (*rig.store.GetImage (kSlot, kDrive));
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        rig.store.GetFlusher().FlushAll();

        Assert::IsTrue (rig.files.contains ("C:\\work\\Loader.recovered.1.woz"), L"the second copy is a new file");
        Assert::IsTrue (rig.files["C:\\work\\Loader.recovered.woz"] == firstCopy, L"and the first is left as it was");
    }



    //  The save before an insert of another file finds the disk's file
    //  changed: the guest's version goes to a new file first, then the new
    //  disk goes in, and the report has both.
    TEST_METHOD (AnInsertOverAChangedFileSavesTheGuestCopyFirst)
    {
        auto         rig   = std::make_unique<SharedImageRig>();
        std::string  other = "C:\\work\\Other.dsk";



        rig->WriteImage (kImagePath, 0x11);
        rig->WriteImage (other, 0x33);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
        rig->store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig->store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        rig->WriteImage (kImagePath, 0x22);

        AssertSucceeded (rig->store.Mount (kSlot, kDrive, other));

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the guest's version is in a copy");
        Assert::AreEqual (other, rig->store.GetSourcePath (kSlot, kDrive), L"the new disk is in the drive");
        Assert::AreEqual ((size_t) 1, rig->reports.size());
        Assert::IsTrue (rig->reports[0].message.find (L"and then inserted") != std::wstring::npos, rig->reports[0].message.c_str());
    }



    //  The same for a remount of the changed file: the copy first, then the
    //  file as the other program left it.
    TEST_METHOD (ARemountOverAChangedFileReportsTheReloadAndTheCopy)
    {
        auto  rig = std::make_unique<SharedImageRig>();



        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
        rig->store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig->store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        rig->WriteImage (kImagePath, 0x22);

        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the guest's version is in a copy");
        Assert::AreEqual (std::string (kImagePath), rig->store.GetSourcePath (kSlot, kDrive), L"the drive has the file");
        Assert::AreEqual ((size_t) 1, rig->reports.size());
        Assert::IsTrue (rig->reports[0].message.find (L"now has the modified version") != std::wstring::npos, rig->reports[0].message.c_str());
        Assert::IsTrue (rig->reports[0].message.find (L"remounted in") == std::wstring::npos);
    }



    //  A guest write open on a flux track when a change settles is a
    //  write: it goes into the preserved copy, and the reloaded disk is the
    //  file as it is.
    TEST_METHOD (AFluxWriteOpenWhenAChangeSettlesIsKeptAndNotSplicedIntoTheNewDisk)
    {
        auto               rig  = std::make_unique<SharedImageRig>();
        Disk2NibbleEngine  eng;
        std::string        path = "C:\\work\\Loader.woz";



        rig->files[path] = MakeFluxWoz (0xFF);
        rig->Stamp (path);
        BindEngineToBay (*rig, eng);

        AssertSucceeded (rig->store.Mount (kSlot, kDrive, path));
        eng.SetDiskImage    (rig->store.GetImage (kSlot, kDrive));
        eng.SetCurrentTrack (4);
        eng.SetMotorOn      (true);

        WriteSome (eng, 400);
        Assert::IsFalse (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the write is open");

        rig->files[path] = MakeFluxWoz (0xAA);
        rig->Stamp (path);
        rig->FireAndSettle (path, ExternalChangeIntent::ReloadInPlace);

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the guest's write goes to a copy");
        Assert::IsTrue (FluxTrackOf (rig->files[rig->PreservedPaths()[0]]) != FluxTrackOf (MakeFluxWoz (0xFF)),
                        L"and the copy has it");
        Assert::IsFalse (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the reloaded disk is clean");
        Assert::IsTrue (rig->store.GetImage (kSlot, kDrive)->GetFluxTrack (1).GetBytes() == FluxTrackOf (MakeFluxWoz (0xAA)),
                        L"and is the file as it is");
    }



    //  An answer arriving while a flux write is open reloads the disk as the
    //  file has it.
    TEST_METHOD (AnAnswerArrivingMidWriteLeavesTheReloadedDiskAsTheFileHasIt)
    {
        auto               rig  = std::make_unique<SharedImageRig>();
        Disk2NibbleEngine  eng;
        std::string        path = "C:\\work\\Loader.woz";



        rig->files[path] = MakeFluxWoz (0xFF);
        rig->Stamp (path);
        BindEngineToBay (*rig, eng);

        AssertSucceeded (rig->store.Mount (kSlot, kDrive, path));
        eng.SetDiskImage    (rig->store.GetImage (kSlot, kDrive));
        eng.SetCurrentTrack (4);
        eng.SetMotorOn      (true);

        rig->files[path] = MakeFluxWoz (0xAA);
        rig->Stamp (path);
        rig->FireAndSettle (path);

        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"a clean disk's change is a question");

        WriteSome (eng, 400);
        rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::ReloadInPlace);

        Assert::IsFalse (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the reloaded disk is clean");
        Assert::IsTrue (rig->store.GetImage (kSlot, kDrive)->GetFluxTrack (1).GetBytes() == FluxTrackOf (MakeFluxWoz (0xAA)),
                        L"and is the file as it is");
    }
};
