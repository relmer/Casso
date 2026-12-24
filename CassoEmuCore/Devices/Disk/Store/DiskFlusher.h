#pragma once

#include "Pch.h"

#include "Devices/Disk/DurableCommit.h"
#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Disk/OnlyInMemoryText.h"
#include "Devices/Disk/Store/DiskBay.h"
#include "Devices/Disk/Store/DiskFileOps.h"

class  BayFileAccess;
class  BayQuestionPoster;
class  DiskBayTable;
class  IBayRepoint;
struct DiskStoreHooks;
struct UnsavedDiskReport;





//  How a flush failure can be put to the user, which differs by what is
//  still standing when it happens.
//
//  THE DISCRIMINATOR IS NOT WHICH FUNCTION FLUSHED. What matters is
//  whether there is a bay still holding the disk, a pump still running,
//  and a thread that can raise a file dialog -- and the moments below
//  have different answers to those.
enum class FlushMoment
{
    //  The machine is running, the bay stays, and a person asked for the
    //  save of one bay: an explicit flush, a write-protect change. The
    //  question goes to the shell and is answered later, and nothing is
    //  lost while it stands.
    Running,

    //  The machine is running, the bay stays, and nobody asked: every bay
    //  is saved at a spindown or a soft reset. The question goes the same way
    //  as at Running.
    Background,

    //  As Background, for every bay before reverse execution takes the machine
    //  behind live. There is no question, because an answer behind live would
    //  discard the newest writes. A failure is a notice, once per mount, and
    //  the disk's next save at live puts the question.
    GoingBehindLive,

    //  As Background, for every bay before a machine switch or a state load
    //  replaces the disks. A disk that is only in memory is saved here too.
    ReplacingAll,

    //  As ReplacingAll, with the disks in a state that is already saved. A
    //  disk that is only in memory has no copy written, no question and no
    //  notice. Any other disk's failure is a notice, since the machine that a
    //  question is about is replaced before the answer.
    ReplacingInState,

    //  The save before a mount over the bay. Only a first recovery copy is
    //  reported; a save after which writes are in no file declines the
    //  mount, and the mount's text reports it.
    Replacing,

    //  The disk is coming out. The question goes the same way, but the
    //  eject waits for it: emptying the bay is what would destroy a disk
    //  whose copy could not be written, so it does not happen until the
    //  user has said which way they want it.
    Ejecting,

    //  The process is on its way out. There is no pump left to deliver a
    //  posted question and no CPU thread to act on the answer -- but this
    //  runs on the UI thread with its apartment still up, so a blocking
    //  file dialog still works. That is the one route left, and asking
    //  through it is synchronous.
    ShuttingDown,

    //  Before an eject for a debugger client. There is no question, and the
    //  caller reports a failure, with the disk in its drive.
    EjectingForClient,

    //  Casso is closing for a debugger client, so there is no question and no
    //  notice: the caller has the results. The first saves a disk whose
    //  file can't be written to a new file. The second writes only to the
    //  disk's file.
    ClosingWithCopies,
    ClosingInPlace,
};

//  What a save that failed to write the bay's file produced.
struct FlushOutcome
{
    HRESULT  saveError        = S_OK;
    bool     isUnserializable = false;
    string   recoveryPath;
    HRESULT  recoveryError    = S_OK;

    //  At Replacing, the file another program changed and where the
    //  guest's version went instead, for the mount to report.
    string   movedFrom;
    string   movedTo;

    //  Whether that disk was only in memory before the copy, for the report.
    MemoryOnly  movedMemory   = MemoryOnly::No;
};

//  Where a save's result goes, on the store's thread: its HRESULT, and what
//  a failed save produced.
using SaveDone = std::function<void (HRESULT hr, const FlushOutcome & outcome)>;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher
//
//  Writes dirty mounted images back to their files, the copy beside a file
//  another program changed, and the recovery copy of an image that does not
//  serialize. Reports a failed save, and writes a WOZ's write-protect flag
//  and real speed key into its file.
//
////////////////////////////////////////////////////////////////////////////////

class DiskFlusher
{
public:
    using Entry = DiskBay;

