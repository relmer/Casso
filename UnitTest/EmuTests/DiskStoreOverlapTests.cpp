#include "Pch.h"

#include "DeferredDiskIoQueue.h"
#include "DiskLossBench.h"
#include "DiskStoreTestSupport.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskStoreOverlapTests
//
//  A guest write, the user's answer, a bay change or another program's change
//  that comes between two steps of the store's file work, or between a copy and
//  its next use.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskStoreOverlapTests)
{
public:

    using enum BenchStep;

    static constexpr int   kSlot       = SharedImageRig::kSlot;
    static constexpr int   kDrive      = SharedImageRig::kDrive;
    static constexpr int   kOtherDrive = 1;
    static constexpr Byte  kEditFill   = 0x77;
    static constexpr Byte  kNewerFill  = 0x55;



    TEST_METHOD (AWriteAfterASaveAsAnswer_IsSavedInTheNewFile)
    {
        DiskLossBench        bench (BenchDisk::Dsk);
        DeferredDiskIoQueue  queue;



        DoSteps (bench, { SavesFail, Write, MotorStop, SavesWork });
        Assert::AreEqual ((size_t) 1, bench.rig.questions.size());

        bench.rig.store.SetIoQueue (&queue);
        DoSteps (bench, { SaveAs, Write, MotorStop });
        queue.RunAll();

        Assert::AreEqual (bench.GetSavePath(), GetPath (bench));

        bench.Do     (Eject);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        Assert::AreEqual ((size_t) 2, CountSavedWrites (bench, bench.GetSavePath()), L"the new file has both guest writes");
    }



    //  The save in flight fails, so the disk's changes are in the new file only.
    TEST_METHOD (ASaveAsAnswerDuringASave_HasEveryWrite)
    {
        DiskLossBench        bench (BenchDisk::Dsk);
        DeferredDiskIoQueue  queue;



        DoSteps (bench, { SavesFail, Write, MotorStop });

        bench.rig.store.SetIoQueue (&queue);
        DoSteps (bench, { Write, MotorStop, SaveAs, Write });
        queue.RunAll();
        bench.Do     (Eject);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        Assert::IsFalse  (bench.rig.store.IsMounted (kSlot, kDrive), L"the disk is saved, so the eject is over");
        Assert::AreEqual ((size_t) 3, CountSavedWrites (bench, bench.GetSavePath()), L"the new file has every guest write");
    }



    TEST_METHOD (AFluxWriteDuringTheSaveBeforeAnInsert_IsInTheFile)
    {
        DiskLossBench        bench (BenchDisk::Woz);
        DeferredDiskIoQueue  queue;



        bench.Do (HalfTrackWrite);
        bench.rig.store.SetIoQueue (&queue);
        bench.rig.store.Mount (kSlot, kDrive, DiskLossBench::kOtherPath, nullptr);

        RunOneJob (queue, L"the read of the new disk");
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the save of the old disk is posted");

        bench.Do     (OpenFluxWrite);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        Assert::AreEqual (std::string (DiskLossBench::kOtherPath), GetPath (bench));
        AssertNoLoss     (bench);
    }



    //  The first write is during the check of the file, so the file is read,
    //  and the second is during the read.
    TEST_METHOD (AWriteWhileTheSameFileIsRead_IsInTheDrive)
    {
        DiskLossBench        bench (BenchDisk::Dsk);
        DeferredDiskIoQueue  queue;
        std::wstring         problem;



        bench.rig.store.SetIoQueue (&queue);
        bench.rig.store.Mount (kSlot, kDrive, bench.rig.imagePath, nullptr);
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the check of the file is posted");

        bench.Do     (Write);
        RunOneJob    (queue, L"the check of the file");
        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the read is posted");

        bench.Do     (Write);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        problem = bench.FindDriveMismatch (BenchDrive::GuestDisk);
        AssertNoLoss   (bench);
        Assert::IsTrue (problem.empty(), problem.c_str());
    }



    TEST_METHOD (ACopyInTheOtherDrive_IsNotWrittenOver)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    copy;
        vector<Byte>   before;



        DoSteps (bench, { ChangeFile, Settle, Write, MotorStop });
        copy   = GetCopyPath (bench);
        before = bench.rig.files[copy];

        AssertSucceeded (bench.rig.store.Mount (kSlot, kOtherDrive, copy));
        DoSteps (bench, { Write, MotorStop });

        Assert::IsTrue (before == bench.rig.files[copy], L"drive 2's file is as it was");
        AssertNoLoss   (bench);
    }



    TEST_METHOD (ACopyAnotherProgramChanged_IsNotWrittenOver)
    {
        for (BenchStep answer : { Insert, Keep })
        {
            DiskLossBench  bench (BenchDisk::Dsk);
            std::string    copy;



            DoSteps (bench, { ChangeFile, Settle, Write, MotorStop });
            copy = GetCopyPath (bench);
            EditFile (bench, copy, kEditFill);

            DoSteps        (bench, { Write, MotorStop });
            AssertFill     (bench, copy, kEditFill);
            AssertNoLoss   (bench);

            bench.Do       (answer);
            AssertFill     (bench, copy, kEditFill);
            AssertNoLoss   (bench);
        }
    }



    TEST_METHOD (KeepAfterAnotherProgramChangedTheCopy_WritesAnotherCopy)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    copy;



        DoSteps (bench, { ChangeFile, Settle, Write, MotorStop });
        copy = GetCopyPath (bench);
        EditFile (bench, copy, kEditFill);

        bench.Do             (Keep);
        Assert::AreNotEqual  (copy, GetPath (bench));
        AssertNoLoss         (bench);

        DoSteps      (bench, { Write, MotorStop });
        AssertFill   (bench, copy, kEditFill);
        AssertNoLoss (bench);
    }



    TEST_METHOD (AFileAtTheReservedPath_IsNotWrittenOver)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    reserved;



        DoSteps (bench, { ChangeFile, Settle });
        reserved = GetCopyPath (bench);
        Assert::IsFalse (reserved.empty(), L"the open question has a path for the copy");
        EditFile (bench, reserved, kEditFill);

        DoSteps      (bench, { Write, MotorStop });
        AssertFill   (bench, reserved, kEditFill);
        AssertNoLoss (bench);
    }



    //  A file that appears after the check for a free path and before the
    //  write.
    TEST_METHOD (AFileThatAppearsAtTheCopysPath_IsNotWrittenOver)
    {
        constexpr const char  *  kPath     = "C:\\work\\Loader.dsk";
        constexpr time_t         kWhen     = 1700000000;
        constexpr int64_t        kLater    = 9;
        const vector<Byte>       kOriginal (NibbleFormat::kImageByteSize, 0x11);
        const vector<Byte>       kOutside  (NibbleFormat::kImageByteSize, kNewerFill);
        const vector<Byte>       kTaken    (NibbleFormat::kImageByteSize, kEditFill);
        LateFileIo               io;
        DiskImageStore           store;
        std::string              path;



        io.files[kPath]  = kOriginal;
        io.stamps[kPath] = FileStamp { kOriginal.size(), 1 };
        io.latePath      = PreservedCopy::MakePath (kPath, PreservedCopy::MakeStamp (kWhen), 0);

        DiskStoreTestSupport::UseFileIo (store, io);
        store.SetTimestampSource ([] () { return kWhen; });
        AssertSucceeded (store.Mount (kSlot, kDrive, kPath));

        DiskStoreTestSupport::WriteOneBit (store);
        io.files[kPath]        = kOutside;
        io.stamps[kPath]       = FileStamp { kOutside.size(), kLater };
        io.files[io.latePath]  = kTaken;
        AssertSucceeded (store.GetFlusher().Flush (kSlot, kDrive));

        path = store.GetSourcePath (kSlot, kDrive);
        Assert::IsTrue      (kTaken   == io.files[io.latePath], L"the other program's new file is as it was");
        Assert::IsTrue      (kOutside == io.files[kPath],       L"and so is the changed file");
        Assert::AreNotEqual (io.latePath, path);
        Assert::IsTrue      (io.files.contains (path), L"the disk is in another file");
    }



    TEST_METHOD (AFileChangedRightAfterAMountReadIt_IsNotWrittenOver)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        bool           isDue = false;



        bench.Do        (Eject);
        ChangeAfterRead (bench, isDue);
        isDue = true;
        AssertSucceeded (bench.rig.store.Mount (kSlot, kDrive, bench.rig.imagePath));
        Assert::IsFalse (isDue);

        DoSteps      (bench, { Write, MotorStop });
        AssertNoLoss (bench);
    }



    TEST_METHOD (AFileChangedRightAfterAReloadReadIt_IsNotWrittenOver)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        bool           isDue = false;



        ChangeAfterRead (bench, isDue);
        isDue = true;
        EditFile        (bench, bench.rig.imagePath, kNewerFill);
        bench.rig.FireAndSettle (bench.rig.imagePath, ExternalChangeIntent::ReloadInPlace);
        Assert::IsFalse (isDue);

        DoSteps      (bench, { Write, MotorStop });
        AssertNoLoss (bench);
    }



    TEST_METHOD (AFileChangedRightAfterAnAnswerReadIt_IsNotWrittenOver)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        bool           isDue = false;



        ChangeAfterRead (bench, isDue);
        EditFile        (bench, bench.rig.imagePath, kNewerFill);
        bench.Do        (Settle);
        isDue = true;
        bench.Do        (Insert);
        Assert::IsFalse (isDue);

        DoSteps      (bench, { Write, MotorStop });
        AssertNoLoss (bench);
    }



    TEST_METHOD (AFileChangedRightAfterADiscardReadIt_IsNotWrittenOver)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        bool           isDue = false;
        vector<Byte>   outside;



        ChangeAfterRead (bench, isDue);
        bench.Do        (Write);
        isDue = true;
        AssertSucceeded (bench.rig.store.DiscardHeldWrites());
        Assert::IsFalse (isDue);
        outside = bench.rig.files[bench.rig.imagePath];

        DoSteps        (bench, { Write, MotorStop });
        Assert::IsTrue (outside == bench.rig.files[bench.rig.imagePath], L"the other program's version is in the file");
    }



    TEST_METHOD (AnEjectDuringAKeepAnswer_SavesTheKeptVersion)
    {
        DiskLossBench        bench (BenchDisk::Dsk);
        DeferredDiskIoQueue  queue;
        vector<Byte>         picked  = bench.rig.files[bench.rig.imagePath];



        DoSteps (bench, { ChangeFile, Settle });
        bench.rig.store.SetIoQueue (&queue);
        bench.Do (Keep);
        bench.rig.store.Eject (kSlot, kDrive, nullptr);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        Assert::IsFalse (bench.rig.store.IsMounted (kSlot, kDrive));
        Assert::IsTrue  (IsInAFile (bench, picked), L"the version the user picked is in a file");
    }



    TEST_METHOD (ALostFileWithNobodyToAsk_IsSavedAtTheEject)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    path  = bench.rig.imagePath;



        DoSteps    (bench, { Write, MotorStop, NobodyIsThere });
        DeleteFrom (bench, path);
        DoSteps    (bench, { Settle, Eject });

        AssertNoLoss (bench);
    }



    TEST_METHOD (AnInsertAfterTheCopyWasDeleted_WritesItAgain)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    copy;



        DoSteps (bench, { ChangeFile, Settle, Write, MotorStop });
        copy = GetCopyPath (bench);
        DeleteFrom   (bench, copy);
        AssertNoLoss (bench);

        bench.Do     (Insert);
        AssertNoLoss (bench);
    }



    TEST_METHOD (AnInsertAfterAnotherProgramChangedTheCopy_WritesAnotherCopy)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    copy;



        DoSteps (bench, { ChangeFile, Settle, Write, MotorStop });
        copy = GetCopyPath (bench);
        EditFile     (bench, copy, kEditFill);

        bench.Do     (Insert);
        AssertFill   (bench, copy, kEditFill);
        AssertNoLoss (bench);
    }



    //  The second save has the file's identity from before the first one, or
    //  a new one, and either way finds the outside change.
    TEST_METHOD (AFailedStatAfterASave_DoesNotEndTheCheckForChanges)
    {
        DiskLossBench  bench    (BenchDisk::Dsk);
        bool           isFailed = false;



        bench.rig.store.SetFlushSink ([&bench, &isFailed] (const std::string & path, const vector<Byte> & bytes) -> HRESULT
        {
            bench.rig.files[path] = bytes;
            bench.rig.Stamp (path);
            isFailed = true;
            return S_OK;
        });

        bench.rig.store.SetIdentityReader ([&bench, &isFailed] (const std::string & path)
        {
            return isFailed ? ImageIdentity() : bench.rig.identities[path];
        });

        DoSteps (bench, { Write, MotorStop });
        Assert::IsTrue (isFailed);
        isFailed = false;

        DoSteps      (bench, { ChangeFile, Write, MotorStop });
        AssertNoLoss (bench);
    }



    //  With a question open the bay stays on its file, and with nobody to put
    //  one to, it moves onto the copy.
    TEST_METHOD (AFailedStatAfterACopy_DoesNotEndTheCheckForChanges)
    {
        for (bool isAsked : { true, false })
        {
            DiskLossBench  bench    (BenchDisk::Dsk);
            bool           isFailed = false;
            std::string    copy;



            FailStatsOfOtherFiles (bench, isFailed);

            if (!isAsked)
            {
                bench.Do (NobodyIsThere);
            }

            DoSteps (bench, { ChangeFile, Settle, Write });
            isFailed = true;
            bench.Do (MotorStop);
            isFailed = false;

            copy = isAsked ? GetCopyPath (bench) : GetPath (bench);
            Assert::AreNotEqual (bench.rig.imagePath, copy);
            EditFile (bench, copy, kEditFill);

            DoSteps      (bench, { Write, MotorStop });
            AssertFill   (bench, copy, kEditFill);
            AssertNoLoss (bench);
        }
    }



    TEST_METHOD (AFailedStatAfterASaveAs_DoesNotEndTheCheckForChanges)
    {
        DiskLossBench  bench    (BenchDisk::Dsk);
        bool           isFailed = false;



        FailStatsOfOtherFiles (bench, isFailed);
        DoSteps (bench, { SavesFail, Write, MotorStop, SavesWork });

        isFailed = true;
        bench.Do (SaveAs);
        isFailed = false;

        Assert::AreEqual (bench.GetSavePath(), GetPath (bench));
        EditFile (bench, bench.GetSavePath(), kEditFill);

        DoSteps      (bench, { Write, MotorStop });
        AssertFill   (bench, bench.GetSavePath(), kEditFill);
        AssertNoLoss (bench);
    }



    TEST_METHOD (ADiskThatLeavesAfterItsCopyWasDeleted_IsWrittenAgain)
    {
        for (BenchStep leave : { Eject, InsertOther, ShutDown })
        {
            DiskLossBench  bench (BenchDisk::Dsk);



            DoSteps      (bench, { ChangeFile, Settle, Write, MotorStop });
            DeleteFrom   (bench, GetCopyPath (bench));
            AssertNoLoss (bench);

            bench.Do     (leave);
            AssertNoLoss (bench);
        }
    }



    TEST_METHOD (AnEjectAfterAnotherProgramChangedTheCopy_WritesAnotherCopy)
    {
        DiskLossBench  bench (BenchDisk::Dsk);
        std::string    copy;



        DoSteps (bench, { ChangeFile, Settle, Write, MotorStop });

        copy = GetCopyPath (bench);
        EditFile     (bench, copy, kEditFill);
        bench.Do     (Eject);
        AssertFill   (bench, copy, kEditFill);
        AssertNoLoss (bench);
    }



    //  A protected disk is otherwise never saved.
    TEST_METHOD (AnEjectOfAProtectedDiskAfterItsCopyWasDeleted_WritesItAgain)
    {
        DiskLossBench  bench (BenchDisk::Dsk);



        DoSteps      (bench, { ChangeFile, Settle, Write, MotorStop, ProtectDrive });
        DeleteFrom   (bench, GetCopyPath (bench));
        bench.Do     (Eject);
        AssertNoLoss (bench);
    }



    //  A question about the file is put while the Save as copy is written. The
    //  copy fails, and the user is notified of it all the same.
    TEST_METHOD (ASaveAsThatFailsBehindAnotherQuestion_IsReported)
    {
        DiskLossBench                                   bench (BenchDisk::Dsk);
        DeferredDiskIoQueue                             queue;
        DiskStoreTestSupport::ScopedFlushNotifyCapture  notices;



        DoSteps (bench, { SavesFail, Write, MotorStop });
        Assert::AreEqual ((size_t) 1, bench.rig.questions.size());

        bench.rig.store.SetIoQueue (&queue);
        DoSteps   (bench, { CopiesFail, SaveAs });
        bench.rig.askSinkDelivers = false;
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        Assert::AreEqual (1, DiskStoreTestSupport::s_flushNotifyCount, L"the failed copy has one message");
    }



    TEST_METHOD (AConflictCopyThatFailsWithNobodyToAsk_IsReported)
    {
        DiskLossBench                                   bench (BenchDisk::Dsk);
        DiskStoreTestSupport::ScopedFlushNotifyCapture  notices;



        DoSteps (bench, { Write, CopiesFail, NobodyIsThere, ChangeFile, Settle });

        Assert::AreEqual (1, DiskStoreTestSupport::s_flushNotifyCount, L"the failed copy has one message");
    }



    //  Another program changes the file again after the answer's read of it.
    //  The later version is found once the first is in the drive.
    TEST_METHOD (AChangeDuringAnAnswersRead_IsFound)
    {
        DiskLossBench        bench (BenchDisk::Dsk);
        DeferredDiskIoQueue  queue;



        DoSteps (bench, { ChangeFile, Settle });
        Assert::AreEqual ((size_t) 1, bench.rig.questions.size());

        bench.rig.store.SetIoQueue (&queue);
        bench.Do (Insert);
        Assert::IsTrue (queue.RunNextWork(), L"the read of the file");

        EditFile   (bench, bench.rig.imagePath, kNewerFill);
        NoteChange (bench, ExternalChangeIntent::Unstated);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        EndQuietPeriod (bench);
        Assert::AreEqual ((size_t) 2, bench.rig.questions.size(), L"the later version has a question too");
    }



    TEST_METHOD (AChangeDuringAReloadsRead_IsFound)
    {
        DiskLossBench        bench (BenchDisk::Dsk);
        DeferredDiskIoQueue  queue;



        bench.rig.store.SetIoQueue (&queue);
        bench.Do       (ChangeFile);
        NoteChange     (bench, ExternalChangeIntent::ReloadInPlace);
        EndQuietPeriod (bench);
        Assert::IsTrue (queue.RunNextWork(), L"the read of the file");

        EditFile   (bench, bench.rig.imagePath, kNewerFill);
        NoteChange (bench, ExternalChangeIntent::ReloadInPlace);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        EndQuietPeriod (bench);
        Assert::IsTrue (bench.rig.files[bench.rig.imagePath] == bench.rig.store.GetImage (kSlot, kDrive)->GetSourceBytes(),
                        L"the later version is in the drive");
    }



