#pragma once

#include "Pch.h"

class DiskBayTable;
struct DiskStoreHooks;





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue
//
//  Runs a change to a mounted disk once the guest is not partway through a
//  write to it. A save in the middle of a sector fails, since a sector format
//  can't store half of one. Write protection, or a disk out of the drive,
//  would cut the write off.
//
//  Nor does a change run while the machine is behind live, where the drive has
//  an older version of the disk than the one the user made the change to.
//
//  The motor doesn't matter, since a program can have it on forever. For the
//  thread with the store's token only.
//
////////////////////////////////////////////////////////////////////////////////

class WriteEndQueue
{
public:
    using Action = std::function<void ()>;

    WriteEndQueue (const DiskBayTable & bays, const DiskStoreHooks & hooks) :
        m_bays  (bays),
        m_hooks (hooks)
    {
    }

    //  Whether a change to the drive's disk has to wait. False during a
    //  WriteEndBypass for the drive.
    bool  IsWriting   (int slot, int drive) const;

    //  Runs the action now, or from RunReady once the write ends. Another disk
    //  can be in the bay by then.
    void  Run         (int slot, int drive, Action action);

    //  Called often. The actions for one drive run in order.
    void  RunReady    ();

    //  Back at live, the actions that were waiting run.
    void  SetBehindLive (bool isBehindLive);
    bool  IsBehindLive  () const { return m_isBehindLive; }

    //  WriteEndBypass's calls. They nest.
    void  BeginBypass (int slot, int drive);
    void  EndBypass   ();

private:
    struct Waiting
    {
        int     slot  = 0;
        int     drive = 0;
        Action  action;
    };

    const DiskBayTable           & m_bays;
    const DiskStoreHooks         & m_hooks;
    vector<Waiting>                m_waiting;
    vector<std::pair<int, int>>    m_bypassed;
    bool                           m_isBehindLive = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndBypass
//
//  For one scope, changes to a drive's disk don't wait for the end of a write,
//  and the ones that were waiting run at its start. For a disk that is about
//  to go, and for a caller that waits on the thread the guest runs on.
//
////////////////////////////////////////////////////////////////////////////////

class WriteEndBypass
{
public:
    WriteEndBypass (WriteEndQueue & queue, int slot, int drive) :
        m_queue (queue)
    {
        m_queue.BeginBypass (slot, drive);
    }

    ~WriteEndBypass()
    {
        m_queue.EndBypass();
    }

    WriteEndBypass             (const WriteEndBypass &) = delete;
    WriteEndBypass & operator= (const WriteEndBypass &) = delete;

private:
    WriteEndQueue  & m_queue;
};
