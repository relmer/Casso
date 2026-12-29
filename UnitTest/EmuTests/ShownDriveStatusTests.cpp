#include "Pch.h"

#include "EmuTests/DiskStoreTestSupport.h"
#include "EmuTests/OwnerThreadStandIn.h"
#include "EmuTests/RewoundShellRig.h"
#include "../EhmTestHelper.h"
#include "Config/UserConfigStore.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/DiskManager.h"
#include "Shell/Layout/DriveLabel.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  ShownDriveStatusTests
//
//  The window's reads of the drives while another thread has the disk store's
//  token. They are reads of the window frame's drive status. Each test changes
//  the drive after the frame takes the status, so a read of the drive has
//  another result, and in Debug it asserts too.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShownDriveStatusTests), public DiskStoreTestSupport
{
public:

    static constexpr int  kSlot       = Rig::kFloppy35Slot;
    static constexpr int  kBay        = Rig::kFloppy525Bay;
    static constexpr int  kCmdStepIn  = 0x0;
    static constexpr int  kCmdStep    = 0x4;
    static constexpr int  kClientW    = 1600;
    static constexpr int  kClientH    = 1000;
    static constexpr UINT kDpi        = 96;
    static constexpr int  kHardSlot   = Rig::kHardDiskSlot;
    static constexpr int  kProFile    = 4;
    static constexpr int  kSider      = 2;

    static inline UserConfigStore     s_config { L"C:\\Casso\\User" };
    static inline InMemoryFileSystem  s_fileSystem;


    TEST_METHOD (TheDeskReadsA35InchDriveFromTheShownStatus)
    {
        Rig                                      rig      (Drive::Floppy35);
        DeskDrive                                  drive     = { DeskDriveModel::UniDisk35, kSlot, 0 };
        ShellDeskScene                           & desk      = rig.shell->GetDeskScene();
        OwnerThreadStandIn                         standIn;
        UnitTestHelpers::WorkerThreadEhmCapture    capture;
        std::string                                path;
        uint32_t                                   blocks    = 0;
        bool                                       isBusy    = false;
        bool                                       hasDisk   = false;
        bool                                       isProtect = false;
        bool                                       isReal    = false;



        rig.GetStorage().SetBlockMediaFileIo (&rig.io, [] (const std::string &) { return WriteProtectInfo { .readOnlyFile = true }; });
        rig.Insert (rig.GetPath (1));
        StartMotor (rig.GetSony());
        rig.GetSony().SetRealSpeed (true);

        InitializeDisks (rig);
        Show (rig);

        rig.GetSony().SetRealSpeed (false);
        rig.Eject();
        Assert::IsFalse (rig.GetSony().HasDisk(), L"the drive is empty, and the status with the disk is the one shown");

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");

        path      = desk.GetDriveImagePath     (drive);
        blocks    = desk.GetDriveDiskBlocks    (drive);
        isBusy    = desk.IsDriveBusy           (drive);
        hasDisk   = desk.HasDiskIn             (drive);
        isProtect = desk.IsDriveWriteProtected (drive);
        isReal    = rig.shell->GetDisks().IsRealSpeed (FloppyMedium::ThreePointFiveInch, kSlot, 0);

        AssertSucceeded  (standIn.GiveBack(), L"GiveBack");
        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the drive");
        Assert::AreEqual (rig.GetPath (1), path);
        Assert::AreEqual ((uint32_t) Gcr35Track::kBlocksTwoSides, blocks);
        Assert::IsTrue   (isBusy,    L"the motor");
        Assert::IsTrue   (hasDisk,   L"the disk");
        Assert::IsTrue   (isProtect, L"the write protection");
        Assert::IsTrue   (isReal,    L"the real speed setting");
    }


    //  The head moves on the drive bar once the window frame has the status
    //  with its track, and not when the drive steps.
    TEST_METHOD (TheDriveBarReadsA35InchHeadFromTheShownStatus)
    {
        Rig                                      rig      (Drive::Floppy35);
        ShellChrome                            & chrome   = rig.shell->GetChrome();
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        bool                                     isEarly  = false;
        bool                                     isMoved  = false;



        InitializeDisks (rig);
        Show (rig);

        rig.shell->GetSettings().GetPrefs().deskFloppies  = "bar";
        rig.shell->GetSettings().GetPrefs().deskHardDisks = "bar";
        rig.shell->GetDeskScene().PlanDrives();
        chrome.LayoutDriveBar (0, kClientW, kClientH, kDpi);

        Assert::IsTrue (chrome.GetDriveBarFan().GetFan().GetClassCount() > 0, L"the drives are on the bar");

        rig.GetSony().SetEnabled (true);
        Sony35TestDrive::Command (rig.GetSony(), kCmdStepIn);
        Sony35TestDrive::Command (rig.GetSony(), kCmdStep);
        Assert::AreEqual (1, rig.GetSony().GetTrack());

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isEarly = chrome.SyncDriveBarViews();
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Show (rig);

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isMoved = chrome.SyncDriveBarViews();
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the drive");
        Assert::IsFalse  (isEarly, L"nothing moves before the status is shown");
        Assert::IsTrue   (isMoved, L"and the head moves after it");
    }


    TEST_METHOD (TheDeskReadsAHardDiskFromTheShownStatus)
    {
        constexpr uint32_t                       kBlocks   = Rig::kHardDisk / BlockDeviceMedia::kBlockBytes;
        Rig                                      rig      (Drive::HardDisk);
        DeskDrive                                drive     = { DeskDriveModel::HardDisk20SC, kHardSlot, 0 };
        ShellDeskScene                         & desk      = rig.shell->GetDeskScene();
        std::string                              shown     = rig.GetPath (1);
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        std::string                              path;
        std::wstring                             label;
        std::wstring                             title;
        uint32_t                                 blocks    = 0;
        bool                                     isBusy    = false;
        bool                                     isProtect = false;



        rig.GetStorage().SetBlockMediaFileIo (&rig.io, [shown] (const std::string & file) { return WriteProtectInfo { .readOnlyFile = file == shown }; });
        rig.Insert (shown);
        rig.Run    (1);
        GetTarget (rig).RecordFastAccess (BlockDeviceOp::Read, 0, 0, {}, GetNow (rig));

        InitializeDisks (rig);
        Show (rig);

        //  The other image has twice the blocks, and the last read is past
        //  the lamp's time.
        rig.io.files[rig.GetPath (0)].resize (2 * Rig::kHardDisk);
        rig.io.stamps[rig.GetPath (0)].sizeBytes = 2 * Rig::kHardDisk;
        rig.Insert (rig.GetPath (0));
        rig.Run();

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");

        path      = desk.GetDriveImagePath     (drive);
        label     = desk.GetDriveModelLabel    (drive);
        title     = desk.GetDriveTitle         (drive);
        blocks    = desk.GetDriveDiskBlocks    (drive);
        isBusy    = desk.IsDriveBusy           (drive);
        isProtect = desk.IsDriveWriteProtected (drive);

        AssertSucceeded  (standIn.GiveBack(), L"GiveBack");
        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the drive");
        Assert::AreEqual (shown, path);
        Assert::AreEqual (kBlocks, blocks);
        Assert::AreEqual (ScsiHardDisk::FormatModelLabel (kBlocks), label);
        Assert::IsTrue   (title.find (DriveLabel::FormatDriveSize (drive.model, kBlocks)) != std::wstring::npos, title.c_str());
        Assert::IsTrue   (isBusy,    L"the lamp");
        Assert::IsTrue   (isProtect, L"the write protection");
    }


    //  Each drive is read by its slot. The capacity is the drive's, and the
    //  Sider's is from the geometry, which the guest sets.
    TEST_METHOD (TheDeskReadsAProFileAndASiderFromTheShownStatus)
    {
        constexpr const char                   * kProFilePath   = "C:\\Disks\\ProFile.po";
        constexpr const char                   * kSiderPath     = "C:\\Disks\\Sider.hdv";
        constexpr uint32_t                       kProFileImage  = 2048;
        constexpr uint32_t                       kProFileBlocks = 9728;
        Rig                                      rig           (Drive::HardDisk, nullptr, { Rig::MakeCard (kProFile, kpszProFileCardDevice, kpszProFile5Device, ""),
                                                                                    Rig::MakeCard (kSider,   kpszSiderCardDevice,   kpszSider10Device,  "") });
        DeskDrive                                drives[]       = { { DeskDriveModel::ProFile, kProFile, 0 }, { DeskDriveModel::Sider, kSider, 0 } };
        ShellDeskScene                         & desk           = rig.shell->GetDeskScene();
        MachineRefs                            & refs           = rig.shell->GetMachine().GetRefs();
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        std::string                              paths[2];
        uint32_t                                 blocks[2]      = {};
        uint32_t                                 capacity[2]    = {};
        bool                                     isBusy[2]      = {};



        Attach (rig, kProFile, kProFilePath, kProFileImage);
        Attach (rig, kSider,   kSiderPath,   BlockDeviceMedia::kSider10MbBlocks);
        rig.Run (1);

        refs.proFileCards.at (0)->GetDrive().RecordFastAccess (BlockDeviceOp::Read, 0, 0, {}, GetNow (rig));
        ReadSector (refs.siderCards.at (0)->GetDrive());

        InitializeDisks (rig);
        Show (rig);

        refs.proFileCards.at (0)->GetDrive().GetMedia().Release();
        refs.siderCards.at (0)->GetDrive().GetMedia().Release();
        refs.siderCards.at (0)->GetDrive().SetGeometry (SiderCard::k20MbCylinders, SiderCard::k20MbHeads);
        rig.Run();

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");

        for (size_t i = 0; i < std::size (drives); i++)
        {
            paths[i]    = desk.GetDriveImagePath      (drives[i]);
            blocks[i]   = desk.GetDriveDiskBlocks     (drives[i]);
            capacity[i] = desk.GetDriveCapacityBlocks (drives[i]);
            isBusy[i]   = desk.IsDriveBusy            (drives[i]);
        }

        AssertSucceeded  (standIn.GiveBack(), L"GiveBack");
        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the drives");
        Assert::AreEqual (std::string (kProFilePath), paths[0]);
        Assert::AreEqual (kProFileImage,  blocks[0]);
        Assert::AreEqual (kProFileBlocks, capacity[0]);
        Assert::IsTrue   (isBusy[0], L"the ProFile's lamp");
        Assert::AreEqual (std::string (kSiderPath), paths[1]);
        Assert::AreEqual (BlockDeviceMedia::kSider10MbBlocks, blocks[1]);
        Assert::AreEqual (BlockDeviceMedia::kSider10MbBlocks, capacity[1]);
        Assert::IsTrue   (isBusy[1], L"the Sider's lamp");
    }


    //  A lamp on the drive bar is lit once the window frame has the status
    //  with it, and not when the drive runs the command.
    TEST_METHOD (TheDriveBarReadsAHardDisksLampFromTheShownStatus)
    {
        Rig                                      rig      (Drive::HardDisk);
        ShellChrome                            & chrome   = rig.shell->GetChrome();
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        bool                                     isEarly  = false;
        bool                                     isMoved  = false;



        rig.Run (1);
        InitializeDisks (rig);
        Show (rig);

        rig.shell->GetSettings().GetPrefs().deskFloppies  = "bar";
        rig.shell->GetSettings().GetPrefs().deskHardDisks = "bar";
        rig.shell->GetDeskScene().PlanDrives();
        chrome.LayoutDriveBar (0, kClientW, kClientH, kDpi);

        Assert::IsTrue (chrome.GetDriveBarFan().GetFan().GetClassCount() > 0, L"the drives are on the bar");

        GetTarget (rig).RecordFastAccess (BlockDeviceOp::Read, 0, 0, {}, GetNow (rig));

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isEarly = chrome.SyncDriveBarViews();
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Show (rig);

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isMoved = chrome.SyncDriveBarViews();
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the drive");
        Assert::IsFalse  (isEarly, L"nothing is lit before the frame has the status");
        Assert::IsTrue   (isMoved, L"and the lamp is lit after it");
    }


    //  The menu's real speed toggle reads the disk's file, and takes its path
    //  from the window frame's status. With the file gone, the toggle ends
    //  there.
    TEST_METHOD (TheRealSpeedToggleFindsTheFileThroughTheShownStatus)
    {
        Rig                                      rig     (Drive::Floppy35);
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        int                                      reads   = 0;



        InitializeDisks (rig);
        Show (rig);

        rig.Eject();
        rig.io.files.erase (rig.GetPath (0));
        reads = rig.io.wholeReads;

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        rig.shell->GetDisks().ToggleRealSpeed (FloppyMedium::ThreePointFiveInch, kSlot, 0);
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the drive");
        Assert::AreEqual (reads + 1, rig.io.wholeReads, L"the shown disk's file is read");
        Assert::IsFalse  (rig.shell->HasPendingCommandsForTest(), L"and with no file, no change is posted");
    }


    //  The drive menu offers the write protection toggle for a disk that can
    //  take it, and not for a damaged one or an empty drive.
    TEST_METHOD (TheWriteProtectToggleIsOfferedFromTheShownStatus)
    {
        Rig                                      rig        (Drive::HardDisk);
        ShellDisks                             & disks      = rig.shell->GetDisks();
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        bool                                     isOffered  = false;
        bool                                     isDamaged  = false;
        bool                                     isEmpty    = false;



        InitializeDisks (rig);
        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 0, "good.woz",    DiskFormat::Woz, MakeWoz()),                L"MountFromBytes");
        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 1, "damaged.woz", DiskFormat::Woz, MakeDamagedStandardWoz()), L"MountFromBytes damaged");
        Show (rig);

        SwapBays (rig);

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isOffered = disks.IsWriteProtectToggleOffered (kBay, 0);
        isDamaged = disks.IsWriteProtectToggleOffered (kBay, 1);
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        rig.GetStore().Eject (kBay, 0);
        rig.GetStore().Eject (kBay, 1);
        Show (rig);

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isEmpty = !disks.IsWriteProtectToggleOffered (kBay, 0) && !disks.IsWriteProtectToggleOffered (kBay, 1);
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the store");
        Assert::IsTrue   (isOffered,  L"for the good disk in the status");
        Assert::IsFalse  (isDamaged,  L"and not for the damaged one");
        Assert::IsTrue   (isEmpty,    L"or an empty drive");
    }


    //  The drive menu offers a salvage for a damaged disk with a standard
    //  layout, and not for a good disk or an empty drive.
    TEST_METHOD (TheSalvageIsOfferedFromTheShownStatus)
    {
        Rig                                      rig        (Drive::HardDisk);
        ShellDisks                             & disks      = rig.shell->GetDisks();
        OwnerThreadStandIn                       standIn;
        UnitTestHelpers::WorkerThreadEhmCapture  capture;
        bool                                     isGood     = false;
        bool                                     isOffered  = false;
        bool                                     isEmpty    = false;



        InitializeDisks (rig);
        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 0, "good.woz",    DiskFormat::Woz, MakeWoz()),                L"MountFromBytes");
        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 1, "damaged.woz", DiskFormat::Woz, MakeDamagedStandardWoz()), L"MountFromBytes damaged");
        Show (rig);

        SwapBays (rig);

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isGood    = disks.IsSalvageOffered (kBay, 0);
        isOffered = disks.IsSalvageOffered (kBay, 1);
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        rig.GetStore().Eject (kBay, 0);
        rig.GetStore().Eject (kBay, 1);
        Show (rig);

        AssertSucceeded (standIn.Take (rig.GetStore().GetThreadOwnership()), L"Take");
        isEmpty = !disks.IsSalvageOffered (kBay, 0) && !disks.IsSalvageOffered (kBay, 1);
        AssertSucceeded (standIn.GiveBack(), L"GiveBack");

        Assert::AreEqual (std::wstring(), capture.TakeFailures(), L"no read of the store");
        Assert::IsFalse  (isGood,    L"not for the good disk in the status");
        Assert::IsTrue   (isOffered, L"but for the damaged one");
        Assert::IsTrue   (isEmpty,   L"and not for an empty drive");
    }


    //  A Disk II widget has the write-protect tooltip on the flat row and on
    //  the drive bar. There isn't one for a hidden widget.
    TEST_METHOD (TheDriveWidgetHasTheWriteProtectTooltip)
    {
        Rig             rig     (Drive::HardDisk);
        ShellDisks    & disks   = rig.shell->GetDisks();
        DriveWidget   & widget  = disks.GetDriveChrome()[0];
        std::wstring    tip;
        std::wstring    hidden;
        RECT            anchor  = {};
        RECT            outer   = {};
        POINT           middle  = {};
        POINT           outside = {};



        InitializeDisks (rig);
        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 0, "good.woz", DiskFormat::Woz, MakeWoz()), L"MountFromBytes");
        disks.SetDriveUserWriteProtect (0, true);
        Show (rig);

        widget.Layout (RECT { 100, 200, 100, 200 }, DxuiDpiScaler());

        outer   = widget.GetOuterRect();
        middle  = { (outer.left + outer.right) / 2, (outer.top + outer.bottom) / 2 };
        outside = { outer.left - 1, outer.top };

        disks.GetWidgetTooltip (outside, tip, anchor);
        Assert::AreEqual (std::wstring(), tip, L"outside the widget");

        disks.GetWidgetTooltip (middle, tip, anchor);
        Assert::AreEqual (std::wstring (L"Drive 1 is write-protected in the Storage menu."), tip);
        Assert::IsTrue   (EqualRect (&outer, &anchor) != FALSE, L"the anchor is the widget");

        widget.Hide();
        disks.GetWidgetTooltip (middle, hidden, anchor);
        Assert::AreEqual (std::wstring(), hidden, L"a hidden widget");
    }


