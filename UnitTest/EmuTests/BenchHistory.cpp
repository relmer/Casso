#include "Pch.h"

#include "BenchHistory.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/HistoryEnd.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::BenchHistory
//
////////////////////////////////////////////////////////////////////////////////

BenchHistory::BenchHistory (DiskImageStore & store, int slot, int drive) :
    m_store (store),
    m_slot  (slot),
    m_drive (drive)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::SetPoint
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::SetPoint()
{
    if (!m_isRecording)
    {
        m_store.SetPositionSource (&m_position);
        m_store.SetMediaRetention (true);
        m_isRecording = true;
    }

    m_past = Capture();
    m_position++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::GoBack
//
//  As ReverseSeeker::LeaveLive does, and then the load of a keyframe.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::GoBack()
{
    DiskFlusher       & flusher = m_store.GetFlusher();
    CopyReportDeferral  reports  (flusher);



    flusher.SaveBeforeHistory();

    m_position++;
    m_live = Capture();

    m_store.SetFlushHold (true);
    flusher.NoteBehindLive();
    m_isBehind = true;

    Load (m_past);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::GoLive
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::GoLive()
{
    Load (m_live);
    BecomeLive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::GoLiveOlder
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::GoLiveOlder()
{
    m_position = m_live.position;
    BecomeLive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::GoOn
//
//  As ReverseSeeker::OnMachineChanged does.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::GoOn()
{
    m_other = m_live;

    m_store.SetFlushHold (false);
    (void) m_store.GetFlusher().LeaveNewerFiles (HistoryEnd::Discarded);
    (void) m_store.GetFlusher().TakeUnsavedAtLeave();
    BecomeLive();
    m_store.GetFlusher().SaveAllUnlessHeld();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::Cut
//
//  As ReverseSeeker::CutAfter does.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::Cut()
{
    m_store.SetFlushHold (false);
    (void) m_store.GetFlusher().LeaveNewerFiles (HistoryEnd::NotReplayed);
    (void) m_store.GetFlusher().TakeUnsavedAtLeave();
    BecomeLive();
    m_store.GetFlusher().SaveAllUnlessHeld();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::Stop
//
//  As ReverseController::Stop does.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::Stop()
{
    m_store.SetFlushHold (false);
    m_store.SetReplaying (false);

    if (m_isBehind)
    {
        (void) m_store.GetFlusher().LeaveNewerFiles (HistoryEnd::NotReplayed);
        (void) m_store.GetFlusher().TakeUnsavedAtLeave();
        m_store.GetFlusher().ReturnToLive();
    }

    m_store.SetMediaRetention (false);
    m_isBehind    = false;
    m_isRecording = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::FailToLeave
//
//  As ReverseSeeker::LeaveLive does when the keyframe of the live end fails.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::FailToLeave()
{
    DiskFlusher       & flusher = m_store.GetFlusher();
    CopyReportDeferral  reports  (flusher);



    flusher.SaveBeforeHistory();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::SwitchBranch
//
//  As ReverseSeeker::SwitchBranch does.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::SwitchBranch()
{
    DiskFlusher       & flusher = m_store.GetFlusher();
    CopyReportDeferral  reports  (flusher);



    if (!m_isBehind)
    {
        flusher.SaveBeforeHistory();

        m_position++;
        m_live = Capture();
    }

    std::swap (m_live, m_other);

    Load (m_live);

    m_store.SetReplaying (true);
    m_store.SetFlushHold (false);
    flusher.ReturnToBranchFile (m_slot, m_drive, m_live.path);

    BecomeLive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::Prune
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::Prune()
{
    m_store.PruneRetainedMedia (m_live.position + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::Capture
//
////////////////////////////////////////////////////////////////////////////////

BenchHistory::Point BenchHistory::Capture() const
{
    DiskImage    * image = m_store.GetImage (m_slot, m_drive);
    StateWriter    writer;
    Point          point;



    point.position = m_position;
    point.mediaId  = m_store.GetMediaId (m_slot, m_drive);
    point.path     = m_store.GetSourcePath (m_slot, m_drive);

    if (image != nullptr)
    {
        AssertSucceeded (image->SaveState (writer), L"SaveState");
        point.state = writer.GetBytes();
    }

    return point;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::Load
//
//  As MachineStateStream does: the disk in the bay first, then its tracks.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::Load (const Point & point)
{
    bool           isChanged = false;
    DiskImage    * image     = nullptr;
    StateReader    reader (point.state);



    AssertSucceeded (m_store.SeatMedia (m_slot, m_drive, point.mediaId, isChanged), L"SeatMedia");

    image      = m_store.GetImage (m_slot, m_drive);
    m_position = point.position;

    if (image != nullptr)
    {
        AssertSucceeded (image->LoadState (reader), L"LoadState");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory::BecomeLive
//
//  As ReverseSeeker::BecomeLive does.
//
////////////////////////////////////////////////////////////////////////////////

void BenchHistory::BecomeLive()
{
    m_isBehind = false;

    m_store.SetFlushHold (false);
    m_store.SetReplaying (false);
    m_store.GetFlusher().ReturnToLive();
}