    DiskFlusher (DiskBayTable         & bays,
                 const DiskStoreHooks & hooks,
                 const BayFileAccess  & files,
                 BayQuestionPoster    & questions,
                 IBayRepoint          & repoint) :
        m_bays      (bays),
        m_hooks     (hooks),
        m_files     (files),
        m_questions (questions),
        m_repoint   (repoint)
    {
    }

    //  Where a file operation's result goes: its HRESULT and the path written
    //  to or attempted.
    using PathDone = std::function<void (HRESULT hr, const string & path)>;
    using CopyDone = std::function<void (HRESULT hr, const string & path, const ImageIdentity & identity)>;

    //  A disk whose newest writes were in no file when the machine went behind
    //  live, with its tracks' generations then.
    struct UnsavedDisk
    {
        uint64_t          imageId = 0;
        string            path;
        vector<uint64_t>  generations;
        int               slot    = 0;
        int               drive   = 0;
    };

    //  One bay's save, and every bay's. The overloads with a done function
    //  return at once and call done on the store's thread when the save is
    //  over; the others return the result.
    HRESULT  Flush                (int slot, int drive);
    void     Flush                (int slot, int drive, std::function<void (HRESULT)> done);
    HRESULT  FlushAll             ();

    //  Succeeds when every disk's writes are in a file, which can be the
    //  recovery copy of a disk its format can't store. The first disk that
    //  couldn't be saved is in outUnsavedPath.
    //  isStateSaved is for a machine switch whose automatic state has the
    //  disks.
    HRESULT  FlushAllForReplace   (std::string & outUnsavedPath, bool isStateSaved = false);

    //  The flushes nobody asked for: the motor spinning down, a reset and a
    //  power cycle. They do nothing while the flush hold is on or a replay is
    //  running; every other flush (eject, machine switch, exit, an explicit
    //  save) writes the disk as it stands now. SaveAllUnlessHeld posts the
    //  file work and returns at once.
    HRESULT  FlushAllUnlessHeld   ();
    void     SaveAllUnlessHeld    ();

    //  Reverse execution's calls. SaveBeforeHistory saves every unsaved disk
    //  while the machine is live, and waits for those saves for at most
    //  s_kLeaveLiveTimeoutMs. With no unsaved disk it does no file work and has
    //  no wait. NoteBehindLive comes after it, once the machine has left live,
    //  and lists the disks whose newest writes are in no file. ReturnToLive is
    //  for a machine that is live again, or has no history.
    void     SaveBeforeHistory    ();
    void     NoteBehindLive       ();
    void     ReturnToLive         ();

    //  A state load behind live, once it has dropped the history after this
    //  point: the disks in the bays are older than their files, and the load
    //  replaces them. Until ReturnToLive a disk is saved only once it is
    //  written.
    void     NotePastVersions     ();

    //  Behind live, the disks whose newest writes are in no file.
    int      CountUnsavedAtLeave  () const { return static_cast<int> (m_unsavedAtLeave.size()); }

    //  The last flush of the process, where a blocking dialog is the only
    //  way to put a question to the user.
    HRESULT  FlushAllForShutdown  ();

    //  The flush before a debugger client's eject. When it fails, the disk
    //  must stay in the drive.
    HRESULT  FlushForClientEject  (int slot, int drive);

    //  The flush before a debugger client closes Casso, with no question or
    //  notice. Each disk that couldn't be saved to its file is added to
    //  outDisks. Without `isCopyAllowed`, no new file is written.
    void     FlushAllForClose     (bool isCopyAllowed, std::vector<UnsavedDiskReport> & outDisks);

    //  For a machine that isn't at live and can't be moved there: each disk
    //  that differs from its file goes to a new one at its next save. True
    //  when one does. No file is read, since the image has the file's bytes
    //  from its last save.
    bool     LeaveNewerFiles      ();

    //  The disks CountUnsavedAtLeave counts, which it no longer counts after
    //  this.
    std::vector<UnsavedDisk>  TakeUnsavedAtLeave ();

    //  Patches the flag byte and header CRC rather than re-serializing the
    //  image. Flushes pending guest writes first.
    HRESULT  SetImageWriteProtect (int slot, int drive, bool writeProtected);
    void     SetImageWriteProtect (int slot, int drive, bool writeProtected, std::function<void (HRESULT)> done);

