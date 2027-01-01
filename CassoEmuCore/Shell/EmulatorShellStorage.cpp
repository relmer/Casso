#include "Pch.h"
#include "AssetBootstrap.h"
#include "CassoExplorer/Model/KnownFolderStore.h"

#include "Shell/DiskDriveCommands.h"
#include "Shell/EmulatorShell.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/Components/ShellChrome.h"
#include "Config/UserConfigStore.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/DiskManager.h"
#include "Shell/EmulatorShellInternal.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Devices/Disk/DriveImageRule.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Devices/Disk/FloppyDiskHistory.h"
#include "Devices/Disk/WriteProtectChange.h"
#include "Shell/BootDriveRule.h"
#include "Shell/DiskMenuRule.h"
#include "Shell/DiskPortChainRule.h"
#include "Shell/DriveDropRule.h"
#include "Shell/Layout/DriveLabel.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Ui/Settings/SlotCards.h"
#include "Shell/TapeManager.h"
#include "Core/JsonParser.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Seams/IHostDialogs.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Debugger/DroppedFiles.h"
#include "Core/TextEncoding.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/DebugMemoryView.h"
#include "Machines/Apple3/Apple3System.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetDropAction
//
//  A file dropped on a drive mounts there and one dropped on the recorder is
//  inserted into it, when DriveImageRule passes the image for that drive.
//  A BASIC program loads wherever it is dropped except on the recorder; on
//  the rest of the window, a disk or a tape is ignored, so a drop that misses
//  a drive mounts nothing.
//
////////////////////////////////////////////////////////////////////////////////

