#include "Pch.h"

#include "AssetBootstrap.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Picker/ExplorerPickerHost.h"
#include "CassoExplorer/Picker/StartupDiskPicker.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DriveStatus.h"
#include "Devices/Disk/Partitions/SiderDefaultImage.h"
#include "Shell/ClipboardManager.h"
#include "Seams/Win32DiskFileIo.h"
#include "resource.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/EmulatorShell.h"
#include "Shell/Layout/DriveLabel.h"
#include "Shell/WindowCommandManager.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Settings/SlotCards.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostDrivePicker
//
//  A picker window with its host.
//
////////////////////////////////////////////////////////////////////////////////

class HostDrivePicker : public IDrivePicker
{
public:
    explicit HostDrivePicker (std::unique_ptr<ExplorerPickerHost> host) : m_host (std::move (host)) {}

    HWND  GetHwnd() const override      { return m_host->GetHwnd(); }
    void  BringToFront() override       { m_host->BringToFront(); }
    void  Close() override              { m_host->Close(); }

private:
    std::unique_ptr<ExplorerPickerHost>  m_host;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::ShellDrivePickers
//
////////////////////////////////////////////////////////////////////////////////

ShellDrivePickers::ShellDrivePickers (EmulatorShell & shell)
    : m_shell      (shell),
      m_shellRoots (&PickerShellRoots::ReadFromShell),
      m_pickers    (*this, MakeHooks())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::~ShellDrivePickers
//
////////////////////////////////////////////////////////////////////////////////

ShellDrivePickers::~ShellDrivePickers()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::MakeHooks
//
//  The door is a Disk II drive's: the other drives have no door that a
//  picker opens.
//
////////////////////////////////////////////////////////////////////////////////

DrivePickers::Hooks ShellDrivePickers::MakeHooks()
{
    DrivePickers::Hooks  hooks;



    hooks.insert = [this] (const PickerDrive & drive, const std::wstring & path, std::wstring & outError)
    {
        return Insert (drive, path, outError);
    };

    hooks.onOpened = [this] (const DriveAddress & address)
    {
        if (!address.isRecorder && !address.isCardDrive && address.slot == DriveDropRule::kDiskIiSlot)
        {
            m_shell.m_disks->OpenDoorForPicker (address.drive);
        }
    };

    hooks.onClosed = [this] (const DriveAddress & address, bool isInserted)
    {
        if (!address.isRecorder && !address.isCardDrive && address.slot == DriveDropRule::kDiskIiSlot)
        {
            m_shell.m_disks->RestoreDoorAfterPicker (address.drive, isInserted);
        }
    };

    //  The recorder makes a blank tape through its save request, and the
    //  tape is in the recorder when that returns. A Sider drive gets a blank
    //  image that the SiderWare installer partitions. Any other disk drive's
    //  picker creates through the New disk image dialog.
    hooks.getCreateNew = [this] (const PickerDrive & drive) -> std::function<bool (std::wstring & outPath)>
    {
        std::string  device;



        if (drive.address.isRecorder)
        {
            return [this] (std::wstring & outPath)
            {
                outPath.clear();

                return m_shell.m_tapeDeck->CreateBlankTape();
            };
        }

        device = GetHardDiskDevice (drive.address);

        if (device != kpszSider10Device && device != kpszSider20Device)
        {
            return nullptr;
        }

        return [this, drive, device] (std::wstring & outPath)
        {
            return CreateBlankSider (drive, device, outPath);
        };
    };

    //  The disks in the machine's drives, for the picker's "In slot 6
    //  drive 1" mark: the Disk II drives', then the 3.5-inch drives' and
    //  hard disks' on the desk. The paths are UTF-8.
    hooks.getMounted = [this] ()
    {
        std::map<std::wstring, std::wstring>  mounted;
        auto                                  add = [&mounted] (const std::string & path, const std::wstring & where)
        {
            std::u8string  u8 (reinterpret_cast<const char8_t *> (path.data()), path.size());

            mounted[std::filesystem::path (u8).wstring()] = where;
        };

        for (const DiskImageStore::MountedSource & source : m_shell.GetShownDriveStatus().GetMountedSources())
        {
            int   cardSlot    = m_shell.m_machine.GetConfig().GetDiskIiSlot();
            int   slot        = (source.slot == DriveDropRule::kDiskIiSlot && cardSlot != 0) ? cardSlot : source.slot;

            //  An Apple ///'s drives are on its disk port, not in a slot.
            bool  hasDiskPort = m_shell.m_machine.GetApple3() != nullptr && source.slot == DriveDropRule::kDiskIiSlot;

            add (source.path, hasDiskPort ? std::format (L"drive {}", source.drive + 1)
                                          : std::format (L"slot {} drive {}", slot, source.drive + 1));
        }

        //  An HD20SC is addressed by its SCSI ID.
        if (m_shell.m_scene)
        {
            for (const DeskDrivePlacement & placement : m_shell.m_scene->GetDrivePlan())
            {
                const DeskDrive  & drive = placement.drive;
                std::string        path  = ShellDeskScene::TakesImage (drive) ? m_shell.m_scene->GetDriveImagePath (drive) : std::string();

                if (!path.empty())
                {
                    add (path, (drive.model == DeskDriveModel::HardDisk20SC) ? std::format (L"slot {} ID {}", DriveLabel::GetSlot (drive), drive.drive)
                                                                             : std::format (L"slot {} drive {}", DriveLabel::GetSlot (drive), drive.drive + 1));
                }
            }
        }

        return mounted;
    };

    return hooks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::Insert
//
//  A floppy's mount is queued for the CPU thread, and its completion adds
//  the image to the recent list and its folder to the Casso node's folders,
//  as for any insert. A hard disk's image is staged for the next restart.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDrivePickers::Insert (const PickerDrive & drive, const std::wstring & path, std::wstring & outError)
{
    outError.clear();

    return m_shell.InsertInDrive (drive.address, drive.receiving.kind, drive.label, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::OpenForDiskII
//
//  The drive as the desk labels it: a //c's or //c Plus's drive is a Disk
//  IIc, the //c's drive 1 is built in, and the //c Plus's are on its disk
//  port.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDrivePickers::OpenForDiskII (int drive)
{
    DeskDrive  deskDrive = m_shell.m_scene->GetDiskIiDrive (drive);



    deskDrive.model   = m_shell.m_disks->GetFloppyModel();
    deskDrive.slot    = DriveDropRule::kDiskIiSlot;
    deskDrive.drive   = drive;
    deskDrive.builtIn = m_shell.m_disks->MachineHasBuiltInDrive() && drive == 0;
    deskDrive.onPort  = m_shell.m_disks->HasDiskIicDrives() && !m_shell.m_disks->MachineHasBuiltInDrive();

    OpenForDeskDrive (deskDrive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::GetHardDiskDevice
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDrivePickers::GetHardDiskDevice (const DriveAddress & address) const
{
    for (const SlotConfig & config : m_shell.m_machine.GetConfig().slots)
    {
        if (config.slot == address.slot && config.enabled && address.drive >= 0 && (size_t) address.drive < config.ports.size())
        {
            return config.ports[(size_t) address.drive].device;
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::CreateBlankSider
//
//  Prompts for the new image's path and how to partition it. A default image
//  is built with SiderWare's default partitions, and the picker inserts it.
//  A custom one is written blank, and the machine restarts into the
//  SiderWare installer.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDrivePickers::CreateBlankSider (const PickerDrive & drive, const std::string & device, std::wstring & outPath)
{
    HRESULT                hr        = S_OK;
    bool                   isCreated = false;
    bool                   isPicked  = false;
    int                    option    = kDefaultPartitions;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    std::vector<Byte>      image;
    Win32DiskFileIo        fileIo;
    std::wstring           error;



    outPath.clear();

    spec.title            = L"New Sider disk image";
    spec.filters          = { { L"Sider hard disk images", L"*.sider" } };
    spec.content          = FileDialogContent::Images;
    spec.defaultExtension = L"sider";
    spec.defaultFileName  = L"New Sider.sider";
    spec.initialFolder    = m_shell.m_windowCommandManager->GetDiskCreateFolder();
    spec.option           = &option;
    spec.optionLabel      = L"Partitions:";
    spec.optionChoices    = { L"Default", L"Custom" };

    m_shell.m_host->BeginModalKeepAlive();
    hr = m_shell.m_hostDialogs.PickFileToSave (m_shell.m_hwnd, spec, picked, isPicked);
    m_shell.m_host->EndModalKeepAlive();

    CHR (hr);
    BAIL_OUT_IF (!isPicked, S_OK);

    if (option == kCustomPartitions)
    {
        hr = SlotCards::MakeBlankImage (device, image);
        CHR (hr);
    }
    else
    {
        hr = BuildDefaultSider (device, image, error);
        CHRF (hr, m_shell.ShowNotification (std::format (L"Error: disk image not created\n{}", error)));
    }

    hr = fileIo.WriteAllBytes (picked.string(), image);
    CHRF (hr, m_shell.ShowNotification (std::format (L"Error: disk image not created\n{} could not be written.", picked.filename().wstring())));

    //  With custom partitions the restart attaches the image, so the picker
    //  has no path to insert.
    if (option == kCustomPartitions)
    {
        isCreated = StartSiderInstaller (drive, device, picked.wstring());
    }
    else
    {
        outPath   = picked.wstring();
        isCreated = true;
    }

Error:
    return isCreated;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::StartSiderInstaller
//
//  Puts the SiderWare installer in slot 6 drive 1, downloading it first when
//  missing, attaches the new image, and restarts. A blank Sider stops in the
//  monitor, and the machine then starts from slot 6, as C600G does. True when
//  the restart is under way.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDrivePickers::StartSiderInstaller (const PickerDrive & drive, const std::string & device, const std::wstring & imagePath)
{
    HRESULT           hr        = S_OK;
    bool              isStarted = false;
    bool              isPosted  = false;
    std::wstring      installer;
    std::wstring      installEnd;
    std::string       error;
    DialogDefinition  def;



    hr = AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::SiderWareInstaller, installer, error);
    CHRF (hr, m_shell.ShowNotification (std::format (L"Error: the SiderWare installer couldn't be downloaded\n{}", TextEncoding::Utf8ToWide (error))));

    def.title = L"Partition the Sider";
    def.icon  = DialogIcon::Warning;
    def.body.push_back (DialogTextRun { std::format (L"The machine restarts now with {} in {} and the SiderWare installer in drive 1.", std::filesystem::path (imagePath).filename().wstring(), drive.label), false, std::wstring() });
    def.body.push_back (DialogTextRun { L"Anything the running program hasn't saved is lost.", false, std::wstring() });
    def.body.push_back (DialogTextRun { L"\n\nCasso types the answers to the installer's first questions for this drive, up to the partition screen. The machine runs at maximum speed until the install is complete.", false, std::wstring() });
    def.buttons.push_back (DialogButton { L"Restart", EmulatorShell::kHardDiskChangeReboot, true,  false, false });
    def.buttons.push_back (DialogButton { L"Cancel",  0,                                     false, true,  false });

    BAIL_OUT_IF (m_shell.ShowModalDialog (def) != EmulatorShell::kHardDiskChangeReboot, S_OK);

    //  Not posted after a no to the question about the history, and then the
    //  machine isn't restarted.
    isPosted = m_shell.PostCommand (IDM_DISK_INSERT1, TextEncoding::WideToUtf8 (installer));
    BAIL_OUT_IF (!isPosted, S_OK);

    m_shell.PostCommand (IDM_HARDDISK_ATTACH,      std::format ("{} {} {}", drive.address.slot, drive.address.drive, TextEncoding::WideToUtf8 (imagePath)));
    m_shell.PostCommand (IDM_START_FROM_SLOT_ONCE, "6");

    //  Casso types the answers to the introduction and to the drive's
    //  subsystem and size, up to the partition screen. The machine runs at
    //  Maximum speed to the end of the install: the prompt for the
    //  Backup/Restore disk on a first drive, or the completion message on a
    //  second drive. The surface check after the support disk is most of the
    //  install's time.
    installEnd = (drive.address.drive == 0) ? L"INSERT THE 'BACKUP" : L"IS COMPLETE";

    m_shell.m_isInstallTurbo.store (true, std::memory_order_release);
    m_shell.m_clipboardManager->QueueTypingSteps ({
        { L"Introduction",              "\r",                                                  {} },
        { L"Please take time",          "\r",                                                  {} },
        { L"Subsystem 1 or 2?",         std::to_string (drive.address.drive + 1) + "\r",       {} },
        { L"Which Sider do you have?",  std::string ((device == kpszSider10Device) ? "1" : "2") + "\r", {} },
        { installEnd,                   std::string(),                                         ClipboardManager::TypingStepAction::ClearInstallTurbo },
    });

    isStarted = true;

Error:
    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::BuildDefaultSider
//
//  A drive with SiderWare's default partitions, put together from the
//  SiderWare installer and DOS 3.3 support disks, downloaded when missing, and
//  the machine's monitor ROM.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDrivePickers::BuildDefaultSider (const std::string & device, std::vector<Byte> & outImage, std::wstring & outError)
{
    HRESULT              hr      = S_OK;
    const RomReference & rom     = m_shell.m_machine.GetConfig().systemRom;
    std::wstring         installerPath;
    std::wstring         supportPath;
    std::string          error;
    std::vector<Byte>    installer;
    std::vector<Byte>    support;
    std::vector<Byte>    romFile;
    std::vector<Byte>    monitor;
    Win32DiskFileIo      fileIo;



    hr = AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::SiderWareInstaller, installerPath, error);
    CHRF (hr, outError = L"The SiderWare installer disk couldn't be downloaded. " + TextEncoding::Utf8ToWide (error));

    hr = AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::SiderWareDos33, supportPath, error);
    CHRF (hr, outError = L"The SiderWare DOS 3.3 support disk couldn't be downloaded. " + TextEncoding::Utf8ToWide (error));

    hr = fileIo.ReadAllBytes (TextEncoding::WideToUtf8 (installerPath), installer);
    CHRF (hr, outError = L"The SiderWare installer disk couldn't be read.");

    hr = fileIo.ReadAllBytes (TextEncoding::WideToUtf8 (supportPath), support);
    CHRF (hr, outError = L"The SiderWare DOS 3.3 support disk couldn't be read.");

    hr = fileIo.ReadAllBytes (rom.resolvedPath, romFile);
    CHRF (hr, outError = L"The machine's ROM couldn't be read.");

    hr = SiderDefaultImage::GetMonitor (romFile, rom.romBankSize, monitor);
    CHRF (hr, outError = L"The machine's ROM has no monitor.");

    hr = SiderDefaultImage::Build ((device == kpszSider10Device) ? 10 : 20, installer, support, monitor, outImage);
    CHRF (hr, outError = L"The SiderWare disks don't match the downloads Casso was built for.");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::OpenForDeskDrive
//
////////////////////////////////////////////////////////////////////////////////

void ShellDrivePickers::OpenForDeskDrive (const DeskDrive & drive)
{
    PickerDrive  picked;



    picked.address             = DriveAddress { drive.slot, drive.drive, false };
    picked.address.isCardDrive = drive.slot == DriveDropRule::kDiskIiSlot && !DeskDrivePlan::IsMainDiskII (drive);
    picked.label               = DriveLabel::GetTitle (drive, true);

    if (!DriveDropRule::TryGetReceivingDrive (drive.model, m_shell.GetHardDiskBlocks (drive.slot, drive.drive), picked.receiving))
    {
        return;
    }

    m_shell.m_chrome->HideTooltips();

    m_pickers.Open (picked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::OpenForRecorder
//
////////////////////////////////////////////////////////////////////////////////

void ShellDrivePickers::OpenForRecorder()
{
    PickerDrive  picked;



    picked.address.isRecorder = true;
    picked.receiving.kind     = ReceivingDriveKind::Recorder;
    picked.label              = kRecorderLabel;

    m_pickers.Open (picked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::OpenPicker
//
//  The picker is in the emulator's current theme.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<IDrivePicker> ShellDrivePickers::OpenPicker (PickerRequest request, bool cascade, std::function<void()> onClosed)
{
    HRESULT                              hr   = S_OK;
    std::unique_ptr<ExplorerPickerHost>  host = MakeHost (std::move (request), m_shell.m_hwnd, cascade);



    host->SetOnClosed (std::move (onClosed));

    hr = host->Open (GetModuleHandle (nullptr));

    if (FAILED (hr))
    {
        return nullptr;
    }

    return std::make_unique<HostDrivePicker> (std::move (host));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::MakeHost
//
//  A picker's host over the emulator's file services, in its theme. A
//  request with no create folder gets the emulator's.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<ExplorerPickerHost> ShellDrivePickers::MakeHost (PickerRequest request, HWND owner, bool cascade)
{
    std::string                          theme    = CassoExplorerPrefs::MapCassoTheme (m_shell.m_settings->GetPrefs().activeTheme);
    ExplorerPickerHost::Services         services = { .shellRoots = &m_shellRoots, .listsStockDisks = true };
    std::unique_ptr<ExplorerPickerHost>  host     = std::make_unique<ExplorerPickerHost> (m_shell.m_settings->GetFileSystem(),
                                                                                            m_shell.m_machine.GetStorage().GetBlockMediaFileIo(),
                                                                                            AssetBootstrap::GetAssetBaseDirectory().wstring(),
                                                                                            services);



    if (request.createFolder.empty())
    {
        request.createFolder = m_shell.m_windowCommandManager->GetDiskCreateFolder();
    }

    //  An Apple ///'s drives list its SOS disks, and no Apple II demo disks.
    if (request.stockDisks.empty() && m_shell.m_machine.GetApple3() != nullptr &&
        request.receivingDrive.has_value() && request.receivingDrive->kind == ReceivingDriveKind::Floppy525)
    {
        request.stockDisks   = StartupDiskPicker::GetSosDisks();
        request.onFetchStock = &StartupDiskPicker::FetchStockDisk;
    }

    //  A 5.25-inch drive on a machine with a Sider also lists the SiderWare
    //  disks, which install and support the Sider.
    if (request.stockDisks.empty() && !m_shell.m_machine.GetRefs().siderCards.empty() &&
        request.receivingDrive.has_value() && request.receivingDrive->kind == ReceivingDriveKind::Floppy525)
    {
        request.stockDisks   = StartupDiskPicker::GetStockDisks (*request.receivingDrive);
        request.demoDisks    = StartupDiskPicker::GetDemoDisks (m_shell.m_machine.GetStorage().GetBlockMediaFileIo(), *request.receivingDrive);
        request.onFetchStock = &StartupDiskPicker::FetchStockDisk;

        for (StockDiskRow & row : StartupDiskPicker::GetSiderWareDisks())
        {
            request.stockDisks.push_back (std::move (row));
        }
    }

    host->Prepare (std::move (request), theme, owner, cascade);

    return host;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers::RunModal
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDrivePickers::RunModal (HWND owner, PickerRequest request, PickerOutcome & outOutcome)
{
    HRESULT                              hr   = S_OK;
    std::unique_ptr<ExplorerPickerHost>  host = MakeHost (std::move (request), (owner != nullptr) ? owner : m_shell.m_hwnd, false);



    m_shell.m_host->BeginModalKeepAlive();
    hr = host->RunModal (GetModuleHandle (nullptr));
    m_shell.m_host->EndModalKeepAlive();

    outOutcome = host->GetOutcome();

    return hr;
}