    //  Sets the real speed key in a mounted WOZ's file and in its loaded
    //  image, with the file work on the I/O queue. The overload without done
    //  returns once it has run.
    HRESULT  SetImageRealSpeed    (int slot, int drive, bool isRealSpeed);
    void     SetImageRealSpeed    (int slot, int drive, bool isRealSpeed, std::function<void (HRESULT)> done);

    //  Saves a bay's disk through the I/O queue, and calls done on the
    //  store's thread when the save is over, or at once when there is
    //  nothing to save. A save requested while one is in flight for the same
    //  disk starts when that one is over, and so does one with nothing to
    //  save, so its done runs after the save in flight.
    void     Save                 (Entry & entry, FlushMoment moment, SaveDone done);

    //  Saves of a disk are deferred from DeferSaves to ResumeSaves, while other
    //  file work commits the disk's file. Called from a save's done, or with no
    //  save of the disk in flight. A save started before the work's
    //  completion would compare the file with the identity from before it.
    void     DeferSaves           (uint64_t imageId);
    void     ResumeSaves          (uint64_t imageId);

    //  Calls next, without a save, once every save of the disk in flight or
    //  deferred is over. With none in flight that is at once. Another disk can
    //  be in the bay by then.
    void     RunAfterSaves        (uint64_t imageId, std::function<void ()> next);

    //  Whether a save of the disk is in flight or deferred.
    bool     IsSaving             (uint64_t imageId) const { return m_waiting.contains (imageId); }

    //  The same save, for a caller that uses the result before it returns:
    //  with a queue that runs work on another thread, these wait for the
    //  save's completion.
    HRESULT  FlushEntry           (Entry & entry, FlushMoment moment);
    HRESULT  FlushEntry           (Entry & entry, FlushMoment moment, FlushOutcome & outOutcome);

    //  Copies the fields a save set into an outcome a caller passes in.
    static void  MergeOutcome     (const FlushOutcome & from, FlushOutcome & into);

    //  Reports a failed save to the user.
    void     ReportSaveFailure    (Entry & entry, FlushMoment moment, const FlushOutcome & outcome);

    //  Reports a guest copy written in place of a file another program
    //  changed. The text depends on what is in the drive, so the report waits
    //  for the end of every eject, mount, machine switch and state load in
    //  progress, each of which is between DeferCopyReports and
    //  ResumeCopyReports. So is the time the machine is behind live. The calls
    //  nest. `imageId` is the disk the copy was made from. While reports are
    //  deferred, a save that finds a changed file puts up no question: the disk
    //  goes to the copy and the report states it.
    void     ReportMovedCopy      (int slot, int drive, const string & original, const string & copy, uint64_t imageId = 0,
                                   MemoryOnly memory = MemoryOnly::No);
    void     DeferCopyReports     ();
    void     ResumeCopyReports    ();

    //  Removes the deferred report of the copy at `path`, for a mount that
    //  reports it with the disk it inserts. Returns whether there was one.
    bool     TakeDeferredCopy     (int slot, int drive, const string & path, string & outOriginal, MemoryOnly & outMemory);

    //  Tells the user the guest's version could not be written beside the
    //  file that displaced it: as a question where one can be answered, and
    //  as a notice where it cannot.
    void     ReportPreserveFailure (Entry & entry, FlushMoment moment,
                                    const string & attemptedPath, HRESULT hrKeep,
                                    const string & original);

    //  Puts the question of where a disk goes on the way out to the shell,
    //  and writes it there before returning. Only called at ShuttingDown. A
    //  disk whose format cannot store its writes is offered a .woz name, and
    //  any disk that does not serialize natively is written as WOZ. A chosen
    //  file that can't be written is reported and the question is put again,
    //  until a file is written or the user cancels.
    bool     RescueOnTheWayOut    (Entry & entry, const string & original, bool isUnserializable);
    HRESULT  WriteRescuedDisk     (Entry & entry, const string & chosen);

    //  The eject's question for a save to the disk's file that failed with no
    //  recovery copy. Returns whether the question was delivered, in which
    //  case the eject continues only after its answer.
    bool     AskBeforeEject       (Entry & entry, const FlushOutcome & outcome);