private:

    //  A file that isn't found until after the first check for it.
    struct LateFileIo : public FakeDiskFileIo
    {
        std::string  latePath;
        int          lateChecks = 0;



        bool  Exists (const std::string & path) override
        {
            bool  isLate = path == latePath && lateChecks++ == 0;



            return !isLate && FakeDiskFileIo::Exists (path);
        }
    };



    static void DoSteps (DiskLossBench & bench, const std::vector<BenchStep> & steps)
    {
        for (BenchStep step : steps)
        {
            bench.Do (step);
        }
    }



    static void RunOneJob (DeferredDiskIoQueue & queue, const wchar_t * what)
    {
        Assert::IsTrue (queue.RunNextWork(), what);
        queue.DrainCompletions();
    }



    static std::string GetPath (const DiskLossBench & bench)
    {
        return bench.rig.store.GetSourcePath (kSlot, kDrive);
    }



    static std::string GetCopyPath (const DiskLossBench & bench)
    {
        return bench.rig.store.GetSharedState (kSlot, kDrive)->GetPreservedPath();
    }



    static void AssertNoLoss (DiskLossBench & bench)
    {
        std::wstring  problem = bench.FindLoss();



        Assert::IsTrue (problem.empty(), problem.c_str());
    }



    static void EditFile (DiskLossBench & bench, const std::string & path, Byte fill)
    {
        bench.rig.files[path].assign (NibbleFormat::kImageByteSize, fill);
        bench.rig.Stamp (path);
    }



    static void DeleteFrom (DiskLossBench & bench, const std::string & path)
    {
        bench.rig.files.erase      (path);
        bench.rig.identities.erase (path);
    }



    static void AssertFill (DiskLossBench & bench, const std::string & path, Byte fill)
    {
        Assert::IsTrue (bench.rig.files[path] == vector<Byte> (NibbleFormat::kImageByteSize, fill), L"the other program's file is as it was");
    }



    //  While `isFailed` is true, the size and date of any file but the disk's
    //  can't be read.
    static void FailStatsOfOtherFiles (DiskLossBench & bench, bool & isFailed)
    {
        bench.rig.store.SetIdentityReader ([&bench, &isFailed] (const std::string & path)
        {
            return (isFailed && path != bench.rig.imagePath) ? ImageIdentity() : bench.rig.identities[path];
        });
    }



    //  While `isDue` is true, the next read of the disk's file returns its
    //  bytes, and another program changes the file right after it.
    static void ChangeAfterRead (DiskLossBench & bench, bool & isDue)
    {
        bench.rig.store.SetImageReader ([&bench, &isDue] (const std::string & path, vector<Byte> & bytes) -> HRESULT
        {
            bytes = bench.rig.files[path];

            if (isDue && path == bench.rig.imagePath)
            {
                isDue = false;
                bench.Do (ChangeFile);
            }

            return S_OK;
        });
    }



    //  A change to the disk's file, reported once, and the next idle pass.
    static void NoteChange (DiskLossBench & bench, ExternalChangeIntent intent)
    {
        bench.rig.nowMs++;
        bench.rig.store.GetChangeMonitor().NoteExternalChange (bench.rig.imagePath, intent, false);
        bench.rig.store.GetChangeMonitor().ApplyPendingReload();
    }



    //  The end of the quiet period, with no new report of a change.
    static void EndQuietPeriod (DiskLossBench & bench)
    {
        bench.rig.nowMs += MountedImageState::kQuietPeriodMs;
        bench.rig.store.GetChangeMonitor().ApplyPendingReload();
    }



    static bool IsInAFile (const DiskLossBench & bench, const vector<Byte> & bytes)
    {
        return std::ranges::any_of (bench.rig.files, [&bytes] (const auto & file) { return file.second == bytes; });
    }



    //  How many of the disk's guest writes are in a sector image. Each write
    //  fills a sector with a byte that is nowhere else on the disk.
    static size_t CountSavedWrites (DiskLossBench & bench, const std::string & path)
    {
        constexpr Byte        kFirstFill = 0xA1;
        constexpr Byte        kLastFill  = 0xA9;
        const vector<Byte>  & bytes      = bench.rig.files[path];
        size_t                count      = 0;
        Byte                  fill       = 0;



        for (fill = kFirstFill; fill <= kLastFill; fill++)
        {
            count += (std::ranges::find (bytes, fill) != bytes.end()) ? 1 : 0;
        }

        return count;
    }
};
