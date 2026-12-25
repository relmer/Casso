#include "Pch.h"
#include "DeferredDiskIoQueue.h"
#include "DiskManagerRig.h"
#include "DiskStoreTestSupport.h"
#include "RewoundShellRig.h"
#include "../EhmTestHelper.h"
#include "HResultAssert.h"
#include "Devices/Disk/IImageWatcher.h"
#include "Shell/DiskManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlightTests
//
//  An insert or a write-protect change with its file work in progress when the
//  machine goes back in history, replays, switches or loads a state.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskChangesInFlightTests), public DiskStoreTestSupport
{
public:

    using Rig = RewoundShellRig::Rig;

    static constexpr int  kSlot  = Rig::kFloppy525Bay;
    static constexpr int  kDrive = 0;



    TEST_METHOD (AnInsertInProgressEndsBeforeAStepBack)
    {
        DeferredDiskIoQueue  queue;
        Rig                  rig    (RewoundShellRig::Drive::Floppy525);
        InsertResult         insert;
        uint64_t             before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        StartInsert (rig, queue, insert);
        rig.Seek    (before);
        Finish      (rig, queue);

        Assert::IsTrue   (insert.isDone);
        AssertSucceeded  (insert.hr, L"the insert");
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath(), L"the earlier disk is in the drive in the past");

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (rig.GetPath (1), rig.GetDrivePath(), L"the inserted disk is in the drive at live");
    }



    //  The wait before the step back runs out, and the read ends after it.
    TEST_METHOD (AnInsertThatEndsBehindLiveIsDeclined)
    {
        StuckQueue    queue;
        Rig           rig    (RewoundShellRig::Drive::Floppy525);
        InsertResult  insert;
        uint64_t      before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        StartInsert (rig, queue, insert);
        rig.Seek    (before);
        Finish      (rig, queue);

        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath(), L"the disk in the past is as it was");
        Assert::IsTrue   (insert.isDone);
        Assert::IsTrue   (insert.diagnosis.failure == MountFailure::BehindLive);

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
    }



    //  The wait before the step back runs out, and the read ends back at live.
    TEST_METHOD (AnInsertFromBeforeAStepBackIsDeclinedAtLive)
    {
        StuckQueue    queue;
        Rig           rig    (RewoundShellRig::Drive::Floppy525);
        InsertResult  insert;
        uint64_t      before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        StartInsert (rig, queue, insert);
        rig.Seek    (before);
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Finish      (rig, queue);

        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::IsTrue   (insert.diagnosis.failure == MountFailure::BehindLive);
    }



    TEST_METHOD (NoInsertEndsDuringAReplay)
    {
        DeferredDiskIoQueue  queue;
        Rig                  rig    (RewoundShellRig::Drive::Floppy525);
        InsertResult         insert;



        StartInsert (rig, queue, insert);
        rig.GetStore().SetReplaying (true);
        Assert::IsTrue (queue.RunNextWork(), L"the read of the new disk");
        rig.GetStore().DrainIo();

        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath(), L"the replay has its disk");

        rig.GetStore().SetReplaying (false);
        Finish (rig, queue);

        AssertSucceeded  (insert.hr, L"the insert");
        Assert::AreEqual (rig.GetPath (1), rig.GetDrivePath());
    }



    //  The switch reads the drive's path right after these saves, and mounts
    //  that file on the new machine.
    TEST_METHOD (AnInsertInProgressEndsBeforeAMachineSwitch)
    {
        DeferredDiskIoQueue  queue;
        Rig                  rig    (RewoundShellRig::Drive::Floppy525);
        InsertResult         insert;
        std::string          path;



        StartInsert     (rig, queue, insert);
        AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");
        path = rig.GetDrivePath();
        Finish          (rig, queue);

        Assert::AreEqual (rig.GetPath (1), path);
        AssertSucceeded  (insert.hr, L"the insert");
    }



    TEST_METHOD (AnInsertInProgressDoesNotReplaceALoadedStatesDisk)
    {
        DeferredDiskIoQueue  queue;
        Rig                  rig    (RewoundShellRig::Drive::Floppy525);
        InsertResult         insert;
        MachineStateError    error;
        std::vector<Byte>    state  = rig.BuildState();



        StartInsert     (rig, queue, insert);
        AssertSucceeded (rig.Load (state, error), L"Load");
        Finish          (rig, queue);

        Assert::IsTrue   (insert.isDone);
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath(), L"the state's disk is in the drive");
    }



    TEST_METHOD (AWriteProtectChangeInProgressEndsBeforeAStepBack)
    {
        DeferredDiskIoQueue  queue;



        RunToggle (queue, [] (DiskImageStore & store, DeferredDiskIoQueue & jobs, const int & changes)
        {
            int  changesAtLeave = 0;



            LeaveLive (store);
            Assert::IsTrue (store.GetImage (kSlot, kDrive)->IsWriteProtected(), L"the change is over before the step");

            changesAtLeave = changes;
            jobs.RunAll();
            Assert::AreEqual (changesAtLeave, changes, L"and nothing changes behind live");
        });
    }



    //  The wait before the step back runs out after the file is read-only.
    TEST_METHOD (AWriteProtectChangeThatEndsBehindLiveIsAppliedAtLive)
    {
        StuckQueue  queue;



        RunToggle (queue, [] (DiskImageStore & store, DeferredDiskIoQueue & jobs, const int & changes)
        {
            int  i              = 0;
            int  changesAtLeave = 0;



            //  The attribute's read and its set.
            for (i = 0; i < 2; i++)
            {
                Assert::IsTrue (jobs.RunNextWork());
                jobs.DrainCompletions();
            }

            LeaveLive (store);
            changesAtLeave = changes;
            jobs.RunAll();

            Assert::IsFalse  (store.GetImage (kSlot, kDrive)->IsWriteProtected(), L"the disk in the past is as it was");
            Assert::AreEqual (changesAtLeave, changes);

            store.SetFlushHold (false);
            store.GetFlusher().ReturnToLive();
            Assert::IsTrue (store.GetImage (kSlot, kDrive)->IsWriteProtected(), L"the disk at live is as its file is");
        });
    }



