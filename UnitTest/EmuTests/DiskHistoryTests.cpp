#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "HResultAssert.h"
#include "Shell/CpuManager.h"
#include "Shell/DeploySave.h"
#include "Shell/DriveStatusPublisher.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kDiskWarmupCycles  = 60000;
static constexpr uint64_t  s_kDiskAfterCycles   = 30000;
static constexpr uint64_t  s_kPastSpindown      = Disk2CardSequencer::kMotorSpindownCycles + 100000;
static constexpr size_t    s_kNibPattern        = 29;
static constexpr Byte      s_kHighBit           = 0x80;
static constexpr DWORD     s_kDeployWaitMs      = 5000;
static constexpr DWORD     s_kShortDeployWaitMs = 50;
static constexpr int       s_kDeployPollMs      = 5;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistoryTests
//
//  Disk media under reverse execution: the image file on the host is never
//  written by a replay or while the machine is behind live, a flush writes
//  the disk as it stands at the current position, and stepping back across a
//  guest write, an eject or a mount puts back the disk the machine had there.
//
//  The disks are nibble images, which serialize whatever bits the guest
//  wrote, and every write to the host goes to a counting sink.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskHistoryTests)
{
public:

    struct FlushLog
    {
        size_t             count = 0;
        std::vector<Byte>  last;
    };


    //  Recording alone holds nothing back: live, the motor stopping writes the
    //  guest's changes to the file as it does without history.
    TEST_METHOD (MotorStoppingWhileLiveAndRecordingWritesTheFile)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        HRESULT            hr         = S_OK;



        PrepareMotorProgram (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kPastSpindown);

        Assert::IsFalse (controller.GetSpan().IsInHistory(), L"the machine is live");
        Assert::AreEqual<size_t> (1, log.count, L"the motor stopped and the file was written");
        Assert::IsFalse (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"nothing is left unwritten");
    }


    //  A step back out and a reverse continue search history for where they
    //  stop. The guest's writes are saved before the machine goes behind live.
    TEST_METHOD (ASearchBackThroughHistorySavesTheDiskFirst)
    {
        struct NeverStops : public IReverseStopTest
        {
            bool  ShouldStopBefore (MachineHost &, Word) override { return false; }
            bool  TakePendingStop  () override                    { return false; }
        };

        for (bool isStepOut : { true, false })
        {
            TestMachine        machine    ("Apple2e");
            ReverseController  controller (machine);
            FlushLog           log;
            NeverStops         stopTest;
            ReverseResult      result;
            HRESULT            hr         = S_OK;
            std::vector<Byte>  newest;



            PrepareRigLoop (machine, log);

            hr = controller.Start (MakeSettings());
            AssertSucceeded (hr, L"Start");

            machine.GetRunner().RunCycles (s_kDiskAfterCycles);

            hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (newest);
            AssertSucceeded (hr, L"Serialize at the live position");

            Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the disk");
            Assert::AreEqual<size_t> (0, log.count, L"and nothing was saved");

            hr = isStepOut ? controller.GetStepper().StepBackOut (result) : controller.GetSeeker().ReverseContinue (stopTest, result);
            AssertSucceeded (hr, L"the search");

            Assert::IsTrue (controller.GetSpan().IsInHistory(), L"the machine is behind live");
            Assert::AreEqual<size_t> (1, log.count, L"one save");
            Assert::IsTrue (newest == log.last, L"of the disk as it was at live");
        }
    }


    //  Behind live, the guest's writes are machine state a step forward can
    //  change again, so an automatic flush leaves the file alone.
    TEST_METHOD (FlushingBehindLiveLeavesTheFileAlone)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        size_t             liveCount  = 0;



        PrepareMotorProgram (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition back to the start");

        Assert::IsTrue (controller.GetSpan().IsInHistory(), L"the machine is behind live");

        liveCount = log.count;
        Assert::AreEqual<size_t> (1, liveCount, L"the live disk was written before the machine went back");

        hr = machine.GetDiskStore().GetFlusher().FlushAllUnlessHeld();
        AssertSucceeded (hr, L"FlushAllUnlessHeld behind live");

        Assert::AreEqual<size_t> (liveCount, log.count, L"nothing reached the file behind live");
    }


    //  Going live again lifts the hold, and the next flush writes the disk as
    //  it stands at the live position.
    TEST_METHOD (FlushingAfterGoingLiveWritesTheLiveDisk)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           liveEnd    = 0;
        std::vector<Byte>  atLive;



        PrepareMotorProgram (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        Assert::AreEqual<size_t> (0, log.count, L"the motor has not stopped yet");
        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the disk");

        liveEnd = machine.GetRunner().GetPosition();

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (atLive);
        AssertSucceeded (hr, L"Serialize at the live position");

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition back to the start");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition back to live");

        Assert::IsFalse (controller.GetSpan().IsInHistory(), L"the machine is live again");

        hr = machine.GetDiskStore().GetFlusher().FlushAllUnlessHeld();
        AssertSucceeded (hr, L"FlushAllUnlessHeld at live");

        Assert::AreEqual<size_t> (1, log.count, L"one write, before the machine went back");
        Assert::IsTrue (atLive == log.last, L"with the disk as it stood at the live position");
    }


    //  A replay runs through the motor stopping again; it must not flush.
    TEST_METHOD (ReplayingPastTheMotorStoppingWritesNothing)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           liveEnd    = 0;
        size_t             liveCount  = 0;



        PrepareMotorProgram (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kPastSpindown);

        liveEnd   = machine.GetRunner().GetPosition();
        liveCount = log.count;

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition back to the start");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition forward past the motor stopping");

        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"back at the live end");
        Assert::AreEqual<size_t>   (liveCount, log.count, L"the replay wrote nothing to the file");
    }


    //  A replayed power cycle must not run the power cycle's flush.
    TEST_METHOD (ReplayingAPowerCycleWritesNothing)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           liveEnd    = 0;
        size_t             liveCount  = 0;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the disk");

        machine.GetHostInput().Record (InputKind::PowerCycle, 0, 0, {});
        machine.PowerCycle();
        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd   = machine.GetRunner().GetPosition();
        liveCount = log.count;

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition back to the start");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition forward past the power cycle");

        Assert::AreEqual<size_t>   (liveCount, log.count, L"the replayed power cycle wrote nothing to the file");
        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"back at the live end");
        Assert::AreEqual<size_t>   (1, liveCount, L"the live power cycle wrote once, as it does without history");
    }


    //  A replayed reset must not run the reset's flush, through the store or
    //  around it. The disk has no file behind it, so a write around the store
    //  has nowhere to go, yet it still clears the dirty bit without reaching
    //  the counting sink: the replayed disk staying dirty is what shows
    //  nothing wrote it.
    TEST_METHOD (ReplayingAResetWritesNothing)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           resetAt    = 0;
        uint64_t           liveEnd    = 0;
        uint64_t           checksum   = 0;
        size_t             liveCount  = 0;
        size_t             keyframe   = 0;
        bool               isSaved    = false;
        bool               isUnsaved  = false;
        bool               isFound    = false;



        PrepareRigLoop (machine, log);
        MountWithoutFile (machine);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the disk");

        resetAt = machine.GetRunner().GetPosition();

        machine.GetHostInput().Record (InputKind::Reset, 0, 0, {});
        machine.SoftReset();
        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd   = machine.GetRunner().GetPosition();
        checksum  = ReverseSessionRig::Checksum (machine);
        liveCount = log.count;
        isSaved   = !machine.GetDiskStore().GetImage (6, 0)->IsDirty();

        //  Live is an instruction later, so the seek below replays rather than
        //  loading the keyframe at live.
        machine.GetRunner().StepOne();

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition back to the start");

        hr = controller.GetSeeker().SeekToPosition (liveEnd - 1, result);
        AssertSucceeded (hr, L"SeekToPosition forward past the reset");

        isUnsaved = machine.GetDiskStore().GetImage (6, 0)->IsDirty();

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition to the live end");

        isFound = controller.GetKeyframes().GetArena().TryFindByPosition (liveEnd, keyframe);

        Assert::IsTrue             (isFound && controller.GetKeyframes().GetArena().GetInfo (keyframe).position < resetAt, L"the replay starts before the reset");
        Assert::AreEqual<size_t>   (1, liveCount, L"the live reset wrote once, through the store");
        Assert::IsTrue             (isSaved, L"and the live disk has nothing left unsaved");
        Assert::AreEqual<size_t>   (liveCount, log.count, L"the replayed reset wrote nothing through the store");
        Assert::IsTrue             (isUnsaved, L"nor around it: the replayed writes are unsaved behind live");
        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"past the reset");
        Assert::AreEqual<uint64_t> (checksum, ReverseSessionRig::Checksum (machine), L"with the whole machine as it was there");
    }


    //  The disk is machine state: a step back across a guest write gives the
    //  track bits as they were before it.
    TEST_METHOD (SteppingBackAcrossAGuestWriteRestoresTheOldTrackBits)
    {
        TestMachine                      machine    ("Apple2e");
        ReverseController                controller (machine);
        FlushLog                         log;
        ReverseResult                    result;
        HRESULT                          hr         = S_OK;
        uint64_t                         before     = 0;
        std::vector<std::vector<Byte>>   oldBits;
        std::vector<std::vector<Byte>>   newBits;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        RunUntilPc (machine, ReverseSessionRig::kWriteRoutine);

        before  = machine.GetRunner().GetPosition();
        oldBits = CopyTracks (machine);

        RunUntilPc (machine, ReverseSessionRig::kReturnSite);

        newBits = CopyTracks (machine);

        Assert::IsFalse (oldBits == newBits, L"the routine wrote to the disk");

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the write");

        Assert::IsTrue (oldBits == CopyTracks (machine), L"the track bits from before the write");
    }


    //  Behind live the file has later writes than the disk, so a commit fails
    //  and writes nothing. Once the history after that point is dropped, the
    //  file gets the disk as it is.
    TEST_METHOD (ACommitBehindLive_WritesNothing)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           start      = 0;
        std::vector<Byte>  atStart;
        std::vector<Byte>  atEnd;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        start = machine.GetRunner().GetPosition();

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (atStart);
        AssertSucceeded (hr, L"Serialize at the start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (atEnd);
        AssertSucceeded (hr, L"Serialize at the end");

        Assert::IsFalse (atStart == atEnd, L"the guest wrote to the disk");

        hr = machine.GetDiskStore().GetFlusher().FlushAll();
        AssertSucceeded (hr, L"FlushAll at the end");

        Assert::AreEqual<size_t> (1, log.count, L"the commit at the end wrote once");
        Assert::IsTrue (atEnd == log.last, L"and wrote the disk as it stood there");

        hr = controller.GetSeeker().SeekToPosition (start, result);
        AssertSucceeded (hr, L"SeekToPosition to the start");

        hr = machine.GetDiskStore().GetFlusher().FlushAll();
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), hr, L"FlushAll at the start");
        Assert::AreEqual<size_t> (1, log.count, L"behind live the commit wrote nothing");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        hr = machine.GetDiskStore().GetFlusher().FlushAll();
        AssertSucceeded (hr, L"FlushAll with the later history dropped");

        Assert::AreEqual<size_t> (2, log.count, L"the commit wrote again");
        Assert::IsTrue (atStart == log.last, L"the disk as it stood at the start, in one write");
    }


    //  Stepping back across an eject puts the disk back in the drive with what
    //  it held there, and stepping forward again takes it out.
    TEST_METHOD (SeekingBackAcrossAnEjectPutsTheDiskBack)
    {
        TestMachine        machine      ("Apple2e");
        ReverseController  controller   (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr           = S_OK;
        uint64_t           before       = 0;
        uint64_t           checksum     = 0;
        uint64_t           liveEnd      = 0;
        uint64_t           liveChecksum = 0;
        size_t             liveCount    = 0;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        before   = machine.GetRunner().GetPosition();
        checksum = ReverseSessionRig::Checksum (machine);

        // A change made at a position replaces what the machine held there.
        machine.GetRunner().StepOne();

        Eject (machine);

        Assert::AreEqual<size_t> (1, log.count, L"an eject saves the disk by default");

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd      = machine.GetRunner().GetPosition();
        liveChecksum = ReverseSessionRig::Checksum (machine);
        liveCount    = log.count;

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the eject");

        Assert::IsTrue (machine.GetDiskStore().IsMounted (6, 0), L"the disk is back in the drive");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (0).GetDisk() == machine.GetDiskStore().GetImage (6, 0), L"and the drive reads it");
        Assert::AreEqual<uint64_t> (checksum, ReverseSessionRig::Checksum (machine), L"the whole machine as it was before the eject");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition past the eject");

        Assert::IsFalse (machine.GetDiskStore().IsMounted (6, 0), L"the replay took the disk out again");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"back at the live end");
        Assert::AreEqual<uint64_t> (liveChecksum, ReverseSessionRig::Checksum (machine), L"the whole machine as it was at the live end");
        Assert::AreEqual<size_t> (liveCount, log.count, L"and wrote nothing to the file");
    }


    //  A protect saves the disk live, and its replay sets the flag alone.
    TEST_METHOD (ReplayingADriveWriteProtectSavesNothing)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           before     = 0;
        uint64_t           liveEnd    = 0;
        size_t             liveCount  = 0;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        before = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        hr = ProtectDrive (machine);
        AssertSucceeded (hr, L"ProtectDrive");

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd   = machine.GetRunner().GetPosition();
        liveCount = log.count;

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the protect");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition past the protect");

        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<size_t>   (liveCount, log.count, L"the replay saved nothing");
        Assert::IsTrue             (machine.GetDiskStore().GetImage (6, 0)->IsUserWriteProtected(), L"and the drive is protected at the live end");
    }


    //  After a protect whose save fails, the drive is unprotected, and the
    //  boundary keyframe at its position has the drive that way, so the
    //  replay matches it.
    TEST_METHOD (ADeclinedProtectReplaysAsAnUnprotectedDrive)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           before     = 0;
        uint64_t           liveEnd    = 0;



        PrepareRigLoop (machine, log);

        machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        before = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        machine.GetDiskStore().GetImage (6, 0)->WriteBit (0, 0, (uint8_t) (machine.GetDiskStore().GetImage (6, 0)->ReadBit (0, 0) ^ 1));

        hr = ProtectDrive (machine);
        AssertFailed (hr, L"the protect's save fails");

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd = machine.GetRunner().GetPosition();

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the protect");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition past the protect");

        Assert::IsTrue  (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::IsFalse (machine.GetDiskStore().GetImage (6, 0)->IsUserWriteProtected(), L"and the drive is unprotected at the live end");
    }


    //  A reset over a dirty disk saves it and reads its file back, with the
    //  reads and saves on one file. A seek to the oldest position and back
    //  across the reset ends at the live machine.
    TEST_METHOD (SeekingAcrossAResetOfADirtyDiskGivesTheLiveMachine)
    {
        TestMachine        machine      ("Apple2e");
        ReverseController  controller   (machine);
        FlushLog           log;
        ReverseResult      result;
        std::vector<Byte>  file;
        HRESULT            hr           = S_OK;
        uint64_t           liveEnd      = 0;
        uint64_t           liveChecksum = 0;
        DiskImage        * image        = nullptr;



        PrepareRigLoop (machine, log);

        AssertSucceeded (ReadPatternImage (std::string(), file), L"ReadPatternImage");

        machine.GetDiskStore().SetImageReader ([&file] (const std::string &, std::vector<Byte> & bytes) { bytes = file; return S_OK; });
        machine.GetDiskStore().SetFlushSink   ([&file, &log] (const std::string &, const std::vector<Byte> & bytes)
        {
            file = bytes;
            log.count++;
            return S_OK;
        });

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        image = machine.GetDiskStore().GetImage (6, 0);
        image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));

        machine.GetRunner().StepOne();
        Reset (machine);

        Assert::IsFalse (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the reset saved the disk");

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd      = machine.GetRunner().GetPosition();
        liveChecksum = ReverseSessionRig::Checksum (machine);

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition back to the start");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition forward across the reset");

        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveChecksum, ReverseSessionRig::Checksum (machine), L"the whole machine as it was at the live end");
    }


    //  A seek moves the disk without a bay change notice, and the next publish
    //  has the bay as the seek left it.
    TEST_METHOD (SeekingAcrossAnEjectRepublishesTheEmptyBay)
    {
        TestMachine           machine    ("Apple2e");
        ReverseController     controller (machine);
        DriveStatusPublisher  publisher;
        FlushLog              log;
        ReverseResult         result;
        HRESULT               hr         = S_OK;
        uint64_t              before     = 0;
        uint64_t              liveEnd    = 0;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);
        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();
        Eject (machine);
        machine.GetRunner().RunCycles (s_kDiskAfterCycles);
        liveEnd = machine.GetRunner().GetPosition();

        (void) publisher.Publish (machine.GetDiskStore(), machine.GetRefs().diskController, true);
        Assert::IsFalse (publisher.Take()->GetBay (6, 0).isMounted, L"at the live end the bay is empty");

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the eject");

        Assert::IsTrue (publisher.Publish (machine.GetDiskStore(), machine.GetRefs().diskController, true) == DriveStatusChange::Bays,
                        L"seeking back is a bay change");
        Assert::IsTrue (publisher.Take()->GetBay (6, 0).isMounted, L"and the disk is back in the published bay");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition past the eject");

        Assert::IsTrue (publisher.Publish (machine.GetDiskStore(), machine.GetRefs().diskController, true) == DriveStatusChange::Bays,
                        L"seeking forward is a bay change");
        Assert::IsFalse (publisher.Take()->GetBay (6, 0).isMounted, L"and the published bay is empty again");
    }

    //  A mount replays from memory, never from the file: going forward across
    //  it gives the disk the machine had, with the writes made after it.
    TEST_METHOD (SeekingForwardAcrossAMountPutsTheSameDiskIn)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           empty      = 0;
        uint64_t           liveEnd    = 0;
        uint64_t           checksum   = 0;
        size_t             liveCount  = 0;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        Eject (machine);

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        empty = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        Mount (machine, "C:\\work\\second.nib");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the second disk");

        liveEnd   = machine.GetRunner().GetPosition();
        checksum  = ReverseSessionRig::Checksum (machine);

        hr = controller.GetSeeker().SeekToPosition (empty, result);
        AssertSucceeded (hr, L"SeekToPosition to the empty drive");

        liveCount = log.count;

        Assert::IsFalse (machine.GetDiskStore().IsMounted (6, 0), L"the drive is empty there");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition past the mount");

        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"back at the live end");
        Assert::IsTrue             (machine.GetDiskStore().IsMounted (6, 0), L"the replay mounted the disk again");
        Assert::AreEqual<std::string> ("C:\\work\\second.nib", machine.GetDiskStore().GetSourcePath (6, 0));
        Assert::AreEqual<uint64_t> (checksum, ReverseSessionRig::Checksum (machine), L"with what it held at the live end");
        Assert::AreEqual<size_t>   (liveCount, log.count, L"and nothing was written to a file");
    }


    //  A step from the past marks the disk store as replaying until the
    //  machine is live again. Quitting there stops recording first, and the
    //  last flush on the way out writes the disk as it is there, after the
    //  save on the way into history.
    TEST_METHOD (QuittingAfterAStepFromThePastWritesTheDisk)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        HRESULT            hr         = S_OK;
        std::vector<Byte>  held;
        size_t             count      = 0;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        StepFromThePast (machine, controller);

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (held);
        AssertSucceeded (hr, L"Serialize where the machine stands");

        controller.Stop();

        count = log.count;

        hr = machine.GetDiskStore().GetFlusher().FlushAllForShutdown();
        AssertSucceeded (hr, L"FlushAllForShutdown");

        Assert::AreEqual<size_t> (count + 1, log.count, L"the last flush wrote the disk");
        Assert::IsTrue (held == log.last, L"as it stood where recording stopped");
    }


    //  A machine switch after a step from the past stops recording, saves the
    //  disk, and mounts it again from its file; the automatic flushes on the
    //  new machine then write as they do without history.
    TEST_METHOD (SwitchingMachinesAfterAStepFromThePastSavesAndRemountsTheDisk)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        HRESULT            hr         = S_OK;
        std::vector<Byte>  held;
        std::vector<Byte>  remounted;
        size_t             count      = 0;



        PrepareRigLoop (machine, log);

        //  The file holds what was last written to it.
        machine.GetDiskStore().SetImageReader ([&log] (const std::string & path, std::vector<Byte> & bytes)
        {
            HRESULT  hrRead = ReadPatternImage (path, bytes);



            if (log.count > 0)
            {
                bytes = log.last;
            }

            return hrRead;
        });

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        StepFromThePast (machine, controller);

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (held);
        AssertSucceeded (hr, L"Serialize where the machine stands");

        controller.Stop();

        count = log.count;

        hr = machine.GetDiskStore().GetFlusher().FlushAll();
        AssertSucceeded (hr, L"FlushAll, as the switch saves the disks");

        Assert::AreEqual<size_t> (count + 1, log.count, L"the switch wrote the disk");
        Assert::IsTrue (held == log.last, L"as it stood where recording stopped");

        hr = machine.GetDiskStore().Mount (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive, "C:\\work\\history.nib");
        AssertSucceeded (hr, L"Mount, as the switch mounts the disk again");

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (remounted);
        AssertSucceeded (hr, L"Serialize the remounted disk");

        Assert::IsTrue (held == remounted, L"the remounted disk holds the guest's writes");

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start, as the new machine starts recording");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the remounted disk");

        hr = machine.GetDiskStore().GetFlusher().FlushAllUnlessHeld();
        AssertSucceeded (hr, L"FlushAllUnlessHeld on the new machine");

        Assert::AreEqual<size_t> (count + 2, log.count, L"the automatic flush wrote the disk");
    }


    //  A reset with a disk in the drive reads the disk back from its file
    //  before the reset itself. Seeking back across it and forward again must
    //  run the reset, and land on the machine the live run left.
    TEST_METHOD (SeekingForwardAcrossAResetWithADiskInGivesTheLiveMachine)
    {
        TestMachine        machine      ("Apple2e");
        ReverseController  controller   (machine);
        FlushLog           log;
        ReverseResult      result;
        HRESULT            hr           = S_OK;
        uint64_t           before       = 0;
        uint64_t           liveEnd      = 0;
        uint64_t           liveCycles   = 0;
        uint64_t           liveChecksum = 0;
        Cpu6502Registers   live         = {};
        Cpu6502Registers   replayed     = {};



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        Reset (machine);

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd      = machine.GetRunner().GetPosition();
        liveCycles   = machine.GetCpu()->GetTotalCycles();
        liveChecksum = ReverseSessionRig::Checksum (machine);
        live         = machine.GetCpu()->GetCpu6502()->GetRegisters();

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition back before the reset");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition forward across the reset");

        replayed = machine.GetCpu()->GetCpu6502()->GetRegisters();

        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"back at the live end");
        Assert::AreEqual<uint64_t> (liveCycles, machine.GetCpu()->GetTotalCycles(), L"at the live run's cycle");
        Assert::AreEqual<Word>     (live.pc, replayed.pc, L"the live run's PC");
        Assert::AreEqual<Byte>     (live.a,  replayed.a,  L"the live run's A");
        Assert::AreEqual<Byte>     (live.x,  replayed.x,  L"the live run's X");
        Assert::AreEqual<Byte>     (live.y,  replayed.y,  L"the live run's Y");
        Assert::AreEqual<Byte>     (live.sp, replayed.sp, L"the live run's stack pointer");
        Assert::AreEqual<Byte>     (live.p,  replayed.p,  L"the live run's flags");
        Assert::AreEqual<uint64_t> (liveChecksum, ReverseSessionRig::Checksum (machine), L"the whole machine as the live run left it");
    }


    //  A file changed outside the emulator and taken up while the machine
    //  runs replaces the disk in the drive. Seeking back across the reload
    //  puts the disk that went out back in the drive, and seeking forward
    //  again takes the reloaded one.
    TEST_METHOD (SeekingBackAcrossAnExternalReloadPutsTheOutgoingDiskBack)
    {
        TestMachine         machine      ("Apple2e");
        ReverseController   controller   (machine);
        DiskImageStore    & store        = machine.GetDiskStore();
        FlushLog            log;
        ReverseResult       result;
        HRESULT             hr           = S_OK;
        int64_t             now          = 0;
        bool                isRewritten  = false;
        uint64_t            before       = 0;
        uint64_t            checksum     = 0;
        uint64_t            outgoing     = 0;
        uint64_t            liveEnd      = 0;
        uint64_t            liveChecksum = 0;



        PrepareRigLoop (machine, log);

        store.SetClock       ([&now] () { return now; });
        store.SetImageReader ([&isRewritten] (const std::string & path, std::vector<Byte> & bytes)
        {
            return isRewritten ? ReadRewrittenImage (path, bytes) : ReadPatternImage (path, bytes);
        });

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        before   = machine.GetRunner().GetPosition();
        checksum = ReverseSessionRig::Checksum (machine);
        outgoing = store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);

        machine.GetRunner().StepOne();

        //  Saved first, so taking up the file is a reload rather than a
        //  conflict with the guest's writes.
        hr = store.GetFlusher().FlushAll();
        AssertSucceeded (hr, L"FlushAll");

        isRewritten = true;

        store.GetChangeMonitor().NoteExternalChange ("C:\\work\\history.nib", ExternalChangeIntent::ReloadInPlace);

        now += MountedImageState::kQuietPeriodMs;

        store.GetChangeMonitor().ApplyPendingReload();

        Assert::AreNotEqual<uint64_t> (outgoing, store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"the changed file was taken up");

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        liveEnd      = machine.GetRunner().GetPosition();
        liveChecksum = ReverseSessionRig::Checksum (machine);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition back before the reload");

        Assert::AreEqual<uint64_t> (outgoing, store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"the disk that went out is back in the drive");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (0).GetDisk() == store.GetImage (6, 0), L"and the drive reads it");
        Assert::AreEqual<uint64_t> (checksum, ReverseSessionRig::Checksum (machine), L"the whole machine as it was before the reload");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition forward across the reload");

        Assert::IsTrue             (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition(), L"back at the live end");
        Assert::AreEqual<uint64_t> (liveChecksum, ReverseSessionRig::Checksum (machine), L"the whole machine as it was at the live end");
    }


    //  The drive's quiet-moment callback takes up a changed file inside an
    //  instruction, after the keyframe at that instruction's start was taken
    //  with the outgoing disk in the drive. While that keyframe is the oldest
    //  one held, seeking back to it must still put the outgoing disk back.
    TEST_METHOD (SeekingBackToTheKeyframeBeforeAReloadInsideAnInstructionPutsTheOutgoingDiskBack)
    {
        static constexpr uint64_t  kLongestInstruction = 7;
        TestMachine                machine     ("Apple2e");
        ReverseController          controller  (machine);
        DiskImageStore           & store       = machine.GetDiskStore();
        FlushLog                   log;
        ReverseResult              result;
        HRESULT                    hr          = S_OK;
        int64_t                    now         = 0;
        bool                       isRewritten = false;
        bool                       hasIdled    = false;
        uint64_t                   sinceIdle   = 0;
        uint64_t                   start       = 0;
        uint64_t                   outgoing    = 0;



        PrepareMotorProgram (machine, log);

        store.SetClock       ([&now] () { return now; });
        store.SetImageReader ([&isRewritten] (const std::string & path, std::vector<Byte> & bytes)
        {
            return isRewritten ? ReadRewrittenImage (path, bytes) : ReadPatternImage (path, bytes);
        });

        //  As the machine builder installs it, noting each time it runs.
        machine.GetRefs().diskController->GetSignals().SetIdleCallback ([&store, &hasIdled] ()
        {
            hasIdled = true;
            store.GetChangeMonitor().ApplyPendingReload();
        });

        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        //  On from one run of the callback to the last instructions before
        //  the next.
        while (!hasIdled)
        {
            machine.GetRunner().StepOne();
        }

        while (sinceIdle + kLongestInstruction < Disk2Signals::kIdleCallbackCycles)
        {
            sinceIdle += machine.GetRunner().StepOne();
        }

        //  Saved first, so taking up the file is a reload rather than a
        //  conflict with the guest's writes.
        hr = store.GetFlusher().FlushAll();
        AssertSucceeded (hr, L"FlushAll");

        isRewritten = true;

        store.GetChangeMonitor().NoteExternalChange ("C:\\work\\history.nib", ExternalChangeIntent::ReloadInPlace);

        now += MountedImageState::kQuietPeriodMs;

        outgoing = store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);
        hasIdled = false;

        //  Recording starts again at each instruction that may be the one
        //  whose tick runs the callback, so the first keyframe is taken at the
        //  start of the instruction that takes up the file.
        while (!hasIdled)
        {
            controller.Stop();

            hr = controller.Start (MakeSettings());
            AssertSucceeded (hr, L"Start");

            start = machine.GetRunner().GetPosition();

            machine.GetRunner().StepOne();
        }

        Assert::AreNotEqual<uint64_t> (outgoing, store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"the instruction's tick took up the changed file");

        //  The next instruction start takes the keyframe after the reload.
        machine.GetRunner().StepOne();

        Assert::AreEqual<uint64_t> (start, controller.GetSeeker().GetOldestPosition(), L"the keyframe from before the reload is the oldest");

        hr = controller.GetSeeker().SeekToPosition (start, result);
        AssertSucceeded (hr, L"SeekToPosition back to the keyframe before the reload");

        Assert::AreEqual<uint64_t> (outgoing, store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"the disk that went out is back in the drive");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (0).GetDisk() == store.GetImage (6, 0), L"and the drive reads it");
    }


    //  An update installed behind live returns to the live end first, so the
    //  deploy flush saves the disk the live run left.
    TEST_METHOD (ADeployBehindLiveSavesTheLiveEndsDisk)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        CpuManager         cpu;
        DeploySave         deploy;
        DeployFlushResult  result;
        std::atomic<int>   goLives    = 0;
        std::vector<Byte>  atLive;
        LiveReturnOutcome  outcome    = LiveReturnOutcome::TimedOut;
        bool               isSaved    = false;
        HRESULT            hr         = S_OK;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        StepFromThePastAfterTheLiveEnd (machine, controller, atLive);

        hr = StartDeployCpu (cpu, machine, controller, deploy, goLives, nullptr);
        AssertSucceeded (hr, L"the CPU thread starts");

        outcome = deploy.RequestLiveReturn (cpu, s_kDeployWaitMs);

        hr = DeploySave::Flush (cpu, machine.GetDiskStore(), s_kDeployWaitMs, result);

        isSaved = DeploySave::IsSavedBehindLive (deploy.GetLastOutcome(), result);

        DeploySave::Resume (cpu, machine.GetDiskStore(), result);
        cpu.Stop();
        machine.ClaimDiskOwnership();

        Assert::IsTrue (outcome == LiveReturnOutcome::ReachedLiveEnd, L"the request returns ReachedLiveEnd");
        AssertSucceeded (hr, L"DeploySave::Flush");
        Assert::AreEqual<size_t> (1, log.count, L"the flush wrote the disk once");
        Assert::IsTrue  (atLive == log.last,     L"as the live run left it");
        Assert::IsFalse (result.wasBehindLive,   L"the machine was live when held");
        Assert::IsFalse (isSaved,                L"so the user is not told it was saved behind live");
    }


    //  When the return to live misses its deadline, the machine is behind
    //  live, and the deploy flush saves the disk at its position. The Go live
    //  queued behind a slow command runs after the hold ends, when its
    //  request no longer waits, so it does not move the machine.
    TEST_METHOD (ADeployWhoseReturnToLiveTimesOutSavesTheDiskWhereItStands)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        CpuManager         cpu;
        DeploySave         deploy;
        DeployFlushResult  result;
        std::atomic<int>   goLives    = 0;
        std::atomic<bool>  isBlocking = false;
        std::vector<Byte>  atLive;
        std::vector<Byte>  afterStep;
        LiveReturnOutcome  outcome    = LiveReturnOutcome::NotBehindLive;
        bool               isSaved    = false;
        bool               isReplay   = false;
        bool               isBehind   = false;
        HRESULT            hr         = S_OK;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        StepFromThePastAfterTheLiveEnd (machine, controller, atLive);

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (afterStep);
        AssertSucceeded (hr, L"Serialize at the machine's position");

        hr = StartDeployCpu (cpu, machine, controller, deploy, goLives, [&]
        {
            auto  deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (s_kDeployWaitMs);

            isBlocking = true;

            while (!cpu.IsDeployHoldRequested() && std::chrono::steady_clock::now() < deadline)
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (s_kDeployPollMs));
            }
        });
        AssertSucceeded (hr, L"the CPU thread starts");

        cpu.PostCommand (IDM_DISK_EJECT2);
        WaitFor ([&] { return isBlocking.load(); });

        outcome = deploy.RequestLiveReturn (cpu, s_kShortDeployWaitMs);

        hr = DeploySave::Flush (cpu, machine.GetDiskStore(), s_kDeployWaitMs, result);

        isSaved = DeploySave::IsSavedBehindLive (deploy.GetLastOutcome(), result);

        DeploySave::Resume (cpu, machine.GetDiskStore(), result);
        WaitFor ([&] { return goLives.load() > 0; });

        cpu.Stop();
        machine.ClaimDiskOwnership();

        isReplay = machine.GetDiskStore().IsReplaying();
        isBehind = controller.GetSpan().IsInHistory();

        Assert::IsTrue  (isBlocking.load(),                     L"the slow command ran");
        Assert::IsTrue  (outcome == LiveReturnOutcome::TimedOut, L"the return to live missed its deadline");
        AssertSucceeded (hr, L"DeploySave::Flush");
        Assert::AreEqual<size_t> (2, log.count,                  L"the seek and then the flush wrote the disk");
        Assert::IsTrue  (afterStep == log.last,                  L"as it was after the step from the past");
        Assert::IsTrue  (result.wasBehindLive,                   L"behind live when held");
        Assert::IsTrue  (result.wasReplaying,                    L"with the replay flag set");
        Assert::IsTrue  (isSaved,                                L"so the user is told");
        Assert::AreEqual (1, goLives.load(),                     L"the queued Go live ran after the hold");
        Assert::IsTrue  (isReplay,                               L"the replay flag is set again");
        Assert::IsTrue  (isBehind,                               L"and the Go live did not move the machine");
    }


    //  The disk in the drive is older than its file, so no save is made and
    //  the update isn't installed.
    TEST_METHOD (AnUpdateThatCannotGoLiveSavesNothing)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        CpuManager         cpu;
        DeploySave         deploy;
        DeployFlushResult  result;
        std::atomic<int>   goLives    = 0;
        std::vector<Byte>  atLive;
        size_t             saves      = 0;
        HRESULT            hr         = S_OK;
        HRESULT            hrSave     = S_OK;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        StepFromThePastAfterTheLiveEnd (machine, controller, atLive);

        cpu.SetCommandGate ([] (WORD id, const std::string &) { return id != IDM_DEPLOY_GO_LIVE; });

        hr = StartDeployCpu (cpu, machine, controller, deploy, goLives, nullptr);
        AssertSucceeded (hr, L"the CPU thread starts");

        saves  = log.count;
        hrSave = deploy.SaveAtLive (cpu, machine.GetDiskStore(), s_kShortDeployWaitMs, result);
        DeploySave::Resume (cpu, machine.GetDiskStore(), result);

        cpu.Stop();
        machine.ClaimDiskOwnership();

        Assert::IsTrue (FAILED (hrSave));
        Assert::IsTrue (saves == log.count);
        Assert::IsTrue (controller.GetSpan().IsInHistory(), L"the machine is where it was");
    }


    //  The zip update installed now, and an update left until Casso closes,
    //  return to the live end and then save through quit: the CPU thread
    //  stops, recording stops, and the exit flush writes the live end's disk.
    TEST_METHOD (AReturnToLiveBeforeQuitSavesTheLiveEndsDisk)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        FlushLog           log;
        CpuManager         cpu;
        DeploySave         deploy;
        std::atomic<int>   goLives    = 0;
        std::vector<Byte>  atLive;
        LiveReturnOutcome  outcome    = LiveReturnOutcome::TimedOut;
        HRESULT            hr         = S_OK;



        PrepareRigLoop (machine, log);

        hr = controller.Start (MakeSettings());
        AssertSucceeded (hr, L"Start");

        StepFromThePastAfterTheLiveEnd (machine, controller, atLive);

        hr = StartDeployCpu (cpu, machine, controller, deploy, goLives, nullptr);
        AssertSucceeded (hr, L"the CPU thread starts");

        outcome = deploy.RequestLiveReturn (cpu, s_kDeployWaitMs);

        cpu.Stop();
        machine.ClaimDiskOwnership();
        controller.Stop();

        hr = machine.GetDiskStore().GetFlusher().FlushAllForShutdown();

        Assert::IsTrue (outcome == LiveReturnOutcome::ReachedLiveEnd, L"the request returns ReachedLiveEnd");
        AssertSucceeded (hr, L"FlushAllForShutdown");
        Assert::AreEqual<size_t> (1, log.count, L"the exit flush wrote the disk once");
        Assert::IsTrue (atLive == log.last,     L"as the live run left it");
    }


