#include "Pch.h"

#include "Devices/Disk/Store/DiskChangesInFlight.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/WriteEndQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlight::Start
//
////////////////////////////////////////////////////////////////////////////////

shared_ptr<DiskAction> DiskChangesInFlight::Start()
{
    shared_ptr<DiskAction>  change = std::make_shared<DiskAction>();



    change->isPast = IsPast();
    m_changes.push_back (change);

    return change;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlight::End
//
////////////////////////////////////////////////////////////////////////////////

void DiskChangesInFlight::End (const shared_ptr<DiskAction> & change)
{
    std::erase (m_changes, change);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlight::FinishAll
//
////////////////////////////////////////////////////////////////////////////////

void DiskChangesInFlight::FinishAll (DWORD timeoutMs, MountFailure reason)
{
    HRESULT  hr = S_OK;



    if (!m_changes.empty())
    {
        hr = m_hooks.ioQueue->WaitUntil ([this] { return m_changes.empty(); }, timeoutMs);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (const shared_ptr<DiskAction> & change : m_changes)
    {
        change->canceled = reason;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlight::FindReason
//
//  A change from live isn't made to a disk from the past. One that started
//  behind live is, such as a command-line mount.
//
////////////////////////////////////////////////////////////////////////////////

MountFailure DiskChangesInFlight::FindReason (const DiskAction & change) const
{
    return (IsPast() && !change.isPast) ? MountFailure::BehindLive : change.canceled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChangesInFlight::IsPast
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChangesInFlight::IsPast() const
{
    return m_bays.IsReplaying() || m_writeEnds.IsBehindLive();
}
