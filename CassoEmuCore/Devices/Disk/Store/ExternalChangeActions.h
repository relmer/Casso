#pragma once

#include "Pch.h"

#include "Devices/Disk/BayQuestion.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"

class  BayFileAccess;
class  BayQuestionPoster;
class  DiskBayTable;
class  DiskFlusher;
class  WriteEndQueue;
struct BaySituation;
struct DiskBay;
struct DiskStoreHooks;

enum class BayStep;





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions
//
//  Applies a ChangeAction to a bay whose file changed outside Casso. BayPolicy
//  picks the action, or the user does in answer to a prompt.
//
////////////////////////////////////////////////////////////////////////////////

class ExternalChangeActions : public IChangeActions
{
public:
    ExternalChangeActions (DiskBayTable         & bays,
                           const DiskStoreHooks & hooks,
                           const BayFileAccess  & files,
                           DiskFlusher          & flusher,
                           BayQuestionPoster    & questions,
                           IBayRepoint          & repoint,
                           IBayLifecycle        & lifecycle,
                           IDriveBlock          & driveBlock,
                           WriteEndQueue        & writeEnds) :
        m_bays       (bays),
        m_hooks      (hooks),
        m_files      (files),
        m_flusher    (flusher),
        m_questions  (questions),
        m_repoint    (repoint),
        m_lifecycle  (lifecycle),
        m_driveBlock (driveBlock),
        m_writeEnds  (writeEnds)
    {
    }

    //  Applies the user's answer to a question, on the thread with the store's
    //  token. `questionId` is the question's id: the answer is dropped when
    //  that question isn't the one the bay has open. `savePath` applies only to
    //  an answer of PreserveCopy.
    void  ResolvePendingChange (int slot, int drive, uint64_t questionId, ChangeAction chosen,
                                const string & savePath = string());

    //  `author` is passed in, because by this point the bay's pending record
    //  can be for a later write.
    void  CarryOutChangeAction (int slot, int drive, ChangeAction action,
                                const vector<Byte> & bytes, ChangeAuthor author,
                                const ImageIdentity & identity) override;

private:
    using Entry = DiskBay;

    //  An action and what came of it, for the reports after it. `original` is
    //  the bay's path before the action, since keeping the disk moves the bay
    //  onto its copy.
    struct ActionResult
    {
        ChangeAction   action        = ChangeAction::Ignore;
        ChangeAuthor   author        = ChangeAuthor::AnotherProgram;
        uint64_t       modified      = 0;                               // the file's time, for DiskStoreHooks::fileChangeSink
        string         original;
        string         preservedPath;
        bool           isTakenUp     = false;
        bool           isRestarted   = false;
        bool           isPreserved   = false;
        HRESULT        hrPreserve    = S_OK;
        ImageIdentity  copyIdentity;
    };

    //  The file an answer is about, read on the I/O queue.
    struct AnswerJob
    {
        int            slot       = 0;
        int            drive      = 0;
        uint64_t       imageId    = 0;
        ChangeAction   chosen     = ChangeAction::Ignore;
        string         path;
        int64_t        lastSeenMs = 0;          // of the change, at the time of the read
        HRESULT        hrRead     = S_OK;
        bool           isReadOnly = false;
        bool           isDenied   = false;
        vector<Byte>   bytes;
        ImageIdentity  current;

        //  The preserved copy at the time of the answer, and whether its file
        //  is as it was written.
        string         copyPath;
        ImageIdentity  copyIdentity;
        bool           isCopyIntact = true;
    };

    //  BayPolicy's situation for an answer to `question` about the bay.
    static BaySituation  MakeAnswer (const Entry & entry, const BayQuestion & question, ChangeAction chosen);

    //  An answer about where to save a disk: its copy, and the end of the
    //  answer.
    void  SaveForAnswer         (Entry & entry, const BayQuestion & question, const string & savePath);
    void  StartAnswerCopy       (Entry & entry, const BayQuestion & question, const string & savePath);
    void  FinishSaveAnswer      (Entry & entry, const BayQuestion & question, BayStep step, HRESULT hr, const string & written);

    //  An answer about which version to use: a read of the file, and its
    //  completion below.
    void  ReadForAnswer         (Entry & entry, ChangeAction chosen);

    //  Whether an answer replaces the disk in the drive with the changed file.
    static bool  IsInsert       (ChangeAction chosen);

    //  ReadForAnswer's completion. Before an insert, unsaved guest writes go to
    //  the preserved copy, and the file is read again after it.
    void  ApplyAnswer           (const AnswerJob & job);
    void  CarryOutAnswer        (const AnswerJob & job, ChangeAction action);
    void  CopyBeforeInsert      (Entry & entry, ChangeAction chosen);
    void  FinishInsertCopy      (int slot, int drive, uint64_t imageId, ActionResult result, bool hasEarlierCopy);

    //  CarryOutChangeAction's steps: for KeepHeld, writing the copy and moving
    //  the bay onto it in the completion, and the reports after any action.
    void  KeepWhenIdle          (int slot, int drive, uint64_t imageId, const ActionResult & result);
    void  StartKeep             (int slot, int drive, uint64_t imageId, const ActionResult & result);
    void  WriteKeptCopy         (int slot, int drive, uint64_t imageId, const string & path, const ActionResult & result);
    void  FinishKeep            (int slot, int drive, uint64_t imageId, ActionResult result, HRESULT hr,
                                 const string & path, const ImageIdentity & identity);
    void  AskAboutLostFile      (Entry & entry, ChangeAction loss, bool isCopyCurrent);
    void  FinishAction          (int slot, int drive, Entry & entry, ActionResult result);

    //  The question an action that is over leads to, if any.
    static BayStep  DecideAfterAction (const ActionResult & result);

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
    const BayFileAccess   & m_files;
    DiskFlusher           & m_flusher;
    BayQuestionPoster     & m_questions;
    IBayRepoint           & m_repoint;
    IBayLifecycle         & m_lifecycle;
    IDriveBlock           & m_driveBlock;
    WriteEndQueue         & m_writeEnds;
};