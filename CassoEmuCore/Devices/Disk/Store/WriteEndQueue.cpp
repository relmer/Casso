#include "Pch.h"

#include "Devices/Disk/Store/WriteEndQueue.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue::IsWriting
//
////////////////////////////////////////////////////////////////////////////////

bool WriteEndQueue::IsWriting (int slot, int drive) const
{
    bool  isBypassed = std::ranges::find (m_bypassed, std::pair (slot, drive)) != m_bypassed.end();



    return !isBypassed && m_hooks.IsDriveWriting (slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue::Run
//
////////////////////////////////////////////////////////////////////////////////

void WriteEndQueue::Run (int slot, int drive, Action action)
{
    m_waiting.push_back (Waiting { slot, drive, std::move (action) });
    RunReady();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue::RunReady
//
//  An action can add another, so the list is taken before any of them runs.
//  A replay runs what already happened, so nothing new happens during one.
//
////////////////////////////////////////////////////////////////////////////////

void WriteEndQueue::RunReady()
{
    vector<Waiting>  waiting;



    if (!m_bays.IsReplaying() && !m_isBehindLive)
    {
        waiting.swap (m_waiting);
    }

    for (Waiting & next : waiting)
    {
        if (IsWriting (next.slot, next.drive))
        {
            m_waiting.push_back (std::move (next));
        }
        else
        {
            next.action();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue::SetBehindLive
//
////////////////////////////////////////////////////////////////////////////////

void WriteEndQueue::SetBehindLive (bool isBehindLive)
{
    m_isBehindLive = isBehindLive;
    RunReady();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue::BeginBypass
//
////////////////////////////////////////////////////////////////////////////////

void WriteEndQueue::BeginBypass (int slot, int drive)
{
    m_bypassed.push_back ({ slot, drive });
    RunReady();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteEndQueue::EndBypass
//
////////////////////////////////////////////////////////////////////////////////

void WriteEndQueue::EndBypass()
{
    m_bypassed.pop_back();
}
