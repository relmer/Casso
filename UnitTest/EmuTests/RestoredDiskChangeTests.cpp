#include "Pch.h"

#include "OpenQuestionAnswer.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "SharedImageRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RestoredDiskChangeTests
//
//  A disk mounted from a machine state whose image file was written after the
//  save: the changed file is mounted or offered, and never overwritten.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RestoredDiskChangeTests)
{
public:

    static constexpr int           kSlot       = SharedImageRig::kSlot;
    static constexpr int           kOtherSlot  = 5;
    static constexpr int           kDrive      = SharedImageRig::kDrive;
    static constexpr const char *  kImagePath  = SharedImageRig::kImagePath;
    static constexpr const char *  kOtherPath  = "C:\\work\\Data.dsk";
    static constexpr Byte          kSavedFill  = 0x11;
    static constexpr Byte          kNewFill    = 0x22;
    static constexpr Byte          kGuestByte  = 0x7F;


    //  The one disk that moved is on its new file, and the move has its path.
    static void CheckMove (const SharedImageRig & rig)
    {
        Assert::AreEqual<size_t> (1, rig.moves.size());
        Assert::AreEqual (kSlot,  rig.moves[0].slot);
        Assert::AreEqual (kDrive, rig.moves[0].drive);
        Assert::AreEqual (rig.store.GetSourcePath (kSlot, kDrive), rig.moves[0].path);
        Assert::AreNotEqual (std::string (kImagePath), rig.moves[0].path);
    }


    //  One disk of a state: its bytes and its file's identity at the save.
    struct Saved
    {
        vector<Byte>   bytes;
        ImageIdentity  identity;
    };


    TEST_METHOD (AnUnmodifiedFileHasNoPendingChange)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        Restore (rig, kSlot, kImagePath, saved, false);
        Settle (rig);

        Assert::AreEqual<size_t> (0, rig.questions.size(), L"nothing to ask");
        Assert::IsTrue   (saved.bytes == Read (rig, kSlot), L"the state's disk is in the drive");
        Assert::IsFalse  (rig.store.GetImage (kSlot, kDrive)->IsDirty());
        Assert::AreEqual (0, rig.reads, L"and the file was not read");
    }


    TEST_METHOD (UnflushedWritesGoToAnUnmodifiedFile)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        saved.bytes.assign (saved.bytes.size(), kNewFill);

        Restore (rig, kSlot, kImagePath, saved, true);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::IsTrue (saved.bytes == rig.files[kImagePath], L"the writes the save had are in the file");
        Assert::AreEqual<size_t> (0, rig.PreservedPaths().size());
    }



    //  With no identity in the state, only the bytes indicate whether the file
    //  has the state's disk.
    TEST_METHOD (UnflushedWritesWithNoIdentityAreSaved)
    {
        SharedImageRig  rig;
        Saved           saved    = Save (rig, kImagePath);
        vector<Byte>    original = saved.bytes;



        saved.identity = ImageIdentity();
        saved.bytes.assign (saved.bytes.size(), kNewFill);

        Restore (rig, kSlot, kImagePath, saved, true);
        rig.store.Eject (kSlot, kDrive);

        Assert::IsTrue   (original == rig.files[kImagePath], L"a file that can be newer isn't written over");
        Assert::AreEqual<size_t> (1, rig.PreservedPaths().size(), L"the disk is in a copy");
        Assert::IsTrue   (saved.bytes == rig.files[rig.PreservedPaths()[0]], L"with the writes the save had");
    }



    TEST_METHOD (ADiskWithNoIdentityThatIsInItsFileIsClean)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        saved.identity = ImageIdentity();

        Restore (rig, kSlot, kImagePath, saved, true);
        Settle  (rig);

        Assert::AreEqual<size_t> (0, rig.questions.size(), L"no question is put");
        Assert::IsFalse  (rig.store.GetImage (kSlot, kDrive)->IsDirty());
    }



    //  The state's disk is in the drive until the user picks the file.
    //  The file became read-only after the save, so it can't take the writes
    //  the save had.
    TEST_METHOD (UnflushedWritesForAReadOnlyFileGoToANewFile)
    {
        SharedImageRig  rig;
        Saved           saved    = Save (rig, kImagePath);
        vector<Byte>    original = saved.bytes;



        saved.bytes.assign (saved.bytes.size(), kNewFill);

        Restore (rig, kSlot, kImagePath, saved, true);
        rig.store.GetImage (kSlot, kDrive)->SetFileWriteProtect (true, false);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual<size_t> (1, rig.PreservedPaths().size());
        Assert::IsTrue   (original == rig.files[kImagePath], L"the read-only file isn't written");
        Assert::IsTrue   (saved.bytes == rig.files[rig.PreservedPaths()[0]]);
        Assert::AreEqual (rig.PreservedPaths()[0], rig.store.GetSourcePath (kSlot, kDrive));
        Assert::AreEqual<size_t> (1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].message.find (L"is read-only. Your disk has been saved as ") != std::wstring::npos);
        Assert::IsFalse  (rig.store.GetImage (kSlot, kDrive)->IsWriteProtected());
        Assert::IsFalse  (rig.store.GetImage (kSlot, kDrive)->IsDirty());
    }


    TEST_METHOD (AChangedFileIsOffered)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.WriteImage (kImagePath, kNewFill);

        Restore (rig, kSlot, kImagePath, saved, false);
        Settle (rig);

        Assert::AreEqual<size_t> (1, rig.questions.size(), L"the user picks a version");
        Assert::IsTrue (rig.questions[0].message.starts_with (L"This disk's file changed after the state was saved."));
        Assert::IsTrue (saved.bytes == Read (rig, kSlot), L"the state's disk is in the drive until then");
        Assert::AreEqual<size_t> (0, rig.PreservedPaths().size(), L"and no copy was needed");

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::ReloadInPlace, "");

        Assert::IsTrue (rig.files[kImagePath] == Read (rig, kSlot), L"the file's bytes are mounted once picked");
    }


    //  The guest writes while the question is up, and the user picks the file.
    TEST_METHOD (AWriteWhileTheQuestionIsUpIsSavedBeforeTheReload)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);
        vector<Byte>    guest;



        rig.WriteImage (kImagePath, kNewFill);

        Restore (rig, kSlot, kImagePath, saved, false);
        Settle (rig);
        WriteAsGuest (rig, kSlot);
        guest = Read (rig, kSlot);

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::ReloadInPlace, "");

        Assert::IsTrue (rig.files[kImagePath] == Read (rig, kSlot), L"the file's bytes are mounted");
        Assert::AreEqual<size_t> (1, rig.PreservedPaths().size(), L"the guest's disk is in a new file");
        Assert::IsTrue (guest == rig.files[rig.PreservedPaths()[0]]);
    }


    //  A change after the answer was found while the machine was running.
    TEST_METHOD (AChangeAfterTheAnswerIsAskedAgain)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.WriteImage (kImagePath, kNewFill);
        Restore (rig, kSlot, kImagePath, saved, false);
        Settle (rig);
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::ReloadInPlace, "");

        rig.WriteImage (kImagePath, kSavedFill);
        rig.FireAndSettle (kImagePath);

        Assert::AreEqual<size_t> (2, rig.questions.size());
        Assert::IsTrue (rig.questions[1].message.starts_with (L"Another program modified this disk while it was mounted in Casso:"));
    }


    //  The guest wrote after the resume and before the pass, so two versions
    //  exist: its disk goes to a new file and a question goes up.
    TEST_METHOD (AGuestWriteBeforeThePassIsAsked)
    {
        SharedImageRig  rig;
        Saved           saved   = Save (rig, kImagePath);
        vector<Byte>    changed;



        rig.WriteImage (kImagePath, kNewFill);
        changed = rig.files[kImagePath];

        Restore (rig, kSlot, kImagePath, saved, false);
        WriteAsGuest (rig, kSlot);
        Settle (rig);

        Assert::AreEqual<size_t> (1, rig.questions.size(), L"the user picks a version");
        Assert::AreEqual<size_t> (0, rig.reports.size());
        Assert::AreEqual<size_t> (1, rig.PreservedPaths().size(), L"the guest's disk is in a new file");
        Assert::IsTrue (changed == rig.files[kImagePath], L"the changed file has its bytes");
    }


    TEST_METHOD (ChangedFilesInTwoSlotsAreBothAsked)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);
        Saved           other = Save (rig, kOtherPath);



        rig.WriteImage (kImagePath, kNewFill);
        rig.WriteImage (kOtherPath, kNewFill);

        Restore (rig, kOtherSlot, kOtherPath, other, false);
        Restore (rig, kSlot,      kImagePath, saved, false);
        Settle (rig);

        Assert::IsTrue (other.bytes == Read (rig, kOtherSlot), L"slot 5 has the state's disk");
        Assert::IsTrue (saved.bytes == Read (rig, kSlot),      L"slot 6 has the state's disk");
        Assert::AreEqual<size_t> (2, rig.questions.size(), L"each drive has a question");
    }


    TEST_METHOD (AGuestWriteBeforeThePassDoesNotOverwriteAChangedFile)
    {
        SharedImageRig  rig;
        Saved           saved   = Save (rig, kImagePath);
        vector<Byte>    changed;



        rig.WriteImage (kImagePath, kNewFill);
        changed = rig.files[kImagePath];

        Restore (rig, kSlot, kImagePath, saved, false);
        WriteAsGuest (rig, kSlot);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::IsTrue (changed == rig.files[kImagePath], L"the changed file has its bytes");
        Assert::AreEqual<size_t> (1, rig.PreservedPaths().size(), L"the guest's disk went to a new file");
        Assert::AreEqual<size_t> (1, rig.questions.size(), L"and the user picks a version");

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld, "");

        Assert::AreEqual (rig.PreservedPaths()[0], rig.store.GetSourcePath (kSlot, kDrive), L"the disk is on the new file");
        Assert::IsTrue   (changed == rig.files[kImagePath]);
        CheckMove (rig);
    }


    //  The machine's settings have the changed file, so nothing moved.
    TEST_METHOD (UsingTheChangedFileDoesNotMoveTheDisk)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.WriteImage (kImagePath, kNewFill);
        Restore (rig, kSlot, kImagePath, saved, false);
        Settle  (rig);

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::ReloadInPlace, "");

        Assert::AreEqual<size_t> (0, rig.moves.size());
        Assert::AreEqual         (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive));
    }


    //  The disk had no writes, and the user picks it over the changed file.
    TEST_METHOD (ADiskPickedOverTheChangedFileMovesToANewFile)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.WriteImage (kImagePath, kNewFill);
        Restore (rig, kSlot, kImagePath, saved, false);
        Settle  (rig);

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld, "");

        CheckMove (rig);
    }


    TEST_METHOD (UnflushedWritesGoToANewFileWhenTheFileChanged)
    {
        SharedImageRig  rig;
        Saved           saved   = Save (rig, kImagePath);
        vector<Byte>    changed;



        rig.WriteImage (kImagePath, kNewFill);
        changed = rig.files[kImagePath];

        Restore (rig, kSlot, kImagePath, saved, true);
        Settle (rig);

        Assert::IsTrue (changed == rig.files[kImagePath], L"the changed file has its bytes");
        Assert::AreEqual<size_t> (1, rig.questions.size(), L"and the user picks a version");
        Assert::AreEqual<size_t> (1, rig.PreservedPaths().size(), L"the guest's disk is in a new file");
        Assert::IsTrue (saved.bytes == rig.files[rig.PreservedPaths()[0]], L"with the state's bytes");
    }


    //  At exit the state is saved before the last flush, so the file is newer
    //  than the state and has the same bytes.
    TEST_METHOD (CassosFlushAfterTheSaveIsNotAChange)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.Stamp (kImagePath);

        Restore (rig, kSlot, kImagePath, saved, true);
        Settle (rig);

        Assert::AreEqual<size_t> (0, rig.questions.size(), L"no question");
        Assert::AreEqual<size_t> (0, rig.PreservedPaths().size(), L"no copy");
        Assert::IsFalse (rig.store.GetImage (kSlot, kDrive)->IsDirty(), L"the file has every write");

        WriteAsGuest (rig, kSlot);
        AssertSucceeded (rig.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive));
        Assert::AreEqual<size_t> (0, rig.PreservedPaths().size(), L"a later write goes to the file itself");
    }


    TEST_METHOD (AMissingFileIsReportedAsDeleted)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.files.erase      (kImagePath);
        rig.identities.erase (kImagePath);

        Restore (rig, kSlot, kImagePath, saved, false);
        Settle (rig);

        Assert::AreEqual<size_t> (1, rig.questions.size());
        Assert::IsTrue (ChangeAction::Deleted == rig.store.GetSharedState (kSlot, kDrive)->GetQuestion().loss);
        Assert::IsTrue (saved.bytes == Read (rig, kSlot), L"the state's disk is in the drive");
    }


    //  A state from before the identity was saved.
    TEST_METHOD (AStateWithNoIdentityUsesTheFileAsItIsNow)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.WriteImage (kImagePath, kNewFill);
        saved.identity = ImageIdentity();

        Restore (rig, kSlot, kImagePath, saved, false);
        Settle (rig);

        Assert::AreEqual<size_t> (0, rig.questions.size());
        Assert::IsTrue (saved.bytes == Read (rig, kSlot));
        Assert::IsTrue (rig.store.GetSharedState (kSlot, kDrive)->GetIdentity().Matches (rig.identities[kImagePath]));
    }


    TEST_METHOD (DisksInTwoSlotsAreCheckedSeparately)
    {
        SharedImageRig  rig;
        Saved           saved   = Save (rig, kImagePath);
        Saved           other   = Save (rig, kOtherPath);
        vector<Byte>    changed;



        rig.WriteImage (kOtherPath, kNewFill);
        changed = rig.files[kOtherPath];

        Restore (rig, kOtherSlot, kOtherPath, other, false);
        Restore (rig, kSlot,      kImagePath, saved, false);

        WriteAsGuest (rig, kOtherSlot);
        AssertSucceeded (rig.store.GetFlusher().FlushAll());
        Settle (rig);

        Assert::IsTrue   (changed == rig.files[kOtherPath], L"slot 5's changed file has its bytes");
        Assert::AreEqual (std::string (kImagePath), rig.store.GetSourcePath (kSlot, kDrive), L"slot 6 has its file");
        Assert::AreEqual<size_t> (1, rig.questions.size(), L"only slot 5's disk has a question");
    }


