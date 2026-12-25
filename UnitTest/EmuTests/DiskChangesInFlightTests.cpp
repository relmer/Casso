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
};
