#include "Pch.h"

#include "EmuTests/DiskStoreTestSupport.h"
#include "EmuTests/OwnerThreadStandIn.h"
#include "EmuTests/RewoundShellRig.h"
#include "../EhmTestHelper.h"
#include "Config/UserConfigStore.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/DiskManager.h"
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
        isBusy    = desk.IsDriveBusy           (drive, 0, 0);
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


private:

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
