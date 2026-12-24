#include "Pch.h"
#include "Shell/Components/ShellStateSave.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellInput.h"
#include "Shell/Components/ShellControllers.h"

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
#include "Devices/Disk/OnlyInMemoryText.h"
#include "Devices/Disk/UnsavedDiskReport.h"
#include "Devices/Printer/PngCodec.h"
#include "Devices/Printer/RgbaImage.h"
#include "Shell/AutoStatePolicy.h"
#include "Shell/Components/ShellSettings.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Dialogs/HistoryTimelineView.h"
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

    (void) TryLoadState (chosen);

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
//  has them in memory, to path. No disk image file is written. The file is
//  written whole to a temporary file and renamed over path, so after a write
//  that fails partway any earlier file at path is intact.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveMachineState (const std::filesystem::path & path)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  thumbnail;
    MachineStateError  error;



    // A state without a thumbnail loads the same; the picture is only for the
    // prompt that offers to replace it.
    hr = m_renderer->CaptureStateThumbnail (thumbnail);

    if (FAILED (hr))
    {
        thumbnail.clear();
    }

    hr = m_stateSave->Write (path, thumbnail, error);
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
//  the running machine's cards loads without the machine's config file.
//  History is dropped and starts again at the loaded point, and the debugger
//  is notified of a state loaded: its breakpoints and watchpoints stay, since
//  the machine is the kind that saved the state.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::LoadMachineStateBytes (
    const std::vector<Byte>         & bytes,
    MachineStateError               & outError,
    std::vector<MachineCardChange>  & outChanges)
{
    HRESULT                       hr             = S_OK;
    MachineStateContents          contents;
    AppleSpeaker                * speaker        = nullptr;
    bool                          isOtherMachine = false;
    bool                          isOtherCards   = false;
    bool                          isSwitched     = false;
    MachineConfig                 config;
    std::optional<uint64_t>       position;
    std::string                   savedCards;
    std::string                   currentCards;
    std::string                   settingsCards;
    std::string                   problem;
    std::vector<RestoredImage>    images;
    CopyReportDeferral            reports        (m_machine.GetDiskStore().GetFlusher());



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
        isOtherCards = !MachineCards::AreSame (savedCards, currentCards, !contents.hasImages);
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
        isOtherCards = !MachineCards::AreSame (savedCards, currentCards, !contents.hasImages);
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
    //  can't be moved to live declines the load.
    hr = m_debugger->GetHistory().MoveToLive (position);
    CHRF (hr, outError = MachineStateFile::MakeError ("history not replayed", s_kpszLiveNotReached));

    hr = MachineStateFile::SaveImagesFirst (m_machine, outError);

    if (FAILED (hr))
    {
        m_debugger->GetHistory().ReturnFromLive (position);
    }

    CHR (hr);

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

    hr = MachineStateFile::Check (m_machine, contents, outError);
    CHR (hr);

    m_debugger->GetHistory().StopRecording();

    hr = MachineStateFile::Apply (m_machine, contents, images, outError);

    m_debugger->GetHistory().StartRecording();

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

    // The machine is quiet once the CPU thread has stopped. The window is
    // being destroyed, so a failed write is reported in a system box.
    SaveAtExit();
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
    HRESULT                hr         = S_OK;
    std::filesystem::path  path       = GetAutoStatePath();
    std::error_code        ec;
    bool                   hasState   = std::filesystem::exists (path, ec);
    bool                   isApproved = m_isAutoStateReplaceApproved.load();
    AutoStateSave          action     = AutoStatePolicy::GetSaveAction (IsAutoStateEnabled(),
                                                                        m_isCommandLineMediaSession,
                                                                        hasState,
                                                                        m_savedStateChoice.load());
    std::vector<Byte>      thumbnail;
    MachineStateError      error;
    bool                   isSaved    = false;



    BAIL_OUT_IF (action == AutoStateSave::Skip, S_OK);
    BAIL_OUT_IF (action == AutoStateSave::PromptFirst && !isApproved, S_OK);

    // A state without a thumbnail resumes the same; the picture is only for
    // the prompt that offers to replace it.
    hr = m_renderer->CaptureStateThumbnail (thumbnail);

    if (FAILED (hr))
    {
        thumbnail.clear();
    }

    hr = isExiting ? m_stateSave->WriteAtExit (path, thumbnail, error) : m_stateSave->Write (path, thumbnail, error);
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
//  The disks are flushed before the state is saved, so it has the disk's new
//  file when a changed file sends the disk to one. The machine is quiet: the
//  CPU thread has stopped. A state has the writes of a disk that couldn't be
//  flushed, so the user picks a file for that disk only when no state is saved.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveAtExit()
{
    std::vector<MachineStorage::UnsavedImage>  unsaved;
    bool                                       isSaved = false;
    std::vector<UnsavedDiskReport>             disks;
    std::vector<UnsavedDiskReport>             copies;



    //  The disks were saved for the debugger client's reply. This has what
    //  the guest wrote since. A save in flight completes on this thread, and
    //  its failure must not open a dialog.
    if (m_clientClose.has_value())
    {
        SetNotifyFunction ([] (const wchar_t *) {});
        m_disks->SaveForClientClose (*m_clientClose, disks);
        (void) SaveAutoState (true);
        return;
    }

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
            ReportAtExit (ChangePrompt::FormatNewerFile (copy.path, copy.copyPath));
        }
    }

    m_disks->FlushImagesAtExit (m_isLiveLostAtExit ? ImageFlush::Whole : ImageFlush::File, unsaved);

    isSaved = SaveAutoState (true);

    if (isSaved)
    {
        m_disks->ReportUnsavedAtExit (unsaved);
    }
    else
    {
        m_disks->FlushImagesAtExit       (ImageFlush::Whole, unsaved);
        m_disks->SaveUnsavedImagesAtExit (unsaved);
    }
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
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::SaveBeforeSwitch (bool isRebuild)
{
    HRESULT                  hr           = S_OK;
    HRESULT                  hrImages     = S_OK;
    HRESULT                  hrLive       = S_OK;
    bool                     isStateSaved = false;
    std::string              unsaved;
    std::optional<uint64_t>  position;



    hrLive = m_debugger->GetHistory().MoveToLive (position);

    if (FAILED (hrLive))
    {
        m_debugger->GetHistory().StopRecording();

        //  A disk that isn't saved here is reported by the flushes below.
        hr       = m_machine.GetDiskStore().GetFlusher().FlushAllForReplace (unsaved);
        hrImages = m_disks->FlushImages (false, unsaved);
        IGNORE_RETURN_VALUE (hr, S_OK);
        IGNORE_RETURN_VALUE (hrImages, S_OK);
    }

    isStateSaved = !isRebuild && SaveAutoState();

    return SaveDisksBeforeSwitch (isStateSaved);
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
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::SaveDisksBeforeSwitch (bool isStateSaved)
{
    HRESULT      hr       = S_OK;
    HRESULT      hrImages = S_OK;
    std::string  unsaved;



    m_unsavedAtSwitch.clear();
    m_isAutoStateReplaceApproved = false;

    m_debugger->GetHistory().StopRecording();

    hr       = m_machine.GetDiskStore().GetFlusher().FlushAllForReplace (m_unsavedAtSwitch, isStateSaved);
    hrImages = m_disks->FlushImages (isStateSaved, unsaved);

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
//  EmulatorShell::SaveBeforeClientClose
//
//  CPU thread, before the reply to EXIT, so the reply has the new files or the
//  reason Casso is open. A disk saved to a new file is on that file from then
//  on, also when Casso is left open for another disk. Behind live, the disks are
//  saved as they are at live, and the machine moves back after it, unless a
//  disk is on a new file. When the history can't be replayed up to live, no
//  disk's file is written, and `choice` is for the disks that are older than
//  their files.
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
    std::optional<uint64_t>         position;
    HRESULT                         hrLive        = S_OK;



    if (QueryInspectorEdits())
    {
        outcome.problem = s_kpszInspectorEdits;
        return outcome;
    }

    m_isUnattended = true;

    hrLive = m_debugger->GetHistory().MoveToLive (position);

    if (FAILED (hrLive) && choice == UnsavedDisksChoice::Fail)
    {
        m_isUnattended  = wasUnattended;
        outcome.problem = s_kpszDisksNotSaved;
        return outcome;
    }

    if (FAILED (hrLive))
    {
        m_debugger->GetHistory().StopRecording();
        position.reset();
    }

    m_disks->SaveForClientClose (choice, disks);

    // Going back in history would put a disk saved to a new file on its old
    // one again.
    if (std::ranges::none_of (disks, &UnsavedDiskReport::IsSaved))
    {
        m_debugger->GetHistory().ReturnFromLive (position);
    }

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
//  state does not resume, the cold-booted machine runs on, the file is not
//  modified, and a notice with the reason appears. A state saved before
//  states stored the machine's cards is deleted instead, with no notice.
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
    else if (FAILED (hr))
    {
        m_chrome->PostNotice (AutoStatePolicy::FormatResumeFailure (std::wstring (m_machine.GetConfig().name.begin(), m_machine.GetConfig().name.end()),
                                                                    error.label));
    }
    else if (cards == ResumeCards::Fresh)
    {
        m_chrome->PostNotice (AutoStatePolicy::FormatFreshStart (TextEncoding::NarrowToWide (m_machine.GetConfig().name), problem));
    }

    return;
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
//  MakeHistoryWarningDialog
//
////////////////////////////////////////////////////////////////////////////////

DialogDefinition EmulatorShell::MakeHistoryWarningDialog (
    HistoryWarning                       reason,
    const std::wstring                 & line,
    std::shared_ptr<IDialogBodyExtra>    timeline)
{
    DialogDefinition  def;
    const wchar_t   * proceed = L"Power cycle";



    if (reason == HistoryWarning::SwitchMachine)
    {
        proceed = L"Switch machine";
    }
    else if (reason == HistoryWarning::LoadState)
    {
        proceed = L"Load state";
    }

    def.title     = L"Casso Wayback Machine";
    def.icon      = DialogIcon::Warning;
    def.bodyExtra = std::move (timeline);
    def.body.push_back (DialogTextRun { line, false, std::wstring() });
    def.buttons.push_back (DialogButton { proceed,   kProceed, true,  false, false });
    def.buttons.push_back (DialogButton { L"Cancel", 0,        false, true,  false });

    return def;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPowerCycleLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetPowerCycleLine (const std::wstring & machine)
{
    return std::format (L"Power cycling the {} discards its history.", machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSwitchMachineLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetSwitchMachineLine (const std::wstring & newMachine, const std::wstring & machine)
{
    return std::format (L"Switching to the {} discards the {}'s history.", newMachine, machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLoadStateLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetLoadStateLine (const std::wstring & machine)
{
    return std::format (L"Loading a state discards the {}'s history.", machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFirmwareRestartLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetFirmwareRestartLine (const std::wstring & machine)
{
    return std::format (L"Restarting the {} to load the card's firmware discards its history.", machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMachineDisplayName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetMachineDisplayName() const
{
    return TextEncoding::NarrowToWide (m_machine.GetConfig().name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowHistoryWarning
//
//
//  With history, the history timeline is below the warning's text, view
//  only.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::ShowHistoryWarning (
    HistoryWarning         reason,
    const std::wstring   & line)
{
    std::shared_ptr<HistoryTimelineView>  timeline;
    ShellHistory                        * history = (m_debugger != nullptr) ? &m_debugger->GetHistory() : nullptr;



    if (history != nullptr && history->HasHistory())
    {
        timeline = std::make_shared<HistoryTimelineView> (history->GetThumbnails());
    }

    return ShowModalDialog (MakeHistoryWarningDialog (reason, line, timeline)) == kProceed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfirmPowerCycle
//
//  The automatic state is deleted here, so the next power-on and the next
//  launch start fresh. Quitting Casso doesn't come through here and saves
//  the state. The warning is about the history, so it is shown only when
//  there is history.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::ConfirmPowerCycle()
{
    std::error_code  ec;
    ShellHistory   * history   = (m_debugger != nullptr) ? &m_debugger->GetHistory() : nullptr;
    bool             isProceed = history == nullptr || !history->HasHistory() ||
                                 ShowHistoryWarning (HistoryWarning::PowerCycle, GetPowerCycleLine (GetMachineDisplayName()));



    if (isProceed && !m_machine.GetConfig().isTemporary)
    {
        std::filesystem::remove (GetAutoStatePath(), ec);
    }

    return isProceed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfirmSwitchMachine
//
//  A switch saves the running machine's automatic state, so only the saved
//  history is lost, and without history there is no warning.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::ConfirmSwitchMachine (const std::wstring & newMachine)
{
    ShellHistory  * history = (m_debugger != nullptr) ? &m_debugger->GetHistory() : nullptr;



    if (history == nullptr || !history->HasHistory())
    {
        return true;
    }

    return ShowHistoryWarning (HistoryWarning::SwitchMachine, GetSwitchMachineLine (newMachine, GetMachineDisplayName()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfirmLoadState
//
//  Every load starts history again at the loaded point, whatever machine
//  type saved the state.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::ConfirmLoadState()
{
    ShellHistory  * history = (m_debugger != nullptr) ? &m_debugger->GetHistory() : nullptr;



    if (history == nullptr || !history->HasHistory())
    {
        return true;
    }

    return ShowHistoryWarning (HistoryWarning::LoadState, GetLoadStateLine (GetMachineDisplayName()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryLoadState
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryLoadState (const std::filesystem::path & path)
{
    bool  isProceed = ConfirmLoadState();



    if (isProceed)
    {
        PostConfirmedCommand (IDM_FILE_LOAD_STATE, CpuCommandDispatcher::PathToPayload (path));
    }

    return isProceed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPowerCycle
//
//  A machine running on saved cards that differ from settings is rebuilt
//  with the cards in settings, which power-cycles it and begins a new
//  history. Any other is power-cycled with kDiscardHistoryPayload, which
//  discards its history, with Esc down when it is down on the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryPowerCycle()
{
    DWORD        processId = 0;
    bool         isEscape  = false;
    bool         isProceed = false;
    std::string  payload   = kDiscardHistoryPayload;



    GetWindowThreadProcessId (GetForegroundWindow(), &processId);
    isEscape  = processId == GetCurrentProcessId() && DxuiInputState::IsKeyDown (VK_ESCAPE);
    isProceed = ConfirmPowerCycle();

    if (isEscape)
    {
        payload += " escape";
    }

    if (isProceed && GetRunningCardChanges().empty())
    {
        PostConfirmedCommand (IDM_MACHINE_POWERCYCLE, payload);
    }
    else if (isProceed)
    {
        PostConfirmedCommand (IDM_FILE_OPEN, TextEncoding::WideToNarrow (m_machine.GetCurrentMachineName()));
    }

    return isProceed;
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
    std::error_code        ec;
    bool                   hasState    = std::filesystem::exists (path, ec);
    AutoStateSave          action      = AutoStatePolicy::GetSaveAction (IsAutoStateEnabled(),
                                                                         m_isCommandLineMediaSession,
                                                                         hasState,
                                                                         m_savedStateChoice.load());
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

    hr = MachineStateFile::Parse (bytes, contents, error);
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
    WIN32_FILE_ATTRIBUTE_DATA   attributes        = {};
    wchar_t                     date[kTextChars]  = {};
    wchar_t                     clock[kTextChars] = {};
    bool                        hasFileTime       = false;



    ticks.QuadPart     = savedAtUtc;
    utc.dwLowDateTime  = ticks.LowPart;
    utc.dwHighDateTime = ticks.HighPart;

    if (savedAtUtc == 0)
    {
        hasFileTime = GetFileAttributesExW (path.c_str(), GetFileExInfoStandard, &attributes) != FALSE;
    }

    if (hasFileTime)
    {
        utc = attributes.ftLastWriteTime;
    }

    FileTimeToLocalFileTime (&utc, &local);
    FileTimeToSystemTime    (&local, &time);

    GetDateFormatEx (LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE,  &time, nullptr, date,  kTextChars, nullptr);
    GetTimeFormatEx (LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &time, nullptr, clock, kTextChars);

    return std::format (L"{} at {}", date, clock);
}





