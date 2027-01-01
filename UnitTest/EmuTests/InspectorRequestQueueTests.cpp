#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DeferredDiskIoQueue.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/WozMetadata.h"
#include "Shell/InspectorRequestQueue.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueueTests
//
//  Copy requests from the inspector window to the emulation thread
//  (contracts/emulation-thread.md): answered in order at Drain, a reply for
//  each, DiskChanged when the drive has another disk, and one wake-up per
//  Drain that answered something.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorRequestQueueTests)
{
public:

    class FakeSource : public IInspectorDiskSource
    {
    public:
        DiskImage  image;
        uint64_t   mediaId  = 42;
        bool       hasDisk  = true;

        const DiskImage * GetImage (int drive, InspectorDiskIdentity & outIdentity) override
        {
            outIdentity.mediaId  = mediaId;
            outIdentity.fileName = "fake.dsk";

            return (hasDisk && drive == 0) ? &image : nullptr;
        }
    };



    static void MakeSource (FakeSource & source)
    {
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0x11);



        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, source.image));
    }



    TEST_METHOD (EachRequestGetsItsReplyAtDrain)
    {
        FakeSource              source;
        InspectorRequestQueue   queue;
        vector<InspectorReply>  replies;
        int                     notified = 0;
        uint64_t                first    = 0;
        uint64_t                second   = 0;



        MakeSource (source);
        queue.SetNotify ([&notified] () { notified++; });

        first  = queue.Post ({ InspectorRequestKind::CopyDisk, 0, 0, {}, -1 });
        second = queue.Post ({ InspectorRequestKind::CopyTracks, 0, 42, { 3, 4 }, -1 });

        queue.TakeReplies (replies);
        Assert::IsTrue (replies.empty(), L"nothing is answered before Drain");
        Assert::IsTrue (queue.HasRequests());

        queue.Drain (source);
        queue.TakeReplies (replies);

        Assert::AreEqual (1, notified);
        Assert::AreEqual (static_cast<size_t> (2), replies.size());
        Assert::AreEqual (first, replies[0].requestId);
        Assert::IsNotNull (replies[0].disk.get());
        Assert::AreEqual (42ull, replies[0].disk->mediaId);
        Assert::AreEqual (second, replies[1].requestId);
        Assert::AreEqual (static_cast<size_t> (2), replies[1].tracks.size());
        Assert::AreEqual (3, replies[1].tracks[0]->slot);
        Assert::IsNotNull (replies[1].layout.get());
        Assert::AreEqual (source.image.GetTrackCount(), replies[1].layout->trackCount);
        Assert::IsFalse (queue.HasRequests());
    }



    TEST_METHOD (AsInsertedGivesTheBytesTheDiskWentInWith)
    {
        FakeSource              source;
        InspectorRequestQueue   queue;
        vector<InspectorReply>  replies;
        vector<Byte>            sectors (NibbleFormat::kImageByteSize, 0x22);



        source.image.LoadFromBytes (DiskFormat::Dsk, sectors, "fake.dsk");
        source.image.ClearDirty();

        queue.Post ({ InspectorRequestKind::CopyAsInserted, 0, 0, {}, -1 });
        queue.Drain (source);
        queue.TakeReplies (replies);

        Assert::IsNotNull (replies[0].sourceBytes.get());
        Assert::IsTrue (*replies[0].sourceBytes == sectors, L"the bytes as loaded, a save notwithstanding");
        Assert::AreEqual (std::string ("fake.dsk"), replies[0].fileName);
        Assert::IsNull (replies[0].disk.get(), L"no copy of the disk now");
    }



    //  FR-117: the comparison is with the disk as it went in, after any number
    //  of saves, and a reload starts it over with the file's new bytes.
    TEST_METHOD (AsInsertedGivesTheBytesTheDiskWentInWithAfterSaves)
    {
        FakeSource              source;
        InspectorRequestQueue   queue;
        vector<InspectorReply>  replies;
        vector<Byte>            inserted (NibbleFormat::kImageByteSize, 0x22);
        vector<Byte>            saved    (NibbleFormat::kImageByteSize, 0x33);
        vector<Byte>            again    (NibbleFormat::kImageByteSize, 0x44);
        vector<Byte>            reloaded (NibbleFormat::kImageByteSize, 0x55);



        source.image.LoadFromBytes (DiskFormat::Dsk, inserted, "fake.dsk");
        source.image.MarkSaved (saved);
        queue.Post ({ InspectorRequestKind::CopyAsInserted, 0, 0, {}, -1 });
        queue.Drain (source);

        source.image.MarkSaved (again);
        queue.Post ({ InspectorRequestKind::CopyAsInserted, 0, 0, {}, -1 });
        queue.Drain (source);

        source.image.LoadFromBytes (DiskFormat::Dsk, reloaded, "fake.dsk");
        queue.Post ({ InspectorRequestKind::CopyAsInserted, 0, 0, {}, -1 });
        queue.Drain (source);

        queue.TakeReplies (replies);

        Assert::AreEqual (static_cast<size_t> (3), replies.size());
        Assert::IsTrue (*replies[0].sourceBytes == inserted, L"the bytes as inserted after one save");
        Assert::IsTrue (*replies[1].sourceBytes == inserted, L"the bytes as inserted after two saves");
        Assert::IsTrue (*replies[2].sourceBytes == reloaded, L"the file's bytes after a reload");
    }



    TEST_METHOD (AnotherDiskOrNoDiskDoesNothing)    {
        FakeSource              source;
        InspectorRequestQueue   queue;
        vector<InspectorReply>  replies;



        MakeSource (source);

        queue.Post ({ InspectorRequestKind::CopyDisk, 0, 41, {}, -1 });
        queue.Post ({ InspectorRequestKind::CopyDisk, 1, 0, {}, -1 });
        queue.Drain (source);
        queue.TakeReplies (replies);

        Assert::IsTrue (replies[0].status == InspectorReplyStatus::DiskChanged);
        Assert::IsNull (replies[0].disk.get());
        Assert::IsTrue (replies[1].status == InspectorReplyStatus::NoDisk);
    }



    TEST_METHOD (ExportCopiesTheRecordAQuarterTrackPlays)
    {
        FakeSource              source;
        InspectorRequestQueue   queue;
        vector<InspectorReply>  replies;



        MakeSource (source);

        queue.Post ({ InspectorRequestKind::Export, 0, 42, {}, 4 * 7 });
        queue.Drain (source);
        queue.TakeReplies (replies);

        Assert::AreEqual (static_cast<size_t> (1), replies[0].tracks.size());
        Assert::AreEqual (source.image.ResolveQuarterTrack (4 * 7), replies[0].tracks[0]->slot);
    }


    //  A source that can change its disk, with the drive's motion, the save's
    //  result and the machine's pause state set by the test.
    class EditSource : public FakeSource
    {
    public:
        InspectorDriveMotion              motion;
        InspectorSaveResult               saveResult   { S_OK, "fake.dsk", false, L"" };
        int                               saves        = 0;
        int                               edits        = 0;
        vector<bool>                      pauses;
        size_t                            pausesAtSave = 0;
        std::shared_ptr<const TrackCopy>  atSave;

        DiskImage *           GetImageForEdit  (int drive) override         { return (hasDisk && drive == 0) ? &image : nullptr; }
        InspectorDriveMotion  GetMotion        (int drive) override         { (void) drive; return motion; }
        void                  SetMachinePaused (bool isPaused) override     { pauses.push_back (isPaused); }
        void                  OnDiskEdited     () override                  { edits++; }

        //  The record as the save finds it, and how many times the machine was
        //  run or paused before it.
        InspectorSaveResult   SaveDrive        (int drive) override
        {
            (void) drive;

            saves++;
            pausesAtSave = pauses.size();
            atSave       = TrackCopy::MakeFromImage (image, image.ResolveWholeTrack (3));

            return saveResult;
        }
    };



    //  An apply of sector 5 of track 3, all $A5.
    static InspectorRequest MakeApply (const DiskImage & image, ApplyMode mode)
    {
        InspectorRequest  request;
        SectorWrite       write;



        write.track  = 3;
        write.slot   = image.ResolveWholeTrack (3);
        write.sector = 5;
        write.bytes.fill (0xA5);

        request.kind           = InspectorRequestKind::Apply;
        request.drive          = 0;
        request.mediaId        = 42;
        request.applyKind      = ApplyKind::Apply;
        request.applyMode      = mode;
        request.writes         = { write };
        request.expectedCounts = { { write.slot, 0 } };

        return request;
    }



    static InspectorReply DrainOne (InspectorRequestQueue & queue, EditSource & source)
    {
        vector<InspectorReply>  replies;



        queue.Drain (source);
        queue.TakeReplies (replies);
        Assert::AreEqual (static_cast<size_t> (1), replies.size());

        return replies[0];
    }



    TEST_METHOD (AnApplyWritesSavesAndAnUndoPutsTheRecordBack)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorReply         reply;
        InspectorRequest       undo;
        int                    slot = 0;



        MakeSource (source);
        slot = source.image.ResolveWholeTrack (3);

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        reply = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::Applied, reply.reason.c_str());
        Assert::AreEqual (1, source.saves);
        Assert::AreEqual (static_cast<size_t> (1), reply.before.size());
        Assert::AreEqual (static_cast<size_t> (1), reply.after.size());
        Assert::IsTrue   (reply.before[0]->bits != reply.after[0]->bits);
        Assert::IsTrue   (TrackCopy::MakeFromImage (source.image, slot)->bits == reply.after[0]->bits);
        Assert::AreEqual (0ull, reply.countsAfter[0].guestWriteCount, L"an edit is not a guest write");

        undo                = MakeApply (source.image, ApplyMode::WaitForStop);
        undo.applyKind      = ApplyKind::Undo;
        undo.writes.clear();
        undo.restore        = reply.before;
        queue.Post (undo);
        reply = DrainOne (queue, source);

        Assert::IsTrue (reply.applyOutcome == ApplyOutcome::Applied, reply.reason.c_str());
        Assert::IsTrue (TrackCopy::MakeFromImage (source.image, slot)->bits == reply.after[0]->bits);
        Assert::AreEqual (2, source.saves);
        Assert::AreEqual (2, source.edits, L"the edit and the undo are both in the history");
    }



    TEST_METHOD (AStampIsAnEditOfTheDisk)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorRequest       request;
        InspectorReply         reply;



        MakeSource (source);

        request.kind    = InspectorRequestKind::Stamp;
        request.mediaId = 42;
        request.stamp   = std::make_shared<FormatStamp>();

        queue.Post (request);
        reply = DrainOne (queue, source);
        Assert::IsTrue   (reply.reason.empty(), reply.reason.c_str());
        Assert::AreEqual (1, source.edits);

        source.saveResult = { E_ACCESSDENIED, "fake.dsk", false, L"Access is denied." };
        queue.Post (request);
        reply = DrainOne (queue, source);
        Assert::IsFalse  (reply.reason.empty());
        Assert::AreEqual (1, source.edits, L"the stamp that wasn't saved is not one");
    }



    TEST_METHOD (AFailedSaveRestoresTheRecordAndAppliesNothing)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  before;



        MakeSource (source);
        before            = TrackCopy::MakeFromImage (source.image, source.image.ResolveWholeTrack (3));
        source.saveResult = { E_ACCESSDENIED, "fake.dsk", false, L"Access is denied." };

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        reply = DrainOne (queue, source);

        Assert::IsTrue (reply.applyOutcome == ApplyOutcome::NotApplied);
        Assert::IsTrue (reply.reason.starts_with (L"Not saved: the file could not be written"), reply.reason.c_str());
        Assert::IsTrue (TrackCopy::MakeFromImage (source.image, before->slot)->bits == before->bits, L"the drive has the record as it was");
        Assert::AreEqual (0, source.edits);
    }



    TEST_METHOD (AnApplyWaitsForTheDriveToStop)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        vector<InspectorReply> replies;



        MakeSource (source);
        source.motion.isTurning = true;

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);
        Assert::IsTrue (queue.HasWaiting());

        queue.Drain (source);
        queue.TakeReplies (replies);
        Assert::IsTrue (replies.empty(), L"still turning, still waiting");
        Assert::AreEqual (0, source.saves);

        source.motion.isTurning = false;
        Assert::IsTrue  (DrainOne (queue, source).applyOutcome == ApplyOutcome::Applied);
        Assert::IsFalse (queue.HasWaiting());
    }



    TEST_METHOD (PauseAndApplyWaitsUntilTheHeadIsOutsideTheField)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorRequest       request;
        int                    slot = 0;



        MakeSource (source);
        slot                    = source.image.ResolveWholeTrack (3);
        request                 = MakeApply (source.image, ApplyMode::PauseAtSafePoint);
        request.spans           = { { slot, 0.2, 0.3 } };
        source.motion.isTurning = true;
        source.motion.slot      = slot;
        source.motion.angle     = 0.25;

        queue.Post (request);
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting, L"the head is over the field");

        source.motion.angle = 0.6;
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Applied);
        Assert::IsTrue (source.pauses.empty(), L"the machine runs on");
    }



    TEST_METHOD (RunToASafePointRunsThePausedMachineAndPausesItAfter)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorRequest       request;
        int                    slot = 0;



        MakeSource (source);
        slot                    = source.image.ResolveWholeTrack (3);
        request                 = MakeApply (source.image, ApplyMode::RunToSafePointStayPaused);
        request.spans           = { { slot, 0.2, 0.3 } };
        source.motion.isTurning = true;
        source.motion.isPaused  = true;
        source.motion.slot      = slot;
        source.motion.angle     = 0.25;

        queue.Post (request);
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);
        Assert::IsTrue (source.pauses == vector<bool> { false }, L"run to reach the safe point");

        source.motion.isPaused = false;
        source.motion.angle    = 0.9;
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Applied);
        Assert::IsTrue (source.pauses == (vector<bool> { false, true }), L"and paused again after");
    }



    TEST_METHOD (AGuestWriteEndingAWaitPausesAMachineRunUntilTheSafePoint)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorRequest       request;
        int                    slot = 0;



        MakeSource (source);
        slot                    = source.image.ResolveWholeTrack (3);
        request                 = MakeApply (source.image, ApplyMode::RunToSafePointStayPaused);
        request.spans           = { { slot, 0.2, 0.3 } };
        source.motion.isTurning = true;
        source.motion.isPaused  = true;
        source.motion.slot      = slot;
        source.motion.angle     = 0.25;

        queue.Post (request);
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);
        Assert::IsTrue (source.pauses == vector<bool> { false }, L"run until the safe point");

        source.image.CountGuestWrite (slot);
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::WaitEnded);
        Assert::IsTrue (source.pauses == (vector<bool> { false, true }), L"paused again, as after a cancel");
    }



    TEST_METHOD (AGuestWriteEndsTheWaitAndCancelEndsItToo)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorRequest       request;
        InspectorRequest       cancel;



        MakeSource (source);
        source.motion.isTurning = true;

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);

        source.image.CountGuestWrite (source.image.ResolveWholeTrack (3));
        Assert::IsTrue  (DrainOne (queue, source).applyOutcome == ApplyOutcome::WaitEnded);
        Assert::IsFalse (queue.HasWaiting());

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::WaitEnded, L"the request's counts are older than the guest's write");

        //  A wait with the current counts, ended by Cancel.
        request                                   = MakeApply (source.image, ApplyMode::WaitForStop);
        request.expectedCounts[0].guestWriteCount = 1;
        cancel.kind                               = InspectorRequestKind::CancelApply;

        queue.Post (request);
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);
        queue.Post (cancel);
        Assert::IsTrue   (DrainOne (queue, source).applyOutcome == ApplyOutcome::Cancelled);
        Assert::IsFalse  (queue.HasWaiting());
        Assert::AreEqual (0, source.saves);
    }



    TEST_METHOD (AWriteProtectedDiskIsNotChanged)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorReply         reply;



        MakeSource (source);
        source.image.SetUserWriteProtected (true);

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        reply = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::NotApplied);
        Assert::AreEqual (0, source.saves);
    }


    TEST_METHOD (ASavedCopyHasTheEditsAndTheDriveDiskHasNot)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorRequest                  request;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  before;
        vector<Byte>                      run (DiskFieldFormat::kSectorBytes, 0xA5);



        MakeSource (source);
        before       = TrackCopy::MakeFromImage (source.image, source.image.ResolveWholeTrack (3));
        request      = MakeApply (source.image, ApplyMode::WaitForStop);
        request.kind = InspectorRequestKind::SaveCopy;

        queue.Post (request);
        reply = DrainOne (queue, source);

        Assert::IsNotNull (reply.sourceBytes.get(), reply.reason.c_str());
        Assert::AreEqual  (static_cast<size_t> (NibbleFormat::kImageByteSize), reply.sourceBytes->size());
        Assert::IsTrue    (std::search (reply.sourceBytes->begin(), reply.sourceBytes->end(), run.begin(), run.end()) != reply.sourceBytes->end(), L"the copy has the sector's new bytes");
        Assert::IsTrue    (TrackCopy::MakeFromImage (source.image, before->slot)->bits == before->bits, L"the drive's disk is unchanged");
        Assert::IsFalse   (source.image.IsDirty());
        Assert::AreEqual  (0, source.saves);
    }



    TEST_METHOD (AnApplyChangesAndSavesTheRecordInOnePassWithTheMachinePausedAfterward)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  before;



        MakeSource (source);
        before                 = TrackCopy::MakeFromImage (source.image, source.image.ResolveWholeTrack (3));
        source.motion.isPaused = true;

        queue.Post (MakeApply (source.image, ApplyMode::RunToSafePointStayPaused));
        reply = DrainOne (queue, source);

        Assert::IsTrue    (reply.applyOutcome == ApplyOutcome::Applied, reply.reason.c_str());
        Assert::AreEqual  (1, source.saves);
        Assert::IsTrue    (source.atSave->bits != before->bits, L"the record has the edit when it is saved");
        Assert::AreEqual  (static_cast<size_t> (0), source.pausesAtSave, L"the machine was not run or paused between the change and the save");
        Assert::IsTrue    (source.pauses == vector<bool> { true }, L"and it is paused after the save");
    }



    TEST_METHOD (AFailedSaveRollsTheRecordBackAndPausesTheMachineAfterward)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorRequest                  request;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  before;
        int                               slot = 0;



        MakeSource (source);
        slot                    = source.image.ResolveWholeTrack (3);
        before                  = TrackCopy::MakeFromImage (source.image, slot);
        request                 = MakeApply (source.image, ApplyMode::RunToSafePointStayPaused);
        request.spans           = { { slot, 0.2, 0.3 } };
        source.motion.isTurning = true;
        source.motion.isPaused  = true;
        source.motion.slot      = slot;
        source.motion.angle     = 0.25;
        source.saveResult       = { E_ACCESSDENIED, "fake.dsk", false, L"Access is denied." };

        queue.Post (request);
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);

        source.motion.isPaused = false;
        source.motion.angle    = 0.9;
        reply                  = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::NotApplied);
        Assert::IsTrue   (source.atSave->bits != before->bits, L"the record had the edit when the save was attempted");
        Assert::IsTrue   (TrackCopy::MakeFromImage (source.image, slot)->bits == before->bits, L"the record is back as it was");
        Assert::IsTrue   (source.pauses == (vector<bool> { false, true }), L"the machine is paused after the rollback");
        Assert::AreEqual (static_cast<size_t> (1), source.pausesAtSave, L"the machine was not run or paused between the change and the save");
    }



    TEST_METHOD (AFailedSaveReportsTheReasonAndNoAppliedRecords)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorReply         reply;



        MakeSource (source);
        source.saveResult = { E_ACCESSDENIED, "fake.dsk", false, L"Access is denied." };

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        reply = DrainOne (queue, source);

        Assert::AreEqual (std::wstring (L"Not saved: the file could not be written. Access is denied."), reply.reason);
        Assert::IsTrue   (reply.after.empty(), L"no record is reported as applied");
        Assert::IsTrue   (reply.countsAfter.empty());
        Assert::IsTrue   (reply.savedPath.empty());
        Assert::AreEqual (static_cast<size_t> (1), reply.before.size(), L"the reply has the record as it was");
    }



    TEST_METHOD (AWriteThatCannotBeMadeChangesNothingAndSavesNothing)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorRequest                  request;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  before;
        constexpr Byte                    kNoSuchSector = 99;



        MakeSource (source);
        before                   = TrackCopy::MakeFromImage (source.image, source.image.ResolveWholeTrack (3));
        request                  = MakeApply (source.image, ApplyMode::WaitForStop);
        request.writes[0].sector = kNoSuchSector;

        queue.Post (request);
        reply = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::NotApplied);
        Assert::IsTrue   (reply.reason.starts_with (L"Not saved: "), reply.reason.c_str());
        Assert::IsFalse  (reply.writeErrors.empty());
        Assert::AreEqual (0, source.saves);
        Assert::IsTrue   (TrackCopy::MakeFromImage (source.image, before->slot)->bits == before->bits, L"the record is as it was");
    }



    TEST_METHOD (ASaveToAPreservedCopyCountsAsAppliedToTheCopy)
    {
        EditSource             source;
        InspectorRequestQueue  queue;
        InspectorReply         reply;



        MakeSource (source);
        source.saveResult = { S_OK, "fake (preserved).dsk", true, L"" };

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        reply = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::AppliedToPreservedCopy, reply.reason.c_str());
        Assert::AreEqual (std::string ("fake (preserved).dsk"), reply.savedPath);
        Assert::AreEqual (static_cast<size_t> (1), reply.after.size());
        Assert::AreEqual (static_cast<size_t> (1), reply.countsAfter.size(), L"the counts for the history are against the copy");
        Assert::AreEqual (1, source.saves);
    }



    TEST_METHOD (RedoPutsTheAppliedRecordBackBitForBit)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorReply                    applied;
        InspectorReply                    undone;
        InspectorReply                    redone;
        InspectorRequest                  request;
        std::shared_ptr<const TrackCopy>  before;
        std::shared_ptr<const TrackCopy>  now;
        int                               slot = 0;



        MakeSource (source);
        slot   = source.image.ResolveWholeTrack (3);
        before = TrackCopy::MakeFromImage (source.image, slot);

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        applied = DrainOne (queue, source);
        Assert::IsTrue (applied.applyOutcome == ApplyOutcome::Applied, applied.reason.c_str());

        request           = MakeApply (source.image, ApplyMode::WaitForStop);
        request.applyKind = ApplyKind::Undo;
        request.writes.clear();
        request.restore   = applied.before;
        queue.Post (request);
        undone = DrainOne (queue, source);

        now = TrackCopy::MakeFromImage (source.image, slot);
        Assert::IsTrue (undone.applyOutcome == ApplyOutcome::Applied, undone.reason.c_str());
        Assert::IsTrue (now->bits == before->bits && now->bitCount == before->bitCount, L"the undo restores every bit");

        request                = MakeApply (source.image, ApplyMode::WaitForStop);
        request.applyKind      = ApplyKind::Redo;
        request.writes.clear();
        request.restore        = applied.after;
        request.expectedCounts = undone.countsAfter;
        queue.Post (request);
        redone = DrainOne (queue, source);

        now = TrackCopy::MakeFromImage (source.image, slot);
        Assert::IsTrue   (redone.applyOutcome == ApplyOutcome::Applied, redone.reason.c_str());
        Assert::IsTrue   (now->bits == applied.after[0]->bits && now->bitCount == applied.after[0]->bitCount, L"the redo restores every bit of the applied record");
        Assert::AreEqual (3, source.saves, L"each of the three saves the disk");
    }



    TEST_METHOD (AnUndoOrRedoAfterAGuestWriteIsNotAppliedWithTheReason)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorReply                    applied;
        InspectorReply                    reply;
        InspectorRequest                  request;
        std::shared_ptr<const TrackCopy>  atGuestWrite;
        int                               slot = 0;



        MakeSource (source);
        slot = source.image.ResolveWholeTrack (3);

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        applied = DrainOne (queue, source);
        Assert::IsTrue (applied.applyOutcome == ApplyOutcome::Applied, applied.reason.c_str());

        source.image.CountGuestWrite (slot);
        atGuestWrite = TrackCopy::MakeFromImage (source.image, slot);

        request                = MakeApply (source.image, ApplyMode::WaitForStop);
        request.applyKind      = ApplyKind::Undo;
        request.writes.clear();
        request.restore        = applied.before;
        request.expectedCounts = applied.countsAfter;
        queue.Post (request);
        reply = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::NotApplied, L"an undo does not wait");
        Assert::IsTrue   (reply.reason.starts_with (L"The guest wrote to a track"), reply.reason.c_str());

        request.applyKind      = ApplyKind::Redo;
        request.restore        = applied.after;
        queue.Post (request);
        reply = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::NotApplied, L"a redo does not wait");
        Assert::IsTrue   (reply.reason.starts_with (L"The guest wrote to a track"), reply.reason.c_str());
        Assert::IsTrue   (TrackCopy::MakeFromImage (source.image, slot)->bits == atGuestWrite->bits, L"the record is as the guest left it");
        Assert::AreEqual (1, source.saves, L"only the first apply is saved");
    }



    TEST_METHOD (AGuestWriteEndsTheWaitWithTheReasonAndChangesNothing)
    {
        EditSource                        source;
        InspectorRequestQueue             queue;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  atGuestWrite;
        int                               slot = 0;



        MakeSource (source);
        slot                    = source.image.ResolveWholeTrack (3);
        source.motion.isTurning = true;

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        Assert::IsTrue (DrainOne (queue, source).applyOutcome == ApplyOutcome::Waiting);

        source.image.CountGuestWrite (slot);

        atGuestWrite            = TrackCopy::MakeFromImage (source.image, slot);
        source.motion.isTurning = false;
        reply                   = DrainOne (queue, source);

        Assert::IsTrue   (reply.applyOutcome == ApplyOutcome::WaitEnded, L"the drive stopped, but the guest wrote first");
        Assert::IsTrue   (reply.reason.starts_with (L"The guest wrote to a track"), reply.reason.c_str());
        Assert::IsTrue   (reply.after.empty());
        Assert::AreEqual (0, source.saves);
        Assert::IsTrue   (TrackCopy::MakeFromImage (source.image, slot)->bits == atGuestWrite->bits);
    }


    //  A drive of a real store. Its image is freed when another disk goes in.
    class StoreSource : public IInspectorDiskSource
    {
    public:
        static constexpr int  kSlot = 6;

        DiskImageStore  store;

        const DiskImage * GetImage (int drive, InspectorDiskIdentity & outIdentity) override
        {
            outIdentity.mediaId = store.GetViewerMediaId (kSlot, drive);

            return store.GetImage (kSlot, drive);
        }

        DiskImage * GetImageForEdit (int drive) override
        {
            return store.GetImage (kSlot, drive);
        }

        InspectorSaveResult SaveDrive (int drive) override
        {
            return { store.GetFlusher().Flush (kSlot, drive), "a.dsk", false, L"" };
        }
    };



    //  An insert is reading its file when an edit of the drive's disk is
    //  applied. The insert ends while the edit's save is waited for, and the
    //  edited disk is freed.
    TEST_METHOD (AnApplyDuringAnInsertHasTheEditedDisksRecords)
    {
        StoreSource             source;
        DeferredDiskIoQueue     io;
        InspectorRequestQueue   queue;
        InspectorRequest        request;
        vector<InspectorReply>  replies;
        vector<Byte>            first  (NibbleFormat::kImageByteSize, 0x11);
        vector<Byte>            second (NibbleFormat::kImageByteSize, 0x22);
        vector<Byte>            saved;
        vector<Byte>            run    (DiskFieldFormat::kSectorBytes, 0xA5);



        source.store.SetImageReader    ([&second] (const std::string &, vector<Byte> & bytes) { bytes = second; return S_OK; });
        source.store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        source.store.SetFlushSink      ([&saved] (const std::string &, const vector<Byte> & bytes) { saved = bytes; return S_OK; });

        AssertSucceeded (source.store.MountFromBytes (StoreSource::kSlot, 0, "a.dsk", DiskFormat::Dsk, first));
        source.store.SetIoQueue (&io);

        source.store.Mount (StoreSource::kSlot, 0, "C:\\work\\b.dsk", [] (HRESULT, const MountDiagnosis &) {});

        request         = MakeApply (*source.store.GetImage (StoreSource::kSlot, 0), ApplyMode::WaitForStop);
        request.mediaId = source.store.GetViewerMediaId (StoreSource::kSlot, 0);
        queue.Post (request);
        queue.Drain (source);
        queue.TakeReplies (replies);

        Assert::AreEqual (static_cast<size_t> (1), replies.size());
        Assert::IsTrue   (replies[0].applyOutcome == ApplyOutcome::Applied, replies[0].reason.c_str());
        Assert::IsTrue   (std::search (saved.begin(), saved.end(), run.begin(), run.end()) != saved.end(), L"the file has the edit");
        Assert::IsTrue   (source.store.GetSourcePath (StoreSource::kSlot, 0).ends_with ("b.dsk"), L"the insert ended during the save");
        Assert::AreEqual (static_cast<size_t> (1), replies[0].after.size());
        Assert::IsTrue   (replies[0].after[0]->bits != replies[0].before[0]->bits, L"the record after the edit is the edited disk's");
        Assert::IsTrue   (replies[0].after[0]->bits != TrackCopy::MakeFromImage (*source.store.GetImage (StoreSource::kSlot, 0), replies[0].after[0]->slot)->bits, L"and not the new disk's");

        source.store.SetIoQueue (nullptr);
    }



    //  A source whose disk is reloaded with other contents during a save.
    class ReloadSource : public EditSource
    {
    public:
        DiskImage  reloaded;

        InspectorSaveResult  SaveDrive (int drive) override
        {
            InspectorSaveResult  result = EditSource::SaveDrive (drive);



            image = reloaded;
            mediaId++;

            return result;
        }
    };



    TEST_METHOD (AFailedSaveChangesNothingOnADiskReloadedMeanwhile)
    {
        ReloadSource                      source;
        InspectorRequestQueue             queue;
        InspectorReply                    reply;
        std::shared_ptr<const TrackCopy>  reloaded;
        vector<Byte>                      other (NibbleFormat::kImageByteSize, 0x22);
        int                               slot  = 0;



        MakeSource (source);
        AssertSucceeded (Nibblizer::NibblizeDsk (other, source.reloaded));

        slot              = source.image.ResolveWholeTrack (3);
        reloaded          = TrackCopy::MakeFromImage (source.reloaded, slot);
        source.saveResult = { E_ACCESSDENIED, "fake.dsk", false, L"Access is denied." };

        queue.Post (MakeApply (source.image, ApplyMode::WaitForStop));
        reply = DrainOne (queue, source);

        Assert::IsTrue (reply.applyOutcome == ApplyOutcome::NotApplied);
        Assert::IsTrue (TrackCopy::MakeFromImage (source.image, slot)->bits == reloaded->bits, L"the reloaded disk has its record");
    }



    TEST_METHOD (AFailedStampChangesNothingOnADiskReloadedMeanwhile)
    {
        ReloadSource           source;
        InspectorRequestQueue  queue;
        InspectorRequest       request;
        InspectorReply         reply;
        WozMetadata            meta;



        MakeSource (source);
        AssertSucceeded (FormatStampChunk::SetStamp (meta, FormatStamp()));
        source.reloaded.SetWozMetadata (meta);
        source.saveResult = { E_ACCESSDENIED, "fake.dsk", false, L"Access is denied." };

        request.kind    = InspectorRequestKind::Stamp;
        request.mediaId = 42;
        request.stamp   = std::make_shared<FormatStamp>();

        queue.Post (request);
        reply = DrainOne (queue, source);

        Assert::IsFalse (reply.reason.empty());
        Assert::IsTrue  (FormatStampChunk::HasStampChunk (source.image.GetWozMetadata()), L"the reloaded disk has its metadata");
    }
};