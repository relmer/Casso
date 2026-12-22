#include "Pch.h"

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
//  save: the changed file is offered or taken up, and never overwritten.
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


    TEST_METHOD (AChangedFileReplacesACleanDisk)
    {
        SharedImageRig  rig;
        Saved           saved = Save (rig, kImagePath);



        rig.WriteImage (kImagePath, kNewFill);
        Restore (rig, kSlot, kImagePath, saved, false);

        Assert::IsTrue (saved.bytes == Read (rig, kSlot), L"the machine resumes with the state's disk");

        Settle (rig);
        Assert::AreEqual<size_t> (1, rig.questions.size(), L"the change is offered, as a watcher's is");

        rig.store.GetChangeActions().ResolvePendingChange (kSlot, kDrive, ChangeAction::ReloadInPlace, "");

        Assert::IsTrue (rig.files[kImagePath] == Read (rig, kSlot), L"the file's bytes are mounted");
        Assert::AreEqual<size_t> (0, rig.PreservedPaths().size(), L"and no copy was needed");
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
        Assert::AreEqual (rig.PreservedPaths()[0], rig.store.GetSourcePath (kSlot, kDrive), L"which the drive has now");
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
        Assert::IsTrue (ChangeAction::Deleted == rig.store.GetSharedState (kSlot, kDrive)->GetAskedAction());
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
        Assert::AreEqual<size_t> (0, rig.questions.size(), L"and no question");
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