private:

    //  A queue whose work outlasts every wait for it.
    struct StuckQueue : public DeferredDiskIoQueue
    {
        HRESULT  WaitUntil (const std::function<bool()> & isDone, DWORD timeoutMs) override
        {
            UNREFERENCED_PARAMETER (timeoutMs);
            return isDone() ? S_OK : HRESULT_FROM_WIN32 (ERROR_TIMEOUT);
        }
    };



    struct InsertResult
    {
        bool            isDone = false;
        HRESULT         hr     = E_PENDING;
        MountDiagnosis  diagnosis;
    };



    //  An insert of the second disk, with its read posted.
    static void StartInsert (Rig & rig, DeferredDiskIoQueue & queue, InsertResult & result)
    {
        rig.GetStore().SetIoQueue (&queue);
        rig.GetStore().Mount (kSlot, kDrive, rig.GetPath (1), [&result] (HRESULT hr, const MountDiagnosis & diagnosis)
        {
            result.isDone    = true;
            result.hr        = hr;
            result.diagnosis = diagnosis;
        });

        Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the read of the new disk is posted");
    }



    static void Finish (Rig & rig, DeferredDiskIoQueue & queue)
    {
        queue.RunAll();
        rig.GetStore().SetIoQueue (nullptr);
    }



    //  The store's calls for a step back, with no machine history.
    static void LeaveLive (DiskImageStore & store)
    {
        store.GetFlusher().SaveBeforeHistory();
        store.SetFlushHold (true);
        store.GetFlusher().NoteBehindLive();
    }



    //  Starts a write-protect change of a disk that can be written, then runs
    //  `test` with the number of media changes so far.
    static void RunToggle (DeferredDiskIoQueue & queue, const std::function<void (DiskImageStore &, DeferredDiskIoQueue &, const int &)> & test)
    {
        static constexpr const wchar_t  * kPath = L"toggle.nib";

        TestMachine        machine ("Apple2e");
        auto               rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore   & store   = machine.GetDiskStore();
        int                changes = 0;



        AssertSucceeded (store.MountFromBytes (kSlot, kDrive, "toggle.nib", DiskFormat::Nib, MakeImage()), L"MountFromBytes");
        AssertSucceeded (rig->fs.WriteAllText (kPath, std::string()), L"the file exists");
        store.SetMediaChangeListener ([&changes] () { changes++; });
        store.SetIoQueue             (&queue);

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);



            AssertSucceeded (manager.ToggleImageWriteProtect (kSlot, kDrive), L"ToggleImageWriteProtect");
            test (store, queue, changes);
            queue.RunAll();
        }

        store.SetIoQueue             (nullptr);
        store.SetMediaChangeListener (nullptr);
    }



    static vector<Byte> MakeImage()
    {
        constexpr size_t  kPattern = 43;
        constexpr Byte    kHighBit = 0x80;
        vector<Byte>      bytes    (NibbleImageCodec::kNibImageSize, 0);
        size_t            i        = 0;



        for (i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> ((i * kPattern) | kHighBit);
        }

        return bytes;
    }
};
