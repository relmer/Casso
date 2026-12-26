#pragma once

#include "Pch.h"
#include "Devices/Disk/BayQuestion.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/Store/FlushMoment.h"





//  What happened to a bay, or is about to.
enum class BayEvent
{
    //  The file changed, and the quiet period is over.
    ChangeFound,

    //  A save, at BaySituation::moment.
    Save,

    //  The bay is about to be empty. Its save is over.
    Eject,

    //  Another image, or the same file again, is about to go in the bay. The
    //  save of the disk in it is over.
    Insert,

    //  An answer to the bay's question arrived.
    Answer,
};





//  The disk's file, against what it was at the last read or save.
enum class BayFile
{
    Same,

    //  Another program's version, which can be this disk.
    Changed,

    //  There, but not this disk: another format, or unreadable.
    Unusable,

    Gone,
};





enum class SaveResult
{
    NotTried,
    Saved,
    Failed,

    //  The file dialog at shutdown, after a save that failed.
    Rescued,
    RescueFailed,
};





//  Which file a save was to.
enum class SaveTarget
{
    //  The disk's file.
    File,

    //  A copy beside the file, which the bay can move onto.
    Copy,

    //  A .woz beside the file, for a disk whose format can't store its writes.
    //  The bay stays on its file.
    Recovery,
};





////////////////////////////////////////////////////////////////////////////////
//
//  BaySituation
//
//  Everything that BayPolicy::Decide depends on.
//
////////////////////////////////////////////////////////////////////////////////

struct BaySituation
{
    BayEvent              event            = BayEvent::ChangeFound;

    //  For Save, what the save is for.
    FlushMoment           moment           = FlushMoment::Running;

    BayFile               file             = BayFile::Same;

    //  The intent stated with a change that has not been acted on yet.
    ExternalChangeIntent  intent           = ExternalChangeIntent::Unstated;

    //  The disk in the drive has changes that are in no file.
    bool                  isDirty          = false;

    //  The disk is in no file, although the guest wrote nothing to it: its
    //  file is gone, or has a version the user didn't pick.
    bool                  isOnlyInMemory   = false;

    //  A copy of the disk was written while a question was open, or ahead of a
    //  reload.
    bool                  hasCopy          = false;

    //  The save that this event led to.
    SaveResult            save             = SaveResult::NotTried;
    SaveTarget            target           = SaveTarget::File;

    //  The disk's format has a place for its writes.
    bool                  canStore         = true;

    //  The file can't be written, or it has writes from later in the machine's
    //  history than the disk.
    bool                  isFileReadOnly   = false;
    bool                  isFileNewer      = false;

    //  The disk is write protected, so nothing is saved to it.
    bool                  isProtected      = false;

    //  The machine has no files, such as a scratch machine.
    bool                  isScratch        = false;

    //  A question about the bay is open, and which. For Answer, the question
    //  the answer is for.
    bool                  isQuestionOpen   = false;
    QuestionKind          question         = QuestionKind::None;

    //  The answer to the question finishes an eject.
    bool                  isEjecting       = false;

    //  The question is about an insert that was declined.
    bool                  isInserting      = false;

    //  For Insert, whether the image is the bay's file again.
    bool                  isSameFile       = false;

    //  The user discarded the disk's changes for the image being inserted.
    bool                  isDiscarded      = false;
    //  For Insert, whether the guest wrote to the disk while the save before
    //  the insert was in flight.
    bool                  isWrittenInSave  = false;

    //  An eject of the disk is in progress.
    bool                  isEjectStarted   = false;

    ChangeAction          answer           = ChangeAction::Ignore;

    //  A question can be put. False after AskSink didn't put one.
    bool                  canAsk           = true;

    //  The user has not been notified of this failure.
    bool                  isNews           = true;

    //  The disk is on the way out of the bay, so there is no question about
    //  its version.
    bool                  isReportDeferred = false;

