#pragma once

#include "Pch.h"
#include "Devices/Disk/MountDiagnosis.h"

class  DiskBayTable;
class  WriteEndQueue;
struct DiskStoreHooks;





//  One insert or write-protect change, from its command to its last completion.
struct DiskAction
{
    //  Why the change was canceled, or None.
    MountFailure  canceled = MountFailure::None;

    //  Whether the machine was behind live at the command.
    bool          isPast   = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlight
//
//  The changes to the drives that the user started and whose file work isn't
//  over. The machine can't go back in history, switch or load a state in the
//  middle of one: the change would then be to a disk at another point in
//  history, or to another machine's disk. So each of those finishes the changes
//  first, and cancels one that takes too long.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChangesInFlight
{
public:
    DiskChangesInFlight (const DiskBayTable & bays, const DiskStoreHooks & hooks, const WriteEndQueue & writeEnds) :
        m_bays      (bays),
        m_hooks     (hooks),
        m_writeEnds (writeEnds)
    {
    }

    shared_ptr<DiskAction>  Start      ();
    void                    End        (const shared_ptr<DiskAction> & change);

    //  Runs the completions of the changes in flight until none is left, or
    //  until the time is over. Then the ones left are canceled for `reason`.
    void                    FinishAll  (DWORD timeoutMs, MountFailure reason);

    //  Why the change can't be made now, or None. For the step that is about to
    //  change a disk.
    MountFailure            FindReason (const DiskAction & change) const;

private:
    //  Whether the disks in the drives are from the past.
    bool                    IsPast     () const;

    const DiskBayTable              & m_bays;
    const DiskStoreHooks            & m_hooks;
    const WriteEndQueue             & m_writeEnds;
    vector<shared_ptr<DiskAction>>    m_changes;
};
