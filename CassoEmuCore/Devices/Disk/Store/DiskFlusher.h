#pragma once

#include "Pch.h"

class  BayFileAccess;
class  DiskBayTable;
class  IBayRepoint;
struct ChangePrompt;
struct DiskBay;
struct DiskStoreHooks;
struct UnsavedDiskReport;





//  How a flush failure can be put to the user, which differs by what is
//  still standing when it happens.
//
//  THE DISCRIMINATOR IS NOT WHICH FUNCTION FLUSHED. What matters is
//  whether there is a bay still holding the disk, a pump still running,
//  and a thread that can raise a file dialog -- and the three moments
//  below have different answers to those.
enum class FlushMoment
{
    //  The machine is running and the bay stays: a spindown, an explicit
    //  flush, a write-protect change, a soft reset. The
    //  question goes to the shell and is answered later, and nothing is
    //  lost while it stands.
    Running,

    //  Another disk or machine takes the disk's place, whatever the answer to
    //  a question is, so a disk whose file changed goes to a new file with a
    //  notice and no question.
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





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher
//
//  Writes dirty mounted images back to their files, and writes a WOZ's
//  write-protect flag and real speed key into its file.
//
////////////////////////////////////////////////////////////////////////////////

class DiskFlusher
{
public:
    DiskFlusher (DiskBayTable         & bays,
                 const DiskStoreHooks & hooks,
                 const BayFileAccess  & files,
                 IBayRepoint          & repoint) :
        m_bays    (bays),
        m_hooks   (hooks),
        m_files   (files),
        m_repoint (repoint)
    {
    }

    HRESULT  Flush                (int slot, int drive);
    HRESULT  FlushAll             ();

    //  The first disk that couldn't be saved is in outUnsavedPath.
    HRESULT  FlushAllForReplace   (std::string & outUnsavedPath);

    //  The flushes nobody asked for: the motor spinning down, a reset and a
    //  power cycle. They do nothing while the flush hold is on or a replay is
    //  running; every other flush (eject, machine switch, exit, an explicit
    //  save) writes the disk as it stands now.
    HRESULT  FlushAllUnlessHeld   ();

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
    HRESULT  FlushEntry           (DiskBay & entry, FlushMoment moment);

    //  For a machine that isn't at live and can't be moved there: each disk
    //  that differs from its file goes to a new one at its next flush. True when one
    //  does.
    bool     LeaveNewerFiles      ();

    //  Succeeds when the guest's writes are in a file, which can be the
    //  recovery copy of a disk its format can't store.
    HRESULT  FlushBeforeReplace   (DiskBay & entry);

    //  Patches the flag byte and header CRC rather than re-serializing the
    //  image. Flushes pending guest writes first.
    HRESULT  SetImageWriteProtect (int slot, int drive, bool writeProtected);

    //  Sets the real speed key in a mounted WOZ's file and in its loaded
    //  image.
    HRESULT  SetImageRealSpeed    (int slot, int drive, bool isRealSpeed);

private:
    HRESULT  FlushEveryBay         (FlushMoment moment, std::string & outUnsavedPath);
    HRESULT  SaveBesideReadOnly    (DiskBay & entry, FlushMoment moment);
    HRESULT  SaveToNewFile         (DiskBay & entry);
    HRESULT  SaveBesideNewer       (DiskBay & entry, FlushMoment moment);
    bool     IsSameAsFile          (const DiskBay & entry) const;
    void     Report                (const DiskBay & entry, FlushMoment moment, const ChangePrompt & notice);

    static bool  IsClosing         (FlushMoment moment) { return moment == FlushMoment::ClosingWithCopies || moment == FlushMoment::ClosingInPlace; }
    static bool  IsForClient       (FlushMoment moment) { return moment == FlushMoment::EjectingForClient || IsClosing (moment); }

    void     ReportPreserveFailure (DiskBay & entry, FlushMoment moment,
                                    const string & attemptedPath, HRESULT hrKeep,
                                    const string & original);
    bool     RescueOnTheWayOut     (DiskBay & entry, const string & original);
    bool     AskAboutConflict      (DiskBay & entry, const std::string & copyPath);

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
    const BayFileAccess   & m_files;
    IBayRepoint           & m_repoint;
};
