#include "Pch.h"

#include "OpenQuestionAnswer.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/WozRealSpeedTag.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "SharedImageRig.h"
#include "DeferredDiskIoQueue.h"
#include "DiskStoreTestSupport.h"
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



    //  A change to the old file is read while the copy for a "Save as..."
    //  answer is written. The bay is on the copy when the read completes, so
    //  the old file's contents are not loaded.
    TEST_METHOD (AChangeToTheOldFileIsNotLoadedAfterASaveAsAnswer)
    {
        std::string                      chosen = "C:\\elsewhere\\Rescued.dsk";
        DeferredDiskIoQueue              queue;
        std::unique_ptr<SharedImageRig>  rig    = std::make_unique<SharedImageRig>();
        vector<Byte>                     before;



        rig->WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
        before = rig->store.GetImage (kSlot, kDrive)->GetTrackBits (0);

        rig->files.erase (kImagePath);
        rig->Stamp (kImagePath);
        rig->FireAndSettle (kImagePath);
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"the question about the deleted file");

        rig->store.SetIoQueue (&queue);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

        rig->WriteImage (kImagePath, 0x33);
        rig->FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"only the copy is posted, and the change waits for it");

        queue.RunAll();

        Assert::AreEqual (chosen, rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the copy");
        Assert::AreEqual ((int) 0x11, (int) rig->files[chosen][0], L"which has the disk");
        Assert::IsTrue   (rig->store.GetImage (kSlot, kDrive)->GetTrackBits (0) == before, L"and so does the drive");
        Assert::AreEqual ((size_t) 0, rig->reports.size(), L"with no reload reported");

        rig->store.SetIoQueue (nullptr);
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



    //  The save in flight finds another program's version of the file, and the
    //  disk moves to a copy. The key is written to the copy.
    TEST_METHOD (SettingRealSpeedDuringASaveThatMovesTheDiskGoesToTheCopy)
    {
        SharedImageRig       rig;
        DeferredDiskIoQueue  queue;
        std::string          wozPath = "C:\\work\\Loader.woz";
        std::string          copy;
        std::vector<Byte>    theirs;
        HRESULT              hrSet   = E_PENDING;
        bool                 isOn    = false;



        rig.files[wozPath] = MakeWoz();
        rig.Stamp (wozPath);

        AssertSucceeded (rig.store.Mount (kSlot, kDrive, wozPath));

        rig.store.SetIoQueue (&queue);
        rig.store.SetAskSink (nullptr);
        rig.store.GetImage (kSlot, kDrive)->WriteBit (0, 0, 1);

        rig.Stamp (wozPath);
        theirs = rig.files[wozPath];

        rig.store.GetFlusher().Flush             (kSlot, kDrive, [] (HRESULT) {});
        rig.store.GetFlusher().SetImageRealSpeed (kSlot, kDrive, true, [&hrSet] (HRESULT hr) { hrSet = hr; });
        queue.RunAll();

        copy = rig.store.GetSourcePath (kSlot, kDrive);

        Assert::AreNotEqual (wozPath, copy, L"the disk moved to a copy");
        AssertSucceeded     (hrSet);
        Assert::IsTrue      (WozRealSpeedTag::TryRead (rig.files[copy], isOn) && isOn, L"the key is in the copy");
        Assert::IsTrue      (theirs == rig.files[wozPath], L"the other program's file is as it was");

        rig.store.SetIoQueue (nullptr);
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

    //  ONE FILE, ONE DRIVE. A file already in one drive moves to the other:
    //  the first drive ejects it, and the second mounts it.
    TEST_METHOD (AFileAlreadyInADriveMovesToTheOther)
    {
        SharedImageRig  rig;
        MountDiagnosis  diagnosis;
        HRESULT         hr        = S_OK;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        hr = rig.store.Mount (kSlot, kDrive + 1, kImagePath, diagnosis);

        AssertSucceeded (hr);
        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive), L"the first drive is empty");
        Assert::IsTrue  (rig.store.IsMounted (kSlot, kDrive + 1));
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



    //  The disk log's report of a mount, of a mount over another disk, and of an
    //  eject, each with its file's path. A mount of the file that is in the drive
    //  isn't reported.
    TEST_METHOD (EachDiskThatGoesInOrComesOutIsReportedWithItsPath)
    {
        static constexpr const char *  kOther = "C:\\Disks\\Other.dsk";
        auto                           rig    = std::make_unique<SharedImageRig>();
        std::string                    loads;



        rig->WriteImage (kImagePath, 0x11);
        rig->WriteImage (kOther,     0x22);

        rig->store.SetDiskLoadSink ([&loads] (int, int, bool isLoaded, const std::string & path) { loads += (isLoaded ? "in " : "out ") + path + ", "; });

        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kImagePath));
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kOther));
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kOther));
        rig->store.Eject (kSlot, kDrive);

        Assert::AreEqual (std::format ("in {0}, out {0}, in {1}, out {1}, ", kImagePath, kOther), loads);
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

            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::Discard);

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
            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);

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

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Discard, "");

        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive), L"the answer finishes the eject");
    }



    //  The guest has written to the disk and another program has changed its
    //  file. An eject requested before the reload's completion has its save in
    //  flight then, so no conflict copy starts. The save writes the guest's
    //  version to a preserved copy, and the bay is empty after it.
    TEST_METHOD (AnEjectBeforeAReloadsCompletionSavesTheGuestCopyAndPutsNoQuestion)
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
        Assert::IsTrue  (rig->questions.empty(), L"with no question");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the guest's version is in one copy");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"which is reported");
        Assert::IsTrue   (rig->reports[0].message.find (L"has been saved as") != std::wstring::npos, L"as saved, not remounted");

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

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        rig->store.Mount (kSlot, kDrive, kOther, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        queue.RunAll();

        AssertSucceeded  (mounted, L"the other disk is mounted");
        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"on the file it was mounted from");

        rig->store.SetIoQueue (nullptr);
    }



    static constexpr const char *  kWozPath = "C:\\work\\Loader.woz";



    //  A WOZ mounted from its file, on a deferred queue, with a guest write at
    //  bit 0 and a changed file. The reload's job is posted.
    static void StartConflict (SharedImageRig & rig, DeferredDiskIoQueue & queue, ExternalChangeIntent intent = ExternalChangeIntent::ReloadInPlace)
    {
        rig.files[kWozPath] = MakeWoz();
        rig.Stamp (kWozPath);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kWozPath));

        rig.store.SetIoQueue (&queue);
        FlipBit (rig, 0);

        rig.Stamp (kWozPath);
        rig.FireAndSettle (kWozPath, intent);
    }



    static void FlipBit (SharedImageRig & rig, size_t bit)
    {
        DiskImage  * image = rig.store.GetImage (kSlot, kDrive);



        image->WriteBit (0, bit, (uint8_t) (image->ReadBit (0, bit) ^ 1));
    }



    //  Whether the file's bit differs from the one MakeWoz put there.
    static bool IsBitFlipped (SharedImageRig & rig, const std::string & path, size_t bit)
    {
        DiskImage  original;
        DiskImage  image;



        original.LoadFromBytes (DiskFormat::Woz, MakeWoz(),       path);
        image.LoadFromBytes    (DiskFormat::Woz, rig.files[path], path);
        Assert::IsTrue (image.IsLoaded(), L"the file is a disk image");

        return image.ReadBit (0, bit) != original.ReadBit (0, bit);
    }



    static void RunOneJob (DeferredDiskIoQueue & queue)
    {
        Assert::IsTrue (queue.RunNextWork(), L"a job is posted");
        queue.DrainCompletions();
    }



    //  The reload waits for the copy of the guest's version, and nothing waits
    //  on the store's thread: the copy is a posted job, and the disk is out of
    //  the drive until its completion.
    TEST_METHOD (AConflictsCopyRunsOnTheIoQueueAndTheReloadFollowsIt)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue);
        RunOneJob     (queue);

        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the copy is posted");
        Assert::IsTrue   (rig->PreservedPaths().empty(), L"nothing is written");
        Assert::IsTrue   (rig->reports.empty(), L"nothing is reloaded");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) == nullptr, L"the disk is out of the drive");
        Assert::IsTrue   (rig->store.IsMounted (kSlot, kDrive), L"and in its bay");

        rig->store.GetChangeMonitor().ApplyPendingReload();
        rig->store.GetFlusher().SaveAllUnlessHeld();
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"a later pass and a save post nothing during the copy");

        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[0], 0), L"with the guest's write");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"the reload is reported");
        Assert::IsFalse  (IsBitFlipped (*rig, kWozPath, 0), L"the changed file is not written");
        Assert::IsTrue   (rig->bayChanges.back() == BayChange::Swapped, L"the changed file is in the bay");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) == rig->store.GetImage (kSlot, kDrive), L"and in the drive");
        Assert::IsFalse  (rig->store.GetSharedState (kSlot, kDrive)->GetPending().seen, L"no change is pending");

        rig->store.SetIoQueue (nullptr);
    }



    //  A write put in the image during the copy, without going through the
    //  drive, is not in the copy. The reload does not replace it: the image
    //  is dirty, and the next pass writes a copy that has it.
    TEST_METHOD (AGuestWriteDuringAConflictsCopyIsNotLost)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue);
        RunOneJob     (queue);
        FlipBit       (*rig, 1);
        RunOneJob     (queue);

        Assert::IsTrue (rig->reports.empty(), L"no reload over the write");
        Assert::IsTrue (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the write is unsaved");

        rig->store.GetChangeMonitor().ApplyPendingReload();
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"the reload follows");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths().back(), 0), L"the copy has the first write");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths().back(), 1), L"and the one during the copy");

        rig->store.SetIoQueue (nullptr);
    }



    //  The file changes again while the copy is written. The bytes already
    //  read are out of date, so the change is pending until a later pass reads
    //  the file again.
    TEST_METHOD (AChangeNotedDuringAConflictsCopyIsReadByALaterPass)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        int                  reads = 0;



        StartConflict (*rig, queue);
        RunOneJob     (queue);

        reads = rig->reads;
        rig->nowMs++;
        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath, ExternalChangeIntent::ReloadInPlace);
        RunOneJob (queue);

        Assert::IsTrue (rig->reports.empty(), L"the older bytes are not loaded");
        Assert::IsTrue (rig->store.GetSharedState (kSlot, kDrive)->GetPending().seen, L"the change is pending");

        rig->store.GetChangeMonitor().ApplyPendingReload();
        queue.RunAll();

        Assert::AreEqual (reads + 1, rig->reads, L"the file is read again");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"and loaded once");

        rig->store.SetIoQueue (nullptr);
    }



    //  The bay is emptied during the copy, and another disk goes in. The
    //  copy's completion does nothing to the new disk, and the copy is reported
    //  with that disk in the text.
    TEST_METHOD (AConflictsCopyThatEndsAfterAnotherDiskIsInTheBayLeavesThatDiskAlone)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        bool                 isChanged = false;
        size_t               changes   = 0;



        rig->store.SetMediaRetention (true);
        StartConflict (*rig, queue);
        RunOneJob     (queue);

        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged));
        AssertSucceeded (rig->store.MountFromBytes (kSlot, kDrive, kOther, DiskFormat::Woz, MakeWoz()));
        changes = rig->bayChanges.size();

        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the copy is written");
        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the other disk is in the bay");
        Assert::AreEqual (changes, rig->bayChanges.size(), L"with no change to the bay");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"in the drive");
        Assert::IsTrue   (rig->questions.empty(), L"with no question");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[0], kOther).message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AConflictsCopyThatEndsWithTheBayEmptyReportsTheSavedCopy)
    {
        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        bool                 isChanged = false;



        rig->store.SetMediaRetention (true);
        StartConflict (*rig, queue);
        RunOneJob     (queue);
        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged), L"SeatMedia to empty");
        queue.RunAll();

        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  A write during the copy leads to a second copy at the same path. The bay
    //  is emptied during that one, or before it starts.
    TEST_METHOD (AConflictsRepeatedCopyIsReportedOnceWhenTheBayIsEmptied)
    {
        for (bool isDuringCopy : { false, true })
        {
            auto                 rig       = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;
            bool                 isChanged = false;



            rig->store.SetMediaRetention (true);
            StartConflict (*rig, queue);
            RunOneJob     (queue);
            FlipBit       (*rig, 1);
            RunOneJob     (queue);
            Assert::IsTrue (rig->reports.empty(), L"no report before the bay is emptied");

            if (isDuringCopy)
            {
                rig->store.GetChangeMonitor().ApplyPendingReload();
                RunOneJob (queue);
                Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the second copy is posted");
            }

            AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged), L"SeatMedia to empty");
            queue.RunAll();

            Assert::AreEqual (rig->PreservedPaths().front(), rig->PreservedPaths().back(), L"the copies are at one path");
            Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
            CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths()[0]);

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  A mount requested during the copy starts its save after the reload, and
    //  its disk goes in.
    TEST_METHOD (AMountDuringAConflictsCopyFollowsTheReload)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                              rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue               queue;
        HRESULT                           mounted = E_PENDING;
        std::vector<BayChange>::iterator  reload;



        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);

        StartConflict (*rig, queue);
        RunOneJob     (queue);
        rig->store.Mount (kSlot, kDrive, kOther, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        queue.RunAll();

        reload = std::find (rig->bayChanges.begin(), rig->bayChanges.end(), BayChange::Swapped);

        Assert::IsTrue   (reload != rig->bayChanges.end(), L"the changed file is reloaded");
        Assert::IsTrue   (std::find (reload, rig->bayChanges.end(), BayChange::Inserted) != rig->bayChanges.end(), L"before the mount");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"and reported once");
        AssertSucceeded  (mounted, L"the other disk is mounted");
        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"on its file");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the guest's version is in one copy");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"the disk is in the drive");

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AConflictsCopyThatFailsPutsOneQuestionAndTheDiskIsBackInTheDrive)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        rig->refusePreserve = true;
        StartConflict (*rig, queue);
        RunOneJob     (queue);
        Assert::IsTrue (rig->questions.empty(), L"no question before the copy has run");

        queue.RunAll();
        rig->store.GetChangeMonitor().ApplyPendingReload();
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"the question is put once");
        Assert::IsFalse  (rig->store.GetSharedState (kSlot, kDrive)->GetPending().seen, L"no change is pending");
        Assert::IsTrue   (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the guest's write is unsaved");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"the disk is in the drive");

        rig->store.SetIoQueue (nullptr);
    }



    //  An eject requested during a copy that fails: the disk is out of the
    //  drive until the eject is over, not only until the copy is.
    TEST_METHOD (AnEjectDuringAConflictsFailedCopyHasTheDiskOutUntilTheEjectIsOver)
    {
        DiskStoreTestSupport::ScopedFlushNotifyCapture  capture;
        auto                                            rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue                             queue;



        rig->refusePreserve = true;
        StartConflict (*rig, queue);
        RunOneJob     (queue);
        rig->store.Eject (kSlot, kDrive, nullptr);
        RunOneJob     (queue);

        Assert::IsTrue (queue.GetPostedCount() > 0, L"the eject's save is posted");
        Assert::IsTrue (rig->store.GetImageInDrive (kSlot, kDrive) == nullptr, L"with the disk out of the drive");

        queue.RunAll();

        Assert::IsTrue   (rig->store.IsMounted (kSlot, kDrive), L"the disk is in its bay");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"and back in the drive");
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"with one question");

        rig->store.SetIoQueue (nullptr);
    }



    //  A KeepHeld answer's copy and the move onto it end in the copy's
    //  completion. A guest write during the copy is in the image, which is
    //  dirty, so the next save puts it in the copy.
    TEST_METHOD (AGuestWriteDuringAKeepAnswersCopyIsSavedToTheCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        std::string          copy;



        StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"an unexplained change is a question");

        copy = rig->PreservedPaths()[0];
        FlipBit (*rig, 1);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        RunOneJob (queue);

        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the copy is posted");
        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on its file");
        Assert::IsFalse  (IsBitFlipped (*rig, copy, 1), L"the copy has no later write");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"the disk is in the drive");

        FlipBit   (*rig, 2);
        RunOneJob (queue);

        Assert::AreEqual (copy, rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the copy");
        Assert::IsTrue   (IsBitFlipped (*rig, copy, 1), L"which has the write made before the answer");
        Assert::IsTrue   (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the write during the copy is unsaved");

        rig->store.GetFlusher().SaveAllUnlessHeld();
        queue.RunAll();

        Assert::IsTrue   (IsBitFlipped (*rig, copy, 2), L"the next save puts it in the copy");
        Assert::AreEqual (copy, rig->store.GetSourcePath (kSlot, kDrive), L"and does not take the copy for a changed file");
        Assert::IsFalse  (IsBitFlipped (*rig, kWozPath, 0), L"the changed file is not written");

        rig->store.SetIoQueue (nullptr);
    }



    //  The guest's version is in its copy when the answer arrives, so only
    //  the copy's identity is read, on the queue.
    TEST_METHOD (AKeepAnswerWithTheCopyWrittenMovesTheBayOntoItWithoutAnotherWrite)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        RunOneJob (queue);
        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on its file");
        RunOneJob (queue);

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the copy is written once");
        Assert::AreEqual (rig->PreservedPaths()[0], rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on it");

        rig->store.SetIoQueue (nullptr);
    }



    //  A save starts after the answer and before the answer's read completes.
    //  The save finds the changed file, writes the preserved copy and moves the
    //  bay onto it, so there is nothing left to do for the answer.
    TEST_METHOD (AKeepAnswerAfterASaveMovedTheBayWritesNoCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();
        FlipBit (*rig, 1);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        rig->store.GetFlusher().SaveAllUnlessHeld();
        queue.RunAll();

        Assert::AreEqual (rig->PreservedPaths()[0], rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the copy");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[0], 1), L"which has the later write");
        Assert::AreEqual (rig->PreservedPaths()[0], rig->PreservedPaths().back(), L"and is the only one");
        Assert::IsFalse  (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"nothing is unsaved");

        rig->store.SetIoQueue (nullptr);
    }



    //  The save in flight when the answer's read completes fails to write its
    //  copy, so the bay is on the changed file. The answer's copy starts after
    //  that save, and the bay moves onto it.
    TEST_METHOD (AKeepAnswersCopyStartsAfterASaveInFlight)
    {
        DiskStoreTestSupport::ScopedFlushNotifyCapture  capture;
        auto                                            rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue                             queue;
        std::string                                     copy;



        StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();
        copy = rig->PreservedPaths()[0];
        FlipBit (*rig, 1);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        rig->store.GetFlusher().SaveAllUnlessHeld();
        RunOneJob (queue);
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the answer's copy is not posted during the save");

        rig->refusePreserve = true;
        RunOneJob (queue);
        Assert::IsTrue (queue.RunNextWork(), L"the save's copy runs");
        rig->refusePreserve = false;
        queue.DrainCompletions();

        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the changed file");
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"and the answer's copy is posted");
        Assert::IsFalse  (IsBitFlipped (*rig, copy, 1), L"with the later write in no file");

        queue.RunAll();

        Assert::AreEqual (copy, rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the copy");
        Assert::IsTrue   (IsBitFlipped (*rig, copy, 1), L"which has the later write");

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AKeepAnswerWhoseCopyFailsPutsOneQuestionAndTheBayIsOnItsFile)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();
        FlipBit (*rig, 1);
        rig->questions.clear();
        rig->refusePreserve = true;

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        RunOneJob (queue);
        Assert::IsTrue (rig->questions.empty(), L"no question before the copy has run");
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"one question");
        Assert::IsTrue   (rig->store.GetSharedState (kSlot, kDrive)->GetQuestion().IsOpen(), L"which is outstanding");
        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on its file");
        Assert::IsTrue   (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the later write is unsaved");
        Assert::IsFalse  (rig->store.GetFlusher().IsSaving (rig->store.GetImage (kSlot, kDrive)->GetImageId()), L"and saves can start");

        rig->store.SetIoQueue (nullptr);
    }



    //  The copy was deleted while the question was on screen, so the answer
    //  writes it again before the bay moves onto it.
    TEST_METHOD (AKeepAnswerWithItsCopyDeletedWritesTheCopyAgain)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        std::string          copy;



        StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();
        copy = rig->PreservedPaths()[0];
        rig->files.erase (copy);
        rig->identities.erase (copy);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->files.count (copy), L"the copy is written again");
        Assert::IsTrue   (IsBitFlipped (*rig, copy, 0), L"with the guest's write");
        Assert::AreEqual (copy, rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on it");

        rig->store.SetIoQueue (nullptr);
    }



    //  The report of a preserved copy when the bay is empty after it.
    static void CheckSavedCopyReport (const ChangePrompt & report, const std::string & copy)
    {
        std::wstring  expected = L"Another program modified Loader.woz while it was mounted in Drive 1. Your disk has been saved as "
                               + ChangePrompt::GetFileName (copy)
                               + L". No changes were made to the other program's modified version of Loader.woz.";



        Assert::AreEqual (std::wstring (L"Disk modified outside Casso"), report.title);
        Assert::AreEqual (expected, report.message);
        Assert::AreEqual ((size_t) 1, report.answers.size(), L"one answer");
        Assert::AreEqual (std::wstring (L"Dismiss"), report.answers[0].label);
    }



    //  The bay is ejected after the conflict's copy is posted. The eject ends
    //  the conflict: there is no reload and no question, and the copy is
    //  reported.
    static void CheckEjectDuringCopy (ExternalChangeIntent intent, bool isChangedAgain)
    {
        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        bool                 isEjected = false;



        StartConflict (*rig, queue, intent);
        RunOneJob     (queue);
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the copy is posted");

        if (isChangedAgain)
        {
            rig->Stamp (kWozPath);
            rig->FireAndSettle (kWozPath, intent);
        }

        rig->store.Eject (kSlot, kDrive, [&isEjected] (bool ejected) { isEjected = ejected; });
        queue.RunAll();

        Assert::IsTrue   (isEjected && !rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
        Assert::IsTrue   (rig->questions.empty(), L"with no question");
        Assert::IsTrue   (std::find (rig->bayChanges.begin(), rig->bayChanges.end(), BayChange::Swapped) == rig->bayChanges.end(), L"and no reload");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[0], 0), L"with the guest's write");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");

        CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths()[0]);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AnEjectDuringAConflictsCopyReportsTheCopyAndDoesNotReload)
    {
        CheckEjectDuringCopy (ExternalChangeIntent::ReloadInPlace, false);
    }



    TEST_METHOD (AnEjectDuringAConflictsCopyPutsNoQuestionAboutAnEmptyBay)
    {
        CheckEjectDuringCopy (ExternalChangeIntent::Unstated, false);
    }



    TEST_METHOD (AnEjectDuringAConflictsCopyWithANewerChangeReportsTheCopy)
    {
        CheckEjectDuringCopy (ExternalChangeIntent::ReloadInPlace, true);
    }



    //  The copy is written, and a newer change is pending when the bay is
    //  ejected. No pass has reported the copy, so the eject does.
    TEST_METHOD (AnEjectAfterAConflictsCopyWithANewerChangeReportsTheCopy)
    {
        auto                 rig = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue);
        RunOneJob     (queue);
        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath, ExternalChangeIntent::ReloadInPlace);
        queue.RunAll();
        Assert::IsTrue (rig->reports.empty(), L"nothing is reported while the change is pending");

        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsFalse  (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths()[0]);

        rig->store.SetIoQueue (nullptr);
    }



    //  The first copy of the WOZ. Its stamp is in local time, so the name
    //  differs by time zone.
    static std::string GetWozCopyPath()
    {
        return PreservedCopy::MakePath (kWozPath, PreservedCopy::MakeStamp (SharedImageRig::kWallClock), 0);
    }



    //  A mount requested during the copy, with a newer change noted. The mount
    //  replaces the disk before a pass can reload it, and reports the copy.
    static void CheckMountWithNewerChange (const std::string & mountPath, const ChangePrompt & expected)
    {
        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        HRESULT              mounted = E_PENDING;



        StartConflict (*rig, queue);
        RunOneJob     (queue);

        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath, ExternalChangeIntent::ReloadInPlace);
        rig->files[mountPath] = MakeWoz();
        rig->Stamp (mountPath);
        rig->store.Mount (kSlot, kDrive, mountPath, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        queue.RunAll();

        AssertSucceeded  (mounted, L"the mount succeeds");
        Assert::AreEqual (mountPath, rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the mounted file");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::AreEqual (GetWozCopyPath(), rig->PreservedPaths()[0]);
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (expected.message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AMountDuringAConflictsCopyWithANewerChangeReportsTheCopy)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        CheckMountWithNewerChange (kOther, ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, GetWozCopyPath(), kOther));
    }



    TEST_METHOD (ARemountDuringAConflictsCopyWithANewerChangeReportsTheCopy)
    {
        CheckMountWithNewerChange (kWozPath, ChangePrompt::ComposeReloadReport (kWozPath, kDrive, false, std::string(), ChangeAuthor::AnotherProgram,
                                                                                GetWozCopyPath(), true));
    }



    //  The mount fails, so the disk is in the drive and the next pass reports
    //  its copy with the reload.
    TEST_METHOD (AFailedMountDuringAConflictsCopyLeavesTheReportToTheReload)
    {
        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        HRESULT              mounted = E_PENDING;



        StartConflict (*rig, queue);
        RunOneJob     (queue);

        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath, ExternalChangeIntent::ReloadInPlace);
        rig->store.Mount (kSlot, kDrive, "C:\\work\\Missing.woz", [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        queue.RunAll();

        Assert::IsTrue (FAILED (mounted), L"the mount fails");
        Assert::IsTrue (rig->reports.empty(), L"with no report");

        rig->store.GetChangeMonitor().ApplyPendingReload();
        queue.RunAll();
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"the reload is the only report");
        Assert::IsTrue   (rig->reports[0].message.find (L"Your disk has been renamed to") != std::wstring::npos, L"with the copy in it");

        rig->store.SetIoQueue (nullptr);
    }



    //  The guest has written to the disk, and another program has changed its
    //  file with no notification, so the next save finds the change.
    static void StartUnnoticedChange (SharedImageRig & rig, DeferredDiskIoQueue & queue)
    {
        rig.files[kWozPath] = MakeWoz();
        rig.Stamp (kWozPath);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kWozPath));
        rig.store.SetIoQueue (&queue);

        FlipBit   (rig, 0);
        rig.Stamp (kWozPath);
    }



    //  One report, with the text for an empty drive, and the guest's write in
    //  the copy.
    static void CheckEjectedOntoCopy (SharedImageRig & rig)
    {
        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive), L"the bay is empty");
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"one copy is written");
        Assert::IsTrue   (IsBitFlipped (rig, rig.PreservedPaths()[0], 0), L"with the guest's write");
        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"one report");

        CheckSavedCopyReport (rig.reports[0], rig.PreservedPaths()[0]);
    }



    //  One report, with the text for a disk in the drive on its copy.
    static void CheckRemountedOnCopy (SharedImageRig & rig)
    {
        ChangePrompt  expected = ChangePrompt::ComposeConflictReport (kWozPath, kDrive, rig.PreservedPaths().at (0), true);



        Assert::IsTrue   (rig.store.GetImageInDrive (kSlot, kDrive) != nullptr, L"the disk is in the drive");
        Assert::AreEqual (rig.PreservedPaths()[0], rig.store.GetSourcePath (kSlot, kDrive), L"on the copy");
        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"one report");
        Assert::AreEqual (expected.message, rig.reports[0].message);
    }



    TEST_METHOD (AnEjectThatFindsTheFileChangedReportsTheSavedCopy)
    {
        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        bool                 isEjected = false;



        StartUnnoticedChange (*rig, queue);

        rig->store.Eject (kSlot, kDrive, [&isEjected] (bool ejected) { isEjected = ejected; });
        queue.RunAll();

        Assert::IsTrue (isEjected, L"the eject empties the bay");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  The question isn't delivered, so the bay moves to the copy.
    TEST_METHOD (ASaveThatFindsTheFileChangedReportsTheRemountedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        rig->askSinkDelivers = false;
        StartUnnoticedChange (*rig, queue);

        rig->store.GetFlusher().SaveAllUnlessHeld();
        queue.RunAll();

        CheckRemountedOnCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  The save writes the copy and puts up the question. The disk is on its
    //  file until the answer, and the change monitor's pass puts up no second
    //  question.
    TEST_METHOD (ASaveThatFindsTheFileChangedPutsUpOneQuestion)
    {
        for (ChangeAction answer : { ChangeAction::KeepHeld, ChangeAction::ReloadInPlace })
        {
            auto                 rig    = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;
            bool                 isKept = answer == ChangeAction::KeepHeld;



            StartUnnoticedChange (*rig, queue);

            rig->store.GetFlusher().SaveAllUnlessHeld();
            queue.RunAll();

            Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
            Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the disk is on its file");

            rig->FireAndSettle (kWozPath, ExternalChangeIntent::Unstated);
            queue.RunAll();

            Assert::AreEqual ((size_t) 1, rig->questions.size(), L"one question");
            Assert::IsTrue   (rig->reports.empty(), L"and no report");

            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, answer);
            queue.RunAll();

            Assert::AreEqual (isKept ? rig->PreservedPaths()[0] : std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the disk the user picked");
            Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"in the one copy");
            Assert::AreEqual ((size_t) 1, rig->questions.size());

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  The change has a stated intent, so the reload replaces the question and
    //  reports the copy the save wrote.
    TEST_METHOD (ASaveThatFindsAStatedChangeHasNoQuestion)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartUnnoticedChange (*rig, queue);
        rig->store.GetChangeMonitor().NoteExternalChange (kWozPath, ExternalChangeIntent::ReloadInPlace);
        rig->store.GetChangeMonitor().ApplyPendingReload();

        rig->store.GetFlusher().SaveAllUnlessHeld();
        queue.RunAll();
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the save writes the copy");

        rig->FireAndSettle (kWozPath, ExternalChangeIntent::ReloadInPlace);
        queue.RunAll();

        Assert::IsTrue   (rig->questions.empty(), L"no question");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::IsTrue   (rig->reports[0].message.find (L"Loader.2") != std::wstring::npos, L"which has the copy's file");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy");
        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"with the changed file in the drive");

        rig->store.SetIoQueue (nullptr);
    }



    //  The machine switch and the state load save the disks this way. The
    //  disk is about to be replaced, so there is no question.
    TEST_METHOD (ASaveBeforeAReplaceReportsTheRemountedCopy)
    {
        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        std::string          unsaved;



        StartUnnoticedChange (*rig, queue);
        rig->store.SetIoQueue (nullptr);

        AssertSucceeded (rig->store.GetFlusher().FlushAllForReplace (unsaved));

        Assert::IsTrue (unsaved.empty(),        L"no disk is unsaved");
        Assert::IsTrue (rig->questions.empty(), L"no question");
        CheckRemountedOnCopy (*rig);
    }



    //  The save in flight at the eject is a motor-off save. It writes the copy,
    //  and the eject empties the bay in the same completion.
    TEST_METHOD (AnEjectDuringASaveThatFindsTheFileChangedReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartUnnoticedChange (*rig, queue);

        rig->store.GetFlusher().SaveAllUnlessHeld();
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  A replay writes to the disk while the eject's copy is in flight, so the
    //  eject is declined with the bay on the copy.
    TEST_METHOD (ADeclinedEjectThatFindsTheFileChangedReportsTheRemountedCopy)
    {
        DiskStoreTestSupport::ScopedFlushNotifyCapture  capture;
        auto                                            rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue                             queue;
        bool                                            isEjected = true;



        StartUnnoticedChange (*rig, queue);

        rig->store.Eject (kSlot, kDrive, [&isEjected] (bool ejected) { isEjected = ejected; });
        RunOneJob (queue);
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the copy is posted");

        rig->store.SetReplaying (true);
        FlipBit (*rig, 1);
        queue.RunAll();
        rig->store.SetReplaying (false);

        Assert::IsFalse (isEjected, L"the eject is declined");
        CheckRemountedOnCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  The question about the change is on screen at the eject. Its answer is
    //  dropped once the bay is empty, so the copy is reported by the eject.
    TEST_METHOD (AnEjectWithAQuestionOutstandingReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        rig->files[kWozPath] = MakeWoz();
        rig->Stamp (kWozPath);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kWozPath));
        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath);
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"an unexplained change is a question");

        rig->store.SetIoQueue (&queue);
        FlipBit (*rig, 0);
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);
        queue.RunAll();

        CheckEjectedOntoCopy (*rig);
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"with no other question");

        rig->store.SetIoQueue (nullptr);
    }



    //  The copy for a lost file is reported by its notice, so the eject does
    //  not report it again.
    TEST_METHOD (AnEjectWithALostFileQuestionOutstandingReportsTheCopyOnce)
    {
        DiskStoreTestSupport::ScopedFlushNotifyCapture  capture;
        auto                                            rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue                             queue;



        rig->files[kWozPath] = MakeWoz();
        rig->Stamp (kWozPath);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kWozPath));
        rig->files.erase (kWozPath);
        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath);
        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"a lost file is a question");

        rig->store.SetIoQueue (&queue);
        FlipBit (*rig, 0);
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsFalse  (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::AreEqual (1, (int) DiskStoreTestSupport::s_flushNotifyCount, L"with one notice");
        Assert::IsTrue   (rig->reports.empty(), L"and no report");

        rig->store.SetIoQueue (nullptr);
    }



    //  A mount's save writes the copy, another drive gets the mounted file
    //  first, and the mount is declined. The eject requested during the save
    //  then empties the bay.
    TEST_METHOD (AnEjectDuringADeclinedMountsSaveReportsTheSavedCopy)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        HRESULT              mounted = S_OK;



        StartUnnoticedChange (*rig, queue);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);

        rig->store.Mount (kSlot, kDrive, kOther, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        RunOneJob (queue);
        rig->store.Mount (kSlot, kDrive + 1, kOther, [] (HRESULT, const MountDiagnosis &) {});
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsTrue (FAILED (mounted), L"the mount is declined");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  A remount's save writes the copy, an eject empties the bay before the
    //  remount reads the file, and the read fails.
    TEST_METHOD (AnEjectBeforeAFailedRemountsReadReportsTheSavedCopy)
    {
        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        HRESULT              mounted = S_OK;



        StartUnnoticedChange (*rig, queue);
        rig->files.erase (kWozPath);

        rig->store.Mount (kSlot, kDrive, kWozPath, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsTrue (FAILED (mounted), L"the remount fails");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  A question about the changed file is on screen, and the guest writes to
    //  the disk after it.
    static void StartQuestion (SharedImageRig & rig, DeferredDiskIoQueue & queue)
    {
        rig.files[kWozPath] = MakeWoz();
        rig.Stamp (kWozPath);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kWozPath));
        rig.Stamp (kWozPath);
        rig.FireAndSettle (kWozPath);
        Assert::AreEqual ((size_t) 1, rig.questions.size(), L"an unexplained change is a question");

        rig.store.SetIoQueue (&queue);
        FlipBit (rig, 0);
    }



    //  A question about the changed file is on screen, and a motor-off save has
    //  written the guest's version to its copy.
    static void StartSavedQuestion (SharedImageRig & rig, DeferredDiskIoQueue & queue)
    {
        StartQuestion (rig, queue);
        rig.store.GetFlusher().SaveAllUnlessHeld();
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"the save writes the copy");
        Assert::IsTrue   (rig.reports.empty(), L"with no report before the answer");
    }



    TEST_METHOD (AnEjectAfterASaveBehindAQuestionReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartSavedQuestion (*rig, queue);

        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AMountAfterASaveBehindAQuestionReportsTheReplacedCopy)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartSavedQuestion (*rig, queue);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);

        rig->store.Mount (kSlot, kDrive, kOther, [] (HRESULT, const MountDiagnosis &) {});
        queue.RunAll();

        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the mounted file");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[0], kOther).message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    //  The answer reports the copy, and a later eject does not report it again.
    TEST_METHOD (AnAnswerAfterASaveBehindAQuestionReportsTheCopyOnce)
    {
        for (ChangeAction answer : { ChangeAction::KeepHeld, ChangeAction::ReloadInPlace })
        {
            auto                 rig      = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;
            std::string          copy;
            ChangePrompt         expected;



            StartSavedQuestion (*rig, queue);
            copy     = rig->PreservedPaths()[0];
            expected = (answer == ChangeAction::KeepHeld)
                           ? ChangePrompt::ComposeConflictReport (kWozPath, kDrive, copy)
                           : ChangePrompt::ComposeReloadReport   (kWozPath, kDrive, false, std::string(), ChangeAuthor::AnotherProgram, copy, true);

            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, answer);
            queue.RunAll();

            Assert::AreEqual ((size_t) 1, rig->reports.size(), L"the answer is reported");
            Assert::AreEqual (expected.message, rig->reports[0].message);

            rig->store.Eject (kSlot, kDrive, nullptr);
            queue.RunAll();

            Assert::IsFalse  (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
            Assert::AreEqual ((size_t) 1, rig->reports.size(), L"with no second report");

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  The copy for a KeepHeld answer is posted, with a later write in it.
    static void StartKeepCopy (SharedImageRig & rig, DeferredDiskIoQueue & queue)
    {
        StartConflict (rig, queue, ExternalChangeIntent::Unstated);
        queue.RunAll();
        FlipBit (rig, 1);

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);
        RunOneJob (queue);

        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the copy is posted");
        Assert::IsTrue   (rig.reports.empty(), L"with nothing reported");
    }



    TEST_METHOD (AnEjectDuringAKeepAnswersCopyReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartKeepCopy (*rig, queue);
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsFalse  (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[0], 1), L"the copy has the later write");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths()[0]);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AMountDuringAKeepAnswersCopyReportsTheReplacedCopy)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartKeepCopy (*rig, queue);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);

        rig->store.Mount (kSlot, kDrive, kOther, [] (HRESULT, const MountDiagnosis &) {});
        queue.RunAll();

        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the mounted file");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[0], kOther).message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    //  A motor-off save's copy is posted, the guest writes again, and the bay is
    //  ejected. The eject's save is posted once the copy is written.
    static void StartEjectWithLaterWrite (SharedImageRig & rig, DeferredDiskIoQueue & queue)
    {
        StartUnnoticedChange (rig, queue);

        rig.store.GetFlusher().SaveAllUnlessHeld();
        RunOneJob (queue);
        FlipBit   (rig, 1);
        rig.store.Eject (kSlot, kDrive, nullptr);
        RunOneJob (queue);

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"the copy is written");
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"and the eject's save is posted");
    }



    TEST_METHOD (AnEjectWhoseSaveToTheCopyFailsReportsTheRemountedCopy)
    {
        DiskStoreTestSupport::ScopedFlushNotifyCapture  capture;
        auto                                            rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue                             queue;



        StartEjectWithLaterWrite (*rig, queue);
        rig->refusePreserve = true;
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->questions.size(), L"the failed save is a question");
        CheckRemountedOnCopy (*rig);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::Discard);
        queue.RunAll();

        Assert::IsFalse  (rig->store.IsMounted (kSlot, kDrive), L"the answer finishes the eject");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"with no second report");

        rig->store.SetIoQueue (nullptr);
    }



    //  Another program changes the copy before the eject's save, so the save
    //  writes a second copy.
    TEST_METHOD (AnEjectWhoseCopyIsChangedTooReportsTheLastCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartEjectWithLaterWrite (*rig, queue);
        rig->Stamp (rig->PreservedPaths()[0]);
        queue.RunAll();

        Assert::IsFalse  (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
        Assert::AreEqual ((size_t) 2, rig->PreservedPaths().size(), L"two copies are written");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[1], 1), L"the last one has every write");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths()[1]);

        rig->store.SetIoQueue (nullptr);
    }



    //  A power cycle saves the disk and mounts its file again, so the drive has
    //  the other program's version after it.
    TEST_METHOD (ARemountDuringASaveThatFindsTheFileChangedReportsTheReload)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartUnnoticedChange (*rig, queue);

        rig->store.GetFlusher().SaveAllUnlessHeld();
        rig->store.Mount (kSlot, kDrive, kWozPath, [] (HRESULT, const MountDiagnosis &) {});
        queue.RunAll();

        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the changed file");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReloadReport (kWozPath, kDrive, false, std::string(), ChangeAuthor::AnotherProgram, rig->PreservedPaths()[0], true).message,
                          rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    //  A mount is requested during a motor-off save's copy, and the guest
    //  writes during it. Another program changes that copy before the mount's
    //  save, so the save writes a second copy.
    static void CheckMountWithTheCopyChanged (const std::string & mountPath)
    {
        auto                 rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        ChangePrompt         expected;



        StartUnnoticedChange (*rig, queue);
        rig->files[mountPath] = MakeWoz();
        rig->Stamp (mountPath);

        rig->store.GetFlusher().SaveAllUnlessHeld();
        RunOneJob (queue);
        FlipBit   (*rig, 1);
        rig->store.Mount (kSlot, kDrive, mountPath, [] (HRESULT, const MountDiagnosis &) {});
        RunOneJob (queue);

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the first copy is written");
        Assert::IsTrue   (rig->reports.empty(), L"with no report before the mount is over");

        rig->Stamp (rig->PreservedPaths()[0]);
        queue.RunAll();

        Assert::AreEqual (mountPath, rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the mounted file");
        Assert::AreEqual ((size_t) 2, rig->PreservedPaths().size(), L"two copies are written");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[1], 1), L"the last one has every write");

        expected = (mountPath == kWozPath)
                       ? ChangePrompt::ComposeReloadReport   (kWozPath, kDrive, false, std::string(), ChangeAuthor::AnotherProgram, rig->PreservedPaths()[1], true)
                       : ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[1], mountPath);

        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (expected.message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AMountWhoseSaveFindsTheCopyChangedReportsTheLastCopyOnce)
    {
        CheckMountWithTheCopyChanged ("C:\\work\\Other.woz");
    }



    TEST_METHOD (ARemountWhoseSaveFindsTheCopyChangedReportsTheLastCopyOnce)
    {
        CheckMountWithTheCopyChanged (kWozPath);
    }



    TEST_METHOD (TheStoresPowerCycleReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartUnnoticedChange (*rig, queue);
        rig->store.PowerCycle();

        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AMoveToTheOtherDriveReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartUnnoticedChange (*rig, queue);
        rig->store.Mount (kSlot, kDrive + 1, kWozPath, [] (HRESULT, const MountDiagnosis &) {});
        queue.RunAll();

        Assert::AreEqual (std::string (kWozPath), rig->store.GetSourcePath (kSlot, kDrive + 1), L"the other drive has the changed file");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AnEjectFromASecondCardReportsTheSavedCopy)
    {
        static constexpr int  kSecondSlot = 5;

        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        DiskImage          * image = nullptr;



        rig->files[kWozPath] = MakeWoz();
        rig->Stamp (kWozPath);
        AssertSucceeded (rig->store.Mount (kSecondSlot, kDrive, kWozPath));
        rig->store.SetIoQueue (&queue);

        image = rig->store.GetImage (kSecondSlot, kDrive);
        image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));
        rig->Stamp (kWozPath);

        rig->store.Eject (kSecondSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsFalse (rig->store.IsMounted (kSecondSlot, kDrive), L"the second card's drive is empty");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  A question states the conflict's copy, and its answer is followed by an
    //  eject. A reloaded disk has a new image id, and the eject empties the bay.
    //  With a guest write after the question, the eject's save writes the copy
    //  again and there is no reload.
    TEST_METHOD (AnEjectDuringAnAnswersReloadEmptiesTheBay)
    {
        for (bool isWritten : { false, true })
        {
            auto                 rig        = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;
            bool                 isEjected  = false;
            bool                 isReloaded = false;



            StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
            queue.RunAll();

            if (isWritten)
            {
                FlipBit (*rig, 1);
            }

            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
            rig->store.Eject (kSlot, kDrive, [&isEjected] (bool ejected) { isEjected = ejected; });
            queue.RunAll();

            isReloaded = HasReloaded (*rig);

            Assert::AreEqual (!isWritten, isReloaded, L"the file is reloaded only over a saved disk");
            Assert::IsTrue   (isEjected && !rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
            Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths().back(), 0), L"the copy has the first write");
            Assert::AreEqual (isWritten, IsBitFlipped (*rig, rig->PreservedPaths().back(), 1), L"and the later one");
            Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
            CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths().back());

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  The answer runs after the eject's save, when the bay is empty, so there
    //  is nothing to reload.
    TEST_METHOD (AnAnswerDuringAnEjectsSaveReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartQuestion (*rig, queue);

        rig->store.Eject (kSlot, kDrive, nullptr);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        queue.RunAll();

        Assert::IsFalse (HasReloaded (*rig), L"the file is not reloaded");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  The reload reports a copy written before it, and the save's copy goes to
    //  the same file.
    TEST_METHOD (AnAnswersReloadBetweenASaveAndItsSecondCopyReportsTheCopyOnce)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartSavedQuestion (*rig, queue);
        FlipBit (*rig, 1);

        rig->store.GetFlusher().SaveAllUnlessHeld();
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        queue.RunAll();

        Assert::AreEqual ((size_t) 2, rig->PreservedPaths().size(), L"the copy is written twice");
        Assert::AreEqual (rig->PreservedPaths()[0], rig->PreservedPaths()[1], L"to one file");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReloadReport (kWozPath, kDrive, false, std::string(), ChangeAuthor::AnotherProgram, rig->PreservedPaths()[0], true).message,
                          rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    //  The answer runs after the save, so the reload's report has the copy.
    TEST_METHOD (AnAnswerDuringASaveReportsTheReloadAndTheCopyOnce)
    {
        for (bool isCopyPosted : { false, true })
        {
            auto                 rig   = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;



            StartQuestion (*rig, queue);
            rig->store.GetFlusher().SaveAllUnlessHeld();

            if (isCopyPosted)
            {
                RunOneJob (queue);
            }

            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
            queue.RunAll();

            CheckInsertedWithCopy (*rig);

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  The answer runs after the mount, about a disk that left the drive, so it
    //  is dropped and the mount's report is the only one.
    TEST_METHOD (AnAnswerDuringAMountsSaveReportsTheReplacedCopyOnce)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartQuestion (*rig, queue);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);

        rig->store.Mount (kSlot, kDrive, kOther, [] (HRESULT, const MountDiagnosis &) {});
        RunOneJob (queue);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        queue.RunAll();

        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the mounted file");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[0], kOther).message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    static bool HasReloaded (SharedImageRig & rig)
    {
        return std::find (rig.bayChanges.begin(), rig.bayChanges.end(), BayChange::Swapped) != rig.bayChanges.end();
    }



    //  The changed file is in the drive, the guest's write at bit 0 is in the
    //  copy, and one report states both.
    static void CheckInsertedWithCopy (SharedImageRig & rig)
    {
        Assert::IsTrue   (HasReloaded (rig), L"the file is reloaded");
        Assert::AreEqual (std::string (kWozPath), rig.store.GetSourcePath (kSlot, kDrive), L"the bay is on the changed file");
        Assert::IsFalse  (rig.store.GetImage (kSlot, kDrive)->IsDirty(), L"with nothing unsaved");
        Assert::IsTrue   (rig.store.GetImageInDrive (kSlot, kDrive) != nullptr, L"and the disk is in the drive");
        Assert::IsFalse  (IsBitFlipped (rig, kWozPath, 0), L"the changed file is not written");
        Assert::IsFalse  (rig.PreservedPaths().empty(), L"a copy is written");
        Assert::IsTrue   (IsBitFlipped (rig, rig.PreservedPaths().back(), 0), L"with the guest's write");
        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReloadReport (kWozPath, kDrive, false, std::string(), ChangeAuthor::AnotherProgram, rig.PreservedPaths().back(), true).message,
                          rig.reports[0].message);
    }



    //  The guest writes after the question, and no save runs before the answer.
    //  The disk is out of the drive while the copy is written on the I/O queue.
    TEST_METHOD (AnInsertAnswerSavesALaterGuestWriteToACopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartQuestion (*rig, queue);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        RunOneJob (queue);

        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the copy is posted");
        Assert::IsFalse  (HasReloaded (*rig), L"with no reload before it");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) == nullptr, L"and the disk out of the drive");

        queue.RunAll();

        CheckInsertedWithCopy (*rig);
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");

        rig->store.SetIoQueue (nullptr);
    }



    //  The question's copy is written already, by a save after the question or
    //  by the conflict before it, and the guest writes again.
    TEST_METHOD (AnInsertAnswerSavesAWriteMadeAfterTheQuestionsCopy)
    {
        for (bool isConflict : { false, true })
        {
            auto                 rig   = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;



            if (isConflict)
            {
                StartConflict (*rig, queue, ExternalChangeIntent::Unstated);
                queue.RunAll();
            }
            else
            {
                StartSavedQuestion (*rig, queue);
            }

            FlipBit (*rig, 1);
            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
            queue.RunAll();

            CheckInsertedWithCopy (*rig);
            Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths().back(), 1), L"the copy has the later write");
            Assert::AreEqual (rig->PreservedPaths().front(), rig->PreservedPaths().back(), L"at the path in the question");

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  A write is put in the image while the answer's file is read, or while
    //  the copy is written.
    TEST_METHOD (AGuestWriteDuringAnInsertAnswerIsSavedToTheCopy)
    {
        for (bool isDuringCopy : { false, true })
        {
            auto                 rig   = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;



            StartQuestion (*rig, queue);
            OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);

            if (isDuringCopy)
            {
                RunOneJob (queue);
            }

            FlipBit (*rig, 1);
            queue.RunAll();

            CheckInsertedWithCopy (*rig);
            Assert::IsTrue (IsBitFlipped (*rig, rig->PreservedPaths().back(), 1), L"the copy has the later write");

            rig->store.SetIoQueue (nullptr);
        }
    }



    TEST_METHOD (AnEjectDuringAnInsertAnswersCopyReportsTheSavedCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartQuestion (*rig, queue);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        RunOneJob (queue);
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        Assert::IsFalse (HasReloaded (*rig), L"the file is not reloaded");
        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  The mount's save starts after the reload, as for a conflict's copy.
    TEST_METHOD (AMountDuringAnInsertAnswersCopyReportsTheCopyOnce)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig     = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        HRESULT              mounted = E_PENDING;



        StartQuestion (*rig, queue);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);

        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        RunOneJob (queue);
        rig->store.Mount (kSlot, kDrive, kOther, [&mounted] (HRESULT hr, const MountDiagnosis &) { mounted = hr; });
        queue.RunAll();

        AssertSucceeded  (mounted, L"the other disk is mounted");
        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"on its file");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"in the drive");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::IsTrue   (IsBitFlipped (*rig, rig->PreservedPaths()[0], 0), L"with the guest's write");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::IsTrue   (rig->reports[0].message.find (ChangePrompt::GetFileName (rig->PreservedPaths()[0])) != std::wstring::npos, L"with the copy in it");

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (AnInsertAnswerWhoseCopyFailsPutsOneQuestionAndDoesNotReload)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartQuestion (*rig, queue);
        rig->refusePreserve = true;
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        queue.RunAll();

        Assert::IsFalse  (HasReloaded (*rig), L"the file is not reloaded");
        Assert::AreEqual ((size_t) 2, rig->questions.size(), L"the failure is one question");
        Assert::AreEqual (std::wstring (L"Error saving to disk"), rig->questions[1].title);
        Assert::IsTrue   (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the guest's write is unsaved");
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"in the drive");
        Assert::IsTrue   (rig->reports.empty(), L"with no report");

        rig->store.SetIoQueue (nullptr);
    }



    //  The file is deleted while the copy is written, so the reload becomes the
    //  question about a lost file, which states the copy.
    TEST_METHOD (AnInsertAnswerWhoseFileIsDeletedDuringTheCopyStatesTheCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartQuestion (*rig, queue);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        RunOneJob (queue);
        rig->files.erase (kWozPath);
        queue.RunAll();

        Assert::IsFalse  (HasReloaded (*rig), L"nothing is reloaded");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::AreEqual ((size_t) 2, rig->questions.size(), L"the lost file is a question");
        Assert::AreEqual (ChangePrompt::Compose (kWozPath, kDrive, ChangeAction::Deleted, rig->PreservedPaths()[0], true).message, rig->questions[1].message);
        Assert::IsTrue   (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"the disk is in the drive");
        Assert::IsTrue   (rig->reports.empty(), L"with no report");

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (ADiskAReverseStepTakesOutDuringAnInsertAnswersCopyReportsTheSavedCopy)
    {
        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        bool                 isChanged = false;



        rig->store.SetMediaRetention (true);
        StartQuestion (*rig, queue);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);
        RunOneJob (queue);
        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged), L"SeatMedia to empty");
        queue.RunAll();

        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    //  The answer empties the bay while a lost file's copy is written. The
    //  notice for that copy is the one an unanswered question gets.
    TEST_METHOD (ADiscardDuringALostFilesCopyStatesTheCopyOnce)
    {
        DiskStoreTestSupport::ScopedFlushNotifyCapture  capture;
        auto                                            rig      = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue                             queue;



        rig->files[kWozPath] = MakeWoz();
        rig->Stamp (kWozPath);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kWozPath));
        rig->files.erase (kWozPath);
        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath);
        rig->store.SetIoQueue (&queue);
        FlipBit (*rig, 0);

        rig->store.GetFlusher().SaveAllUnlessHeld();
        RunOneJob (queue);
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::Discard);
        Assert::IsFalse (rig->store.IsMounted (kSlot, kDrive), L"the bay is empty");
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"one copy is written");
        Assert::AreEqual (1, (int) DiskStoreTestSupport::s_flushNotifyCount, L"with one notice");
        Assert::IsTrue   (rig->reports.empty(), L"and no report");

        rig->store.SetIoQueue (nullptr);
    }



    //  A replay is running when the copy completes. The changed file is not
    //  loaded until a pass after the replay.
    TEST_METHOD (AConflictsCopyThatEndsInAReplayLeavesTheChangePending)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue, ExternalChangeIntent::ReloadInPlace);
        RunOneJob     (queue);
        rig->store.SetReplaying (true);
        RunOneJob     (queue);

        Assert::IsTrue (rig->reports.empty() && rig->questions.empty(), L"nothing is done in the replay");
        Assert::IsTrue (rig->store.GetSharedState (kSlot, kDrive)->GetPending().seen, L"the change is pending");
        Assert::IsTrue (rig->store.GetImageInDrive (kSlot, kDrive) != nullptr, L"the disk is in the drive");

        rig->store.SetReplaying (false);
        rig->store.GetChangeMonitor().ApplyPendingReload();
        queue.RunAll();

        Assert::IsTrue   (rig->questions.empty(), L"a stated intent has no question");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"and the reload is reported");

        rig->store.SetIoQueue (nullptr);
    }



    //  A replay is running when the reload's read completes: no copy starts.
    TEST_METHOD (AReloadsReadThatEndsInAReplayStartsNoCopy)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;



        StartConflict (*rig, queue);
        rig->store.SetReplaying (true);
        queue.RunAll();

        Assert::IsTrue (rig->PreservedPaths().empty(), L"no copy is written");
        Assert::IsTrue (rig->store.GetSharedState (kSlot, kDrive)->GetPending().seen, L"the change is pending");

        rig->store.SetReplaying (false);
        rig->store.SetIoQueue (nullptr);
    }



    //  A flux write is open when the conflict's copy completes. It is a guest
    //  write that is not in the copy, so the disk is not reloaded over it.
    TEST_METHOD (AFluxWriteOpenWhenAConflictsCopyEndsIsNotLost)
    {
        auto                 rig   = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        Disk2NibbleEngine    eng;
        DiskImage          * image = nullptr;



        rig->files[kWozPath] = MakeFluxWoz (0xFF);
        rig->Stamp (kWozPath);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kWozPath));
        rig->store.SetIoQueue (&queue);
        image = rig->store.GetImage (kSlot, kDrive);
        FlipBit (*rig, 0);

        rig->Stamp (kWozPath);
        rig->FireAndSettle (kWozPath, ExternalChangeIntent::ReloadInPlace);
        RunOneJob (queue);

        eng.SetDiskImage    (image);
        eng.SetCurrentTrack (4);
        eng.SetMotorOn      (true);
        WriteSome (eng, 400);
        RunOneJob (queue);

        Assert::IsTrue (rig->reports.empty(), L"no reload over the write");
        Assert::IsTrue (image->IsDirty(), L"which is unsaved");

        eng.SetDiskImage (nullptr);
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

        rig->store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, rig->questions[0].questionId, ChangeAction::KeepHeld);

        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the bay is on the second disk's file");
        Assert::IsTrue   (rig->PreservedPaths().empty(), L"no copy is written");
        Assert::IsTrue   (rig->store.GetSharedState (kSlot, kDrive)->GetQuestion().IsOpen(), L"the second question is outstanding");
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
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::KeepHeld);

        Assert::IsFalse (rig->store.GetSharedState (kSlot, kDrive)->GetQuestion().IsOpen(), L"no question is outstanding");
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
        Assert::IsTrue (rig->store.GetSharedState (kSlot, kDrive)->GetQuestion().IsOpen(), L"the question is up");

        rig->store.Eject (kSlot, kDrive);
        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, mediaId, changed), L"SeatMedia");

        Assert::IsTrue  (changed, L"the disk is back in the bay");
        Assert::IsFalse (rig->store.GetSharedState (kSlot, kDrive)->GetQuestion().IsOpen(), L"with no question outstanding");
    }



    //  A reverse step takes the disk out with a question outstanding, after a
    //  save wrote its copy. An eject after the disk is put back does not report
    //  the copy again.
    TEST_METHOD (ADiskAReverseStepTakesOutReportsItsSavedCopyOnce)
    {
        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        uint64_t             mediaId   = 0;
        bool                 isChanged = false;



        rig->store.SetMediaRetention (true);
        StartSavedQuestion (*rig, queue);
        mediaId = rig->store.GetMediaId (kSlot, kDrive);

        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged), L"SeatMedia to empty");
        CheckEjectedOntoCopy (*rig);

        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, mediaId, isChanged), L"SeatMedia");
        rig->store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();

        CheckEjectedOntoCopy (*rig);

        rig->store.SetIoQueue (nullptr);
    }



    TEST_METHOD (ADiskAReverseStepReplacesReportsItsReplacedCopy)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        uint64_t             mediaId   = 0;
        bool                 isChanged = false;



        rig->store.SetMediaRetention (true);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kOther));
        mediaId = rig->store.GetMediaId (kSlot, kDrive);
        StartSavedQuestion (*rig, queue);

        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, mediaId, isChanged), L"SeatMedia");

        Assert::AreEqual (std::string (kOther), rig->store.GetSourcePath (kSlot, kDrive), L"the earlier disk is in the bay");
        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[0], kOther).message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
    }



    //  A reverse step takes the disk out, and a later step puts it back, both
    //  with the machine behind live. The report is sent when the machine is
    //  live again, with the text for the drive then.
    TEST_METHOD (AReverseStepsReportIsSentWhenTheMachineIsLiveAgain)
    {
        for (bool isPutBack : { false, true })
        {
            auto                 rig       = std::make_unique<SharedImageRig>();
            DeferredDiskIoQueue  queue;
            uint64_t             mediaId   = 0;
            bool                 isChanged = false;



            rig->store.SetMediaRetention (true);
            StartSavedQuestion (*rig, queue);
            mediaId = rig->store.GetMediaId (kSlot, kDrive);

            rig->store.SetFlushHold (true);
            AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged), L"SeatMedia to empty");

            if (isPutBack)
            {
                AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, mediaId, isChanged), L"SeatMedia");
            }

            Assert::IsTrue (rig->reports.empty(), L"no report behind live");

            rig->store.SetFlushHold (false);

            Assert::AreEqual (isPutBack, rig->store.IsMounted (kSlot, kDrive), L"the disk is in the bay after the second step");
            Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
            CheckSavedCopyReport (rig->reports[0], rig->PreservedPaths()[0]);

            rig->store.SetIoQueue (nullptr);
        }
    }



    //  The conflict's copy ends behind live, with the disk out of the bay, and
    //  an earlier disk is in the bay when the machine is live again.
    TEST_METHOD (AConflictsCopyThatEndsBehindLiveIsReportedWithTheDiskInTheDriveThen)
    {
        static constexpr const char *  kOther = "C:\\work\\Other.woz";

        auto                 rig       = std::make_unique<SharedImageRig>();
        DeferredDiskIoQueue  queue;
        uint64_t             mediaId   = 0;
        bool                 isChanged = false;



        rig->store.SetMediaRetention (true);
        rig->files[kOther] = MakeWoz();
        rig->Stamp (kOther);
        AssertSucceeded (rig->store.Mount (kSlot, kDrive, kOther));
        mediaId = rig->store.GetMediaId (kSlot, kDrive);
        StartConflict (*rig, queue);
        RunOneJob     (queue);

        rig->store.SetFlushHold (true);
        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, 0, isChanged), L"SeatMedia to empty");
        queue.RunAll();
        Assert::IsTrue (rig->reports.empty(), L"no report behind live");

        AssertSucceeded (rig->store.SeatMedia (kSlot, kDrive, mediaId, isChanged), L"SeatMedia");
        rig->store.SetFlushHold (false);

        Assert::AreEqual ((size_t) 1, rig->reports.size(), L"one report");
        Assert::AreEqual (ChangePrompt::ComposeReplacedReport (kWozPath, kDrive, rig->PreservedPaths()[0], kOther).message, rig->reports[0].message);

        rig->store.SetIoQueue (nullptr);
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
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

        rig.refusePreserve = false;
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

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
    //  file has it, with the write in a copy.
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
        OpenQuestionAnswer::Give (rig->store, kSlot, kDrive, ChangeAction::ReloadInPlace);

        Assert::IsFalse (rig->store.GetImage (kSlot, kDrive)->IsDirty(), L"the reloaded disk is clean");
        Assert::IsTrue (rig->store.GetImage (kSlot, kDrive)->GetFluxTrack (1).GetBytes() == FluxTrackOf (MakeFluxWoz (0xAA)),
                        L"and is the file as it is");
        Assert::AreEqual ((size_t) 1, rig->PreservedPaths().size(), L"the guest's write goes to a copy");
        Assert::IsTrue (FluxTrackOf (rig->files[rig->PreservedPaths()[0]]) != FluxTrackOf (MakeFluxWoz (0xFF)),
                        L"and the copy has it");
    }
};
