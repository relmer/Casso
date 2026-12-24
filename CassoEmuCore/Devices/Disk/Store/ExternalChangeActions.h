#pragma once

#include "Pch.h"

#include "Devices/Disk/BayQuestion.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"

class  BayFileAccess;
class  BayQuestionPoster;
class  DiskBayTable;
class  DiskFlusher;
struct DiskBay;
struct DiskStoreHooks;





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions
//
//  Applies a ChangeAction to a bay whose file changed outside Casso. The
//  action comes from ExternalChangePolicy or from the user's answer to a
//  prompt.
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
                           IDriveBlock          & driveBlock) :
        m_bays       (bays),
        m_hooks      (hooks),
        m_files      (files),
        m_flusher    (flusher),
        m_questions  (questions),
        m_repoint    (repoint),
        m_lifecycle  (lifecycle),
        m_driveBlock (driveBlock)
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
        ChangeAction  action        = ChangeAction::Ignore;
        ChangeAuthor  author        = ChangeAuthor::AnotherProgram;
        string        original;
        string        preservedPath;
        bool          isTakenUp     = false;
        bool          isRestarted   = false;
        bool          isPreserved   = false;
        HRESULT       hrPreserve    = S_OK;
    };

    //  The file an answer is about, read on the I/O queue.
    struct AnswerJob
    {
        int            slot       = 0;
        int            drive      = 0;
        uint64_t       imageId    = 0;
        ChangeAction   chosen     = ChangeAction::Ignore;
        string         path;
        HRESULT        hrRead     = S_OK;
        bool           isReadOnly = false;
        bool           isDenied   = false;
        vector<Byte>   bytes;
        ImageIdentity  current;
    };

    //  ResolvePendingChange's answers: to a conflict whose copy could not be
    //  written, and to a question about a file that is gone; and their steps
    //  after the file work: the read an answer is about, the conflict answer
    //  after its copy, and the lost file's copy.
    void  ResolveConflictAnswer (int slot, int drive, Entry & entry, const BayQuestion & question, ChangeAction chosen, const string & savePath);
    void  ResolveLostFileAnswer (int slot, int drive, Entry & entry, const BayQuestion & question, ChangeAction chosen, const string & savePath);
    void  ReadForAnswer         (Entry & entry, ChangeAction chosen);
    void  FinishConflictAnswer  (int slot, int drive, Entry & entry, const BayQuestion & question, HRESULT hr, const string & written);
    void  SaveLostFileCopy      (int slot, int drive, Entry & entry, ChangeAction loss, const string & savePath);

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
    void  StartKeep             (int slot, int drive, uint64_t imageId, const ActionResult & result);
    void  WriteKeptCopy         (int slot, int drive, Entry & entry, const string & path, const ActionResult & result);
    void  FinishKeep            (int slot, int drive, uint64_t imageId, ActionResult result, HRESULT hr,
                                 const string & path, const ImageIdentity & identity);
    void  AskAboutLostFile      (Entry & entry, ChangeAction loss, bool isCopyCurrent);
    void  FinishAction          (int slot, int drive, Entry & entry, ActionResult result);

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
    const BayFileAccess   & m_files;
    DiskFlusher           & m_flusher;
    BayQuestionPoster     & m_questions;
    IBayRepoint           & m_repoint;
    IBayLifecycle         & m_lifecycle;
    IDriveBlock           & m_driveBlock;
};