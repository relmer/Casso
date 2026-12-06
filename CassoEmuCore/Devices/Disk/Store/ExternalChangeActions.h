#pragma once

#include "Pch.h"

#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"

class  BayFileAccess;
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
                           IBayRepoint          & repoint,
                           IBayLifecycle        & lifecycle) :
        m_bays      (bays),
        m_hooks     (hooks),
        m_files     (files),
        m_flusher   (flusher),
        m_repoint   (repoint),
        m_lifecycle (lifecycle)
    {
    }

    //  Applies the user's answer to a prompt, on the thread with the store's
    //  token. `savePath` applies only to an answer of PreserveCopy.
    //  `questionPath` is the question's file: an answer is dropped when the
    //  bay is on another file by then, since that disk's question is a
    //  different one. Empty applies the answer to the bay's question.
    void  ResolvePendingChange (int slot, int drive, ChangeAction chosen,
                                const string & savePath     = string(),
                                const string & questionPath = string());

    //  `author` is passed in, because by this point the bay's pending record
    //  can be for a later write.
    void  CarryOutChangeAction (int slot, int drive, ChangeAction action,
                                const vector<Byte> & bytes, ChangeAuthor author,
                                const ImageIdentity & identity) override;

private:
    using Entry = DiskBay;

    //  ResolvePendingChange's answers: to a conflict whose copy could not be
    //  written, and to a question about a file that is gone; and their steps
    //  after the file work: the read an answer is about, the conflict answer
    //  after its copy, and the lost file's copy.
    void  ResolveConflictAnswer (int slot, int drive, Entry & entry, ChangeAction chosen, const string & savePath);
    void  ResolveLostFileAnswer (int slot, int drive, Entry & entry, ChangeAction chosen, const string & savePath);
    void  ReadForAnswer         (int slot, int drive, Entry & entry, ChangeAction chosen);
    void  FinishConflictAnswer  (int slot, int drive, Entry & entry, bool finishEject, HRESULT hr, const string & written);
    void  SaveLostFileCopy      (int slot, int drive, Entry & entry, ChangeAction asked, const string & savePath);

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
    const BayFileAccess   & m_files;
    DiskFlusher           & m_flusher;
    IBayRepoint           & m_repoint;
    IBayLifecycle         & m_lifecycle;
};