    //  Writes the bay's image as WOZ at `path` with a .woz extension, and
    //  makes it the bay's recovery copy, marked as reported. The bay stays on
    //  its file, whose format cannot change.
    HRESULT  WriteWozCopy         (Entry & entry, const string & path, string & outPath);

    //  A Save as answer: a native copy at `savePath`, with the bay moved onto
    //  it, or, finishing an eject, a WOZ copy when the image does not
    //  serialize natively. The path passed to done is the file written or
    //  attempted.
    void     SaveAnswerCopy       (Entry & entry, const string & savePath, bool isEjecting, PathDone done);

    //  Preserves an image that could not be serialized to its file's format,
    //  beside the original and losslessly. The original is not written.
    void     TryWriteRecoveryImage (Entry & entry, PathDone done);

    //  TryWriteRecoveryImage's steps: whether the copy this mount wrote is as
    //  it was written, and a new copy at the first free recovery name.
    bool     IsRecoveryCopyIntact  (const Entry & entry);
    HRESULT  WriteNewRecoveryImage (const Entry & entry, const vector<Byte> & wozBytes, string & outPath);

    //  Writes the bay's image to a preserved copy through the I/O queue. The
    //  path is the name to use, or empty for a free preserved-copy name; done
    //  receives the path written to or attempted, and the copy's identity.
    //
    //  SERIALIZED FROM THE MOUNTED IMAGE rather than copied from the file: the
    //  point of preserving it is that the file no longer contains this version.
    void     SaveLoadedImage      (Entry & entry, const string & path, CopyDone done);

    //  A preserved-copy path nothing is at yet.
    //
    //  THE COLLISION LOOP IS NOT OPTIONAL. Two conflicts on one image inside a
    //  second is exactly what a build loop produces, and a one-second stamp
    //  cannot keep the accumulate-rather-than-overwrite promise on its own.
    HRESULT  FindFreePreservedPath (const string & imagePath, string & outPath) const;

    //  Whether something is already at `path`, through the file seam.
    bool     DoesPathExist        (const string & path) const;

    //  Puts bytes at a path through the I/O queue, and returns once they are
    //  there. Every write of an image, a salvaged copy or a preserved copy
    //  goes through here or through the queue directly.
    HRESULT  CommitFile           (const string & path, const vector<Byte> & bytes, CommitMode mode);

    //  Whether a bay's guest writes are in a file and the disk is not only in
    //  memory, and whether its recovery copy is current and as this mount wrote
    //  it.
    bool     AreWritesSaved       (Entry & entry);
    bool     IsRecoveryCurrent    (Entry & entry);

    //  Whether a bay's disk is only in memory, for the text of a message. A
    //  disk with guest writes whose file has another program's version is
    //  MemoryOnly::No, because the texts about changes are true of it. For a
    //  path, MemoryOnly::No when no bay has the file.
    static MemoryOnly  GetMemoryOnly (const Entry & entry);
    MemoryOnly         GetMemoryOnly (const string & path) const;

    //  AreWritesSaved, for every bay.
    bool     AreAllWritesSaved    ();

private:
    //  How long a caller that uses a result waits for it, and how long a step
    //  back waits for the saves before it.
    static constexpr DWORD  s_kSyncIoTimeoutMs    = 30000;
    static constexpr DWORD  s_kLeaveLiveTimeoutMs = 2000;

    //  A result a waiting caller reads once the completion has run.
    struct IoWait
    {
        HRESULT       hr     = S_OK;
        FlushOutcome  outcome;
        bool          isDone = false;
    };

    //  One save's state from the post to the completion. The I/O thread
    //  reads the request half and writes the result half; only the store's
    //  thread calls done.
    struct SaveJob
    {
        int                slot        = 0;
        int                drive       = 0;
        uint64_t           imageId     = 0;
        FlushMoment        moment      = FlushMoment::Background;
        SaveDone           done;
        string             path;
        ImageIdentity      recorded;
        bool               hasTarget   = false;
        HRESULT            hrSerialize = S_OK;
        vector<Byte>       bytes;
        vector<uint64_t>   generations;

        //  The disk as WOZ, when it does not serialize to the file's format.
        HRESULT            hrWoz       = S_OK;
        vector<Byte>       wozBytes;

