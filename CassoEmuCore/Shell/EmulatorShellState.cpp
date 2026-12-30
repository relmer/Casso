#include "Pch.h"
#include "Shell/Components/ShellStateSave.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellInput.h"
#include "Shell/Components/ShellControllers.h"
#include "Shell/Components/ShellPrinter.h"

#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/ShellHistory.h"
#include "Shell/EmulatorShellInternal.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/MachineStateFile.h"
#include "Shell/StateLoadCheck.h"
#include "Shell/MachineStateStream.h"
#include "Shell/MachineManager.h"
#include "Core/MachineCards.h"
#include "Core/TextEncoding.h"
#include "AssetBootstrap.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/HistoryEnd.h"
#include "Devices/Disk/OnlyInMemoryText.h"
#include "Devices/Disk/UnsavedDiskReport.h"
#include "Devices/Printer/PngCodec.h"
#include "Devices/Printer/RgbaImage.h"
#include "Shell/AutoStatePolicy.h"
#include "Shell/Components/ShellSettings.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "resource.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Devices/Disk/Store/DiskFlusher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShowSaveStateDialog
//
//  File > Save state. UI thread: asks where, offering the machine's name and
//  the time, and posts the path to the CPU thread, which saves the machine
//  between instructions.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ShowSaveStateDialog()
{
    HRESULT         hr     = S_OK;
    FileDialogSpec  spec;
    SYSTEMTIME      now    = {};
    fs::path        chosen;
    bool            picked = false;



    GetLocalTime (&now);

    spec.filters          = { { L"Casso machine state", std::wstring (L"*.") + MachineStateFile::kExtension } };
    spec.defaultExtension = MachineStateFile::kExtension;
    spec.defaultFileName  = MachineStateFile::MakeDefaultFileName (m_machine.GetCurrentMachineName(), now);
    spec.initialFolder    = AssetBootstrap::GetStateDirectory();

    hr = m_hostDialogs.PickFileToSave (m_hwnd, spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    PostCommand (IDM_FILE_SAVE_STATE, CpuCommandDispatcher::PathToPayload (chosen));

Error:
    if (FAILED (hr))
    {
        m_chrome->PostNotice (L"The file dialog could not be opened.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowLoadStateDialog
//
//  File > Load state. UI thread: asks which file, and posts its path to the
//  CPU thread, which loads it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ShowLoadStateDialog()
{
    HRESULT         hr     = S_OK;
    FileDialogSpec  spec;
    fs::path        chosen;
    bool            picked = false;



    spec.filters          = { { L"Casso machine state", std::wstring (L"*.") + MachineStateFile::kExtension } };
    spec.defaultExtension = MachineStateFile::kExtension;
    spec.initialFolder    = AssetBootstrap::GetStateDirectory();

    hr = m_hostDialogs.PickFileToOpen (m_hwnd, spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    RequestLoadState (chosen);

Error:
    if (FAILED (hr))
    {
        m_chrome->PostNotice (L"The file dialog could not be opened.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveMachineState
//
//  CPU thread. Writes the whole machine, its disks included as the machine
//  has them in memory, and its history, to path. No disk image file is
//  written. The file is written whole to a temporary file and renamed over
//  path, so after a write that fails partway any earlier file at path is
//  intact.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveMachineState (const std::filesystem::path & path)
{
    HRESULT            hr        = S_OK;
    uint64_t           resumeAt  = 0;
    std::vector<Byte>  thumbnail;
    std::vector<Byte>  history;
    MachineStateError  error;



    // A state without a thumbnail loads the same; the picture is only for the
    // prompt that offers to replace it.
    hr = m_renderer->CaptureStateThumbnail (thumbnail);

    if (FAILED (hr))
    {
        thumbnail.clear();
    }

    // A history that cannot be saved is left out, and the state saved
    // without it.
    hr = m_history->BuildSavedHistory (history, resumeAt);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = m_stateSave->Write (path, thumbnail, history, error);

    m_history->ReturnFromSave (resumeAt);

    CHR (hr);

    m_chrome->PostNotice (L"Machine state saved to " + path.wstring() + L".");

Error:
    if (FAILED (hr))
    {
        m_chrome->PostNotice (FormatStateError (L"saved", error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadMachineState
//
//  CPU thread. The file's bytes are loaded as LoadMachineStateBytes loads
//  them, and the outcome is posted as a notice.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::LoadMachineState (const std::filesystem::path & path)
{
    HRESULT                         hr    = S_OK;
    std::vector<Byte>               bytes;
    MachineStateError               error;
    std::vector<MachineCardChange>  changes;
    std::wstring                    notice;



    hr = ReadStateFile (path, bytes);
    CHRF (hr, error = MachineStateFile::MakeError ("file not read", "The state file could not be read."));

    hr = LoadMachineStateBytes (bytes, error, changes);
    CHR (hr);

    notice = L"Machine state loaded from " + path.wstring() + L".";

    if (!changes.empty())
    {
        notice += L" " + TextEncoding::NarrowToWide (MachineCards::DescribeChanges (changes));
    }

    m_chrome->PostNotice (notice);

Error:
    if (FAILED (hr))
    {
        m_chrome->PostNotice (FormatStateError (L"loaded", error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadMachineStateBytes
//
//  CPU thread. Parses the state, checks its disk images and cards, loads it
//  into a machine built for the check, and saves the disks in the drives,
//  before anything changes. A state another machine kind saved then opens
//  that machine, as opening a machine does. A state saved with other cards
//  rebuilds the machine with them, and settings don't change. A state with
//  the running machine's cards loads without the machine's config file. A
//  state with history replaces the history recording with the state's history
//  when this build can load it, and history starts again at the loaded point
//  when it cannot. A state with no history is a marked point in the history
//  recording, which forks there behind live. The debugger is notified of a
//  state loaded: its breakpoints and watchpoints stay, since the machine is
//  the kind that saved the state.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::LoadMachineStateBytes (
    const std::vector<Byte>         & bytes,
    MachineStateError               & outError,
    std::vector<MachineCardChange>  & outChanges)
{
    HRESULT                  hr             = S_OK;
    MachineStateContents     contents;
    bool                     isOtherMachine = false;
    bool                     isOtherCards   = false;
    bool                     isSwitched     = false;
    bool                     isForking      = false;
    bool                     isForked       = false;
    bool                     isFinished     = false;
    MachineConfig            config;
    std::optional<uint64_t>  position;
    std::string              savedCards;
    std::string              currentCards;
    std::string              settingsCards;
    std::string              problem;
    CopyReportDeferral       reports        (m_machine.GetDiskStore().GetFlusher());



    m_disks->SetIsClientLoad (m_isUnattended);

    hr = MachineStateFile::Parse (bytes, contents, outError);
    CHR (hr);

    //  The disk images are checked here, with no machine, before another
    //  machine is opened.
    hr = MachineStateFile::CheckDisks (contents, outError);
    CHR (hr);

    outChanges.clear();

    hr = MachineStateStream::ReadSavedCards (contents.machineState, savedCards);
    CHRF (hr, outError = MachineStateFile::MakeError ("damaged state file", "The file is not a complete Casso machine state."));

    isOtherMachine = contents.machineName != m_machine.GetCurrentMachineName();

    // The running machine has other cards than settings do after an automatic
    // state or a state file with other cards was loaded.
    if (!isOtherMachine)
    {
        currentCards = MachineCards::Write (m_machine.GetConfig());
        isOtherCards = savedCards != currentCards;
    }

    // These are the loads that build a machine.
    if (isOtherMachine || isOtherCards)
    {
        hr = m_machineManager->CheckCards (contents.machineName, savedCards, settingsCards, problem, &config);
        CHRF (hr, outError = MachineStateFile::MakeError ("cards not available", std::format ("The state was saved with cards that can't be built here. {}", problem).c_str()));

        hr = StateLoadCheck::Run (config, contents, nullptr, outError);
        CHR (hr);
    }
    else
    {
        hr = StateLoadCheck::Run (m_attachedConfig != nullptr ? *m_attachedConfig : m_machine.GetConfig(), contents, &m_machine, outError);
        CHR (hr);
    }

    if (isOtherMachine)
    {
        currentCards = settingsCards;
        isOtherCards = savedCards != currentCards;
    }

    if (isOtherCards)
    {
        hr = MachineCards::Compare (savedCards, currentCards, outChanges);
        CHRF (hr, outError = MachineStateFile::MakeError ("damaged state file", "The file is not a complete Casso machine state."));
    }

    // With no machine to build, every check runs here.
    if (!isOtherMachine && !isOtherCards)
    {
        hr = MachineStateFile::Check (m_machine, contents, outError);
        CHR (hr);
    }

    //  The 5.25-inch disks. Behind live this writes nothing: the disks' files
    //  have the guest's newest writes, or the load is declined. Ahead of the
    //  switch to another machine and of the history's stop, so a load declined
    //  for a disk that could not be saved changes neither.
    hr = MachineStateFile::SaveDisksFirst (m_machine, outError);
    CHR (hr);

    //  The hard disks and 3.5-inch disks are saved as they are at live, since a
    //  file can have a later write than this point in history. A machine that
    //  can't be moved to live declines the load. A sector being written at live
    //  is finished first.
    hr = m_history->MoveToLive (position);
    CHRF (hr, outError = MachineStateFile::MakeError ("history not replayed", s_kpszLiveNotReached));

    isFinished = m_machine.FinishDiskWrites();
    IGNORE_RETURN_VALUE (isFinished, true);

    hr = MachineStateFile::SaveImagesFirst (m_machine, outError);

    //  The save changed the drives' state, so history takes a boundary
    //  keyframe.
    m_machine.GetStorage().NotifyImageChanged();

    //  A state with no history forks this machine's history at the point the
    //  load was made. A switch to another machine saves this machine's history
    //  with that point, and goes to live itself.
    if (FAILED (hr) || isOtherMachine || (contents.historySection.empty() && !isOtherCards))
    {
        m_history->ReturnFromLive (position);
    }

    CHR (hr);

    //  The load goes ahead, so the history after this point is a branch. The
    //  disks in the drives here are replaced, so their files, which have newer
    //  contents, aren't written.
    isForking = !isOtherMachine && m_history->IsBehindLive();

    if (isForking)
    {
        m_machine.GetStorage().SetReplacingImages (true);

        hr       = m_debugger->DivergeHistory();
        isForked = SUCCEEDED (hr);

        if (!isForked)
        {
            m_machine.GetStorage().SetReplacingImages (false);
        }

        CHRF (hr, outError = MachineStateFile::MakeError ("history kept", s_kpszLoadNotForked));
    }

    // The switch saves the outgoing machine's automatic state as any switch
    // does, but the state being loaded replaces the incoming machine's, so
    // its automatic state is not resumed.
    if (isOtherMachine || isOtherCards)
    {
        m_isLoadingStateSwitch = true;
        hr = m_machineManager->SwitchMachine (contents.machineName, isOtherCards ? savedCards : std::string());
        m_isLoadingStateSwitch = false;
        CHRF (hr, outError = m_unsavedAtSwitch.empty() ? MachineStateFile::MakeError ("machine not opened", "The machine that saved the state could not be opened with the cards it was saved with.")
                                                       : MachineStateFile::MakeUnsavedError (m_unsavedAtSwitch, m_machine.GetDiskStore().GetFlusher().GetMemoryOnly (m_unsavedAtSwitch)));

        isSwitched = true;
    }

    hr = ApplyMachineState (contents, outError, isForked);

    //  A state with history is loaded at live, and nothing was forked for it.
    //  After a load that failed, the machine goes back to its point in history.
    if (FAILED (hr) && !isSwitched && !isForked)
    {
        m_history->ReturnFromLive (position);
    }

    CHR (hr);

Error:
    //  After a load that failed, the disks from before it are in the drives,
    //  and one that is older than its file doesn't go over it.
    if (isForked)
    {
        m_machine.GetStorage().SetReplacingImages (false);

        if (FAILED (hr))
        {
            (void) m_machine.GetStorage().LeaveNewerFiles (HistoryEnd::Discarded);
            m_machine.GetDiskStore().GetFlusher().SaveAllUnlessHeld();
        }

        m_machine.GetStorage().ReturnImagesToFiles();
    }

    if (isSwitched)
    {
        QueueImageNotices();
    }

    if (FAILED (hr) && isSwitched)
    {
        outError.detail += " The machine that saved the state is open now, and nothing was loaded into it.";
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyMachineState
//
//  CPU thread. The machine that saved the state is open, with the state's
//  cards. With areDisksSaved, the disks' files have their newest contents
//  and the disks in the drives are from earlier in history, so they aren't
//  written. The state's history replaces the machine's only once the state is
//  in, so a load that fails doesn't lose the machine's history.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::ApplyMachineState (
    MachineStateContents  & contents,
    MachineStateError     & outError,
    bool                    areDisksSaved)
{
    HRESULT                     hr         = S_OK;
    AppleSpeaker              * speaker    = nullptr;
    bool                        hasHistory = !contents.historySection.empty();
    std::vector<RestoredImage>  images;



    hr = MachineStateFile::Check (m_machine, contents, outError);
    CHR (hr);

    m_history->PrepareStateLoad();

    hr = MachineStateFile::Apply (m_machine, contents, images, outError, areDisksSaved);

    if (SUCCEEDED (hr) && hasHistory)
    {
        m_history->StopRecording();
        m_history->SetPendingHistory (std::move (contents.historySection));
        m_history->StartRecording();
    }
    else
    {
        m_history->FinishStateLoad (SUCCEEDED (hr));
    }

    CHR (hr);

    m_disks->ReportRestoredImages (images);

    //  The state has the Joyport as the players were set when it was saved.
    //  The machine reads the players as they are set now.
    if (m_input != nullptr)
    {
        m_input->GetControllers().ApplyJoyportToMachine();
    }

    speaker = m_machine.GetRefs().speaker;

    if (speaker != nullptr)
    {
        speaker->ClearTimestamps();
        speaker->BeginFrame();
    }

    m_debugger->NotifyDebugMachineChanged (fs::path (m_machine.GetCurrentMachineName()).string(), true);

    m_debugger->GetViewModel().MarkDirty();

    m_renderer->RenderFramebuffer();
    m_renderer->PublishFramebuffer();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadStateFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::ReadStateFile (
    const std::filesystem::path  & path,
    std::vector<Byte>            & outBytes)
{
    HRESULT          hr      = S_OK;
    std::ifstream    in;
    std::streamoff   size    = 0;
    bool             isOpen  = false;
    bool             hasSize = false;
    bool             isRead  = false;



    outBytes.clear();

    in.open (path, std::ios::binary | std::ios::ate);

    isOpen = in.is_open();
    CBR (isOpen);

    size = in.tellg();
    hasSize = size >= 0;
    CBR (hasSize);

    outBytes.resize (static_cast<size_t> (size));

    in.seekg (0);
    in.read (reinterpret_cast<char *> (outBytes.data()), size);

    isRead = !in.fail();
    CBR (isRead);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatStateError
//
//  "Machine state not loaded: different ROM images. The state was ..."
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::FormatStateError (
    const wchar_t            * verb,
    const MachineStateError  & error)
{
    return std::format (L"Machine state not {}: {}. {}",
                        verb,
                        fs::path (error.label).wstring(),
                        TextEncoding::Utf8ToWide (error.detail));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAutoStatePath
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path EmulatorShell::GetAutoStatePath() const
{
    return AutoStatePolicy::GetAutoStatePath (m_stateFolder.empty() ? AssetBootstrap::GetStateDirectory() : m_stateFolder, m_machine.GetCurrentMachineName());
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAutoStateSaveAction
//
////////////////////////////////////////////////////////////////////////////////

AutoStateSave EmulatorShell::GetAutoStateSaveAction() const
{
    std::error_code  ec;
    bool             hasState = std::filesystem::exists (GetAutoStatePath(), ec);



    return AutoStatePolicy::GetSaveAction (IsAutoStateEnabled(),
                                           m_isCommandLineMediaSession,
                                           hasState,
                                           m_savedStateChoice.load());
}





////////////////////////////////////////////////////////////////////////////////
//
//  StopCpuThreadAndSaveState
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StopCpuThreadAndSaveState()
{
    m_cpuManager.Stop();

    // The CPU thread released the disk store's token as it stopped. Where it
    // never started, the token is this thread's already, and claiming again
    // changes nothing.
    m_machine.ClaimDiskOwnership();

    m_stateSave->CloseDialog();
    ReportCollectedNotices();

    // The machine is quiet once the CPU thread has stopped. The window is
    // being destroyed, so a failed write is reported in a system box.
    SaveAtExit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveAtSessionEnd
//
//  No dialog opens, since Windows ends the process soon after. A disk that
//  can't be saved to its file goes to a new one beside it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveAtSessionEnd()
{
    if (!m_isSavedAtSessionEnd)
    {
        m_isSavedAtSessionEnd = true;
        m_clientClose         = UnsavedDisksChoice::Copy;

        m_printer->StopAndSavePendingStrip();
        StopCpuThreadAndSaveState();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAutoStateEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsAutoStateEnabled() const
{
    return AutoStatePolicy::IsEnabled (m_settings->GetPrefs().autoSaveMachineState, m_machine.GetConfig().isTemporary);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveAutoState
//
//  The thread that owns the machine: the CPU thread on a switch, the UI
//  thread at exit once the CPU thread has stopped. For the machine a
//  command-line launch started with its own media, an earlier automatic
//  state is replaced only if the user chose to in the prompt. The file is
//  written whole and renamed over the old one, so after a failure the
//  earlier state is intact. At exit the window is being destroyed and a
//  notice posted to it never appears, so a failure is reported in a system
//  box.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::SaveAutoState (bool isExiting)
{
    HRESULT                  hr         = S_OK;
    std::filesystem::path    path       = GetAutoStatePath();
    std::error_code          ec;
    bool                     hasState   = std::filesystem::exists (path, ec);
    bool                     isApproved = m_isAutoStateReplaceApproved.load();
    AutoStateSave            action     = AutoStateSave::Skip;
    uint64_t                 resumeAt   = 0;
    std::vector<Byte>        thumbnail;
    std::vector<Byte>        history;
    std::optional<uint64_t>  position;
    MachineStateError        error;
    bool                     isSaved    = false;



    // At exit, the history was taken before recording stopped.
    if (isExiting)
    {
        history.swap (m_exitHistory);
    }

    BAIL_OUT_IF (!IsAutoStateEnabled(), S_OK);

    //  A state that didn't load isn't replaced. While its file can't be moved,
    //  no state is saved, and the caller saves the disks to files instead.
    if (hasState && m_isAutoStateUnresumed)
    {
        hasState = SetAutoStateAside() == path;
        CBRFEx (!hasState, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION),
                error = MachineStateFile::MakeError ("the earlier state is in use", "The earlier state couldn't be loaded, and its file couldn't be moved, so it wasn't replaced."));
    }

    action = GetAutoStateSaveAction();
    BAIL_OUT_IF (action == AutoStateSave::Skip, S_OK);
    BAIL_OUT_IF (action == AutoStateSave::PromptFirst && !isApproved, S_OK);

    // A state without a thumbnail resumes the same; the picture is only for
    // the prompt that offers to replace it.
    hr = m_renderer->CaptureStateThumbnail (thumbnail);

    if (FAILED (hr))
    {
        thumbnail.clear();
    }

    // On a switch the machine is left at history's live end, as it is about
    // to go. That is also where a state with no history is saved.
    if (!isExiting)
    {
        hr = m_history->BuildSavedHistory (history, resumeAt);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = m_history->MoveToLive (position);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    hr = isExiting ? m_stateSave->WriteAtExit (path, thumbnail, history, error) : m_stateSave->Write (path, thumbnail, history, error);
    CHR (hr);

    isSaved = true;

Error:
    if (FAILED (hr) && isExiting)
    {
        ReportAtExit (FormatStateError (L"saved", error));
    }
    else if (FAILED (hr))
    {
        m_chrome->PostNotice (FormatStateError (L"saved", error));
    }

    return isSaved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveAtExit
//
//  The disks are saved before the state, so it has the new file of a disk that
//  another program changed the file of, or that was only in memory. The user
//  picks a file for a disk that can't be saved, though the state has it too,
//  because a state can be deleted or fail to load. The machine is quiet: the CPU
//  thread has stopped. File work that was in progress ends first, so an insert
//  is in the state.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveAtExit()
{
    HRESULT                                    hr      = S_OK;
    std::vector<MachineStorage::UnsavedImage>  unsaved;
    std::vector<UnsavedDiskReport>             disks;
    std::vector<UnsavedDiskReport>             copies;



    //  The disks were saved for the debugger client's reply. This has what
    //  the guest wrote since. A save in flight completes on this thread, and
    //  its failure must not open a dialog.
    if (m_clientClose.has_value())
    {
        SetNotifyFunction ([] (const wchar_t *) {});
        FinishDiskWork (kExitIoTimeoutMs);
        m_disks->SaveForClientClose (*m_clientClose, disks);
        (void) SaveAutoState (true);
        m_disks->SaveLostDisksAtExit (false);
        return;
    }

    FinishDiskWork (kExitIoTimeoutMs);

    //  The disks that are older than their files go to new files before the
    //  state is saved, so it has the new files.
    if (m_isLiveLostAtExit)
    {
        m_machine.GetDiskStore().GetFlusher().FlushAllForClose (true, copies);
    }

    for (const UnsavedDiskReport & copy : copies)
    {
        if (copy.IsSaved())
        {
            ReportAtExit (ShellDisks::FormatMoved (copy));
        }
    }

    hr = m_machine.GetDiskStore().GetFlusher().FlushAllForShutdown();
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_areDisksSavedAtExit = true;

    m_disks->FlushImagesAtExit (ImageFlush::Whole, unsaved);

    //  Each disk that wasn't saved is reported by now, and Casso closes.
    hr = m_disks->SaveUnsavedImagesAtExit (unsaved);
    IGNORE_RETURN_VALUE (hr, S_OK);

    (void) SaveAutoState (true);
    m_disks->SaveLostDisksAtExit (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveBeforeSwitch
//
//  Behind live, the state and the disks are saved as they are at live, since a
//  disk's file can have a later write than this point in history. When the
//  history can't be replayed up to live, the disks that are older than their
//  files go to new files, ahead of the state, so it has the new files.
//
//  A disk that is only in memory goes to a new file ahead of the state too.
//
//  An insert in progress ends first. The switch mounts the files that are in
//  the drives after this.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::SaveBeforeSwitch (bool isRebuild)
{
    HRESULT                  hr           = S_OK;
    HRESULT                  hrImages     = S_OK;
    HRESULT                  hrLive       = S_OK;
    bool                     isStateDue   = !isRebuild && IsAutoStateEnabled();
    bool                     isStateSaved = false;
    bool                     isFinished   = false;
    std::string              unsaved;
    std::optional<uint64_t>  position;



    m_machine.GetDiskStore().FinishDiskChanges();

    hrLive = m_history->MoveToLive (position);

    if (FAILED (hrLive))
    {
        m_history->StopRecording();
        position.reset();
    }
    else
    {
        isFinished = m_machine.FinishDiskWrites();
        IGNORE_RETURN_VALUE (isFinished, true);
    }

    if (isStateDue || FAILED (hrLive))
    {
        //  A disk that can't be saved is in the state. With no state saved, the
        //  flush below declines the switch.
        hr       = m_machine.GetDiskStore().GetFlusher().FlushAllForReplace (unsaved, isStateDue);
        hrImages = m_disks->FlushImages (isStateDue, unsaved);
        IGNORE_RETURN_VALUE (hr, S_OK);
        IGNORE_RETURN_VALUE (hrImages, S_OK);

        //  The flush can put a disk on a new file, so history takes a boundary
        //  keyframe.
        m_machine.GetStorage().NotifyImageChanged();
    }

    //  The saved history has the position the machine was at.
    if (!isRebuild)
    {
        m_history->ReturnFromLive (position);
    }

    isStateSaved = !isRebuild && SaveAutoState();

    return SaveDisksBeforeSwitch (isStateSaved, isStateSaved && isStateDue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveDisksBeforeSwitch
//
//  The history of the machine being replaced ends here, which also lets the
//  flush write. With a state saved, no write is lost when a disk can't be
//  flushed, so the switch goes ahead. A disk with a recovery copy counts as
//  saved.
//
//  With areDisksFlushed, the disks were flushed ahead of the state. Another
//  flush would report a disk that can't be saved twice.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::SaveDisksBeforeSwitch (bool isStateSaved, bool areDisksFlushed)
{
    HRESULT      hr       = S_OK;
    HRESULT      hrImages = S_OK;
    std::string  unsaved;



    m_unsavedAtSwitch.clear();
    m_isAutoStateReplaceApproved = false;

    m_history->StopRecordingAtLive();

    if (!areDisksFlushed)
    {
        hr       = m_machine.GetDiskStore().GetFlusher().FlushAllForReplace (m_unsavedAtSwitch, isStateSaved);
        hrImages = m_disks->FlushImages (isStateSaved, unsaved);
    }

    if (SUCCEEDED (hr))
    {
        hr                = hrImages;
        m_unsavedAtSwitch = unsaved;
    }

    if (isStateSaved)
    {
        hr = S_OK;
        m_unsavedAtSwitch.clear();
    }

    if (FAILED (hr))
    {
        m_debugger->GetHistory().StartRecording();
    }

    // A failed load of a state reports the disk in its error.
    if (FAILED (hr) && !m_isLoadingStateSwitch)
    {
        m_chrome->PostNotice (FormatUnsavedAtSwitch());
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatUnsavedAtSwitch
//
//  The notice for a machine switch declined because of the disk at
//  m_unsavedAtSwitch.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::FormatUnsavedAtSwitch()
{
    MemoryOnly    memory = m_machine.GetDiskStore().GetFlusher().GetMemoryOnly (m_unsavedAtSwitch);
    std::wstring  notice;



    if (memory != MemoryOnly::No)
    {
        notice = OnlyInMemoryText::FormatMachineNotChanged (m_unsavedAtSwitch, memory);
    }
    else
    {
        notice = std::format (L"\"{}\" has changes that couldn't be saved, so the machine wasn't changed.", TextEncoding::Utf8ToWide (fs::path (m_unsavedAtSwitch).filename().string()));
    }

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportAtExit
//
//  In a system box, since the window is being destroyed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReportAtExit (const std::wstring & text)
{
    if (m_clientClose.has_value())
    {
        return;
    }

    if (m_exitReport != nullptr)
    {
        m_exitReport (text);
    }
    else
    {
        MessageBoxW (nullptr, text.c_str(), L"Casso", MB_OK | MB_ICONWARNING | MB_TASKMODAL);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCollectingNotices
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetCollectingNotices (bool isCollecting)
{
    std::lock_guard<std::mutex>  lock (m_collectedMutex);



    m_isCollectingNotices = isCollecting;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryCollectNotice
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryCollectNotice (const std::wstring & text)
{
    std::lock_guard<std::mutex>  lock (m_collectedMutex);



    if (m_isCollectingNotices)
    {
        m_collectedNotices.push_back (text);
    }

    return m_isCollectingNotices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CollectNotice
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::CollectNotice (const std::wstring & text)
{
    std::lock_guard<std::mutex>  lock (m_collectedMutex);



    m_collectedNotices.push_back (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishDiskWork
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::FinishDiskWork (DWORD timeoutMs)
{
    HRESULT  hr = S_OK;



    SetCollectingNotices (true);
    hr = m_machine.GetDiskStore().GetIoQueue().WaitUntilIdle (timeoutMs);
    SetCollectingNotices (false);

    //  After a time-out, the destructor waits for the rest.
    IGNORE_RETURN_VALUE (hr, S_OK);

    ReportCollectedNotices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportCollectedNotices
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReportCollectedNotices()
{
    std::vector<std::wstring>  notices;



    {
        std::lock_guard<std::mutex>  lock (m_collectedMutex);

        notices.swap (m_collectedNotices);
    }

    for (const std::wstring & notice : notices)
    {
        ReportAtExit (notice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SaveBeforeClientClose
//
//  CPU thread, before the reply to EXIT, so the reply has the new files or the
//  reason Casso is open. A disk saved to a new file is on that file from then
//  on, also when Casso is left open for another disk. Behind live, the disks are
//  saved as they are at live, and the machine moves back after it. When the
//  history can't be replayed up to live, no disk's file is written, and
//  `choice` is for the disks that are older than their files.
//
//  The flag is set for a save that was in flight before the command: this
//  waits for it, and its failure goes to an infobar.
//
////////////////////////////////////////////////////////////////////////////////

ExitOutcome EmulatorShell::SaveBeforeClientClose (UnsavedDisksChoice choice)
{
    ExitOutcome                     outcome;
    std::vector<UnsavedDiskReport>  disks;
    std::string                     problem;
    bool                            wasUnattended = m_isUnattended;
    bool                            isFinished    = false;
    std::optional<uint64_t>         position;
    HRESULT                         hrLive        = S_OK;



    if (QueryInspectorEdits())
    {
        outcome.problem = s_kpszInspectorEdits;
        return outcome;
    }

    m_isUnattended = true;

    hrLive = m_history->MoveToLive (position);

    if (FAILED (hrLive) && choice == UnsavedDisksChoice::Fail)
    {
        m_isUnattended  = wasUnattended;
        outcome.problem = s_kpszDisksNotSaved;
        return outcome;
    }

    if (FAILED (hrLive))
    {
        m_history->StopRecording();
        position.reset();
    }
    else
    {
        //  Half a sector can't be saved.
        isFinished = m_machine.FinishDiskWrites();
        IGNORE_RETURN_VALUE (isFinished, true);
    }

    m_disks->SaveForClientClose (choice, disks);

    //  The flush changed the drives' state, so history takes a boundary
    //  keyframe. The machine can go on after this.
    m_machine.GetStorage().NotifyImageChanged();
    m_history->ReturnFromLive (position);

    m_isUnattended = wasUnattended;

    for (const UnsavedDiskReport & disk : disks)
    {
        if (disk.IsSaved())
        {
            outcome.lines.push_back (std::format ("\"{}\" was saved as \"{}\".", disk.path, disk.copyPath));
        }
        else if (choice == UnsavedDisksChoice::Discard && disk.memory != MemoryOnly::No)
        {
            outcome.lines.push_back (OnlyInMemoryText::FormatDiscardedForClient (disk.path, disk.memory));
        }
        else if (choice == UnsavedDisksChoice::Discard)
        {
            outcome.lines.push_back (std::format ("The changes to \"{}\" weren't saved.", disk.path));
        }
        else if (disk.memory != MemoryOnly::No)
        {
            problem += OnlyInMemoryText::FormatNotSavedForClient (disk.path, disk.memory) + " ";
        }
        else
        {
            problem += std::format ("\"{}\" has changes that couldn't be saved. ", disk.path);
        }
    }

    if (problem.empty())
    {
        return outcome;
    }

    for (const std::string & line : outcome.lines)
    {
        problem += line + " ";
    }

    outcome.problem = problem + "Casso is still open.";

    if (FAILED (hrLive))
    {
        m_debugger->GetHistory().StartRecording();
    }

    for (const UnsavedDiskReport & disk : disks)
    {
        if (disk.IsSaved())
        {
            m_chrome->PostNotice (TextEncoding::Utf8ToWide (std::format ("\"{}\" was saved as \"{}\".", disk.path, disk.copyPath)));
        }
        else if (disk.memory != MemoryOnly::No)
        {
            m_chrome->PostNotice (OnlyInMemoryText::FormatNotSaved (disk.path, disk.memory));
        }
        else
        {
            m_chrome->PostNotice (ChangePrompt::FormatUnsaved (disk.path));
        }
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResumeMachineState
//
//  The machine resumes with the state's disks. When another program changed a
//  hard disk's or 3.5-inch disk's file since the save, a prompt offers it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::ResumeMachineState (const MachineStateContents & contents, MachineStateError & outError)
{
    HRESULT                     hr     = S_OK;
    std::vector<RestoredImage>  images;



    hr = MachineStateFile::Apply (m_machine, contents, images, outError);
    CHR (hr);

    m_disks->ReportRestoredImages (images);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResumeAutoState
//
//  The thread that owns the machine, with history not recording: at startup
//  before the CPU thread starts, and late in a machine switch, after the
//  machine is built and power cycled and before history starts. When the
//  state does not resume, the cold-booted machine runs on, the file is moved
//  aside so no exit replaces it, and a notice with the reason appears. For a
//  damaged file, a prompt offers to delete it. A state in a format older than
//  the oldest that loads is deleted, with no notice.
//
//  A state saved with other cards rebuilds the machine with them first, and
//  settings don't change. When they can't be built, the machine runs on
//  with the cards in settings, and a notice with the reason appears.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ResumeAutoState (bool isStartup)
{
    HRESULT                       hr            = S_OK;
    HRESULT                       hrCheck       = S_OK;
    std::filesystem::path         path          = GetAutoStatePath();
    std::error_code               ec;
    bool                          hasState      = std::filesystem::exists (path, ec);
    bool                          isEnabled     = IsAutoStateEnabled();
    bool                          shouldLoad    = false;
    std::vector<Byte>             bytes;
    MachineStateContents          contents;
    MachineStateError             error;
    AppleSpeaker                * speaker       = nullptr;
    std::string                   savedCards;
    std::string                   settingsCards;
    std::string                   problem;
    ResumeCards                   cards         = ResumeCards::Settings;
    std::wstring                  machine;



    m_isAutoStateUnresumed = false;

    shouldLoad = isStartup
                 ? AutoStatePolicy::ShouldResumeAtStartup (isEnabled, m_isCommandLineMediaSession, hasState)
                 : AutoStatePolicy::ShouldResumeOnSwitch  (isEnabled, m_isLoadingStateSwitch, hasState);

    BAIL_OUT_IF (!shouldLoad, S_OK);

    hr = ReadStateFile (path, bytes);
    CHRF (hr, error = MachineStateFile::MakeError ("file not read", "The automatic state file could not be read."));

    hr = MachineStateFile::Parse (bytes, contents, error);
    CHR (hr);

    hr = MachineStateStream::ReadSavedCards (contents.machineState, savedCards);
    CHRF (hr, error = MachineStateFile::MakeError ("damaged state file", "The file is not a complete Casso machine state."));

    hrCheck = m_machineManager->CheckCards (m_machine.GetCurrentMachineName(), savedCards, settingsCards, problem);
    cards   = AutoStatePolicy::ChooseResumeCards (savedCards, settingsCards, SUCCEEDED (hrCheck));
    BAIL_OUT_IF (cards == ResumeCards::Fresh, S_OK);

    // A switch to the running machine is a rebuild, which doesn't resume
    // this state again. Its history starts again once the state is in.
    if (cards == ResumeCards::Saved)
    {
        m_isLoadingStateSwitch = true;
        hr = m_machineManager->SwitchMachine (m_machine.GetCurrentMachineName(), savedCards);
        m_isLoadingStateSwitch = false;
        CHRF (hr, error = m_unsavedAtSwitch.empty() ? MachineStateFile::MakeError ("machine not opened", "The machine could not be built with the cards it was saved with.")
                                                    : MachineStateFile::MakeUnsavedError (m_unsavedAtSwitch, m_machine.GetDiskStore().GetFlusher().GetMemoryOnly (m_unsavedAtSwitch)));

        m_debugger->GetHistory().StopRecording();
    }

    hr = ResumeMachineState (contents, error);
    CHR (hr);

    // History starts from the state's history once the machine is ready.
    m_history->SetPendingHistory (std::move (contents.historySection));

    speaker = m_machine.GetRefs().speaker;

    if (speaker != nullptr)
    {
        speaker->ClearTimestamps();
        speaker->BeginFrame();
    }

Error:
    if (AutoStatePolicy::ShouldDeleteUnresumed (hr))
    {
        std::filesystem::remove (path, ec);
    }
    else if (FAILED (hr) || cards == ResumeCards::Fresh)
    {
        path    = SetAutoStateAside();
        machine = TextEncoding::NarrowToWide (m_machine.GetConfig().name);

        if (SUCCEEDED (hr))
        {
            m_chrome->PostNotice (AutoStatePolicy::FormatFreshStart (machine, problem, path.filename().wstring()));
        }
        else if (AutoStatePolicy::IsDamaged (error.label))
        {
            ReportDamagedState (path);
        }
        else
        {
            m_chrome->PostNotice (AutoStatePolicy::FormatResumeFailure (machine, error.label, path.filename().wstring()));
        }
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAutoStateAside
//
//  The thread that owns the machine, or the UI thread in the prompt before an
//  exit. A file that another program has open can't be moved, and SaveAutoState
//  calls this again.
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path EmulatorShell::SetAutoStateAside()
{
    std::filesystem::path  path = GetAutoStatePath();
    std::filesystem::path  kept = AutoStatePolicy::GetKeptStatePath (path.parent_path(),
                                                                     m_machine.GetCurrentMachineName(),
                                                                     GetLocalFileTime (path),
                                                                     [] (const std::filesystem::path & each)
                                                                     {
                                                                         std::error_code  ec;

                                                                         return std::filesystem::exists (each, ec);
                                                                     });
    std::error_code        ec;



    std::filesystem::rename (path, kept, ec);

    m_isAutoStateUnresumed = static_cast<bool> (ec);

    return ec ? path : kept;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportDamagedState
//
//  --saved-state means that a script started Casso, and a dialog would block
//  it. No prompt opens for a file that couldn't be moved, since a later save
//  can put a good state there before the answer.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReportDamagedState (const std::filesystem::path & path)
{
    bool                                    isMoved = path != GetAutoStatePath();
    bool                                    canAsk  = isMoved && m_hwnd != nullptr && !m_isUnattended && m_savedStateChoice == SavedStateChoice::Ask;
    std::unique_ptr<std::filesystem::path>  asked   = std::make_unique<std::filesystem::path> (path);



    if (canAsk && PostMessageW (m_hwnd, (UINT) AppMessage::ShellDamagedStateAsk, 0, reinterpret_cast<LPARAM> (asked.get())))
    {
        (void) asked.release();
    }
    else
    {
        m_chrome->PostNotice (AutoStatePolicy::FormatResumeFailure (TextEncoding::NarrowToWide (m_machine.GetConfig().name), "damaged state file", path.filename().wstring()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AskAboutDamagedState
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AskAboutDamagedState (const std::filesystem::path & path)
{
    constexpr int     kDelete = 1;
    constexpr int     kKeep   = 0;
    DialogDefinition  def;
    std::error_code   ec;



    def.title          = L"Delete the damaged saved state?";
    def.icon           = DialogIcon::Warning;
    def.closeBoxResult = kKeep;
    def.body.push_back    (DialogTextRun { AutoStatePolicy::FormatDamagedQuestion (TextEncoding::NarrowToWide (m_machine.GetConfig().name), path.filename().wstring()), false, std::wstring() });
    def.buttons.push_back (DialogButton { L"Delete", kDelete, false, false, false });
    def.buttons.push_back (DialogButton { L"Keep",   kKeep,   true,  true,  false });

    if (ShowModalDialog (def) == kDelete)
    {
        std::filesystem::remove (path, ec);

        if (ec)
        {
            m_chrome->PostNotice (std::format (L"\"{}\" couldn't be deleted.", path.filename().wstring()));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReconcileCards
//
//  After a failure the cards are as they were, and the switch goes on.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReconcileCards (const std::wstring & machineName)
{
    HRESULT  hr = m_machineManager->ReconcileCards (machineName);



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRunningCardChanges
//
//  Empty when the cards in settings can't be read.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MachineCardChange> EmulatorShell::GetRunningCardChanges()
{
    std::vector<MachineCardChange>  changes;
    HRESULT                         hr      = m_machineManager->GetRunningCardChanges (changes);



    if (FAILED (hr))
    {
        changes.clear();
    }

    return changes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeleteAutoState
//
//  Before a power cycle, so the next power-on and the next launch start
//  fresh. Quitting Casso doesn't come through here and saves the state. A state
//  that didn't load isn't deleted.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DeleteAutoState()
{
    std::error_code  ec;



    if (!m_machine.GetConfig().isTemporary && !m_isAutoStateUnresumed)
    {
        std::filesystem::remove (GetAutoStatePath(), ec);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestLoadState
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RequestLoadState (const std::filesystem::path & path)
{
    PostUngatedCommand (IDM_FILE_LOAD_STATE, CpuCommandDispatcher::PathToPayload (path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestSwitchMachine
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RequestSwitchMachine (const std::string & machineName)
{
    PostUngatedCommand (IDM_FILE_OPEN, machineName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestPowerCycle
//
//  A machine running on saved cards that differ from settings is rebuilt
//  with the cards in settings, which power-cycles it and begins a new
//  history. Any other is power-cycled with kDiscardHistoryPayload, which
//  discards its history, with Esc down when it is down on the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RequestPowerCycle()
{
    DWORD        processId = 0;
    bool         isEscape  = false;
    std::string  payload   = kDiscardHistoryPayload;



    GetWindowThreadProcessId (GetForegroundWindow(), &processId);
    isEscape = processId == GetCurrentProcessId() && DxuiInputState::IsKeyDown (VK_ESCAPE);

    DeleteAutoState();

    if (isEscape)
    {
        payload += " escape";
    }

    if (GetRunningCardChanges().empty())
    {
        PostUngatedCommand (IDM_MACHINE_POWERCYCLE, payload);
    }
    else
    {
        RequestSwitchMachine (GetCurrentMachineNameNarrow());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PromptToReplaceAutoState
//
//  UI thread. For the machine a command-line launch started with its own
//  media, an existing automatic state is the user's earlier session, so
//  before it is replaced the prompt has when it was saved and its screen,
//  and the user chooses. Closing the prompt replaces nothing.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PromptToReplaceAutoState()
{
    constexpr int          kReplace    = 1;
    constexpr int          kKeep       = 0;
    constexpr float        kThumbDp    = 280.0f;
    HRESULT                hr          = S_OK;
    HRESULT                hrThumb     = S_OK;
    std::filesystem::path  path        = GetAutoStatePath();
    AutoStateSave          action      = GetAutoStateSaveAction();
    std::vector<Byte>      bytes;
    MachineStateContents   contents;
    MachineStateError      error;
    RgbaImage              thumbnail;
    DialogImage            image;
    DialogDefinition       def;
    int                    choice      = kKeep;



    m_isAutoStateReplaceApproved = false;

    BAIL_OUT_IF (action != AutoStateSave::PromptFirst, S_OK);

    hr = ReadStateFile (path, bytes);
    CHR (hr);

    //  This state wasn't read at startup. One that can't load isn't replaced.
    hr = MachineStateFile::Parse (bytes, contents, error);

    if (FAILED (hr))
    {
        path = SetAutoStateAside();
    }

    if (AutoStatePolicy::IsDamaged (error.label) && path != GetAutoStatePath())
    {
        AskAboutDamagedState (path);
    }

    CHR (hr);

    def.title = L"Replace the saved machine state?";
    def.body.push_back (DialogTextRun { std::format (L"Casso started with media from the command line, so the {} state saved {} was not resumed. "
                                                     L"Replace it with the current state?",
                                                     std::wstring (m_machine.GetConfig().name.begin(), m_machine.GetConfig().name.end()),
                                                     FormatAutoStateTime (contents.savedAtUtc, path)),
                                        false,
                                        std::wstring() });

    if (!contents.thumbnailPng.empty())
    {
        hrThumb = PngCodec::DecodeRgba (contents.thumbnailPng, thumbnail);
    }

    if (!contents.thumbnailPng.empty() && SUCCEEDED (hrThumb))
    {
        image.rgba      = std::move (thumbnail.rgba);
        image.width     = thumbnail.width;
        image.height    = thumbnail.height;
        image.displayDp = kThumbDp;
        def.image       = std::move (image);
    }

    def.buttons.push_back (DialogButton { L"Replace",       kReplace, false, false, false });
    def.buttons.push_back (DialogButton { L"Don't replace", kKeep,    true,  true,  false });
    def.closeBoxResult = kKeep;

    choice = ShowModalDialog (def);

    m_isAutoStateReplaceApproved = choice == kReplace;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatAutoStateTime
//
//  The local date and time an automatic state was saved, for the prompt. A
//  version-1 state has no save time, so the file's time is used instead.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::FormatAutoStateTime (
    uint64_t                       savedAtUtc,
    const std::filesystem::path  & path)
{
    constexpr int               kTextChars        = 128;
    ULARGE_INTEGER              ticks             = {};
    FILETIME                    utc               = {};
    FILETIME                    local             = {};
    SYSTEMTIME                  time              = {};
    wchar_t                     date[kTextChars]  = {};
    wchar_t                     clock[kTextChars] = {};



    ticks.QuadPart     = savedAtUtc;
    utc.dwLowDateTime  = ticks.LowPart;
    utc.dwHighDateTime = ticks.HighPart;

    FileTimeToLocalFileTime (&utc, &local);
    FileTimeToSystemTime    (&local, &time);

    if (savedAtUtc == 0)
    {
        time = GetLocalFileTime (path);
    }

    GetDateFormatEx (LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE,  &time, nullptr, date,  kTextChars, nullptr);
    GetTimeFormatEx (LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &time, nullptr, clock, kTextChars);

    return std::format (L"{} at {}", date, clock);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLocalFileTime
//
//  When the file was last written.
//
////////////////////////////////////////////////////////////////////////////////

SYSTEMTIME EmulatorShell::GetLocalFileTime (const std::filesystem::path & path)
{
    WIN32_FILE_ATTRIBUTE_DATA  attributes = {};
    FILETIME                   local      = {};
    SYSTEMTIME                 time       = {};



    if (GetFileAttributesExW (path.c_str(), GetFileExInfoStandard, &attributes))
    {
        FileTimeToLocalFileTime (&attributes.ftLastWriteTime, &local);
        FileTimeToSystemTime    (&local, &time);
    }

    return time;
}





