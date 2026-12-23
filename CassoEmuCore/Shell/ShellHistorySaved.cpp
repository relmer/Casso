#include "Pch.h"

#include "Shell/ShellHistory.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/CpuManager.h"
#include "Shell/IDebuggerHost.h"
#include "Shell/MachineHost.h"
#include "Shell/SavedHistory.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BuildSavedHistory
//
//  The state saved is the active path's live end, so behind live the
//  machine goes there first; the position it was at is where a load
//  resumes. A history that cannot be saved is left out of the file, which
//  then loads with history starting afresh.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellHistory::BuildSavedHistory (
    std::vector<Byte>  & outSection,
    uint64_t           & outResumePosition)
{
    HRESULT               hr       = S_OK;
    EmuCpu              * cpu      = m_machine.GetCpu();
    DiskImageStore      & store    = m_machine.GetDiskStore();
    bool                  isBehind = false;
    uint64_t              mediaId  = 0;
    SavedHistoryContents  contents;
    ReverseResult         result;



    outSection.clear();
    outResumePosition = m_machine.GetRunner().GetPosition();

    BAIL_OUT_IF (!m_isOn || !IsRecording() || cpu == nullptr, S_OK);

    //  A disk that left a bay is not saved with history yet, so neither is
    //  history whose keyframes may have it in a bay.
    BAIL_OUT_IF (store.GetRetainedMediaCount() > 0, S_OK);

    contents.resumePosition = m_machine.GetRunner().GetPosition();
    contents.resumeCycle    = cpu->GetHistoryCycles();

    isBehind = m_reverseHost->IsBehindLive();

    if (isBehind)
    {
        hr = m_reverseHost->Execute (ReverseCommand::GoLive, 0, nullptr, result);
        CHR (hr);
    }

    hr = m_machine.GetStateStream().ComputeFingerprint (contents.fingerprint);
    CHR (hr);

    hr = m_reverseHost->GetController().SaveHistory (contents.keyframes);
    CHR (hr);

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            mediaId = store.GetMediaId (slot, drive);

            if (mediaId != 0)
            {
                contents.media.push_back (SavedBayMedium { slot, drive, mediaId });
            }
        }
    }

    hr = SavedHistory::Build (contents, outSection);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        outSection.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GoLiveForFlush
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ShellHistory::GoLiveForFlush()
{
    HRESULT        hr       = S_OK;
    uint64_t       position = m_machine.GetRunner().GetPosition();
    ReverseResult  result;



    BAIL_OUT_IF (!IsBehindLive(), S_OK);

    hr = m_reverseHost->Execute (ReverseCommand::GoLive, 0, nullptr, result);
    CHR (hr);

Error:
    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReturnFromSave
//
//  A save made behind live went to the live end; the machine goes back to
//  where it was.
//
////////////////////////////////////////////////////////////////////////////////

void ShellHistory::ReturnFromSave (uint64_t resumePosition)
{
    HRESULT        hr = S_OK;
    ReverseResult  result;



    BAIL_OUT_IF (!IsRecording() || resumePosition >= m_machine.GetRunner().GetPosition(), S_OK);

    hr = m_reverseHost->Execute (ReverseCommand::Seek, resumePosition, nullptr, result);
    CHR (hr);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartFromSaved
//
//  The pending section is taken whatever happens. It must parse, come from
//  a build that saves the machine as this one does, and have the media in
//  the bays the state put there; then recording starts from it, and a save
//  made behind live goes back to where it was, paused. When it fails,
//  nothing is recording.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellHistory::StartFromSaved()
{
    HRESULT               hr          = S_OK;
    uint64_t              fingerprint = 0;
    bool                  isSameBuild = false;
    bool                  isBehind    = false;
    std::vector<Byte>     section;
    SavedHistoryContents  contents;
    ReverseResult         result;



    section.swap (m_pendingHistory);

    hr = SavedHistory::Parse (section.data(), section.size(), contents);
    CHR (hr);

    hr = m_machine.GetStateStream().ComputeFingerprint (fingerprint);
    CHR (hr);

    isSameBuild = fingerprint == contents.fingerprint;
    CBREx (isSameBuild, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = RestoreMediaIds (contents.media);
    CHR (hr);

    hr = m_reverseHost->StartRecordingFromSaved (ReverseHost::MakeSettings (m_budgetMb, static_cast<int> (KeyframeSettings::kDefaultFrames)), contents.keyframes);
    CHR (hr);

    isBehind = contents.resumePosition < m_machine.GetRunner().GetPosition();

    if (isBehind)
    {
        m_cpuManager.SetPaused (true);
        m_cpuManager.PostCommand (IDM_DEBUG_PAUSE_CHANGED, [] (IDebugCommandTarget & target) { target.NotifyDebugPauseChanged (true); });

        hr = m_reverseHost->Execute (ReverseCommand::Seek, contents.resumePosition, nullptr, result);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreMediaIds
//
//  Each bay with a medium in the saved history has one now, and no other
//  bay has one; each such medium is given the id the keyframes use for it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellHistory::RestoreMediaIds (const std::vector<SavedBayMedium> & media)
{
    HRESULT           hr         = S_OK;
    DiskImageStore  & store      = m_machine.GetDiskStore();
    size_t            mounted    = 0;
    bool              isSameBays = false;
    bool              isInBay    = false;
    DiskImage       * image      = nullptr;



    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            mounted += (store.GetMediaId (slot, drive) != 0) ? 1 : 0;
        }
    }

    isSameBays = mounted == media.size();
    CBREx (isSameBays, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (const SavedBayMedium & medium : media)
    {
        isInBay = medium.slot < DiskBayTable::kSlotCount && medium.drive < DiskBayTable::kDriveCount && store.GetMediaId (medium.slot, medium.drive) != 0;
        CBREx (isInBay, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

    for (const SavedBayMedium & medium : media)
    {
        image = store.GetImage (medium.slot, medium.drive);
        CBRA (image);

        image->SetImageId (medium.mediaId);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareStateLoad
//
////////////////////////////////////////////////////////////////////////////////

void ShellHistory::PrepareStateLoad()
{
    HRESULT   hr  = S_OK;
    EmuCpu  * cpu = m_machine.GetCpu();



    m_cyclesBeforeLoad = (cpu != nullptr) ? cpu->GetHistoryCycles() : 0;

    BAIL_OUT_IF (!IsRecording() || !m_reverseHost->IsBehindLive(), S_OK);

    hr = m_reverseHost->Fork();
    CHR (hr);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishStateLoad
//
//  The loaded state's history cycles count from the power-on before its
//  save, and may be fewer than the newest keyframe's, so they are raised to
//  those before the load. A load that succeeds gets a StateLoad entry in
//  the journal. Either way there is a boundary keyframe: after a load that
//  fails, the machine was put back from a state, with its hard disks at new
//  versions of their write logs.
//
////////////////////////////////////////////////////////////////////////////////

void ShellHistory::FinishStateLoad (bool isLoaded)
{
    HRESULT   hr  = S_OK;
    EmuCpu  * cpu = m_machine.GetCpu();



    BAIL_OUT_IF (!IsRecording() || cpu == nullptr, S_OK);

    cpu->AdvanceHistoryCycles (m_cyclesBeforeLoad);

    if (isLoaded)
    {
        m_machine.GetHostInput().Record (InputKind::StateLoad, 0, 0, std::string_view());
    }

    hr = m_reverseHost->GetController().GetSeeker().OnMachineChanged();
    CHR (hr);

Error:
    return;
}