    //  An automatic save: the motor stopped, or a reset.
    bool                  isAutomatic      = false;

    //  The guest is partway through a write to the disk. A change to its file,
    //  an answer and an explicit save wait for the end of it.
    bool                  isWriting        = false;

    //  The file can change under this event: a save of the disk is in flight,
    //  another program has the file open, or the file changed again.
    bool                  isBusy           = false;

    //  Reverse execution. Behind live, the disk is at an earlier point in
    //  history, and its file has the newest version. While flushes are on
    //  hold, no automatic save runs. A replay recomputes what already ran.
    bool                  isBehindLive     = false;
    bool                  isFlushHeld      = false;
    bool                  isReplaying      = false;
};





//  What to do next. After Save, SaveCopy, SaveRecovery, MoveToCopy and Rescue
//  the caller updates the situation and calls Decide again.
enum class BayStep
{
    //  Nothing. The disk stays in the drive.
    Done,

    //  Nothing yet. The change stays pending, and an answer or a save runs
    //  later.
    Wait,

    //  Save the disk to its file.
    Save,

    //  Save the disk to another file: the one the user picked, or a copy
    //  beside the original.
    SaveCopy,

    //  Save the disk to a .woz beside its file.
    SaveRecovery,

    //  Check that the copy with the disk's writes is as it was written. When it
    //  isn't, the disk is in no file again.
    CheckCopy,

    //  Move the bay onto the file SaveCopy wrote.
    MoveToCopy,
    MoveToCopyAndEject,

    //  Load the file into the drive.
    Reload,
    Restart,

    //  The image can be freed or replaced.
    Release,

    //  Mark the disk clean without a save. Its writes are not for a file.
    DropWrites,

    //  Drop the disk's changes and empty the drive.
    DiscardAndEject,

    //  Insert the disk whose insert was declined, with no save of this one.
    DiscardAndInsert,

    //  Eject once the open question has an answer.
    EjectWhenAnswered,

    //  Put a question.
    AskVersion,
    AskLostFile,
    AskWhereToSave,

    //  Put up the infobar about a disk that stays in the drive with its
    //  changes. The second one can discard them for the declined insert.
    OfferSave,
    OfferSaveOrDiscard,

    //  Put up the file dialog that blocks.
    Rescue,

    //  Notify the user of a save that failed.
    Notify,

    //  End the event with an error. The disk stays in the drive with its
    //  writes, and the caller reports the error.
    Fail,
};





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicy
//
//  The one place that picks what happens to a disk when its file changed, a
//  save failed, or the user answered. No clock, files, windows or emulator, so
//  a test can sweep it as a table.
//
//  The rules in every case: a write by the guest is saved before anything
//  replaces the disk, another program's version of the file is not written
//  over, and only the user discards a disk.
//
////////////////////////////////////////////////////////////////////////////////

class BayPolicy
{
public:

    static BayStep  Decide             (const BaySituation & situation);

    //  Whether the disk is saved at `moment` because it is about to come out of
    //  the drive or Casso is about to close.
    static bool     IsLeaving          (FlushMoment moment);

    //  Whether `moment` is a save for a debugger client, whose caller reports
    //  the result.
    static bool     IsForClient        (FlushMoment moment);
    static bool     IsClosing          (FlushMoment moment);

private:

    static BayStep  DecideOnChange     (const BaySituation & situation);
    static BayStep  DecideOnSave       (const BaySituation & situation);
    static BayStep  DecideBeforeSave   (const BaySituation & situation);
    static BayStep  DecideOnSavedCopy  (const BaySituation & situation);
    static BayStep  DecideOnFailedSave (const BaySituation & situation);
    static BayStep  DecideOnFailedCopy (const BaySituation & situation);
    static BayStep  DecideOnRelease    (const BaySituation & situation);
    static BayStep  DecideOnAnswer     (const BaySituation & situation);
    static BayStep  DecideOnVersion    (const BaySituation & situation);
};