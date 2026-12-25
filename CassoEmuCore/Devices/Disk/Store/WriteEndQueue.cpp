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
//  An action can add another, or start a bypass that runs the ones after it,
//  so each is taken off the list before it runs and the search starts over.
//  A replay runs what already happened, so nothing new happens during one.
//
////////////////////////////////////////////////////////////////////////////////

void WriteEndQueue::RunReady()
{
    bool  isRun = true;



    while (isRun && !m_bays.IsReplaying() && !m_isBehindLive)
    {
        auto  next = std::ranges::find_if (m_waiting, [this] (const Waiting & waiting) { return !IsWriting (waiting.slot, waiting.drive); });

        isRun = next != m_waiting.end();

        if (isRun)
        {
            Action  action = std::move (next->action);

            m_waiting.erase (next);
            action();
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
