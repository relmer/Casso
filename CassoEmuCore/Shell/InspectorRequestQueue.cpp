#include "Pch.h"

#include "Shell/InspectorRequestQueue.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/SectorFieldWriter.h"
#include "Devices/Disk/Inspector/InspectorImageLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::SetNotify
//
////////////////////////////////////////////////////////////////////////////////

void InspectorRequestQueue::SetNotify (Notify notify)
{
    std::scoped_lock  lock (m_lock);



    m_notify = std::move (notify);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::Post
//
////////////////////////////////////////////////////////////////////////////////

uint64_t InspectorRequestQueue::Post (InspectorRequest request)
{
    std::scoped_lock  lock (m_lock);
    uint64_t          id   = m_nextId++;



    m_requests.emplace_back (id, std::move (request));

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::Drain
//
//  The requests are taken under the lock and answered outside it, so a
//  window posting while the copies are made never waits on them. An apply
//  that waited on an earlier pass is checked again first; a new one that has
//  to wait gets the reply Waiting, and its result comes on a later pass.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorRequestQueue::Drain (IInspectorDiskSource & source)
{
    vector<std::pair<uint64_t, InspectorRequest>>  requests;
    vector<InspectorReply>                         replies;
    vector<Waiting>                                stillWaiting;
    Notify                                         notify;



    {
        std::scoped_lock  lock (m_lock);

        requests.swap (m_requests);
    }

    for (Waiting & waiting : m_waiting)
    {
        InspectorReply  reply;

        if (TryApply (waiting.id, waiting.request, source, waiting.isRunForced, reply))
        {
            replies.push_back (std::move (reply));
        }
        else
        {
            stillWaiting.push_back (std::move (waiting));
        }
    }

    m_waiting = std::move (stillWaiting);

    for (const auto & [id, request] : requests)
    {
        if (request.kind == InspectorRequestKind::Apply)
        {
            Waiting         waiting { id, request, false };
            InspectorReply  reply;

            if (!TryApply (id, request, source, waiting.isRunForced, reply))
            {
                reply.applyOutcome = ApplyOutcome::Waiting;
                m_waiting.push_back (std::move (waiting));
            }

            replies.push_back (std::move (reply));
        }
        else if (request.kind == InspectorRequestKind::CancelApply)
        {
            for (Waiting & waiting : m_waiting)
            {
                InspectorReply  reply;

                reply.requestId    = waiting.id;
                reply.kind         = InspectorRequestKind::Apply;
                reply.drive        = waiting.request.drive;
                reply.mediaId      = waiting.request.mediaId;
                reply.applyKind    = waiting.request.applyKind;
                reply.applyOutcome = ApplyOutcome::Cancelled;
                replies.push_back (std::move (reply));

                //  A machine that was run only to get to the safe point is paused again.
                if (waiting.isRunForced)
                {
                    source.SetMachinePaused (true);
                }
            }

            m_waiting.clear();
        }
        else
        {
            replies.push_back (Answer (id, request, source));
        }
    }

    if (!replies.empty())
    {
        std::scoped_lock  lock (m_lock);

        m_replies.insert (m_replies.end(), std::make_move_iterator (replies.begin()), std::make_move_iterator (replies.end()));
        notify = m_notify;
    }

    if (notify)
    {
        notify();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::TakeReplies
//
////////////////////////////////////////////////////////////////////////////////

void InspectorRequestQueue::TakeReplies (vector<InspectorReply> & outReplies)
{
    std::scoped_lock  lock (m_lock);



    outReplies.clear();
    outReplies.swap (m_replies);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::HasRequests
//
//  Lets the emulation thread skip Drain on the passes where nothing waits.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorRequestQueue::HasRequests() const
{
    std::scoped_lock  lock (m_lock);



    return !m_requests.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::HasWaiting
//
//  Emulation thread only, as Drain is.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorRequestQueue::HasWaiting() const
{
    return !m_waiting.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::RestoreRecord
//
////////////////////////////////////////////////////////////////////////////////

void InspectorRequestQueue::RestoreRecord (DiskImage & image, const TrackCopy & copy)
{
    if (copy.kind == TrackKind::Flux)
    {
        image.SetFluxTrack (copy.slot, copy.fluxBytes);
    }
    else
    {
        image.GetTrackBitsForWrite (copy.slot) = copy.bits;
        image.SetTrackBitCount (copy.slot, copy.bitCount);
    }

    image.MarkTrackChangedByWriter (copy.slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::IsSafePoint
//
//  A drive that is not turning is always at a safe point. While it turns,
//  only an apply that may pause the machine has one: no write latch since
//  the last pass and the write mode off, and the head outside every data
//  field the apply changes (FR-103).
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorRequestQueue::IsSafePoint (const InspectorRequest & request, const InspectorDriveMotion & motion)
{
    size_t  drive     = static_cast<size_t> (std::clamp (request.drive, 0, static_cast<int> (m_lastWriteNibbles.size()) - 1));
    bool    isWriting = motion.isWriting || motion.writeNibbles != m_lastWriteNibbles[drive];
    bool    isSafe    = !motion.isTurning;
    double  start     = 0.0;
    double  end       = 0.0;
    double  angle     = 0.0;



    m_lastWriteNibbles[drive] = motion.writeNibbles;

    if (!isSafe && request.applyMode != ApplyMode::WaitForStop && !isWriting)
    {
        isSafe = true;

        for (const EditedFieldSpan & span : request.spans)
        {
            if (span.slot != motion.slot)
            {
                continue;
            }

            start  = span.startTurn - std::floor (span.startTurn);
            end    = start + std::max (span.endTurn - span.startTurn, 0.0);
            angle  = motion.angle - std::floor (motion.angle);
            angle += (angle < start) ? 1.0 : 0.0;
            isSafe = isSafe && !(angle >= start && angle <= end);
        }
    }

    return isSafe;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::TryApply
//
//  At a safe point, all in one pass so the guest never runs in between:
//  each track record is copied, changed (by the writer for an apply, from the
//  history's copies for an undo or redo), and the disk saved. A failed save
//  puts the copies back. A guest write since the window's view of a record
//  ends an apply's wait, and makes an undo or redo unavailable (FR-103,
//  FR-104, FR-107).
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorRequestQueue::TryApply (uint64_t id, const InspectorRequest & request, IInspectorDiskSource & source, bool & inOutIsRunForced, InspectorReply & outReply)
{
    InspectorDiskIdentity     identity;
    const DiskImage         * current   = source.GetImage (request.drive, identity);
    DiskImage               * image     = source.GetImageForEdit (request.drive);
    DiskImage               * edited    = nullptr;
    InspectorDriveMotion      motion    = source.GetMotion (request.drive);
    InspectorSaveResult       save;
    vector<int>               slots;
    vector<SectorWriteError>  errors;
    HRESULT                   hr        = S_OK;
    bool                      isDone    = true;
    bool                      isChanged = false;
    bool                      isAtSafe  = false;



    outReply.requestId    = id;
    outReply.kind         = InspectorRequestKind::Apply;
    outReply.drive        = request.drive;
    outReply.mediaId      = identity.mediaId;
    outReply.applyKind    = request.applyKind;
    outReply.applyOutcome = ApplyOutcome::NotApplied;

    for (const RecordWriteCount & count : request.expectedCounts)
    {
        isChanged = isChanged || (image != nullptr && image->GetGuestWriteCount (count.slot) != count.guestWriteCount);
    }

    if (current == nullptr || image == nullptr)
    {
        outReply.status = InspectorReplyStatus::NoDisk;
        outReply.reason = L"There is no disk in the drive";
    }
    else if (request.mediaId != identity.mediaId)
    {
        outReply.status = InspectorReplyStatus::DiskChanged;
        outReply.reason = L"The disk in the drive changed";
    }
    else if (isChanged)
    {
        outReply.applyOutcome = (request.applyKind == ApplyKind::Apply) ? ApplyOutcome::WaitEnded : ApplyOutcome::NotApplied;
        outReply.reason       = L"The guest wrote to a track this edit changes";
    }
    else if (image->IsWriteProtected())
    {
        outReply.reason = L"The disk is write-protected";
    }
    else if (!IsSafePoint (request, motion))
    {
        isDone                   = false;
        outReply.isMachinePaused = motion.isPaused;

        if (request.applyMode == ApplyMode::RunToSafePointStayPaused && motion.isPaused)
        {
            source.SetMachinePaused (false);
            inOutIsRunForced = true;
        }
    }
    else
    {
        isAtSafe = true;

        for (const SectorWrite & write : request.writes)
        {
            slots.push_back (write.slot);
        }

        for (const std::shared_ptr<const TrackCopy> & copy : request.restore)
        {
            slots.push_back (copy->slot);
        }

        std::sort (slots.begin(), slots.end());
        slots.erase (std::unique (slots.begin(), slots.end()), slots.end());

        for (int slot : slots)
        {
            outReply.before.push_back (TrackCopy::MakeFromImage (*image, slot));
        }

        //  An undo or redo after a guest write comes as writes too.
        if (request.applyKind == ApplyKind::Apply || !request.writes.empty())
        {
            hr = SectorFieldWriter::Write (*image, request.writes, SectorWritePolicy::Editor, errors);
        }
        else
        {
            for (const std::shared_ptr<const TrackCopy> & copy : request.restore)
            {
                RestoreRecord (*image, *copy);
            }
        }

        if (FAILED (hr))
        {
            outReply.writeErrors = errors;
            outReply.reason      = errors.empty() ? std::wstring (L"Not saved: the sectors could not be written")
                                                  : L"Not saved: " + TextEncoding::Utf8ToWide (SectorFieldWriter::Describe (errors.front()));
        }
        else
        {
            for (int slot : slots)
            {
                outReply.after.push_back (TrackCopy::MakeFromImage (*image, slot));
                outReply.countsAfter.push_back ({ slot, image->GetGuestWriteCount (slot) });
            }

            save = source.SaveDrive (request.drive);

            if (FAILED (save.hr))
            {
                edited = FindImageForEdit (source, request.drive, identity.mediaId);

                for (const std::shared_ptr<const TrackCopy> & copy : outReply.before)
                {
                    if (edited != nullptr)
                    {
                        RestoreRecord (*edited, *copy);
                    }
                }

                outReply.after.clear();
                outReply.countsAfter.clear();
                outReply.reason = L"Not saved: the file could not be written. " + save.reason;
            }
            else
            {
                outReply.applyOutcome = save.isPreservedCopy ? ApplyOutcome::AppliedToPreservedCopy : ApplyOutcome::Applied;
                outReply.savedPath    = save.path;

                source.OnDiskEdited();
            }
        }

    }

    //  In this mode the machine is paused afterward (FR-103), and a machine
    //  run only until the safe point is paused again when the apply ends
    //  without one, as after a cancel.
    if (isDone && request.applyMode == ApplyMode::RunToSafePointStayPaused && (isAtSafe || inOutIsRunForced))
    {
        source.SetMachinePaused (true);
    }

    return isDone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::Answer
//
////////////////////////////////////////////////////////////////////////////////

InspectorReply InspectorRequestQueue::Answer (uint64_t id, const InspectorRequest & request, IInspectorDiskSource & source)
{
    InspectorReply         reply;
    InspectorDiskIdentity  identity;
    const DiskImage *      image    = source.GetImage (request.drive, identity);
    int                    slot     = -1;



    reply.requestId = id;
    reply.kind      = request.kind;
    reply.drive     = request.drive;
    reply.mediaId   = identity.mediaId;

    if (image == nullptr)
    {
        reply.reason = source.GetOpenError (request.drive);
        reply.status = reply.reason.empty() ? InspectorReplyStatus::NoDisk : InspectorReplyStatus::Unopenable;
    }
    else if (request.mediaId != 0 && request.mediaId != identity.mediaId)
    {
        reply.status = InspectorReplyStatus::DiskChanged;
    }
    else if (request.kind == InspectorRequestKind::CopyDisk)
    {
        reply.disk = DiskCopy::MakeFromImage (*image, identity.mediaId, identity.fileName, identity.fileSize, identity.isReadOnly);
        InspectorImageLoader::AddSectorListFile (identity.fileName, reply.disk);
    }
    else if (request.kind == InspectorRequestKind::CopyAsInserted)
    {
        reply.sourceBytes = source.GetAsInsertedBytes (request.drive);
        reply.fileName    = identity.fileName;

        if (reply.sourceBytes == nullptr)
        {
            reply.sourceBytes = std::make_shared<const vector<Byte>> (image->GetInsertedBytes());
        }
    }
    else if (request.kind == InspectorRequestKind::CopyTracks)
    {
        for (int s : request.slots)
        {
            reply.tracks.push_back (TrackCopy::MakeFromImage (*image, s));
        }

        for (slot = request.trackCount; slot < image->GetTrackCount(); slot++)
        {
            reply.tracks.push_back (TrackCopy::MakeFromImage (*image, slot));
        }

        reply.layout = QuarterTrackMap::MakeFromImage (*image);
    }
    else if (request.kind == InspectorRequestKind::SaveCopy)
    {
        AnswerSaveCopy (request, source, reply);
    }
    else if (request.kind == InspectorRequestKind::Stamp)
    {
        AnswerStamp (request, source, reply);
    }
    else if (request.quarterTrack >= 0 && request.quarterTrack < DiskImage::kQuarterTrackCount)
    {
        slot = image->ResolveQuarterTrack (request.quarterTrack);

        if (slot >= 0)
        {
            reply.tracks.push_back (TrackCopy::MakeFromImage (*image, slot));
        }
    }

    return reply;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::FindImageForEdit
//
//  The image of the disk with `mediaId`, or null when another disk is in the
//  drive. An insert or an eject can end during a save, and a disk that is out
//  of the drive is freed, so an image from before a save isn't used after it.
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * InspectorRequestQueue::FindImageForEdit (IInspectorDiskSource & source, int drive, uint64_t mediaId)
{
    InspectorDiskIdentity    identity;
    const DiskImage        * current   = source.GetImage (drive, identity);
    bool                     isSame    = current != nullptr && identity.mediaId == mediaId;



    return isSame ? source.GetImageForEdit (drive) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::AnswerStamp
//
//  The request's format stamp put in the drive's disk and the disk saved,
//  with the drive's usual save. When the save fails, the disk's metadata is
//  restored, if the disk is in the drive, and the reply has the reason.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorRequestQueue::AnswerStamp (const InspectorRequest & request, IInspectorDiskSource & source, InspectorReply & inOutReply)
{
    DiskImage            * image      = source.GetImageForEdit (request.drive);
    WozMetadata            before;
    WozMetadata            meta;
    InspectorSaveResult    save;
    HRESULT                hr         = S_OK;
    bool                   hasDisk    = image != nullptr && request.stamp != nullptr;
    bool                   isWritable = false;
    bool                   isSaved    = false;



    inOutReply.reason = L"There is no disk in the drive";
    CBRF (hasDisk, inOutReply.status = InspectorReplyStatus::NoDisk);

    inOutReply.reason = L"The disk is write-protected";
    isWritable        = !image->IsWriteProtected();
    CBR (isWritable);

    before = image->GetWozMetadata();
    meta   = before;

    inOutReply.reason = L"The format stamp is too large to save";
    hr                = FormatStampChunk::SetStamp (meta, *request.stamp);
    CHR (hr);

    image->SetWozMetadata (meta);
    image->MarkDirty();

    save              = source.SaveDrive (request.drive);
    isSaved           = SUCCEEDED (save.hr);
    inOutReply.reason = L"Not saved: the file could not be written. " + save.reason;

    if (!isSaved)
    {
        image = FindImageForEdit (source, request.drive, inOutReply.mediaId);
    }

    if (!isSaved && image != nullptr)
    {
        image->SetWozMetadata (before);
    }

    CBR (isSaved);

    inOutReply.reason.clear();
    inOutReply.savedPath = save.path;

    source.OnDiskEdited();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRequestQueue::AnswerSaveCopy
//
//  The drive's disk as it is now, guest writes and applied edits included,
//  with the pending edits written into a copy of it, all or nothing, and
//  serialized in the disk's format (FR-101). The drive's disk is not
//  changed. The mounted files go back too, since the copy must not be saved
//  over any of them.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorRequestQueue::AnswerSaveCopy (const InspectorRequest & request, IInspectorDiskSource & source, InspectorReply & inOutReply)
{
    DiskImage *               image  = source.GetImageForEdit (request.drive);
    vector<SectorWriteError>  errors;
    vector<Byte>              bytes;
    HRESULT                   hr     = E_NOTIMPL;



    inOutReply.mountedPaths = source.GetMountedPaths();
    inOutReply.reason       = L"This program cannot save a copy of the disk";

    if (image != nullptr)
    {
        image->CommitPendingWrite();

        DiskImage  copy = *image;

        copy.SetPendingWriteOwner (nullptr);

        hr = SectorFieldWriter::Write (copy, request.writes, SectorWritePolicy::Editor, errors);
        inOutReply.writeErrors = errors;
        inOutReply.reason      = errors.empty() ? std::wstring (L"The sectors could not be written") : TextEncoding::Utf8ToWide (SectorFieldWriter::Describe (errors.front()));

        if (SUCCEEDED (hr))
        {
            hr = copy.Serialize (bytes);
            inOutReply.reason = FAILED (hr) ? std::wstring (L"The disk could not be saved in its format") : std::wstring();
        }
    }

    if (SUCCEEDED (hr))
    {
        inOutReply.sourceBytes = std::make_shared<const vector<Byte>> (std::move (bytes));
    }
}