        bool               isChanged   = false;
        bool               isFileThere = false;
        HRESULT            hrCommit    = S_OK;
        ImageIdentity      after;

        //  The file is read-only, so the copy is written with no attempt to
        //  save the disk to the file.
        bool               isReadOnly  = false;

        //  The file has writes from later in the machine's history, so the
        //  copy is written with no attempt to save the disk to the file.
        bool               isFileNewer = false;

        //  The guest wrote nothing and the disk is only in memory, so a file
        //  that is back with the bay's identity is not written.
        bool               isOnlyInMemory = false;

        //  Read from the bay when the preserved copy is posted: whether an
        //  earlier copy is at its path, and whether a question about a lost
        //  file is outstanding.
        bool               hasEarlierCopy = false;
        bool               isFileLost     = false;
    };

    //  A recovery copy's state, in the same halves.
    struct RecoveryJob
    {
        int                slot         = 0;
        int                drive        = 0;
        uint64_t           imageId      = 0;
        PathDone           done;
        string             imagePath;
        string             copyPath;
        ImageIdentity      copyIdentity;
        bool               isElsewhere  = false;
        bool               isCurrent    = false;
        bool               isNameFixed  = false;
        HRESULT            hrWoz        = S_OK;
        vector<Byte>       wozBytes;
        vector<uint64_t>   generations;

        HRESULT            hr           = S_OK;
        bool               isWritten    = false;
        string             outPath;
        ImageIdentity      after;
    };

    //  A save requested while one was in flight for the same disk, or, when
    //  `next` is set, a RunAfterSaves call and no save.
    struct SaveRequest
    {
        FlushMoment             moment       = FlushMoment::Background;
        SaveDone                done;
        std::function<void ()>  next;
        bool                    isUnattended = false;
    };

    //  A guest copy to report once no report is deferred.
    struct MovedCopy
    {
        int         slot        = 0;
        int         drive       = 0;
        string      original;
        string      copy;
        uint64_t    imageId     = 0;
        bool        isReadOnly  = false;
        MemoryOnly  memory      = MemoryOnly::No;
        bool        isFileNewer = false;
    };

    //  Save's steps: whether the bay has anything to save, posting the work,
    //  the work, and the completion, which goes on to a preserved copy when
    //  the file had changed, to a recovery copy when the image would not
    //  serialize, and otherwise applies the save to the bay.
    bool           IsSaveNeeded        (Entry & entry, FlushMoment moment);
    static bool    IsFileReadOnly      (const Entry & entry);

    //  Whether the disk is as it was when Casso last read or saved its file.
    static bool    IsSameAsFile        (const Entry & entry);

    //  Whether NotePastVersions found the bay's disk, with no write since.
    bool           IsPastVersion       (const Entry & entry) const;

    //  Whether a save's completion uses the bytes from its start, because the
    //  image can be at another point in history by then.
    bool           IsCaptureUsed       (const SaveJob & job) const { return m_isBehindLive || job.moment == FlushMoment::GoingBehindLive; }

    //  After a write of the disk as it was at `generations`: the image is clean
    //  when it has not changed since, and the disk is no longer unsaved.
    void           NoteWritten         (uint64_t imageId, const vector<uint64_t> & generations);
    static void    ApplyWritten        (DiskImage & image, const vector<Byte> & bytes, const vector<uint64_t> & generations);

    //  SaveLoadedImage's and TryWriteRecoveryImage's file work, for bytes that
    //  are already serialized.
    void           WriteDiskCopy       (Entry & entry, const string & path, const vector<Byte> & bytes,
                                        const vector<uint64_t> & generations, CopyDone done);
    void           WriteRecovery       (Entry & entry, HRESULT hrWoz, const vector<Byte> & wozBytes,
                                        const vector<uint64_t> & generations, PathDone done);

    //  Whether the save is the last one before the disk is taken out of the
    //  drive or the process ends.
    static bool    IsLeaving           (FlushMoment moment);

    //  Whether Casso is closing for a debugger client, and whether the save is
    //  for one at all. Its caller has the result, so no dialog opens.
    static bool    IsClosing           (FlushMoment moment) { return moment == FlushMoment::ClosingWithCopies || moment == FlushMoment::ClosingInPlace; }
    static bool    IsForClient         (FlushMoment moment) { return moment == FlushMoment::EjectingForClient || IsClosing (moment); }