private:

    //  Runs the guest until it has written to the disk and on past that,
    //  serializes the disk at the live end into atLive, then seeks back to
    //  where the writes were made and runs one instruction there, so the
    //  store's replay flag is set behind live.
    static void StepFromThePastAfterTheLiveEnd (
        TestMachine        & machine,
        ReverseController  & controller,
        std::vector<Byte>  & atLive)
    {
        HRESULT        hr     = S_OK;
        uint64_t       middle = 0;
        ReverseResult  result;



        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        middle = machine.GetRunner().GetPosition();

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (atLive);
        AssertSucceeded (hr, L"Serialize at the live end");

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition back into history");

        machine.GetRunner().StepOne();

        Assert::IsTrue (controller.GetSpan().IsInHistory(),             L"the step left the machine behind live");
        Assert::IsTrue (machine.GetDiskStore().IsReplaying(), L"with the store's replay flag set");
    }


    //  Starts a CPU thread paused, with no frame work and no service function,
    //  and moves the disk store's token to it, so only its commands run the
    //  machine.
    //  IDM_DEPLOY_GO_LIVE runs as GoLiveForDeploy does, seeking to the live
    //  end in place of the reverse command; IDM_DISK_EJECT2 runs `slow`.
    //  Nothing here asserts, because an Assert off the test thread ends the
    //  test host.
    static HRESULT StartDeployCpu (
        CpuManager                   & cpu,
        TestMachine                  & machine,
        ReverseController            & controller,
        DeploySave                   & deploy,
        std::atomic<int>             & goLives,
        const std::function<void()>  & slow)
    {
        cpu.SetPaused (true);
        cpu.SetDeployHoldHooks ([&machine] { machine.ReleaseDiskOwnership(); },
                                [&machine] { machine.ClaimDiskOwnership(); });

        machine.ReleaseDiskOwnership();

        return cpu.Start ([&machine] { machine.ClaimDiskOwnership(); },
                          [&, slow] (const EmulatorCommand & cmd)
                          {
                              if (cmd.id == IDM_DEPLOY_GO_LIVE)
                              {
                                  GoLiveForTest (controller, deploy, cmd.payload);
                                  goLives++;
                              }
                              else if (cmd.id == IDM_DISK_EJECT2 && slow)
                              {
                                  slow();
                              }
                          },
                          nullptr,
                          [&machine] { machine.ReleaseDiskOwnership(); });
    }


    static void GoLiveForTest (
        ReverseController  & controller,
        DeploySave         & deploy,
        const std::string  & payload)
    {
        uint64_t                       serial  = 0;
        std::optional<ReverseOutcome>  reverse;
        LiveReturnOutcome              outcome = LiveReturnOutcome::NotBehindLive;
        ReverseResult                  result;
        HRESULT                        hr      = S_OK;



        if (DeploySave::TryParseSerial (payload, serial) && deploy.IsAwaited (serial))
        {
            if (controller.GetSpan().IsInHistory())
            {
                hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetLiveEndPosition(), result);

                if (SUCCEEDED (hr))
                {
                    reverse = result.outcome;
                }

                outcome = DeploySave::ToLiveReturnOutcome (reverse, controller.GetSpan().IsInHistory());
            }

            deploy.CompleteLiveReturn (serial, outcome);
        }
    }


    template <typename Predicate>
    static void WaitFor (Predicate isDone)
    {
        auto  deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (s_kDeployWaitMs);



        while (!isDone() && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (s_kDeployPollMs));
        }
    }

    //  The rig's budget rather than the default's 64 MB, which a Debug build
    //  fills at each start of recording: one test starts recording again at
    //  each of a run of instructions.
    static ReverseSettings MakeSettings()
    {
        ReverseSettings  settings;



        settings.keyframes.budgetBytes = ReverseSessionRig::kTestBudgetBytes;

        return settings;
    }


    //  The rig's machine and guest loop, with a nibble image in slot 6 drive
    //  1. Reads of an image file give a patterned nibble image, every write
    //  to the host is counted, and a bay change points the drive at the bay's
    //  disk, as the shell does.
    static void PrepareRigLoop (TestMachine & machine, FlushLog & log)
    {
        DiskImageStore  & store = machine.GetDiskStore();



        ReverseSessionRig::Prepare (machine);

        store.SetImageReader    (ReadPatternImage);
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

        store.SetBayChangeSink ([&machine] (int slot, int drive, BayChange change)
        {
            if (slot == ReverseSessionRig::kDiskSlot && change != BayChange::Restored)
            {
                machine.GetRefs().diskController->SetExternalDisk (drive, machine.GetDiskStore().GetImage (slot, drive));
            }
        });

        Mount (machine, "C:\\work\\history.nib");

        store.SetFlushSink ([&log] (const std::string &, const std::vector<Byte> & bytes)
        {
            log.count++;
            log.last = bytes;
            return S_OK;
        });

        machine.GetRefs().iieSoftSwitches->SetPaddle (0, 0);
    }


    //  The rig's machine with a guest that turns the motor on, waits for it to
    //  spin up, writes sixteen bytes, turns the motor off and counts forever.
    static void PrepareMotorProgram (TestMachine & machine, FlushLog & log)
    {
        static constexpr Byte  kProgram[] =
        {
            0xAD, 0xE9, 0xC0,       // 0800  LDA $C0E9    motor on
            0xAD, 0xEA, 0xC0,       // 0803  LDA $C0EA    drive 1
            0xA2, 0x00,             // 0806  LDX #$00
            0xCA,                   // 0808  DEX
            0xD0, 0xFD,             // 0809  BNE $0808    spin up
            0x20, 0x00, 0x09,       // 080B  JSR $0900    write
            0xAD, 0xE8, 0xC0,       // 080E  LDA $C0E8    motor off
            0xEE, 0x04, 0x03,       // 0811  INC $0304
            0x4C, 0x11, 0x08,       // 0814  JMP $0811
        };
        size_t  i = 0;



        PrepareRigLoop (machine, log);

        for (i = 0; i < sizeof (kProgram); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (ReverseSessionRig::kProgramStart + i), kProgram[i]);
        }
    }


    static HRESULT ReadPatternImage (const std::string &, std::vector<Byte> & bytes)
    {
        size_t  i = 0;



        bytes.assign (NibbleImageCodec::kNibImageSize, 0);

        for (i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> ((i * s_kNibPattern) | s_kHighBit);
        }

        return S_OK;
    }


    //  The image file after another program has rewritten it.
    static HRESULT ReadRewrittenImage (
        const std::string  & path,
        std::vector<Byte>  & bytes)
    {
        HRESULT  hr = ReadPatternImage (path, bytes);



        std::reverse (bytes.begin(), bytes.end());

        return hr;
    }


    //  Mounts an image in slot 6 drive 1 as the CPU thread does: journaled
    //  first, then mounted.
    static void Mount (TestMachine & machine, const std::string & path)
    {
        HRESULT  hr = S_OK;



        machine.GetHostInput().Record (InputKind::DiskMount, 0, 0, path);

        hr = machine.GetDiskStore().Mount (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive, path);
        AssertSucceeded (hr, L"Mount");
    }


    //  Puts a patterned nibble image with no file behind it in slot 6 drive
    //  1 and points the drive at it. A write that goes around the store then
    //  has nowhere to go, but it still clears the dirty bit.
    static void MountWithoutFile (TestMachine & machine)
    {
        DiskImageStore     & store = machine.GetDiskStore();
        std::vector<Byte>    bytes;
        HRESULT              hr    = S_OK;



        hr = ReadPatternImage ({}, bytes);
        AssertSucceeded (hr, L"ReadPatternImage");

        hr = store.MountFromBytes (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive, {}, DiskFormat::Nib, bytes);
        AssertSucceeded (hr, L"MountFromBytes");

        machine.GetRefs().diskController->SetExternalDisk (ReverseSessionRig::kDiskDrive, store.GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive));
    }


    //  Ejects slot 6 drive 1 as the CPU thread does.
    static void Eject (TestMachine & machine)
    {
        machine.GetHostInput().Record (InputKind::DiskEject, 0, 0, {});
        machine.GetDiskStore().Eject (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);
    }


    //  Protects slot 6 drive 1 as the CPU thread does: journaled first, then
    //  the store's protect, which saves the disk.
    static HRESULT ProtectDrive (TestMachine & machine)
    {
        machine.GetHostInput().Record (InputKind::DriveWriteProtect, ReverseSessionRig::kDiskDrive, 1, {});

        return machine.GetDiskStore().SetUserWriteProtect (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive, true);
    }


    //  Resets the machine as the CPU thread does: journaled first, then the
    //  slot 6 disk read back from its file, then the reset itself.
    static void Reset (TestMachine & machine)
    {
        HRESULT  hr = S_OK;



        machine.GetHostInput().Record (InputKind::Reset, 0, 0, {});

        hr = machine.GetDiskStore().Mount (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive, "C:\\work\\history.nib");
        AssertSucceeded (hr, L"Mount, reading the disk back");

        machine.SoftReset();
    }


    //  Runs the guest until it has written to the disk and on past that, then
    //  seeks back to where the writes were made and runs one instruction there,
    //  as the debugger's step or the emulator running on from the past does.
    static void StepFromThePast (
        TestMachine        & machine,
        ReverseController  & controller)
    {
        HRESULT        hr     = S_OK;
        uint64_t       middle = 0;
        ReverseResult  result;



        machine.GetRunner().RunCycles (s_kDiskWarmupCycles);

        middle = machine.GetRunner().GetPosition();

        machine.GetRunner().RunCycles (s_kDiskAfterCycles);

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition back into history");

        machine.GetRunner().StepOne();

        Assert::IsTrue (controller.GetSpan().IsInHistory(), L"the step left the machine behind live");
        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the disk holds the guest's writes");
    }


    static void RunUntilPc (TestMachine & machine, Word pc)
    {
        static constexpr size_t  kMaxSteps = 200000;
        size_t                   steps     = 0;



        machine.GetRunner().StepOne();

        while (machine.GetCpu()->GetPC() != pc && steps < kMaxSteps)
        {
            machine.GetRunner().StepOne();
            steps++;
        }

        Assert::AreEqual<Word> (pc, machine.GetCpu()->GetPC(), L"the guest reached the address");
    }


    static std::vector<std::vector<Byte>> CopyTracks (TestMachine & machine)
    {
        DiskImage                       * image  = machine.GetDiskStore().GetImage (6, 0);
        std::vector<std::vector<Byte>>    tracks;
        int                               track  = 0;



        Assert::IsNotNull (image, L"a disk is mounted");

        for (track = 0; track < image->GetTrackCount(); track++)
        {
            tracks.push_back (image->GetTrackBits (track));
        }

        return tracks;
    }
};
