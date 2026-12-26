#include "Pch.h"

#include "OpenQuestionAnswer.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "DiskStoreTestSupport.h"
#include "SharedImageRig.h"
#include "Devices/Disk/UnsavedDiskReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedImageFlushTests
//
//  Flushes, ejects and shutdown over an image changed outside: the copy
//  written beside it, the rescue prompt, and conflicts.
//
////////////////////////////////////////////////////////////////////////////////




TEST_CLASS (SharedImageFlushTests)
{
public:

    static constexpr int           kSlot      = SharedImageRig::kSlot;
    static constexpr int           kDrive     = SharedImageRig::kDrive;
    static constexpr const char *  kDirectory = SharedImageRig::kDirectory;
    static constexpr const char *  kImagePath = SharedImageRig::kImagePath;

    static void MountWithWrites (SharedImageRig & rig)
    {
        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
    }



    //  With a bad address field on track 3, which a sector image can't store.
    static void MountWithUnstorableWrites (SharedImageRig & rig)
    {
        MountWithWrites (rig);

        DiskStoreTestSupport::CorruptOneAddressField (*rig.store.GetImage (kSlot, kDrive), 3);
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
    }



    static void CheckNothingAsked (const SharedImageRig & rig)
    {
        Assert::AreEqual (0, rig.rescuesAsked);
        Assert::IsTrue   (rig.reports.empty());
        Assert::IsTrue   (rig.questions.empty());
    }



    //  A mounted disk with no guest writes, whose file was deleted, with the
    //  question about it on screen. The disk is only in memory.
    static void LoseTheFile (SharedImageRig & rig)
    {
        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.files.erase (kImagePath);
        rig.Stamp (kImagePath);
        rig.FireAndSettle (kImagePath);

        Assert::AreEqual ((size_t) 1, rig.questions.size(), L"the question is on screen");
        Assert::IsFalse  (rig.store.GetImage (kSlot, kDrive)->IsDirty(), L"and the guest wrote nothing");
    }


    static void AssertOneWholeCopy (SharedImageRig & rig)
    {
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"the disk is saved to a new file");
        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, rig.files[rig.PreservedPaths()[0]].size());
        Assert::AreEqual ((int) 0x11, (int) rig.files[rig.PreservedPaths()[0]][0], L"with the disk's contents");
        Assert::AreEqual ((size_t) 0, rig.files.count (kImagePath), L"and not to the deleted file");
    }


    TEST_METHOD (EjectingADiskThatIsOnlyInMemorySavesIt)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        LoseTheFile (rig);
        rig.store.Eject (kSlot, kDrive);

        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive), L"the disk is out");
        AssertOneWholeCopy (rig);
        Assert::AreEqual (1, ScopedNoticeCapture::s_count, L"and the copy is reported once");
    }


    TEST_METHOD (EjectingADiskThatIsOnlyInMemoryIsDeclinedWhenItCannotBeSaved)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        LoseTheFile (rig);
        rig.refusePreserve = true;
        rig.store.Eject (kSlot, kDrive);

        Assert::IsTrue   (rig.store.IsMounted (kSlot, kDrive), L"the disk is in the drive");
        Assert::AreEqual (1, ScopedNoticeCapture::s_count, L"with one notice");

        //  The answer on screen applies to it.
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Discard);
        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive), L"and a discard empties the drive");
    }


    TEST_METHOD (AMountOverADiskThatIsOnlyInMemorySavesItOrIsDeclined)
    {
        static constexpr const char  * kOtherPath = "C:\\work\\Other.dsk";

        ScopedNoticeCapture            notices;
        SharedImageRig                 rig;
        MountDiagnosis                 diagnosis;
        HRESULT                        hr         = S_OK;



        LoseTheFile (rig);
        rig.WriteImage (kOtherPath, 0x22);
        rig.refusePreserve = true;

        hr = rig.store.Mount (kSlot, kDrive, kOtherPath, diagnosis);
        AssertFailed     (hr, L"the mount is declined while the disk can't be saved");
        Assert::IsTrue   (diagnosis.failure == MountFailure::UnsavedWrites);
        Assert::AreEqual (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive), L"the disk is in the drive");

        rig.refusePreserve = false;

        hr = rig.store.Mount (kSlot, kDrive, kOtherPath, diagnosis);
        AssertSucceeded  (hr, L"the mount goes ahead once it is saved");
        AssertOneWholeCopy (rig);
        Assert::AreEqual (std::string (kOtherPath), rig.store.GetSourcePath (kSlot, kDrive));
    }


    //  The save a machine switch and a state load make first.
    TEST_METHOD (ASwitchOverADiskThatIsOnlyInMemorySavesItOrIsDeclined)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;
        std::string          unsaved;
        HRESULT              hr      = S_OK;



        LoseTheFile (rig);
        rig.refusePreserve = true;

        hr = rig.store.GetFlusher().FlushAllForReplace (unsaved);
        AssertFailed     (hr, L"the disk can't be saved");
        Assert::AreEqual (std::string (kImagePath), unsaved);
        Assert::IsFalse  (rig.store.GetFlusher().AreAllWritesSaved());

        rig.refusePreserve = false;

        hr = rig.store.GetFlusher().FlushAllForReplace (unsaved);
        AssertSucceeded  (hr, L"the disk is saved");
        Assert::IsTrue   (rig.store.GetFlusher().AreAllWritesSaved());
        AssertOneWholeCopy (rig);

        hr = rig.store.GetFlusher().FlushAllForReplace (unsaved);
        AssertSucceeded  (hr, L"a second save writes nothing");
        AssertOneWholeCopy (rig);
    }


    TEST_METHOD (AQuitWithADiskThatIsOnlyInMemorySavesIt)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        LoseTheFile (rig);
        AssertSucceeded (rig.store.GetFlusher().FlushAllForShutdown());

        AssertOneWholeCopy (rig);
        Assert::AreEqual (0, rig.rescuesAsked, L"so there is no dialog");
    }


    TEST_METHOD (AQuitOffersTheDialogForADiskThatIsOnlyInMemoryAndCannotBeSaved)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;
        HRESULT              hr = S_OK;



        LoseTheFile (rig);
        rig.refusePreserve = true;
        rig.rescueChoice   = "C:\\elsewhere\\OnTheWayOut.dsk";

        hr = rig.store.GetFlusher().FlushAllForShutdown();
        IGNORE_RETURN_VALUE (hr, S_OK);

        Assert::AreEqual (1, rig.rescuesAsked, L"the dialog is offered");
        Assert::AreEqual ((size_t) 1, rig.files.count (rig.rescueChoice), L"and the disk is in the picked file");
        Assert::AreEqual (0, ScopedNoticeCapture::s_count, L"with no notice of a loss");
    }


    //  Every spindown, reset and power cycle saves the disks, and a disk with
    //  no guest writes is not written then.
    TEST_METHOD (ASpindownWritesNoCopyOfADiskThatIsOnlyInMemory)
    {
        SharedImageRig  rig;



        LoseTheFile (rig);
        AssertSucceeded (rig.store.GetFlusher().FlushAll());
        rig.store.GetFlusher().SaveAllUnlessHeld();

        Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size(), L"the question on screen is about where to save it");
    }


    //  A "Keep" answer whose copy can't be written. The disk in the drive has
    //  no guest writes, and its file has the other program's version.
    TEST_METHOD (EjectingAKeptDiskWhoseCopyFailedSavesItOrIsDeclined)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath);

        rig.refusePreserve = true;
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);
        Assert::AreEqual ((size_t) 2, rig.questions.size(), L"the failed copy is a question");

        rig.store.Eject (kSlot, kDrive);
        Assert::IsTrue   (rig.store.IsMounted (kSlot, kDrive), L"the disk is in the drive");

        rig.refusePreserve = false;
        rig.store.Eject (kSlot, kDrive);
        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive), L"and comes out once it is saved");
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size());
        Assert::AreEqual ((int) 0x11, (int) rig.files[rig.PreservedPaths()[0]][0], L"with the version the user kept");
        Assert::AreEqual ((int) 0x22, (int) rig.files[kImagePath][0], L"and the file has the other one");
    }


    //  As above, with the file changed again and that question on screen.
    TEST_METHOD (EjectingAKeptDiskWhoseCopyFailedSavesItAfterAnotherChange)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath);

        rig.refusePreserve = true;
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Ignore);

        rig.refusePreserve = false;
        rig.WriteImage (kImagePath, 0x33);
        rig.FireAndSettle (kImagePath);
        Assert::AreEqual ((size_t) 3, rig.questions.size(), L"a question about the second change");

        rig.store.Eject (kSlot, kDrive);
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"the disk is saved");
        Assert::AreEqual ((int) 0x11, (int) rig.files[rig.PreservedPaths()[0]][0], L"with the version the user chose");
    }


    //  A file that is back with the disk's contents has the disk, so an eject
    //  writes nothing.
    TEST_METHOD (EjectingADiskWhoseFileIsBackWritesNothing)
    {
        SharedImageRig  rig;
        ImageIdentity   identity;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        identity = rig.identities[kImagePath];

        rig.files.erase (kImagePath);
        rig.Stamp (kImagePath);
        rig.FireAndSettle (kImagePath);

        rig.files[kImagePath]      = vector<Byte> (NibbleFormat::kImageByteSize, 0x11);
        rig.identities[kImagePath] = identity;
        rig.store.Eject (kSlot, kDrive);

        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive), L"the disk is out");
        Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size());
        Assert::IsTrue   (rig.identities[kImagePath].Matches (identity), L"and its file is not written");
    }


    //  "Save as..." on a lost file fails, and the second question is
    //  dismissed. The disk is in its drive, and an eject, an insert, a switch
    //  and a quit each save it to a new file.
    TEST_METHOD (DismissingAFailedSaveOfALostFileLeavesTheDiskInTheDrive)
    {
        static constexpr const char  * kOtherPath = "C:\\work\\Other.dsk";
        static constexpr int           kPaths     = 4;

        for (int path = 0; path < kPaths; path++)
        {
            ScopedNoticeCapture  notices;
            SharedImageRig       rig;
            std::string          unsaved;
            HRESULT              hr      = S_OK;



            LoseTheFile (rig);
            rig.WriteImage (kOtherPath, 0x22);

            rig.refusePreserve = true;
            OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, "C:\\full\\Saved.dsk");
            rig.refusePreserve = false;

            Assert::AreEqual ((size_t) 2, rig.questions.size(), L"the failed save is a question");
            Assert::IsTrue   (rig.questions[1].answers[rig.questions[1].safeAnswer].action == ChangeAction::Ignore, L"with Dismiss as its safe answer");

            OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Ignore);

            Assert::IsTrue   (rig.store.IsMounted (kSlot, kDrive), L"the disk is in the drive");
            Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size(), L"in memory only");
            Assert::AreEqual ((size_t) 2, rig.questions.size(), L"with no other question");

            switch (path)
            {
                case 0:   rig.store.Eject (kSlot, kDrive);                          break;
                case 1:   hr = rig.store.Mount (kSlot, kDrive, kOtherPath);         break;
                case 2:   hr = rig.store.GetFlusher().FlushAllForReplace (unsaved); break;
                default:  hr = rig.store.GetFlusher().FlushAllForShutdown();        break;
            }

            AssertSucceeded (hr);
            AssertOneWholeCopy (rig);
        }
    }


    //  AND A RESERVATION DOES NOT OUTLIVE THE DISK IT WAS MADE FOR. Neither
    //  eject clears one, which costs nothing while the bay stands empty --
    //  nothing reads a reservation on an empty bay. The disk mounted next is
    //  what inherited it, and filed its own copy under the name and the moment
    //  belonging to a disk that had already left the drive.
    TEST_METHOD (AReservationDoesNotOutliveTheDiskItWasMadeFor)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        //  A question goes up, reserving a name stamped with this moment, and
        //  the user takes the disk out instead of answering it.
        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath);

        Assert::AreEqual ((size_t) 1, rig.questions.size(),
                          L"an unexplained change is a question");

        rig.store.Eject (kSlot, kDrive);

        //  An hour later a disk goes back in, and it conflicts on its own.
        rig.wallClock += 3600;

        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size());

        Assert::AreNotEqual (PreservedCopy::MakePath (
                                 kImagePath,
                                 PreservedCopy::MakeStamp (rig.wallClock - 3600), 0),
                             rig.PreservedPaths()[0],
                             L"not under the name reserved for the disk that left");
        Assert::AreEqual (PreservedCopy::MakePath (
                              kImagePath,
                              PreservedCopy::MakeStamp (rig.wallClock), 0),
                          rig.PreservedPaths()[0],
                          L"but under one belonging to the disk that is in the drive");
    }



    TEST_METHOD (TheStoreDoesNotReportItsOwnWriteAsAnExternalChange)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        //  A guest write, flushed the way the motor-off hook flushes it. The
        //  flush changes the file, and a directory watcher reports that.
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        rig.FireAndSettle (kImagePath);

        Assert::AreEqual ((size_t) 0, rig.reports.size(),
                          L"the emulator's own commit is not somebody else's change");
        Assert::AreEqual (0, rig.restarts);
    }



    TEST_METHOD (ASecondFlushIsNotRefusedByTheFirstFlushesOwnChange)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        //  Without the post-commit refresh this is where every ordinary
        //  session breaks: the first flush changes the file, nothing updates
        //  what was recorded, and the second flush refuses itself.
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[1] = 0x7E;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));
    }



    //  THE OUTCOME MUST NOT DEPEND ON WHICH END FOUND THE COLLISION. This is
    //  the flush half; the watcher half is below. Both leave the original
    //  holding the other program's version and the guest's version in a file
    //  of its own, so the same collision produces the same two files either
    //  way. It did not use to: whichever side was quicker decided which
    //  version kept the original name.
    TEST_METHOD (AFlushOverAnExternalChangeLeavesTheFileAloneAndMovesTheGuestsVersion)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        //  The guest writes, and something else rewrites the file before the
        //  flush lands -- the same conflict the watcher finds, discovered at
        //  the other end because notification never arrived.
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual ((int) 0x33, (int) rig.files[kImagePath][0],
                          L"the original still holds what the other program wrote");

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size());
        Assert::AreNotEqual ((int) 0x33,
                             (int) rig.files[rig.PreservedPaths()[0]][0],
                             L"and the guest's version went to a file of its own");

        Assert::IsFalse (rig.store.GetImage (kSlot, kDrive)->IsDirty(),
                         L"which leaves nothing unsaved in the bay");

        //  The user picks a version, as when the watcher finds the change.
        Assert::AreEqual ((size_t) 1, rig.questions.size());
        Assert::AreEqual (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive), L"the bay waits for the answer");

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);

        Assert::AreEqual (rig.PreservedPaths()[0], rig.store.GetSourcePath (kSlot, kDrive),
                          L"and then reads and writes the new file");
    }



    TEST_METHOD (AFlushIsRefusedEntirelyWhenTheDisplacedVersionCannotBeKept)
    {
        SharedImageRig  rig;
        HRESULT         hrFlush = S_OK;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;

        hrFlush = rig.store.GetFlusher().Flush (kSlot, kDrive);

        //  The whole promise is that a version is never destroyed. A preserve
        //  that did not happen therefore stops the write that would have done
        //  the destroying.
        Assert::IsTrue (FAILED (hrFlush));
        Assert::AreEqual ((int) 0x33, (int) rig.files[kImagePath][0],
                          L"the file still holds the external version");
        Assert::IsTrue (rig.store.GetImage (kSlot, kDrive)->IsDirty(),
                        L"and the guest's writes are still in memory");
    }



    TEST_METHOD (AFlushThatCannotKeepTheDisplacedVersionAsksWhereToPutIt)
    {
        SharedImageRig  rig;
        HRESULT         hrFlush = S_OK;
        std::string  chosen  = "C:\\elsewhere\\Rescued.dsk";



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;

        hrFlush = rig.store.GetFlusher().Flush (kSlot, kDrive);

        Assert::IsTrue (FAILED (hrFlush));
        Assert::AreEqual ((size_t) 1, rig.questions.size(),
                          L"asked, not merely announced");
        Assert::AreEqual ((size_t) 0, rig.reports.size(),
                          L"and not put where no answer can be given");

        //  "Save as..." and nothing else destructive.
        Assert::AreEqual ((size_t) 2, rig.questions[0].answers.size());
        Assert::IsTrue (rig.questions[0].answers[0].action == ChangeAction::PreserveCopy);
        Assert::IsTrue (rig.questions[0].answers[rig.questions[0].safeAnswer].action
                            == ChangeAction::Ignore);

        //  And answering it puts the disk where the user chose, with the drive
        //  still running on it.
        rig.refusePreserve = false;

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

        Assert::AreEqual (chosen, rig.store.GetSourcePath (kSlot, kDrive),
                          L"the drive reads and writes the rescued file now");
        Assert::AreEqual ((int) 0x33, (int) rig.files[kImagePath][0],
                          L"and the original still holds the external version");

        Assert::IsFalse (rig.questions.empty(), L"the flush asked");
        Assert::AreEqual (std::string (kImagePath), rig.questions[0].imagePath, L"about the file it was composed from");
    }



    //  AND AN EJECT THAT CANNOT KEEP IT WAITS TO BE TOLD WHAT TO DO. Emptying
    //  the bay is what destroys a disk whose copy has nowhere to go, so the one
    //  moment the user must be asked is the moment it was about to happen. Both
    //  answers end with the drive empty, so nothing is stuck in it.
    TEST_METHOD (AnEjectThatCannotKeepTheDisplacedVersionAsksBeforeEmptyingTheDrive)
    {
        SharedImageRig          rig;
        std::string  chosen = "C:\\elsewhere\\Rescued.dsk";



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;

        rig.store.Eject (kSlot, kDrive);

        Assert::AreEqual ((size_t) 1, rig.questions.size(),
                          L"asked, because the drive is about to be emptied");
        Assert::IsTrue (rig.store.IsMounted (kSlot, kDrive),
                        L"and the disk is still there while the question stands");

        //  Neither answer is a dismissal: the drive empties either way, and
        //  the safe one is the one that keeps the disk.
        Assert::AreEqual ((size_t) 2, rig.questions[0].answers.size());
        Assert::IsTrue (rig.questions[0].answers[0].action == ChangeAction::PreserveCopy);
        Assert::IsTrue (rig.questions[0].answers[1].action == ChangeAction::Discard);
        Assert::AreEqual ((size_t) 0, rig.questions[0].safeAnswer);

        rig.refusePreserve = false;

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, chosen);

        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive),
                         L"the eject finishes once it has an answer");
        Assert::IsTrue (rig.files.count (chosen) != 0,
                        L"and the disk went where the user said");
    }



    //  AND DISCARDING FINISHES THE EJECT TOO. Left dirty, the eject would find
    //  the same collision and put the same question up again, and a disk the
    //  user had just thrown away would be one they could not throw away.
    TEST_METHOD (DiscardingAtAnEjectEmptiesTheDriveRatherThanAskingAgain)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;

        rig.store.Eject (kSlot, kDrive);

        Assert::AreEqual ((size_t) 1, rig.questions.size());

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Discard, "");

        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive),
                         L"the drive empties");
        Assert::AreEqual ((size_t) 1, rig.questions.size(),
                          L"and is not asked about a second time");
        Assert::AreEqual ((int) 0x33, (int) rig.files[kImagePath][0],
                          L"the file keeps the other program's version");
    }



    //  The store's notices for the span of a test, and the last one's text.
    struct ScopedNoticeCapture
    {
        static inline int           s_count = 0;
        static inline std::wstring  s_last;

        static void  Capture (const wchar_t * message) { s_count++; s_last = (message != nullptr) ? message : L""; }

        ScopedNoticeCapture()  { s_count = 0; s_last.clear(); SetNotifyFunction (Capture); }
        ~ScopedNoticeCapture() { SetNotifyFunction (nullptr); }
    };



    //  AND WITH NO QUESTION POSSIBLE THE DISK STAYS IN THE DRIVE. Its writes
    //  are in no file, so emptying the bay would destroy them. The notice
    //  states that the disk is in the drive and that another eject raises the
    //  question again.
    TEST_METHOD (AnEjectOverAChangedFileWithNoQuestionPossibleKeepsTheDisk)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve  = true;
        rig.askSinkDelivers = false;

        rig.store.Eject (kSlot, kDrive);

        Assert::IsTrue   (rig.store.IsMounted (kSlot, kDrive), L"the disk is in the drive");
        Assert::IsTrue   (rig.store.GetImage (kSlot, kDrive)->IsDirty(), L"with the guest's writes");
        Assert::AreEqual (1, ScopedNoticeCapture::s_count, L"one notice");
        Assert::IsTrue   (ScopedNoticeCapture::s_last.rfind (L"Casso could not save your changes to the disk image:\n\nC:\\work\\Loader.dsk\n\n"
                                                             L"Another program changed this file after it was inserted, so Casso did not "
                                                             L"overwrite it.", 0) == 0,
                          L"in the approved text");
        Assert::IsTrue   (ScopedNoticeCapture::s_last.ends_with (L"\n\nThe disk is still in drive 1 with your changes. Eject it again to "
                                                                 L"choose another place to save them. The file on disk has the other "
                                                                 L"program's version."),
                          L"which ends with the eject's paragraph");
        Assert::AreEqual ((int) 0x33, (int) rig.files[kImagePath][0], L"and the file has the other program's version");
    }



    //  A close for a debugger client reports each disk to its caller, and
    //  nothing to the user.
    TEST_METHOD (AClientsCloseSavesADiskToANewFileWithNoNotice)
    {
        SharedImageRig                  rig;
        std::vector<UnsavedDiskReport>  disks;



        MountWithWrites (rig);
        rig.refuseOriginal = true;

        rig.store.GetFlusher().FlushAllForClose (true, disks);

        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::AreEqual (std::string (kImagePath), disks[0].path);
        Assert::AreEqual (rig.PreservedPaths().at (0), disks[0].copyPath);
        CheckNothingAsked (rig);

        //  On its new file now.
        rig.store.GetFlusher().FlushAllForClose (true, disks);
        Assert::AreEqual ((size_t) 1, disks.size());
    }



    //  Casso's report at exit has the reason in it.
    static void CheckCloseReason (ImageMoveReason reason)
    {
        SharedImageRig                  rig;
        std::vector<UnsavedDiskReport>  disks;



        MountWithWrites (rig);
        rig.refuseOriginal = reason == ImageMoveReason::NotWritten;

        if (reason == ImageMoveReason::FileChanged)
        {
            rig.WriteImage (kImagePath, 0x22);
        }

        if (reason == ImageMoveReason::FileNotOpened)
        {
            rig.files.erase      (kImagePath);
            rig.identities.erase (kImagePath);
        }

        if (reason == ImageMoveReason::FileNewer)
        {
            rig.store.GetImage (kSlot, kDrive)->SetSourceOutdated();
            rig.store.GetFlusher().NoteBehindLive();
        }

        rig.store.GetFlusher().FlushAllForClose (true, disks);

        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::IsTrue   (disks[0].IsSaved());
        Assert::AreEqual ((int) reason, (int) disks[0].reason);
    }



    TEST_METHOD (ACloseReportsADiskWhoseFileCannotBeWritten) { CheckCloseReason (ImageMoveReason::NotWritten);    }
    TEST_METHOD (ACloseReportsADiskWhoseFileChanged)         { CheckCloseReason (ImageMoveReason::FileChanged);   }
    TEST_METHOD (ACloseReportsADiskWhoseFileIsGone)          { CheckCloseReason (ImageMoveReason::FileNotOpened); }
    TEST_METHOD (ACloseReportsADiskWithANewerFile)           { CheckCloseReason (ImageMoveReason::FileNewer);     }



    TEST_METHOD (AClientsCloseReportsADiskThatCanBeSavedNowhere)
    {
        SharedImageRig                  rig;
        std::vector<UnsavedDiskReport>  disks;



        MountWithWrites (rig);
        rig.refuseOriginal = true;
        rig.refusePreserve = true;

        rig.store.GetFlusher().FlushAllForClose (true, disks);

        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::IsFalse  (disks[0].IsSaved());
        Assert::IsTrue   (rig.store.GetImage (kSlot, kDrive)->IsDirty());
        CheckNothingAsked (rig);
    }



    TEST_METHOD (AClientsCloseWithNoCopiesWritesNoNewFile)
    {
        SharedImageRig                  rig;
        std::vector<UnsavedDiskReport>  disks;



        MountWithWrites (rig);
        rig.refuseOriginal = true;

        rig.store.GetFlusher().FlushAllForClose (false, disks);

        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::IsFalse  (disks[0].IsSaved());
        Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size());
        CheckNothingAsked (rig);

        rig.refuseOriginal = false;
        disks.clear();
        rig.store.GetFlusher().FlushAllForClose (false, disks);
        Assert::IsTrue   (disks.empty(), L"a disk saved to its file isn't listed");
    }



    //  Another program changed the file, so it isn't overwritten.
    TEST_METHOD (AClientsCloseNeverOverwritesAChangedFile)
    {
        for (bool isCopyAllowed : { false, true })
        {
            SharedImageRig                  rig;
            std::vector<UnsavedDiskReport>  disks;



            MountWithWrites (rig);
            rig.WriteImage (kImagePath, 0x22);

            rig.store.GetFlusher().FlushAllForClose (isCopyAllowed, disks);

            Assert::AreEqual ((size_t) 1, disks.size());
            Assert::AreEqual (isCopyAllowed, disks[0].IsSaved());
            Assert::AreEqual ((int) 0x22, (int) rig.files[kImagePath][0]);
            CheckNothingAsked (rig);
        }
    }



    //  The new file is used in place of a file that is read-only.
    TEST_METHOD (AClientsCloseSavesADiskOnAReadOnlyFileOnlyWhenCopiesAreAllowed)
    {
        for (bool isCopyAllowed : { false, true })
        {
            SharedImageRig                  rig;
            std::vector<UnsavedDiskReport>  disks;
            vector<Byte>                    before;



            MountWithWrites (rig);
            before = rig.files[kImagePath];
            rig.store.GetImage (kSlot, kDrive)->SetFileWriteProtect (true, false);

            rig.store.GetFlusher().FlushAllForClose (isCopyAllowed, disks);

            Assert::AreEqual ((size_t) 1, disks.size());
            Assert::AreEqual (isCopyAllowed, disks[0].IsSaved());
            Assert::AreEqual (isCopyAllowed ? (size_t) 1 : (size_t) 0, rig.PreservedPaths().size());
            Assert::AreEqual (!isCopyAllowed, rig.store.GetImage (kSlot, kDrive)->IsDirty());
            Assert::IsTrue   (rig.files[kImagePath] == before, L"the read-only file isn't written");
            CheckNothingAsked (rig);
        }
    }



    //  A track its format can't store goes to a lossless copy, and the disk
    //  stays on its file. An eject reports that copy, once.
    TEST_METHOD (AClientsCloseOfADiskItsFormatCanNotStoreWritesARecoveryCopy)
    {
        for (bool isCopyAllowed : { false, true })
        {
            ScopedNoticeCapture             notices;
            SharedImageRig                  rig;
            std::vector<UnsavedDiskReport>  disks;
            size_t                          files = 0;



            MountWithUnstorableWrites (rig);
            files = rig.files.size();

            rig.store.GetFlusher().FlushAllForClose (isCopyAllowed, disks);

            Assert::AreEqual ((size_t) 1, disks.size());
            Assert::AreEqual (isCopyAllowed, disks[0].IsSaved());
            Assert::AreEqual (files + (isCopyAllowed ? 1 : 0), rig.files.size());
            Assert::AreEqual (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive));
            Assert::AreEqual (0, ScopedNoticeCapture::s_count);
            CheckNothingAsked (rig);

            if (isCopyAllowed)
            {
                Assert::AreEqual ((size_t) 1, rig.files.count (disks[0].copyPath));
                Assert::IsTrue   (disks[0].copyPath.ends_with (".woz"));
            }
        }
    }



    TEST_METHOD (AClientsEjectOfADiskItsFormatCanNotStoreReportsItsRecoveryCopyOnce)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;
        size_t               files = 0;



        MountWithUnstorableWrites (rig);
        files = rig.files.size();

        AssertSucceeded  (rig.store.GetFlusher().FlushForClientEject (kSlot, kDrive));
        Assert::AreEqual (0, ScopedNoticeCapture::s_count);

        rig.store.Eject  (kSlot, kDrive);
        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive));
        Assert::AreEqual (1, ScopedNoticeCapture::s_count);
        Assert::AreEqual (files + 1, rig.files.size());
        CheckNothingAsked (rig);
    }



    //  Its writes would be in no file, so the disk stays in the drive.
    TEST_METHOD (AClientsEjectFailsWhenTheRecoveryCopyCanNotBeWritten)
    {
        ScopedNoticeCapture  notices;
        SharedImageRig       rig;



        MountWithUnstorableWrites (rig);
        rig.refusePreserve = true;

        AssertFailed     (rig.store.GetFlusher().FlushForClientEject (kSlot, kDrive));
        Assert::IsTrue   (rig.store.GetImage (kSlot, kDrive)->IsDirty());
        Assert::AreEqual (0, ScopedNoticeCapture::s_count);
        CheckNothingAsked (rig);
    }



    //  The question about the file is on screen before the close.
    TEST_METHOD (AClientsCloseListsADiskThatIsOnlyInMemory)
    {
        for (bool isCopyAllowed : { false, true })
        {
            ScopedNoticeCapture             notices;
            SharedImageRig                  rig;
            std::vector<UnsavedDiskReport>  disks;



            LoseTheFile (rig);
            rig.store.GetFlusher().FlushAllForClose (isCopyAllowed, disks);

            Assert::AreEqual ((size_t) 1, disks.size());
            Assert::AreEqual (std::string (kImagePath), disks[0].path);
            Assert::AreEqual (isCopyAllowed, disks[0].IsSaved());
            Assert::AreEqual (0, ScopedNoticeCapture::s_count);
            Assert::AreEqual (0, rig.rescuesAsked);
            Assert::AreEqual ((size_t) 1, rig.questions.size(), L"no second question");

            if (isCopyAllowed)
            {
                AssertOneWholeCopy (rig);
                Assert::AreEqual (rig.PreservedPaths()[0], disks[0].copyPath);
            }
            else
            {
                Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size());
            }
        }
    }



    //  A save before the close wrote the copy and put up a question, whose
    //  answer would have reported it.
    TEST_METHOD (AClientsCloseListsACopyWhoseQuestionHasNoAnswer)
    {
        SharedImageRig                  rig;
        std::vector<UnsavedDiskReport>  disks;



        MountWithWrites (rig);
        rig.WriteImage (kImagePath, 0x22);
        AssertSucceeded  (rig.store.GetFlusher().FlushAll());
        Assert::AreEqual ((size_t) 1, rig.questions.size());
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size());

        rig.store.GetFlusher().FlushAllForClose (false, disks);

        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::AreEqual (std::string (kImagePath), disks[0].path);
        Assert::AreEqual (rig.PreservedPaths()[0], disks[0].copyPath);
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"no second copy");
        Assert::AreEqual ((int) 0x22, (int) rig.files[kImagePath][0]);
        Assert::IsTrue   (rig.reports.empty());
    }



    //  With no question, the writes would be lost if the eject went ahead.
    TEST_METHOD (AClientsEjectFailsWhenTheDiskCanNotBeSaved)
    {
        for (bool isChanged : { false, true })
        {
            SharedImageRig  rig;



            MountWithWrites (rig);
            rig.refuseOriginal = !isChanged;
            rig.refusePreserve = true;

            if (isChanged)
            {
                rig.WriteImage (kImagePath, 0x22);
            }

            AssertFailed   (rig.store.GetFlusher().FlushForClientEject (kSlot, kDrive));
            Assert::IsTrue (rig.store.GetImage (kSlot, kDrive)->IsDirty());
            Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size());
            CheckNothingAsked (rig);

            rig.refuseOriginal = false;
            rig.refusePreserve = false;
            AssertSucceeded (rig.store.GetFlusher().FlushForClientEject (kSlot, kDrive));
            Assert::IsFalse (rig.store.GetImage (kSlot, kDrive)->IsDirty());
        }
    }



    //  THE LAST FLUSH OF THE PROCESS ASKS THROUGH A DIALOG THAT BLOCKS. There
    //  is no pump left to deliver a posted question and no thread to act on the
    //  answer, but the apartment is still up -- so the asking and the writing
    //  both happen inside the call that found the problem.
    TEST_METHOD (ShutdownAsksWhereToPutADiskItCannotOtherwiseSave)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;
        rig.rescueChoice   = "C:\\elsewhere\\OnTheWayOut.dsk";

        //  The flush itself still reports failure, and truthfully: the file it
        //  was asked to write keeps the other program's version. What changed
        //  is where the guest's disk went.
        HRESULT  hrFlush = rig.store.GetFlusher().FlushAllForShutdown();

        Assert::IsTrue (FAILED (hrFlush));

        Assert::AreEqual (1, rig.rescuesAsked,
                          L"asked once, on the way out");
        Assert::AreEqual ((size_t) 0, rig.questions.size(),
                          L"and not through the route that needs an answer later");
        Assert::IsTrue (rig.files.count (rig.rescueChoice) != 0,
                        L"the disk is on disk where the user said");
        Assert::IsFalse (rig.store.GetImage (kSlot, kDrive)->IsDirty(),
                         L"and nothing is left waiting to be written");
    }



    //  The disk is in the file the user picked, so the drive has that file, and
    //  the sink that saves the machine's paths is called with it. A disk that
    //  its format can't store is a WOZ.
    TEST_METHOD (TheDriveHasTheFilePickedAtShutdown)
    {
        for (bool isWoz : { false, true })
        {
            SharedImageRig  rig;
            std::string     expected = isWoz ? "C:\\elsewhere\\OnTheWayOut.woz" : "C:\\elsewhere\\OnTheWayOut.dsk";
            std::string     moved;
            HRESULT         hr       = S_OK;



            if (isWoz)
            {
                MountWithUnstorableWrites (rig);
            }
            else
            {
                rig.WriteImage (kImagePath, 0x11);
                AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
                rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
                rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
                rig.WriteImage (kImagePath, 0x33);
            }

            rig.store.SetBayMovedSink ([&moved] (int, int, const std::string & path) { moved = path; });
            rig.refusePreserve = true;
            rig.rescueChoice   = "C:\\elsewhere\\OnTheWayOut.dsk";

            hr = rig.store.GetFlusher().FlushAllForShutdown();
            IGNORE_RETURN_VALUE (hr, S_OK);

            Assert::AreEqual ((size_t) 1, rig.files.count (expected), L"the disk is in the picked file");
            Assert::AreEqual (expected, rig.store.GetSourcePath (kSlot, kDrive));
            Assert::AreEqual (expected, moved, L"the next launch opens it");

            //  The disk has nothing to save, so another flush writes nothing.
            AssertSucceeded  (rig.store.GetFlusher().FlushAllForShutdown());
            Assert::AreEqual (1, rig.rescuesAsked);
        }
    }



    //  AND DECLINING IS ALLOWED. What must not happen is being told the writes
    //  are safe in memory that is about to be released.
    TEST_METHOD (ADeclinedShutdownRescueLeavesNothingBehindToWrite)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.refusePreserve = true;

        //  rescueChoice left empty: the user closed the picker.
        rig.store.GetFlusher().FlushAllForShutdown();

        Assert::AreEqual (1, rig.rescuesAsked);
        Assert::AreEqual ((size_t) 0, rig.PreservedPaths().size(),
                          L"nothing was written anywhere");
        Assert::AreEqual ((int) 0x33, (int) rig.files[kImagePath][0],
                          L"and the file keeps the other program's version");
    }



    //  THE HOLE THIS CLOSES. Keeping used to leave the chosen version in
    //  memory and nothing else: the recorded identity was left stale so that a
    //  LATER flush would preserve the file's version first. But a disk the
    //  guest had not written to was not dirty, and a flush of a clean image is
    //  a no-op, so ejecting or quitting threw away the very version the user
    //  had just chosen to keep, silently. Writing it at the moment of the
    //  choice is the only form of "kept" that survives the session.
    //  THE RACE A REAL WALKTHROUGH FOUND. The external change is noticed
    //  BEFORE the guest write makes the image dirty, so the ordinary question
    //  goes up first. The guest then writes, the flush finds the same
    //  collision from the other end, and settles it while that question is
    //  still on screen.
    //
    //  Both ends used to pick the copy's name independently, so the dialog
    //  offered a file that was never created -- measured five seconds apart --
    //  and the flush moved the bay, leaving the user answering about a file it
    //  no longer had.
    TEST_METHOD (AFlushDuringAnOpenQuestionUsesTheNameTheQuestionShowed)
    {
        SharedImageRig  rig;
        std::wstring    offered;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        //  Clean when the change lands, so this is a question and not a
        //  conflict.
        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath);

        Assert::AreEqual ((size_t) 1, rig.questions.size(), L"a question, not a conflict");

        offered = rig.questions[0].message;

        Assert::IsTrue (offered.find (L".dsk") != std::wstring::npos,
                        L"the question tells the user where their disk would go");

        //  NOW the guest writes, and the flush finds the collision from the
        //  other end while that question is still up.
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(),
                          L"the guest's version is written -- that part is not optional");

        Assert::IsTrue (offered.find (ChangePrompt::GetFileName (rig.PreservedPaths()[0]))
                            != std::wstring::npos,
                        L"and under the name the open question is already showing");

        //  THE ANSWER STILL OWNS THE OUTCOME. Moving the bay here is what left
        //  the user answering about a file it no longer had.
        Assert::AreEqual (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive),
                          L"the bay has not moved while the question stands");

        Assert::AreEqual ((size_t) 0, rig.reports.size(),
                          L"and nothing was reported over the top of the question");

        //  Answering it now does what it said, and does not make a second copy
        //  of the same disk.
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(),
                          L"still one copy, not two");
        Assert::IsTrue (offered.find (ChangePrompt::GetFileName (
                            rig.store.GetSourcePath (kSlot, kDrive))) != std::wstring::npos,
                        L"and the bay is on the file the user was promised");
    }



    TEST_METHOD (ADirtyImageMeetingAnExternalChangeKeepsBothVersions)
    {
        SharedImageRig  rig;
        Byte            guestWrote = 0x7F;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = guestWrote;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);

        //  The external version is mounted, because it is the newest thing and
        //  the developer just made it.
        Assert::IsFalse (rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen);
        Assert::IsFalse (rig.store.GetImage (kSlot, kDrive)->IsDirty(),
                         L"the guest's writes are on disk under their own name now");

        //  And the guest's version is on disk under a name of its own, which is
        //  what makes this a report rather than a question.
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size());

        //  IT HOLDS WHAT THE GUEST HAD, not what replaced it. Preserving after
        //  the swap rather than before would put the external version in both
        //  files and lose the guest's entirely, while every other assertion
        //  here still passed.
        Assert::AreEqual ((int) 0x11, (int) rig.files[rig.PreservedPaths()[0]][0],
                          L"the preserved copy is the version that was displaced");
        Assert::AreEqual ((int) 0x22, (int) rig.files[kImagePath][0],
                          L"and the file still holds the external one");
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue (rig.reports[0].message.find (
                            fs::path (rig.PreservedPaths()[0]).filename().wstring())
                        != std::wstring::npos,
                        L"and the user is told which file it went to");
    }



    TEST_METHOD (AConflictThatCannotBePreservedChangesNothingAtAll)
    {
        SharedImageRig  rig;
        Byte            before = 0;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        before = SharedImageRig::FirstTrackByte (rig.store);

        rig.refusePreserve = true;

        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);

        //  This is the decision most worth asserting: a preserve that silently
        //  did not happen would break the promise exactly where it matters.
        Assert::AreEqual ((int) before, (int) SharedImageRig::FirstTrackByte (rig.store),
                          L"nothing was mounted over the guest's work");
        Assert::IsTrue (rig.store.GetImage (kSlot, kDrive)->IsDirty());
        //  A QUESTION, NOT A NOTICE, because it offers somewhere else to put
        //  the file and a notice has nowhere to put an answer.
        Assert::AreEqual ((size_t) 1, rig.questions.size(), L"the user is told why");
        Assert::IsTrue (rig.questions[0].answers.size() == 2,
                        L"and is offered a way out rather than homework");

        //  AND IT DOES NOT SPIN. The change is dropped rather than left
        //  pending: leaving it meant a full image read and another failed
        //  write on every idle tick, sixty times a second for as long as the
        //  folder stayed full. The next change to the file, or the next flush,
        //  is what tries again.
        Assert::IsFalse (rig.store.GetSharedState (kSlot, kDrive)->GetPending().seen,
                         L"the change is not left pending");

        {
            size_t  i = 0;

            for (i = 0; i < 100; i++)
            {
                rig.nowMs += MountedImageState::kQuietPeriodMs;
                rig.store.GetChangeMonitor().ApplyPendingReload();
            }
        }

        Assert::AreEqual ((size_t) 1, rig.questions.size(),
                          L"and a hundred idle ticks later it has still done nothing more");
    }



    TEST_METHOD (TwoConflictsInOneSecondProduceTwoDistinctCopies)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        for (int round = 0; round < 2; round++)
        {
            rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] =
                (Byte) (0x70 + round);
            rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);

            rig.WriteImage (kImagePath, (Byte) (0x20 + round));
            rig.FireAndSettle (kImagePath, ExternalChangeIntent::ReloadInPlace);
        }

        //  A one-second stamp cannot keep the accumulate-rather-than-overwrite
        //  promise on its own, and a build loop makes exactly this case.
        Assert::AreEqual ((size_t) 2, rig.PreservedPaths().size());
        Assert::IsTrue (rig.PreservedPaths()[0] != rig.PreservedPaths()[1],
                        L"the second copy must not be written over the first");

        //  Both are still there, which is the whole promise: repeated
        //  conflicts accumulate.
        Assert::IsTrue (rig.files.count (rig.PreservedPaths()[0]) == 1);
        Assert::IsTrue (rig.files.count (rig.PreservedPaths()[1]) == 1);

        //  And they sort in the order they happened, which is what the
        //  zero-padded counter is for.
        Assert::IsTrue (rig.PreservedPaths()[0] < rig.PreservedPaths()[1],
                        L"the order things happened must read off the directory");
    }



    TEST_METHOD (EjectingWithWritesTheFileHasNotSeenPreservesThem)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        //  The guest writes, something else rewrites the file, and the user
        //  ejects rather than answering anything. An eject is a plausible
        //  response to being told something, and it must not become the one
        //  path that loses work.
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        rig.WriteImage (kImagePath, 0x33);

        rig.store.Eject (kSlot, kDrive);

        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(),
                          L"the version the eject displaced is on disk");
        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive));
    }



    TEST_METHOD (AMountFromBytesIsNeverStaleCheckedIntoARefusedFlush)
    {
        SharedImageRig           rig;
        vector<Byte>  bytes (NibbleFormat::kImageByteSize, 0x55);



        //  Nothing backs it, so there is no identity to compare and nothing to
        //  refuse. Without the recorded-identity gate this flush would fail.
        AssertSucceeded (rig.store.MountFromBytes (kSlot, kDrive, "memory.dsk",
                                                   DiskFormat::Dsk, bytes));

        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));
    }
};
