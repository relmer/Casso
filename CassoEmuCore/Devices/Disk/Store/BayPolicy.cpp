#include "Pch.h"

#include "Devices/Disk/Store/BayPolicy.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::Decide
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::Decide (const BaySituation & situation)
{
    BayStep  step = BayStep::Done;



    switch (situation.event)
    {
        case BayEvent::ChangeFound:  step = DecideOnChange  (situation);  break;
        case BayEvent::Save:         step = DecideOnSave    (situation);  break;
        case BayEvent::Eject:
        case BayEvent::Insert:       step = DecideOnRelease (situation);  break;
        case BayEvent::Answer:       step = DecideOnAnswer  (situation);  break;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::IsLeaving
//
////////////////////////////////////////////////////////////////////////////////

bool BayPolicy::IsLeaving (FlushMoment moment)
{
    return moment != FlushMoment::Running && moment != FlushMoment::Background && moment != FlushMoment::GoingBehindLive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::IsClosing
//
////////////////////////////////////////////////////////////////////////////////

bool BayPolicy::IsClosing (FlushMoment moment)
{
    return moment == FlushMoment::ClosingWithCopies || moment == FlushMoment::ClosingInPlace;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::IsForClient
//
////////////////////////////////////////////////////////////////////////////////

bool BayPolicy::IsForClient (FlushMoment moment)
{
    return moment == FlushMoment::EjectingForClient || IsClosing (moment);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnChange
//
//  An open question goes first: a reload would replace the disk the question
//  is about. A replay must not take up a changed file, because that disk isn't
//  the one in history. A file that can't be loaded is next, since there is
//  nothing to reload. The guest's writes come before the stated intent, which
//  is only about what the machine does with the new version.
//
//  With no stated intent, the user picks the version.
//
//  A write during the copy isn't in it, so the change waits for another copy.
//  With an eject in progress, the eject reports the copy.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnChange (const BaySituation & situation)
{
    bool     isCopied = situation.save == SaveResult::Saved;
    BayStep  step     = BayStep::AskVersion;



    if (situation.isWriting)
    {
        step = BayStep::Wait;
    }
    else if (situation.isQuestionOpen || situation.isReplaying || situation.isBusy)
    {
        step = BayStep::Wait;
    }
    else if (situation.file == BayFile::Same)
    {
        step = BayStep::Done;
    }
    else if (situation.file == BayFile::Unusable || situation.file == BayFile::Gone)
    {
        step = BayStep::AskLostFile;
    }
    else if (situation.save == SaveResult::Failed)
    {
        step = BayStep::AskWhereToSave;
    }
    else if (isCopied && (situation.isDirty || situation.isEjectStarted))
    {
        step = BayStep::Wait;
    }
    else if (situation.isDirty)
    {
        step = BayStep::SaveCopy;
    }
    else if (situation.intent == ExternalChangeIntent::ReloadInPlace)
    {
        step = BayStep::Reload;
    }
    else if (situation.intent == ExternalChangeIntent::Restart)
    {
        step = BayStep::Restart;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnSave
//
//  A recovery copy that was written is a save that failed too: the disk's file
//  doesn't have the writes, and the user is notified of where they are.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnSave (const BaySituation & situation)
{
    bool     isStoredFile = !situation.isFileReadOnly && !situation.isFileNewer && !situation.isBehindLive;
    BayStep  step         = BayStep::Done;



    if (situation.save == SaveResult::NotTried)
    {
        step = DecideBeforeSave (situation);
    }
    else if (situation.save == SaveResult::RescueFailed)
    {
        step = BayStep::Notify;
    }
    else if (situation.save == SaveResult::Failed && situation.target == SaveTarget::Copy && isStoredFile)
    {
        step = DecideOnFailedCopy (situation);
    }
    else if (situation.save == SaveResult::Failed || situation.target == SaveTarget::Recovery)
    {
        step = situation.save == SaveResult::Rescued ? BayStep::Done : DecideOnFailedSave (situation);
    }
    else if (situation.save == SaveResult::Saved && situation.target == SaveTarget::Copy)
    {
        step = DecideOnSavedCopy (situation);
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideBeforeSave
//
//  Whether there is anything to save, and to which file. Called before the
//  file is compared, with BayFile::Same, and after.
//
//  A disk that is only in memory is saved when it comes out of the drive, even
//  with no guest writes or with write protection on. At any other moment the
//  open question is about where to save it. A machine switch whose saved state has
//  the disk doesn't save it.
//
//  Behind live the file has the newest writes and the bay an older version. An
//  automatic save and a machine switch write nothing, and any other save that
//  the disk stays in the drive for fails: the user moves the machine to live
//  first. A disk that comes out of the drive, or is there when Casso closes,
//  goes to a copy, as at any time its file is newer.
//
//  A client's close in place can't write a copy.
//
//  Changes the user discarded for an insert aren't saved while the new image is
//  read. When it can't be read, the disk stays in the drive and a later save
//  writes them.
//
//  A clean disk whose writes are in a copy goes only after a check of the copy,
//  since the user or another program can have deleted or changed it.
//
//  An explicit save waits for the end of a guest write, with nothing to save
//  yet too: write protection follows it, and would cut the write off.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideBeforeSave (const BaySituation & situation)
{
    bool     isInPlace  = situation.moment == FlushMoment::ClosingInPlace;
    bool     isInState  = situation.moment == FlushMoment::ReplacingInState;
    bool     isExplicit = situation.moment == FlushMoment::Running;
    bool     isHeld     = situation.isAutomatic && (situation.isFlushHeld || situation.isBehindLive);
    bool     isOlder    = situation.isBehindLive && (isInState || situation.moment == FlushMoment::ReplacingAll);
    bool     isNewer    = situation.isFileNewer || situation.isBehindLive;
    bool     isUnwanted = situation.isDiscarded && !isExplicit && !IsLeaving (situation.moment);
    bool     isMemory   = situation.isOnlyInMemory && IsLeaving (situation.moment);
    bool     isCopyOnly = situation.hasCopy && IsLeaving (situation.moment) && !isInState && !situation.isBehindLive;
    bool     needsCopy  = situation.file != BayFile::Same || situation.isFileReadOnly || isNewer;
    bool     isDropped  = situation.isProtected && !isMemory && !situation.isFileReadOnly && !isNewer;
    BayStep  step       = BayStep::Save;



    if (situation.isReplaying || isHeld || isOlder || isUnwanted)
    {
        step = BayStep::Done;
    }
    else if (isExplicit && situation.isWriting)
    {
        step = BayStep::Wait;
    }
    else if (situation.isScratch)
    {
        step = BayStep::DropWrites;
    }
    else if ((isMemory && isInState) || (!situation.isDirty && !isMemory))
    {
        step = isCopyOnly ? BayStep::CheckCopy : BayStep::Done;
    }
    else if (isDropped)
    {
        step = BayStep::DropWrites;
    }
    else if (situation.isBehindLive && !IsLeaving (situation.moment))
    {
        step = BayStep::Fail;
    }
    else if (needsCopy)
    {
        step = (isInPlace || (isInState && situation.file == BayFile::Gone)) ? BayStep::Fail : BayStep::SaveCopy;
    }
    else if (!situation.canStore)
    {
        step = isInPlace ? BayStep::Fail : BayStep::SaveRecovery;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnSavedCopy
//
//  The disk's file has another program's version, or can't have this one, and
//  the disk is in a copy. An open question is about the same change, so the
//  bay moves or not by its answer. At a client's close no answer is coming.
//
//  With a stated reload or restart, the change monitor does that next. With no
//  stated intent the user picks the version, unless the disk is on its way out
//  of the drive or its file is gone.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnSavedCopy (const BaySituation & situation)
{
    bool     isStaying = !IsLeaving (situation.moment) && situation.moment != FlushMoment::GoingBehindLive;
    bool     isVersion = isStaying && situation.file == BayFile::Changed && !situation.isReportDeferred;
    bool     isStated  = situation.intent != ExternalChangeIntent::Unstated;
    BayStep  step      = BayStep::MoveToCopy;



    if (situation.isQuestionOpen && !IsClosing (situation.moment))
    {
        step = BayStep::Done;
    }
    else if (isVersion && isStated)
    {
        step = BayStep::Done;
    }
    else if (isVersion && situation.canAsk)
    {
        step = BayStep::AskVersion;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnFailedSave
//
//  The disk's file could not be written, or can't have the disk's writes.
//
//  A failed automatic save is reported once for a mount, in an infobar when
//  there is somewhere to put one. So is a recovery copy, which has the writes,
//  unless the save was explicit.
//  With no copy, an eject puts the question of where to save the disk, and an
//  exit puts up the file dialog. A mount over the disk reports the failure
//  itself. At a client's close with copies, a copy follows.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnFailedSave (const BaySituation & situation)
{
    bool         hasCopy     = situation.target == SaveTarget::Recovery && situation.save == SaveResult::Saved;
    bool         isExplicit  = situation.moment == FlushMoment::Running;
    FlushMoment  moment      = situation.moment;
    bool         isOffered   = (isExplicit || moment == FlushMoment::Background) && situation.canAsk && !situation.isQuestionOpen;
    BayStep      step        = BayStep::Notify;



    if (moment == FlushMoment::ClosingWithCopies && situation.target == SaveTarget::File)
    {
        step = BayStep::SaveCopy;
    }
    else if (IsForClient (moment))
    {
        step = BayStep::Fail;
    }
    else if (moment == FlushMoment::Replacing)
    {
        step = (hasCopy && situation.isNews) ? BayStep::Notify : BayStep::Done;
    }
    else if (hasCopy)
    {
        step = (isExplicit || situation.isNews) ? BayStep::Notify : BayStep::Done;
    }
    else if (moment == FlushMoment::Ejecting)
    {
        step = situation.canAsk ? BayStep::AskWhereToSave : BayStep::Notify;
    }
    else if (moment == FlushMoment::ShuttingDown)
    {
        step = BayStep::Rescue;
    }
    else if (!isExplicit && !situation.isNews)
    {
        step = BayStep::Done;
    }
    else if (isOffered)
    {
        step = BayStep::OfferSave;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnFailedCopy
//
//  The copy for a file with another program's version could not be written.
//  The user picks a file for it, and an eject waits for that. Going behind live
//  has no question, because an answer there would discard the newest writes,
//  and neither has a machine switch whose saved state has the disk.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnFailedCopy (const BaySituation & situation)
{
    BayStep  step = BayStep::Notify;



    if (IsForClient (situation.moment))
    {
        step = BayStep::Fail;
    }
    else if (situation.moment == FlushMoment::ShuttingDown)
    {
        step = BayStep::Rescue;
    }
    else if (situation.moment == FlushMoment::GoingBehindLive)
    {
        step = (situation.isQuestionOpen || !situation.isNews) ? BayStep::Done : BayStep::Notify;
    }
    else if (situation.moment != FlushMoment::ReplacingInState && situation.canAsk && !situation.isQuestionOpen)
    {
        step = BayStep::AskWhereToSave;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnRelease
//
//  After the save of a disk that is about to go: it goes only once its writes
//  are in a file. An eject that put a question goes ahead with its answer. When
//  a later eject saved the disk with that question open, there is nothing left
//  to answer.
//
//  A disk the guest wrote to during a save before an insert is saved again. The
//  save itself worked, so there is nothing to put to the user.
//
//  A disk that can't be saved is not replaced. An insert of another disk
//  offers to discard its changes, and only that answer does. A reset reads the
//  bay's file again, and the user is notified of a failed save once.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnRelease (const BaySituation & situation)
{
    bool     isSaved   = situation.hasCopy || situation.isDiscarded || (!situation.isDirty && !situation.isOnlyInMemory);
    bool     isWaiting = situation.event == BayEvent::Eject && situation.isEjecting && !(isSaved && situation.isQuestionOpen);
    bool     isOffered = situation.event == BayEvent::Insert && situation.save == SaveResult::Failed && situation.canAsk && !situation.isQuestionOpen;
    bool     isLate    = situation.event == BayEvent::Insert && situation.save != SaveResult::Failed && situation.isDirty && situation.isWrittenInSave;
    BayStep  step      = BayStep::Fail;



    if (isWaiting)
    {
        step = BayStep::EjectWhenAnswered;
    }
    else if (isSaved)
    {
        step = BayStep::Release;
    }
    else if (isLate)
    {
        step = BayStep::Save;
    }
    else if (isOffered && !situation.isSameFile)
    {
        step = BayStep::OfferSaveOrDiscard;
    }
    else if (isOffered && situation.isNews)
    {
        step = BayStep::OfferSave;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnAnswer
//
//  For a disk that can't be saved, or whose file is gone. The disk stays in the
//  drive on the file it was saved to, unless an eject raised the question.
//
//  An answer the question didn't offer does nothing. The disk may be in no
//  file.
//
//  Behind live the drive has an older version than the one the question is
//  about, so an answer waits for live.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnAnswer (const BaySituation & situation)
{
    bool     isLost = situation.question == QuestionKind::LostFile;
    BayStep  step   = BayStep::Done;



    if (situation.isWriting || situation.isBehindLive)
    {
        step = BayStep::Wait;
    }
    else if (situation.question == QuestionKind::Version)
    {
        step = DecideOnVersion (situation);
    }
    else if (situation.question == QuestionKind::None)
    {
        step = BayStep::Done;
    }
    else if (situation.answer == ChangeAction::Discard && (isLost || situation.isEjecting))
    {
        step = BayStep::DiscardAndEject;
    }
    else if (situation.answer == ChangeAction::Discard && situation.isInserting)
    {
        step = BayStep::DiscardAndInsert;
    }
    else if (situation.answer == ChangeAction::PreserveCopy)
    {
        step = situation.save == SaveResult::NotTried ? BayStep::SaveCopy
             : situation.save == SaveResult::Failed   ? (isLost ? BayStep::AskLostFile : BayStep::AskWhereToSave)
             : situation.isEjecting                   ? BayStep::MoveToCopyAndEject
                                                      : BayStep::MoveToCopy;
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy::DecideOnVersion
//
//  The answer to which version to use. A file that has since gone is another
//  question.
//
//  The guest can write while the question is open or the file is read, so an
//  insert saves the disk to a copy first, and again after a write during that.
//  With an eject in progress the eject's save writes it.
//
//  For "Keep your current version", a save while the question was open can have
//  written the copy already.
//
////////////////////////////////////////////////////////////////////////////////

BayStep BayPolicy::DecideOnVersion (const BaySituation & situation)
{
    bool     isInsert = situation.answer == ChangeAction::ReloadInPlace || situation.answer == ChangeAction::Restart;
    bool     isKeep   = situation.answer == ChangeAction::KeepHeld;
    bool     hasFile  = situation.file == BayFile::Same || situation.file == BayFile::Changed;
    bool     isSaved  = situation.save == SaveResult::Saved || (situation.hasCopy && !situation.isDirty);
    BayStep  step     = BayStep::Done;



    if (!isInsert && !isKeep)
    {
        step = BayStep::Done;
    }
    else if (isInsert && situation.isBusy)
    {
        step = BayStep::Wait;
    }
    else if (!hasFile)
    {
        step = BayStep::AskLostFile;
    }
    else if (isInsert && situation.isEjectStarted && (situation.isDirty || situation.save != SaveResult::NotTried))
    {
        step = BayStep::Done;
    }
    else if (situation.save == SaveResult::Failed)
    {
        step = BayStep::AskWhereToSave;
    }
    else if (isKeep)
    {
        step = isSaved ? BayStep::MoveToCopy : BayStep::SaveCopy;
    }
    else if (situation.isDirty)
    {
        step = BayStep::SaveCopy;
    }
    else
    {
        step = (situation.answer == ChangeAction::Restart) ? BayStep::Restart : BayStep::Reload;
    }

    return step;
}