private:

    //  Puts an image on "disk" and returns what a state saved then has.
    static Saved Save (SharedImageRig & rig, const std::string & path)
    {
        Saved  saved;



        rig.WriteImage (path, kSavedFill);

        saved.bytes    = rig.files[path];
        saved.identity = rig.identities[path];

        return saved;
    }


    static void Restore (SharedImageRig & rig, int slot, const std::string & path, const Saved & saved, bool hasUnflushedWrites)
    {
        AssertSucceeded (rig.store.MountRestored (slot, kDrive, path, DiskFormat::Dsk, saved.bytes, saved.identity, hasUnflushedWrites));
    }


    static void Settle (SharedImageRig & rig)
    {
        rig.nowMs += MountedImageState::kQuietPeriodMs;
        rig.store.GetChangeMonitor().ApplyPendingReload();
    }


    static void WriteAsGuest (SharedImageRig & rig, int slot)
    {
        rig.store.GetImage (slot, kDrive)->GetTrackBitsForWrite (0)[0] = kGuestByte;
        rig.store.GetImage (slot, kDrive)->SetLoadedForTest (true, true);
    }


    static vector<Byte> Read (SharedImageRig & rig, int slot)
    {
        vector<Byte>  bytes;



        AssertSucceeded (rig.store.GetImage (slot, kDrive)->Serialize (bytes));

        return bytes;
    }
};