private:

    static ScsiHardDisk & GetTarget (Rig & rig)
    {
        return rig.shell->GetMachine().GetRefs().scsiCards.at (0)->GetTarget (0);
    }


    static uint64_t GetNow (Rig & rig)
    {
        return *rig.shell->GetMachine().GetCpu()->GetBusCyclePtr();
    }


    static void Attach (Rig & rig, int slot, const std::string & path, uint32_t blocks)
    {
        std::wstring  error;
        HRESULT       hr    = S_OK;



        rig.io.files[path]  = std::vector<Byte> ((size_t) blocks * BlockDeviceMedia::kBlockBytes, 0);
        rig.io.stamps[path] = FileStamp { rig.io.files[path].size(), 1 };

        hr = rig.GetStorage().AttachHardDisk (slot, 0, path, error);
        AssertSucceeded (hr, error.c_str());
    }


    //  The guest's command to read sector 0.
    static void ReadSector (XebecS1410 & drive)
    {
        drive.Select (XebecS1410::kIdBit);

        for (Byte value : { XebecS1410::kCmdRead, Byte (0), Byte (0), Byte (0), Byte (1), Byte (0) })
        {
            drive.WriteByte (value);
        }

        Assert::AreNotEqual ((uint64_t) 0, drive.GetLastActivityCycle(), L"the command ran");
    }


    //  The damaged disk goes in drive 1 and the good one in drive 2, with
    //  nothing published.
    void SwapBays (Rig & rig)
    {
        rig.GetStore().Eject (kBay, 0);
        rig.GetStore().Eject (kBay, 1);

        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 0, "damaged.woz", DiskFormat::Woz, MakeDamagedStandardWoz()), L"MountFromBytes damaged");
        AssertSucceeded (rig.GetStore().MountFromBytes (kBay, 1, "good.woz",    DiskFormat::Woz, MakeWoz()),                L"MountFromBytes");
    }


    //  The disk manager puts the store on the host's files and its I/O thread,
    //  so the store goes back on the rig's files after it.
    static void InitializeDisks (Rig & rig)
    {
        rig.shell->GetDisks().Initialize (s_config, s_fileSystem, true);
        rig.GetStore().SetIoQueue (nullptr);
        rig.PutStoreOnFiles();
    }


    static void Show (Rig & rig)
    {
        (void) rig.shell->GetDisks().GetManager()->PublishDriveStatus (true);
        rig.shell->GetDisks().GetManager()->UpdateDriveWidgets();
    }


    static void StartMotor (Sony35Drive & drive)
    {
        drive.SetEnabled (true);
        Sony35TestDrive::Command (drive, Sony35TestDrive::kCmdMotorOn);
        Assert::IsTrue (drive.IsMotorOn());
    }
};
