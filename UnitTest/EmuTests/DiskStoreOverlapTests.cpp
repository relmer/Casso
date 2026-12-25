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
        queue.RunAll ();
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
        queue.RunAll ();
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
        queue.RunAll ();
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
        queue.RunAll ();
        bench.rig.store.SetIoQueue (nullptr);

        problem = bench.FindDriveMismatch (BenchDrive::GuestDisk);
        AssertNoLoss   (bench);
        Assert::IsTrue (problem.empty(), problem.c_str());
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