    //  The notice after a failed save of a disk that is only in memory.
    static wstring FormatOnlyInMemory  (const string & path, MemoryOnly memory, FlushMoment moment);
    void           StartSave           (Entry & entry, FlushMoment moment, SaveDone done);
    static void    RunSaveWork         (SaveJob & job, const DiskFileOps & ops);
    void           CompleteSave        (const shared_ptr<SaveJob> & job);
    void           RecordSave          (Entry & entry, const SaveJob & job);
    void           PreserveAfterChange (Entry & entry, const shared_ptr<SaveJob> & job);
    void           FinishPreserve      (const shared_ptr<SaveJob> & job, const string & original, bool isAsked,
                                        HRESULT hrKeep, const string & triedPath, const ImageIdentity & identity);
    bool           AskAboutConflict    (Entry & entry, const SaveJob & job);
    void           ReportPreservedCopy (const SaveJob & job, const string & original, const string & copy, MemoryOnly memory, FlushOutcome & outcome);
    void           AddMovedCopy        (const MovedCopy & added);
    void           SaveUnserializable  (Entry & entry, const shared_ptr<SaveJob> & job);
    void           FailInPlaceSave     (Entry & entry, const shared_ptr<SaveJob> & job, HRESULT hrFail);
    static void    RunRecoveryWork     (RecoveryJob & job, const DiskFileOps & ops);
    void           CompleteRecovery    (const shared_ptr<RecoveryJob> & job);

    //  Calls the save's done function, then starts the saves requested meanwhile.
    void           FinishSave          (uint64_t imageId, HRESULT hr, const FlushOutcome & outcome, SaveDone & done);
    void           StartWaitingSaves   (uint64_t imageId, std::vector<SaveRequest> & waiting);
    void           StartWaitingSave    (uint64_t imageId, SaveRequest & request);

    //  Whether the work in progress is for a debugger client.
    bool           IsUnattended        () const;

    //  The write-protect change's file work and completion.
    void           PatchWriteProtectFlag (int slot, int drive, uint64_t imageId, const string & path,
                                          bool isTwoImg, bool writeProtected, std::function<void (HRESULT)> done);

    //  The real speed key's file work and completion.
    void           PatchRealSpeedKey     (int slot, int drive, uint64_t imageId, const string & path,
                                          bool isRealSpeed, std::function<void (HRESULT)> done);

    //  What FlushAll and FlushAllForShutdown do once the moment is decided.
    HRESULT        FlushEveryBay       (FlushMoment moment);

    void           SendCopyReports     ();

    //  Returns once the completion for wait has run, for a caller that uses
    //  the result.
    HRESULT        WaitForIo           (const IoWait & wait);

    DiskBayTable                                  & m_bays;
    const DiskStoreHooks                          & m_hooks;
    const BayFileAccess                           & m_files;
    BayQuestionPoster                             & m_questions;
    IBayRepoint                                   & m_repoint;

    //  For each disk with a save in flight, the saves requested meanwhile.
    std::map<uint64_t, std::vector<SaveRequest>>    m_waiting;

    std::vector<MovedCopy>                          m_movedCopies;
    int                                             m_copyReportDeferrals = 0;

    //  Set from NoteBehindLive to ReturnToLive, and the disks unsaved in
    //  between.
    bool                                            m_isBehindLive        = false;
    std::vector<UnsavedDisk>                        m_unsavedAtLeave;

    //  The disks NotePastVersions found, with their tracks' generations.
    std::map<uint64_t, vector<uint64_t>>            m_pastVersions;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CopyReportDeferral
//
//  Defers the reports of guest copies for one scope.
//
////////////////////////////////////////////////////////////////////////////////

class CopyReportDeferral
{
public:
    explicit CopyReportDeferral (DiskFlusher & flusher) :
        m_flusher (flusher)
    {
        m_flusher.DeferCopyReports();
    }

    ~CopyReportDeferral()
    {
        m_flusher.ResumeCopyReports();
    }

    CopyReportDeferral             (const CopyReportDeferral &) = delete;
    CopyReportDeferral & operator= (const CopyReportDeferral &) = delete;

private:
    DiskFlusher  & m_flusher;
};