EmulatorShell::DropAction EmulatorShell::GetDropAction (int tag, const std::wstring & path)
{
    if (tag == ShellTapeDeck::kTapeDropTag)
    {
        return TapeImageLoader::IsTapeFileExtension (path) ? DropAction::InsertTape : DropAction::None;
    }

    if (tag != kScreenDropTag && ImageClassifier::IsImageExtension (fs::path (path).extension().wstring()))
    {
        return DropAction::MountDisk;
    }

    return DroppedFiles::IsBasicProgramFile (path) ? DropAction::LoadBasic : DropAction::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnFileDropped
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnFileDropped (int tag, const std::wstring & path)
{
    ReceivingDrive  drive;
    DriveAddress    address;
    ImageClass      image;



    switch (GetDropAction (tag, path))
    {
    case DropAction::InsertTape:
    case DropAction::MountDisk:
        //  Any other drop does nothing: no mount, no eject and no message,
        //  since the cursor over that drive was the no-drop cursor.
        image = ImageClassifier::Classify (m_machine.GetStorage().GetBlockMediaFileIo(), TextEncoding::WideToUtf8 (path));

        if (!TryGetDropDrive (tag, drive, address) || !DriveImageRule::Accepts (drive, image))
        {
            break;
        }

        //  A drop is a hand-off like an insert from another tool: its folder
        //  joins the known-folder list once the mount succeeds, with nobody to
        //  answer.
        if (drive.kind == ReceivingDriveKind::Floppy525 && address.slot == DriveDropRule::kDiskIiSlot)
        {
            m_disks->GetIntentReplies().NoteInsert (address.drive, fs::path (path).string(), nullptr);
        }

        InsertInDrive (address, drive.kind, GetDropDriveLabel (tag), path);
        break;

    case DropAction::LoadBasic:
        LoadDroppedBasic (path);
        break;

    default:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::RegisterScreenDropTarget
//
//  The whole window as a drop target, registered first after the hit
//  tester is cleared so the drives and the recorder, registered after it,
//  are picked ahead of it where they lie.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RegisterScreenDropTarget()
{
    RECT  client = {};



    if (m_hwnd == nullptr || !GetClientRect (m_hwnd, &client) || IsRectEmpty (&client))
    {
        return;
    }

    m_uiShell.GetHitTester().Register (DxuiHitRect { client, DxuiHitSlot::Custom, kScreenDropTag });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::LoadDroppedBasic
//
//  UI thread. The file is read and its program tokenized here; the CPU
//  thread writes it into memory (LoadBasicProgram).
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::LoadDroppedBasic (const std::wstring & path)
{
    std::ifstream      file     (fs::path (path), std::ios::binary);
    std::vector<Byte>  bytes    ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    std::vector<Byte>  tokenized;
    std::string        error;
    std::wstring       name     = fs::path (path).filename().wstring();
    bool               isPosted = false;



    if (!file.good() && !file.eof())
    {
        m_chrome->ShowNotice (name + L" could not be read.");
        return;
    }

    if (IsBusinessBasicMachine() ? !TryGetDroppedBusinessBasic (bytes, tokenized, error) : !DroppedFiles::TryGetBasicProgram (path, bytes, tokenized, error))
    {
        m_chrome->ShowNotice (name + L" was not loaded as a BASIC program: " + TextEncoding::NarrowToWide (error));
        return;
    }

    isPosted = PostCommand (IDM_BASIC_LOAD, CpuCommandDispatcher::MakeBasicPayload (path, tokenized));

    //  Not posted after a no to the question about the history.
    if (isPosted)
    {
        m_chrome->ShowNotice (L"Loaded " + name + L" as the BASIC program.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsBusinessBasicMachine
//
//  An Apple /// outside Apple II emulation, where Applesoft's addresses are
//  other software's memory and the BASIC is Business BASIC.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsBusinessBasicMachine()
{
    return m_machine.GetApple3() != nullptr && !m_machine.GetApple3()->GetVideo().IsEmulationMode();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::TryGetDroppedBusinessBasic
//
//  UI thread. False with the reason for a listing that does not tokenize,
//  and when the interpreter is not in memory or has no room for the
//  program, which LoadBasicProgram checks again before it writes.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryGetDroppedBusinessBasic (const std::vector<Byte> & bytes, std::vector<Byte> & tokenized, std::string & error)
{
    DebugMemoryView                           view  (m_machine);
    std::unique_ptr<BusinessBasicProgram>     basic = BasicProgramFactory::CreateBusinessBasic (view);
    std::vector<BusinessBasicProgram::Write>  writes;



    if (basic == nullptr)
    {
        error = BasicProgramFactory::kNoBusinessBasic;
        return false;
    }

    if (!DroppedFiles::TryGetBusinessBasicProgram (bytes, basic->GetRelease(), tokenized, error))
    {
        return false;
    }

    if (!basic->TryMakeLoadWrites (tokenized, writes))
    {
        error = BusinessBasicProgram::kNoRoom;
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::LoadBasicProgram
//
//  CPU thread. Written as BASICLOAD writes it, and noted as a debugger's
//  edit is, so history replays it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::LoadBasicProgram (const std::filesystem::path & path, const std::vector<Byte> & tokenized)
{
    DebugMemoryView                           view (m_machine);
    std::unique_ptr<BusinessBasicProgram>     basic;
    std::vector<BusinessBasicProgram::Write>  writes;
    Byte                                      low  = 0;
    Byte                                      high = 0;



    if (IsBusinessBasicMachine())
    {
        basic = BasicProgramFactory::CreateBusinessBasic (view);

        if (basic == nullptr || !basic->TryMakeLoadWrites (tokenized, writes))
        {
            return;
        }

        for (const BusinessBasicProgram::Write & write : writes)
        {
            view.TryPoke (write.at, write.value);
        }
    }
    else
    {
        view.TryPeek (ApplesoftProgram::kMemSiz,              low);
        view.TryPeek ((Word) (ApplesoftProgram::kMemSiz + 1), high);

        for (const auto & [address, write] : ApplesoftProgram::MakeLoadWrites (tokenized, (Word) (low | (high << 8))))
        {
            for (size_t i = 0; i < write.size(); i++)
            {
                view.TryPoke ((Word) (address + i), write[i]);
            }
        }
    }

    m_machine.NoteDebuggerEdit();
    m_machine.GetStartMonitor().NoteHostFile (TextEncoding::WideToNarrow (path.native()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetDropDriveLabel
//
//  The drive under a drop tag, as the staged-image infobar states it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetDropDriveLabel (int tag)
{
    const DriveBarFan  & fan       = m_chrome->GetDriveBarFan().GetFan();
    int                  index     = 0;
    int                  barClass  = 0;
    int                  entry     = 0;
    bool                 isExtra   = DriveDropRule::TryGetExtraIndex (tag, index);
    bool                 isBar     = DriveDropRule::TryGetBarEntry (tag, barClass, entry);



    if (isExtra && index < m_scene->GetScene().GetExtraCount())
    {
        return DriveLabel::GetTitle (m_scene->GetScene().GetExtraDrive (index), true);
    }

    if (isBar && barClass < fan.GetClassCount() && entry < fan.GetEntryCount (barClass))
    {
        return DriveLabel::GetTitle (fan.GetDrive (barClass, entry), true);
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::InsertInDrive
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::InsertInDrive (const DriveAddress & address, ReceivingDriveKind kind, const std::wstring & label, const std::wstring & path)
{
    HRESULT  hr = S_OK;



    if (address.isRecorder)
    {
        m_tapeDeck->InsertTape (path);
        return true;
    }

    //  A hard disk's image takes a restart, which is confirmed first.
    if (kind == ReceivingDriveKind::HardDisk)
    {
        ChangeHardDiskImage (address.slot, address.drive, label, path);
        return true;
    }

    if (kind != ReceivingDriveKind::Floppy525)
    {
        m_disks->MountCardFloppy (address.slot, address.drive, path);
        return true;
    }

    hr = m_disks->Mount (address.slot, address.drive, path);

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::RunModalPicker
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::RunModalPicker (HWND owner, PickerRequest request, PickerOutcome & outOutcome)
{
    return m_drivePickers->RunModal (owner, std::move (request), outOutcome);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetHardDiskBlocks
//
////////////////////////////////////////////////////////////////////////////////

uint32_t EmulatorShell::GetHardDiskBlocks (int slot, int port) const
{
    for (const SlotConfig & config : m_machine.GetConfig().slots)
    {
        if (config.slot == slot && config.enabled && port >= 0 && (size_t) port < config.ports.size())
        {
            const BlockDriveSpec *  drive = BlockDeviceCatalog::FindDrive (config.ports[(size_t) port].device);

            return (drive != nullptr) ? drive->maxBlocks : 0;
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::TryGetDropDrive
//
//  The drive under a drop tag: a Disk II drive, the recorder, or a drive on
//  the desk or the drive bar that takes a disk while the machine runs.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryGetDropDrive (int tag, ReceivingDrive & outDrive, DriveAddress & outAddress)
{
    const DriveBarFan  & fan       = m_chrome->GetDriveBarFan().GetFan();
    int                  index     = 0;
    int                  barClass  = 0;
    int                  entry     = 0;
    bool                 isExtra   = DriveDropRule::TryGetExtraIndex (tag, index);
    bool                 isBar     = DriveDropRule::TryGetBarEntry (tag, barClass, entry);
    const DeskDrive    * deskDrive = nullptr;



    outDrive   = ReceivingDrive();
    outAddress = DriveAddress();

    if (DriveDropRule::IsRecorderTag (tag))
    {
        outDrive.kind         = ReceivingDriveKind::Recorder;
        outAddress.isRecorder = true;
        return true;
    }

    if (DriveDropRule::IsDiskIiTag (tag))
    {
        outDrive.kind    = ReceivingDriveKind::Floppy525;
        outAddress.slot  = DriveDropRule::kDiskIiSlot;
        outAddress.drive = tag;
        return true;
    }

    if (isExtra && index < m_scene->GetScene().GetExtraCount())
    {
        deskDrive = &m_scene->GetScene().GetExtraDrive (index);
    }
    else if (isBar && barClass < fan.GetClassCount() && entry < fan.GetEntryCount (barClass))
    {
        deskDrive = &fan.GetDrive (barClass, entry);
    }

    if (deskDrive == nullptr)
    {
        return false;
    }

    outAddress.slot  = deskDrive->slot;
    outAddress.drive = deskDrive->drive;

    return DriveDropRule::TryGetReceivingDrive (deskDrive->model, GetHardDiskBlocks (deskDrive->slot, deskDrive->drive), outDrive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsDropAccepted
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsDropAccepted (int tag, const ImageClass & image)
{
    ReceivingDrive  drive;
    DriveAddress    address;
    bool            hasDrive = TryGetDropDrive (tag, drive, address);



    return hasDrive && DriveImageRule::Accepts (drive, image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SetSecondDriveConnected
//
//  Makes the same live change Settings makes (the command ejects a disk from
//  a drive being removed and lays out the chrome again), then saves it, since
//  no Settings OK will follow to save it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetSecondDriveConnected (bool connected)
{
    if (!m_disks->IsSecondDriveOffered() || connected == m_disks->ShouldShowExternalDrive())
    {
        return;
    }

    HandleCommand (connected ? IDM_DRIVE_EXTERNAL_CONNECT : IDM_DRIVE_EXTERNAL_DISCONNECT);
    SaveStorageDevices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SetTapeRecorderConnected
//
//  Disconnecting ejects the tape first, which writes back anything recorded
//  onto it, since a disconnected recorder has no tape. The recorder is
//  removed from the drive band, the fullscreen strip and the desk scene
//  alike, which all check IsTapeRecorderShown.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetTapeRecorderConnected (bool connected)
{
    if (!m_tapeDeck->MachineHasCassettePort() || connected == m_tapeDeck->IsRecorderConnected())
    {
        return;
    }

    if (!connected && m_tapeDeck->GetManager() != nullptr)
    {
        m_tapeDeck->GetManager()->Eject();
    }

    if (!connected)
    {
        m_drivePickers->Close (DriveAddress { 0, 0, true });
    }

    m_tapeDeck->SetRecorderConnected (connected);

    m_chrome->ReflowChromeForMachineChange();
    SaveStorageDevices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SaveStorageDevices
//
//  Writes which storage devices are connected into the machine's saved
//  settings: the second drive in the machine's port or its Disk ][ card's,
//  and the recorder in $cassoUiPrefs.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveStorageDevices()
{
    SaveMachineSettings ([this] (SettingsPanelState & state)
    {
        if (m_disks->IsSecondDriveOffered())
        {
            state.SetSecondDriveAttached (m_disks->ShouldShowExternalDrive());
        }

        state.SetTapeRecorderConnected (m_tapeDeck->IsRecorderConnected());
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SaveHardDiskImage
//
//  Writes a hard disk's new image into the machine's saved settings, where
//  the Machine tab has it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveHardDiskImage (int slot, int drive, const std::string & path)
{
    SaveMachineSettings ([slot, drive, &path] (SettingsPanelState & state)
    {
        HRESULT  hr = state.SetSlotPortImage (slot, (size_t) drive, path);



        IGNORE_RETURN_VALUE (hr, S_OK);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::MakeHardDiskChangeDialog
//
////////////////////////////////////////////////////////////////////////////////

DialogDefinition EmulatorShell::MakeHardDiskChangeDialog (const std::wstring & driveTitle, const std::wstring & fileName)
{

    DialogDefinition  def;



    def.title = L"Change hard disk image";
    def.icon  = DialogIcon::Warning;
    def.body.push_back (DialogTextRun { std::format (L"Changing the image in {} to {} requires a reboot.", driveTitle, fileName), false, std::wstring() });
    def.buttons.push_back (DialogButton { L"Reboot", kHardDiskChangeReboot, true,  false, false });
    def.buttons.push_back (DialogButton { L"Cancel", 0,                     false, true,  false });

    return def;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::ChangeHardDiskImage
//
//  UI thread. On Reboot the image is attached on the CPU thread, which
//  reboots the machine once it is attached; on Cancel nothing changes.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ChangeHardDiskImage (const DeskDrive & drive, const std::wstring & path)
{
    ChangeHardDiskImage (drive.slot, drive.drive, m_scene->GetDriveTitle (drive), path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::ChangeHardDiskImage
//
//  As above, for a drive given by its address and title, as a drive's picker
//  has it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ChangeHardDiskImage (int slot, int drive, const std::wstring & driveTitle, const std::wstring & path)
{
    int  choice = 0;



    m_chrome->HideTooltips();

    choice = ShowModalDialog (MakeHardDiskChangeDialog (driveTitle, fs::path (path).filename().wstring()));

    if (choice == kHardDiskChangeReboot)
    {
        PostCommand (IDM_HARDDISK_ATTACH, std::format ("{} {} {}", slot, drive, TextEncoding::WideToUtf8 (path)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::ChangePortDrive
//
//  The chain is saved with the machine, and the machine is rebuilt from it
//  on the CPU thread, as Machine configuration's machine switch does. A swap
//  removes the drive and plugs in one of the other size, which goes where
//  the firmware looks for its kind.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ChangePortDrive (PortDriveChange change, const std::string & device, size_t nth)
{
    m_chrome->HideTooltips();

    SaveMachineSettings ([&device, change, nth] (SettingsPanelState & state)
    {
        if (change != PortDriveChange::PlugIn)
        {
            state.RemoveDiskPortDrive (device, nth);
        }

        if (change == PortDriveChange::PlugIn)
        {
            state.AddDiskPortDrive (device);
        }
        else if (change == PortDriveChange::Swap)
        {
            state.AddDiskPortDrive (DiskPortChainRule::GetSwapDevice (device));
        }
    });

    RequestSwitchMachine (GetCurrentMachineNameNarrow());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddPortDriveRows
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddPortDriveRows (const std::string & device, int nth, std::vector<DxuiPopupMenuItem> & items)
{
    const EmulatorCommands  & commands = m_chrome->GetMainMenu().GetCommands();



    items.push_back (DxuiPopupMenuItem::ForSeparator());

    if (nth >= 0)
    {
        auto  unplug = std::make_shared<DxuiCommand>();



        unplug->label    = L"Deta&ch drive";
        unplug->dispatch = [this, device, nth] () { ChangePortDrive (PortDriveChange::Unplug, device, (size_t) nth); };

        items.push_back (DxuiPopupMenuItem::ForCommand (unplug));

        if (!DiskPortChainRule::GetSwapDevice (device).empty())
        {
            auto  swap = std::make_shared<DxuiCommand>();



            swap->label     = (device == kpszApple35DriveDevice) ? L"S&wap for a 5.25-inch drive" : L"S&wap for a 3.5-inch drive";
            swap->dispatch  = [this, device, nth] () { ChangePortDrive (PortDriveChange::Swap, device, (size_t) nth); };
            swap->isVisible = [this, device] () { return DiskPortChainRule::CanSwap (m_machine.GetConfig(), device); };

            items.push_back (DxuiPopupMenuItem::ForCommand (swap));
        }
    }

    items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_STORAGE_ATTACH_APPLE35)));
    items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_STORAGE_ATTACH_FLOPPY)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::MakeRelabeled
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DxuiCommand> EmulatorShell::MakeRelabeled (const std::shared_ptr<const DxuiCommand> & command, const wchar_t * label)
{
    std::shared_ptr<DxuiCommand>  copy;



    if (command == nullptr)
    {
        return command;
    }

    copy            = std::make_shared<DxuiCommand> (*command);
    copy->label     = label;
    copy->labelText = nullptr;

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::BrowseHardDisk
//
//  The drive's picker, whose pick is confirmed and attached as a drop is.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::BrowseHardDisk (const DeskDrive & drive)
{
    m_drivePickers->OpenForDeskDrive (drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SaveMachineSettings
//
//  Applies `edit` to the machine's saved settings, through the same document
//  Settings writes.
//
//  Read fresh from disk each time, so a Machine configuration sheet open alongside is not
//  overwritten by a stale copy -- and Settings re-reads the drive state on OK
//  for the same reason.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SaveMachineSettings (const std::function<void (SettingsPanelState &)> & edit)
{
    HRESULT  hr = EditSavedMachine ([&edit] (SettingsPanelState & state)
    {
        edit (state);
        return S_OK;
    });



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::EditSavedMachine
//
//  Reads the running machine's saved settings, applies `edit`, and writes
//  them back, through the same document Settings writes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::EditSavedMachine (const std::function<HRESULT (SettingsPanelState & state)> & edit)
{
    HRESULT             hr                = S_OK;
    std::string         machineNameNarrow = GetCurrentMachineNameNarrow();
    std::wstring        configRelPath     = std::wstring (L"Machines\\") + m_machine.GetCurrentMachineName() +
                                            L"\\" + m_machine.GetCurrentMachineName() + L".json";
    fs::path            configPath        = PathResolver::FindFile (PathResolver::BuildSearchPaths (
                                                PathResolver::GetExecutableDirectory(),
                                                PathResolver::GetWorkingDirectory()),
                                                configRelPath);
    JsonValue           defaultJson;
    JsonParseError      parseErr;
    std::ifstream       configFile;
    std::stringstream   ss;



    BAIL_OUT_IF (m_settings->GetConfigStore() == nullptr || configPath.empty(), HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    configFile.open (configPath);
    BAIL_OUT_IF (!configFile.good(), HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    ss << configFile.rdbuf();

    hr = JsonParser::Parse (ss.str(), defaultJson, parseErr);
    CHRA (hr);

    hr = SettingsPanelState::EditSaved (*m_settings->GetConfigStore(), m_settings->GetFileSystem(), machineNameNarrow, defaultJson, edit);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddStorageMenuRows
//
//  A device's right-click menu. A drive's is the same rows as its submenu of
//  the Storage menu (AddDriveMenuRows); the recorder's is the switch
//  that connects it, then the Storage menu's tape commands, so their
//  enabled state matches the menu's.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddStorageMenuRows (int device, std::vector<DxuiPopupMenuItem> & items)
{
    const EmulatorCommands  & commands = m_chrome->GetMainMenu().GetCommands();
    std::vector<int>          ids;



    if (device >= kStorageMenuBar)
    {
        const DriveBarFan  & fan   = m_chrome->GetDriveBarFan().GetFan();
        int                  c     = (device - kStorageMenuBar) / ShellDeskScene::kBarDropClassStride;
        int                  entry = (device - kStorageMenuBar) % ShellDeskScene::kBarDropClassStride;



        if (entry < fan.GetEntryCount (c))
        {
            AddDriveMenuRows (fan.GetDrive (c, entry), items);
        }

        return;
    }

    if (device >= kStorageMenuDeskExtra)
    {
        if (device - kStorageMenuDeskExtra < m_scene->GetScene().GetExtraCount())
        {
            AddDriveMenuRows (DeskDrivePlan::GetMountDrive (m_scene->GetScene().GetExtraDrive (device - kStorageMenuDeskExtra)), items);
        }

        return;
    }

    if (device != kStorageMenuRecorder)
    {
        AddDriveMenuRows (m_scene->GetDiskIiDrive (device), items);
        return;
    }

    ids = { IDM_STORAGE_RECORDER, 0, IDM_TAPE_INSERT, IDM_TAPE_PLAY, IDM_TAPE_STOP, IDM_TAPE_REWIND,
            IDM_TAPE_FASTFORWARD, IDM_TAPE_EJECT };

    for (int id : ids)
    {
        items.push_back (id == 0 ? DxuiPopupMenuItem::ForSeparator() : DxuiPopupMenuItem::ForCommand (commands.Find (id)));
    }

    ids.clear();

    // Every device's menu ends with the auto-hide switch, since the drives and
    // the recorder appear and disappear together, then the recorder's place row.
    ids.push_back (0);
    ids.push_back (IDM_VIEW_AUTOHIDE_DRIVES);
    ids.push_back (IDM_VIEW_RECORDER_ON_DESK);

    for (int id : ids)
    {
        items.push_back (id == 0 ? DxuiPopupMenuItem::ForSeparator() : DxuiPopupMenuItem::ForCommand (commands.Find (id)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddDriveBarMenuRows
//
//  The menu for a right-click on the drive bar away from any device: the
//  drives and the recorder that can be attached, then the auto-hide switch
//  and the recorder's place row that end every device's menu.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddDriveBarMenuRows (std::vector<DxuiPopupMenuItem> & items)
{
    const EmulatorCommands  & commands = m_chrome->GetMainMenu().GetCommands();
    const int                 ids[]    = { IDM_STORAGE_ATTACH_APPLE35, IDM_STORAGE_ATTACH_FLOPPY, IDM_STORAGE_DRIVE2,
                                           IDM_STORAGE_RECORDER, 0, IDM_VIEW_AUTOHIDE_DRIVES, IDM_VIEW_RECORDER_ON_DESK };



    for (int id : ids)
    {
        items.push_back (id == 0 ? DxuiPopupMenuItem::ForSeparator() : DxuiPopupMenuItem::ForCommand (commands.Find (id)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddViewMenuRows
//
//  The menu for a right-click on the picture or on the desk scene away from
//  any drive: show or hide the monitor frame, the Apple /// and the //c
//  switch bar, each row only where it applies. The desk scene adds Reset view,
//  since the menu opens on the click that used to start a double-click reset
//  of the scene.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddViewMenuRows (std::vector<DxuiPopupMenuItem> & items)
{
    const EmulatorCommands  & commands = m_chrome->GetMainMenu().GetCommands();



    if (DeskSceneActive())
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_VIEW_MONITOR_FRAME)));
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_VIEW_APPLE3_CASE)));
    }

    if (MachineHasCaseSwitches())
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_VIEW_SWITCH_BAR)));
    }

    if (DeskSceneActive())
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_VIEW_RESET_SIZE)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetFocusedStorageDevice
//
//  The drive with the keyboard focus, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorShell::GetFocusedStorageDevice() const
{
    for (const DriveWidget & drive : m_disks->GetDriveChrome())
    {
        if (drive.IsFocused())
        {
            return drive.GetDrive();
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetStorageMenuAnchor
//
//  Where a drive's menu opens for the keyboard: under the drive on the drive
//  bar, then the flat widget, then the drive in the desk scene. With none
//  of them on screen, at the bottom left of the picture.
//
////////////////////////////////////////////////////////////////////////////////

POINT EmulatorShell::GetStorageMenuAnchor (int drive) const
{
    const DriveBarFan  & fan    = m_chrome->GetDriveBarFan().GetFan();
    RECT                 anchor = {};
    bool                 isMade = false;



    for (int c = 0; m_chrome->GetDriveBarFan().IsVisible() && c < fan.GetClassCount(); c++)
    {
        for (int entry = 0; !isMade && entry < fan.GetEntryCount (c); entry++)
        {
            isMade = fan.IsSlotShown (c, entry) && DeskDrivePlan::IsMainDiskII (fan.GetDrive (c, entry)) && fan.GetDrive (c, entry).drive == drive;
            anchor = isMade ? fan.GetSlotRect (c, entry) : anchor;
        }
    }

    for (const DriveWidget & widget : m_disks->GetDriveChrome())
    {
        if (!isMade && widget.IsVisible() && widget.GetDrive() == drive)
        {
            anchor = widget.GetOuterRect();
            isMade = anchor.right > anchor.left;
        }
    }

    if (!isMade && DeskSceneActive() && drive >= 0 && drive < m_scene->GetScene().Composition().driveCount)
    {
        anchor = m_scene->GetScene().Composition().driveRectPx[drive];
        isMade = anchor.right > anchor.left;
    }

    if (!isMade)
    {
        anchor = m_viewportBoundsPx;
    }

    return POINT { anchor.left, anchor.bottom };
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::TryGetContextMenu
//
//  The menu of the focused drive for the keyboard, or of what is under the
//  pointer: a storage device, the Apple /// away from its drive, the drive
//  bar, the switch bar, then the picture. `isOnDesk` is for a click on the
//  desk scene, whose view menu opens anywhere that has no other menu.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryGetContextMenu (const DxuiContextMenuRequest & request, bool isOnDesk, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    int  x      = request.pointPx.x;
    int  y      = request.pointPx.y;
    int  device = request.isKeyboard ? GetFocusedStorageDevice() : StorageDeviceAt (x, y);



    outAt = request.pointPx;

    if (device >= 0)
    {
        AddStorageMenuRows (device, outItems);
        outAt = request.isKeyboard ? GetStorageMenuAnchor (device) : outAt;
    }
    else if (request.isKeyboard)
    {
        //  Nothing else with the keyboard focus has a menu.
    }
    else if (m_scene->IsOverApple3Case (x, y))
    {
        AddViewMenuRows (outItems);
    }
    else if (IsOnDriveBar (x, y))
    {
        AddDriveBarMenuRows (outItems);
    }
    else if (IsOnSwitchBar (x, y))
    {
        outItems.push_back (DxuiPopupMenuItem::ForCommand (m_chrome->GetMainMenu().GetCommands().Find (IDM_VIEW_SWITCH_BAR)));
    }
    else if (isOnDesk || PtInRect (&m_viewportBoundsPx, request.pointPx))
    {
        AddViewMenuRows (outItems);
    }

    return !outItems.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::ShowContextMenu
//
//  Every context menu of the window opens here. A right-click on the drive
//  bar also marks the drive under it as its class's last clicked drive.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::ShowContextMenu (const DxuiContextMenuRequest & request, bool isOnDesk)
{
    std::vector<DxuiPopupMenuItem>  items;
    POINT                           atPx  = {};
    bool                            hasIt = m_host != nullptr && TryGetContextMenu (request, isOnDesk, items, atPx);



    if (hasIt)
    {
        if (!request.isKeyboard)
        {
            m_chrome->MarkDriveBarRecent (request.pointPx);
        }

        DxuiContextMenu::Show (*m_host, atPx.x, atPx.y, std::move (items));
    }

    return hasIt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsOnSwitchBar
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsOnSwitchBar (int x, int y) const
{
    POINT  pt  = { x, y };
    RECT   bar = m_chrome->GetSwitchBar().GetBounds();



    return IsSwitchBarShown() && bar.right > bar.left && PtInRect (&bar, pt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsOnDriveBar
//
//  Whether a client point is on the docked drive band or on the auto-hide
//  strip while it is on screen.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsOnDriveBar (int x, int y) const
{
    POINT  pt    = { x, y };
    RECT   band  = m_chrome->GetDriveBand().GetBounds();
    RECT   strip = m_scene->GetStripRectPx();



    return (band.bottom > band.top && PtInRect (&band, pt)) ||
           (m_scene->IsStripShowing() && PtInRect (&strip, pt));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddFloppyRows
//
//  The disk's commands, then the drive's place on the port. Rows that don't
//  apply are left out: the Disk II commands on a 3.5-inch drive, "Unplug
//  drive" on a built-in drive, and the plug-in and swap rows the port has no
//  room for.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddFloppyRows (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items)
{
    const EmulatorCommands  & commands = m_chrome->GetMainMenu().GetCommands();
    bool                      isDiskIi = DeskDrivePlan::IsMainDiskII (drive);
    int                       menu     = isDiskIi ? m_disks->GetMenuIndex (drive.drive) : -1;
    bool                      isFirst  = (menu == 0);
    std::string               device;
    int                       nth      = -1;



    // A machine's second Disk II is connected and disconnected here.
    if (isDiskIi && !isFirst && m_machine.GetApple3() == nullptr && !DiskPortChainRule::IsOffered (m_machine.GetConfig()))
    {
        // The drive number is in the menu's title, so it isn't in the row.
        items.push_back (DxuiPopupMenuItem::ForCommand (MakeRelabeled (commands.Find (IDM_STORAGE_DRIVE2),
                                                                       m_disks->ShouldShowExternalDrive() ? L"Detac&h drive" : L"Attac&h drive")));
        items.push_back (DxuiPopupMenuItem::ForSeparator());
    }

    if (ShellDeskScene::IsSecondDiskII (drive))
    {
        AddSecondDiskIiRows (drive, items);
    }
    else if (menu >= 0)
    {
        using Kind = DiskDriveCommands::Kind;

        items.push_back (DxuiPopupMenuItem::ForCommand (MakeRelabeled (commands.Find (DiskDriveCommands::GetCommand (Kind::Insert,    menu)), L"&Insert disk...")));
        AddSwapDiskRow (drive, items);
        items.push_back (DxuiPopupMenuItem::ForCommand (MakeRelabeled (commands.Find (DiskDriveCommands::GetCommand (Kind::Eject,     menu)), L"&Eject disk")));
        auto  wp = std::make_shared<DxuiCommand> (*commands.Find (DiskDriveCommands::GetCommand (Kind::ImageWriteProtect, menu)));

        // The number in the menu's title isn't in an empty drive's row either.
        wp->labelText = [mainText = wp->labelText, mainLabel = wp->label] ()
        {
            std::wstring  text = mainText ? mainText() : mainLabel;

            return (text == mainLabel) ? std::wstring (L"&Write-protect disk") : text;
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (wp));
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (DiskDriveCommands::GetCommand (Kind::Salvage,           menu))));
        items.push_back (DxuiPopupMenuItem::ForCommand (MakeRelabeled (commands.Find (DiskDriveCommands::GetCommand (Kind::Inspect,   menu)), L"Inspect &disk...")));
        items.push_back (DxuiPopupMenuItem::ForCommand (MakeRelabeled (commands.Find (DiskDriveCommands::GetCommand (Kind::Thumbnail, menu)), L"Save screenshot as the disk's thu&mbnail")));

        auto  realSpeed = std::make_shared<DxuiCommand>();

        realSpeed->label     = L"Load at &real speed";
        realSpeed->dispatch  = [this, drive] () { m_disks->ToggleRealSpeed (FloppyMedium::FiveQuarterInch, 6, drive.drive); };
        realSpeed->isChecked = [this, drive] () { return m_disks->IsRealSpeed (FloppyMedium::FiveQuarterInch, 6, drive.drive); };
        realSpeed->isEnabled = [this, drive] () { return !m_disks->GetMountedImagePath (drive.drive).empty(); };
        items.push_back (DxuiPopupMenuItem::ForCommand (realSpeed));
    }
    else
    {
        auto  insert = std::make_shared<DxuiCommand>();
        auto  eject  = std::make_shared<DxuiCommand>();



        insert->label    = L"&Insert disk...";
        insert->dispatch = [this, drive, isDiskIi] () { isDiskIi ? m_disks->BrowseForDisk (drive.drive) : m_scene->BrowseDeskDrive (drive); };
        eject->label     = L"&Eject disk";
        eject->dispatch  = [this, drive] () { m_disks->EjectDeskDrive (drive); };
        eject->isEnabled = [this, drive, isDiskIi] () { return isDiskIi ? !m_disks->GetMountedImagePath (drive.drive).empty() : !m_scene->GetDriveImagePath (drive).empty(); };

        items.push_back (DxuiPopupMenuItem::ForCommand (insert));
        AddSwapDiskRow (drive, items);
        items.push_back (DxuiPopupMenuItem::ForCommand (eject));

        if (drive.model == DeskDriveModel::UniDisk35 || drive.model == DeskDriveModel::Apple35Drive ||
            drive.model == DeskDriveModel::Apple35Plus)
        {
            auto  realSpeed = std::make_shared<DxuiCommand>();



            realSpeed->label     = L"Load at &real speed";
            realSpeed->dispatch  = [this, drive] () { m_disks->ToggleRealSpeed (FloppyMedium::ThreePointFiveInch, drive.slot, drive.drive); };
            realSpeed->isChecked = [this, drive] () { return m_disks->IsRealSpeed (FloppyMedium::ThreePointFiveInch, drive.slot, drive.drive); };
            realSpeed->isEnabled = [this, drive] () { return !m_scene->GetDriveImagePath (drive).empty(); };
            items.push_back (DxuiPopupMenuItem::ForCommand (realSpeed));
        }
    }

    if (DiskPortChainRule::IsOffered (m_machine.GetConfig()))
    {
        FindPortDrive (drive, device, nth);
        AddPortDriveRows (device, nth, items);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddSecondDiskIiRows
//
//  The commands of the main Disk II's drives, for a drive on a second Disk II
//  card.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddSecondDiskIiRows (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items)
{
    auto                      hasDisk   = [this, drive] () { return !m_scene->GetDriveImagePath (drive).empty(); };
    int                       index     = m_inspectorHost.GetDriveIndex (drive.slot, drive.drive);
    const EmulatorCommands  & commands  = m_chrome->GetMainMenu().GetCommands();
    auto                      insert    = std::make_shared<DxuiCommand>();
    auto                      eject     = std::make_shared<DxuiCommand>();
    auto                      protect   = std::make_shared<DxuiCommand>();
    auto                      salvage   = std::make_shared<DxuiCommand> (*commands.Find (IDM_DISK_SALVAGE1));
    auto                      inspect   = std::make_shared<DxuiCommand>();
    auto                      thumbnail = std::make_shared<DxuiCommand>();
    auto                      realSpeed = std::make_shared<DxuiCommand>();



    insert->label    = L"&Insert disk...";
    insert->dispatch = [this, drive] () { m_scene->BrowseDeskDrive (drive); };

    eject->label     = L"&Eject disk";
    eject->dispatch  = [this, drive] () { m_disks->EjectDeskDrive (drive); };
    eject->isEnabled = hasDisk;

    protect->label     = L"&Write-protect disk";
    protect->dispatch  = [this, drive] () { m_cpuManager.PostCommand ((drive.drive == 0) ? IDM_DISK_WP1 : IDM_DISK_WP2, std::to_string (drive.slot)); };
    protect->isEnabled = [this, drive] () { return m_disks->IsWriteProtectToggleOffered (drive.slot, drive.drive); };

    if (hasDisk())
    {
        protect->label = WriteProtectChange::GetMenuLabel (m_scene->IsDriveWriteProtected (drive), fs::path (m_scene->GetDriveImagePath (drive)).filename().wstring());
    }

    salvage->dispatch  = [this, drive] () { m_disks->RunSalvageFlow (drive.slot, drive.drive); };
    salvage->isEnabled = [this, drive] () { return m_disks->IsSalvageOffered (drive.slot, drive.drive); };

    inspect->label    = L"Inspect &disk...";
    inspect->dispatch = [this, index] () { OpenDiskInspector (index); };

    thumbnail->label     = L"Save screenshot as the disk's thu&mbnail";
    thumbnail->dispatch  = [this, index] () { SetDiskThumbnail (index); };
    thumbnail->isEnabled = hasDisk;

    realSpeed->label     = L"Load at &real speed";
    realSpeed->dispatch  = [this, drive] () { m_disks->ToggleRealSpeed (FloppyMedium::FiveQuarterInch, drive.slot, drive.drive); };
    realSpeed->isChecked = [this, drive] () { return m_disks->IsRealSpeed (FloppyMedium::FiveQuarterInch, drive.slot, drive.drive); };
    realSpeed->isEnabled = hasDisk;

    items.push_back (DxuiPopupMenuItem::ForCommand (insert));
    AddSwapDiskRow (drive, items);

    for (const std::shared_ptr<DxuiCommand> & row : { eject, protect, salvage, inspect, thumbnail, realSpeed })
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::FindPortDrive
//
//  The //c Plus's 5.25-inch drives are drives 1 and 2 of slot 6, and only
//  the last one is unplugged, since a disk is saved by its drive's number.
//  The 3.5-inch drives behind the built-in one are on the chain, the
//  built-in drive taking the first desk index.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::FindPortDrive (const DeskDrive & drive, std::string & outDevice, int & outNth) const
{
    outDevice.clear();
    outNth = -1;

    if (DeskDrivePlan::IsDiskII (drive.model))
    {
        outDevice = kpszDiskIicDevice;
        outNth    = (drive.drive == DiskPortChainRule::CountDrives (m_machine.GetConfig(), kpszDiskIicDevice) - 1) ? drive.drive : -1;
        return;
    }

    if (drive.model == DeskDriveModel::Apple35Drive)
    {
        outDevice = kpszApple35DriveDevice;
    }
    else if (drive.model == DeskDriveModel::UniDisk35)
    {
        outDevice = kpszUniDisk35Device;
    }

    for (const PortConfig & port : m_machine.GetConfig().ports)
    {
        for (size_t i = 0; !outDevice.empty() && i < port.chain.size() && (int) i < drive.drive; i++)
        {
            outNth += (port.chain[i].device == outDevice) ? 1 : 0;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddSwapDiskRow
//
//  "Insert <disk>" for the disk the drive had before the one in it, or with
//  the drive empty, the last one it had. Choosing it ejects the disk in the
//  drive and inserts that one. No row when the drive has had one disk or
//  none. A Disk II drive's paths are in the process code page; a 3.5-inch
//  drive's are UTF-8.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddSwapDiskRow (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items)
{
    FloppyDiskHistory  & history   = m_disks->GetFloppyHistory();
    bool                 isDiskIi  = DeskDrivePlan::IsDiskII (drive.model);
    int                  slot      = ShellDisks::GetHistorySlot (isDiskIi ? FloppyMedium::FiveQuarterInch : FloppyMedium::ThreePointFiveInch, drive.slot);
    std::string          mounted   = isDiskIi ? GetShownDriveStatus().GetBay (drive.slot, drive.drive).path : m_scene->GetDriveImagePath (drive);
    std::string          candidate;
    std::wstring         path;
    std::wstring         label;
    auto                 swap      = std::make_shared<DxuiCommand>();



    history.Observe (slot, drive.drive, mounted);

    candidate = history.GetSwapCandidate (slot, drive.drive, mounted);

    if (candidate.empty())
    {
        return;
    }

    path  = isDiskIi ? fs::path (candidate).wstring() : TextEncoding::Utf8ToWide (candidate);
    label = L"Insert " + fs::path (path).filename().wstring();

    //  A file name's ampersands are text, not the row's access key.
    for (size_t at = label.find (L'&'); at != std::wstring::npos; at = label.find (L'&', at + 2))
    {
        label.insert (at, 1, L'&');
    }

    swap->label    = label;
    swap->dispatch = [this, drive, path] ()
    {
        HRESULT  hr = m_disks->MountInDeskDrive (drive, path);



        IGNORE_RETURN_VALUE (hr, S_OK);
    };

    items.push_back (DxuiPopupMenuItem::ForCommand (swap));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddDriveMenuRows
//
//  A drive's menu from the desk or the drive bar, headed by its title.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddDriveMenuRows (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items)
{
    items = BuildDriveMenuRows (drive);
    AddSharedDriveRows (drive, items);
    DxuiAccessKeys::MakeUnique (items);
    items.insert (items.begin(), DxuiPopupMenuItem::ForHeader (m_scene->GetDriveTitle (drive)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::BuildDriveMenuRows
//
//  The commands for one drive, which are its submenu of the Storage menu and
//  the start of its right-click menu.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorShell::BuildDriveMenuRows (const DeskDrive & drive)
{
    std::vector<DxuiPopupMenuItem>  items;



    if (ShellDeskScene::IsHardDisk (drive))
    {
        auto  change = std::make_shared<DxuiCommand>();



        change->label    = L"&Change disk image...";
        change->dispatch = [this, drive] () { BrowseHardDisk (drive); };

        items.push_back (DxuiPopupMenuItem::ForCommand (change));
    }
    else
    {
        AddFloppyRows (drive, items);
    }

    DxuiAccessKeys::MakeUnique (items);

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AddSharedDriveRows
//
//  The end of a drive's right-click menu: the rows that attach a detached
//  drive or recorder, then the switches for every drive. They aren't in the
//  drive's submenu, because the Storage and View menus have them.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::AddSharedDriveRows (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items)
{
    const EmulatorCommands  & commands = m_chrome->GetMainMenu().GetCommands();
    bool                      isFirst  = DeskDrivePlan::IsMainDiskII (drive) && m_disks->GetMenuIndex (drive.drive) == 0;
    std::vector<int>          switches = { IDM_VIEW_AUTOHIDE_DRIVES, IDM_VIEW_FLOPPIES_ON_DESK, IDM_VIEW_FLOPPY_PAIR_BESIDE };



    if (ShellDeskScene::IsHardDisk (drive))
    {
        switches = { IDM_VIEW_AUTOHIDE_DRIVES, IDM_VIEW_HARD_DISKS_ON_DESK };
    }

    // Drive 1 is always there, so its menu is where a detached drive 2 or
    // recorder is attached again: neither is on screen to be clicked.
    items.push_back (DxuiPopupMenuItem::ForSeparator());

    if (isFirst && m_disks->IsSecondDriveOffered() && !m_disks->ShouldShowExternalDrive())
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_STORAGE_DRIVE2)));
    }

    if (isFirst && m_tapeDeck->MachineHasCassettePort() && !m_tapeDeck->IsTapeRecorderShown())
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (IDM_STORAGE_RECORDER)));
    }

    items.push_back (DxuiPopupMenuItem::ForSeparator());

    // The Apple ///'s first drive is built in to it.
    if (DeskDrivePlan::IsMainDiskII (drive) && drive.builtIn)
    {
        switches.push_back (IDM_VIEW_APPLE3_CASE);
    }

    for (int id : switches)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.Find (id)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::BuildStorageMenuRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorShell::BuildStorageMenuRows()
{
    std::vector<StorageDriveMenu>  drives;



    for (const DeskDrive & drive : m_scene->GetMachineDrives())
    {
        drives.push_back ({ m_scene->GetDriveTitle (drive), BuildDriveMenuRows (drive) });
    }

    return m_chrome->GetMainMenu().GetCommands().BuildStorageItems (std::move (drives), m_disks->ShouldShowExternalDrive());
}
