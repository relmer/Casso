#pragma once

#include "Pch.h"

#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskFileOps.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"

class  BayFileAccess;
class  BayQuestionPoster;
class  ChangeInbox;
class  DiskFlusher;
class  IDiskFileIo;
class  WriteEndQueue;
struct BaySituation;
struct DiskBay;
struct DiskStoreHooks;

enum class BayFile;
enum class BayStep;





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor
//
//  Marks changes made to mounted images' files outside Casso as pending, and
//  picks the ChangeAction for each one once it settles. NoteExternalChange
//  may be called from any thread; everything else runs on the thread with
//  the store's token.
//
////////////////////////////////////////////////////////////////////////////////

class ExternalChangeMonitor : public IImageChangeNotes
{
public:
    ExternalChangeMonitor (DiskBayTable          & bays,
                           const DiskStoreHooks  & hooks,
                           const BayFileAccess   & files,
                           DiskFlusher           & flusher,
                           ChangeInbox           & inbox,
                           BayQuestionPoster     & questions,
                           IChangeActions        & actions,
                           IDriveBlock           & driveBlock,
                           const WriteEndQueue   & writeEnds) :
        m_bays       (bays),
        m_hooks      (hooks),
        m_files      (files),
        m_flusher    (flusher),
        m_inbox      (inbox),
        m_questions  (questions),
        m_actions    (actions),
        m_driveBlock (driveBlock),
        m_writeEnds  (writeEnds)
    {
    }

    //  Called from any thread. Puts the change in an inbox and returns.
    void         NoteExternalChange           (const string & path, ExternalChangeIntent intent,
                                               bool fromCassoExplorer = false) override;

    //  Called on the CPU thread at a moment with no disk operation in flight.
    void         ApplyPendingReload           ();

    //  Whether the file's bytes can be this disk, by a trial load.
    static bool  IsLoadable                   (const string & path, const vector<Byte> & bytes);

private:
    //  One bay's reload from the post to its end, which in a conflict is the
    //  completion of the guest's copy. The I/O thread reads the request half
    //  and writes the result half.
    struct ReloadJob
    {
        int                    slot              = 0;
        int                    drive             = 0;
        uint64_t               imageId           = 0;
        string                 path;
        ExternalChangeIntent   intent            = ExternalChangeIntent::Unstated;
        bool                   fromCassoExplorer = false;
        int64_t                lastSeenMs        = 0;
        ImageIdentity          recorded;
        IDiskFileIo          * fileIo            = nullptr;

        bool                   isHeldElsewhere   = false;
        bool                   isChanged         = false;
        HRESULT                hrRead            = S_OK;
        bool                   isExists          = false;
        bool                   isReadOnly        = false;
        bool                   isDenied          = false;
        vector<Byte>           bytes;
        ImageIdentity          current;
        string                 stamp;
        string                 freeName;

        //  Whether an earlier copy is at the conflict copy's path, set on the
        //  store's thread.
        bool                   hasEarlierCopy    = false;
    };

    //  One bay's settled change, and its steps: whether the change is due, the
    //  file work, the decision after it, moving the guest's version to a
    //  separate file in a conflict, applying the decision, and putting the
    //  question. In a conflict, FinishConflictCopy runs once the copy is
    //  written, and FinishChangedFile runs from it.
    void         ApplyPendingReloadToBay      (int slot, int drive);
    bool         IsReloadDue                  (DiskBay & entry, ExternalChangeIntent & outIntent, bool & outFromExplorer);
    static void  RunReloadWork                (ReloadJob & job, const DiskFileOps & ops);
    void         ApplyChangedFile             (const shared_ptr<ReloadJob> & job);
    void         PreserveGuestCopyForConflict (DiskBay & entry, const shared_ptr<ReloadJob> & job);
    void         FinishConflictCopy           (ReloadJob & job, HRESULT hr, const string & savePath, const ImageIdentity & identity);
    void         ReportFailedConflictCopy     (DiskBay & entry, HRESULT hr, const string & savePath);
    void         FinishChangedFile            (DiskBay & entry, const ReloadJob & job, BayStep step, bool isPreserved, const string & savePath);
    void         AskAboutChange               (DiskBay & entry, ChangeAction action, const ReloadJob & job);
    void         ReportFileChange             (const ReloadJob & job, ChangeAction action) const;

    //  BayPolicy's situation for a change to the bay's file, and what the job
    //  found at `path`.
    BaySituation    MakeSituation  (const DiskBay & entry) const;
    static BayFile  GetFile        (const ReloadJob & job, const string & path);

    int64_t      GetNowMs                     () const;

    DiskBayTable                         & m_bays;
    const DiskStoreHooks                 & m_hooks;
    const BayFileAccess                  & m_files;
    DiskFlusher                          & m_flusher;
    ChangeInbox                          & m_inbox;
    BayQuestionPoster                    & m_questions;
    IChangeActions                       & m_actions;
    IDriveBlock                          & m_driveBlock;
    const WriteEndQueue                  & m_writeEnds;

    //  Whether a bay's reload job is in flight.
    bool  m_isJobPosted[DiskBayTable::kSlotCount][DiskBayTable::kDriveCount] = {};
};
