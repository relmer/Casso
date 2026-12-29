#include "Pch.h"

#include "EmuTests/TestMachine.h"
#include "EmuTests/DiskManagerRig.h"
#include "EmuTests/DeferredDiskIoQueue.h"
#include "EmuTests/DiskStoreTestSupport.h"
#include "HResultAssert.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/IImageWatcher.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Shell/DiskManager.h"
#include "Shell/Layout/DriveLamp.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr int     s_kShownSlot    = 6;
static constexpr int     s_kShownDrive   = 0;
static constexpr size_t  s_kShownPattern = 43;
static constexpr Byte    s_kShownHighBit = 0x80;
static constexpr Word    s_kShownMotorOn = 0xC0E9;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManagerDriveStatusTests
//
//  The DiskManager's drive status: a mount is published before its
//  completion is posted, and a publish that changes a bay calls the status
//  callback once, while one that changes nothing or only activity calls it
//  not at all.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskManagerDriveStatusTests), public DiskStoreTestSupport
{
public:

    TEST_METHOD (TheMountIsPublishedBeforeItsCompletion)
    {
        TestMachine       machine ("Apple2e");
        auto              rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore  & store   = machine.GetDiskStore();
        std::string       seen;
        HRESULT           hr      = S_OK;



        PrepareStore (store);

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            manager.SetMountCompletedCallback ([&] (const FloppyMountReport &)
            {
                seen = manager.TakeLatestDriveStatus()->GetBay (6, s_kShownDrive).path;
            });

            hr = manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, s_kShownDrive, "C:\\work\\shown.nib");
        }

        AssertSucceeded (hr, L"MountFloppy");
        Assert::AreEqual (std::string ("C:\\work\\shown.nib"), seen, L"the completion finds the mount already published");
    }


    TEST_METHOD (APublishWhilePausedGivesAMountAsABayChangeAndOneWake)
    {
        TestMachine        machine ("Apple2e");
        auto               rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore   & store   = machine.GetDiskStore();
        int                wakes   = 0;
        DriveStatusChange  mounted = DriveStatusChange::None;
        DriveStatusChange  idle    = DriveStatusChange::None;
        DriveStatusChange  motor   = DriveStatusChange::None;
        bool               isShown = false;
        HRESULT            hr      = S_OK;



        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.SetStatusWake ([&wakes] { wakes++; });

            hr = store.MountFromBytes (6, s_kShownDrive, "paused.nib", DiskFormat::Nib, MakeImage());
            AssertSucceeded (hr, L"MountFromBytes");

            mounted = manager.PublishDriveStatus (true);
            isShown = manager.TakeLatestDriveStatus()->GetBay (6, s_kShownDrive).isMounted;
            idle    = manager.PublishDriveStatus (true);

            (void) machine.GetRefs().diskController->Read (s_kShownMotorOn);
            motor = manager.PublishDriveStatus (true);
        }

        Assert::IsTrue (mounted == DriveStatusChange::Bays,     L"the mount is a bay change");
        Assert::IsTrue (isShown,                                L"and the published bay has the disk");
        Assert::IsTrue (idle == DriveStatusChange::None,        L"a publish with nothing changed changes nothing");
        Assert::IsTrue (motor == DriveStatusChange::Activity,   L"the motor alone is activity");
        Assert::AreEqual (1, wakes,                             L"and only the bay change woke the window");
    }


    //  A 3.5-inch drive's disk, its real speed setting and its motor are
    //  published with the bays, from the drive.
    TEST_METHOD (A35InchDriveIsPublishedWithTheBays)
    {
        static constexpr int           kSlot      = 5;
        static constexpr int           kDrive     = 1;
        static constexpr const char *  kPath      = "shown.po";

        FakeDiskFileIo                      io;
        TestMachine::BlockCard              card      { .slot = kSlot, .device = kpszLironCardDevice, .ports = std::vector<PortConfig> (2) };
        auto                                rig       = std::make_unique<DiskManagerRig>();
        DriveStatusChange                   inserted  = DriveStatusChange::None;
        DriveStatusChange                   idle      = DriveStatusChange::None;
        DriveStatusChange                   isMarked  = DriveStatusChange::None;
        DriveStatusChange                   ejected   = DriveStatusChange::None;
        std::shared_ptr<const DriveStatus>  shown;
        std::shared_ptr<const DriveStatus>  marked;
        std::shared_ptr<const DriveStatus>  empty;
        MountDiagnosis                      diagnosis;
        std::wstring                        error;
        int                                 wakes     = 0;
        HRESULT                             hr        = S_OK;



        for (PortConfig & port : card.ports)
        {
            port.device = kpszUniDisk35Device;
        }

        io.files[kPath]  = std::vector<Byte> (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0);
        io.stamps[kPath] = FileStamp { io.files[kPath].size(), 1 };

        TestMachine       machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);
        DiskImageStore  & store   = machine.GetDiskStore();

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.SetStatusWake ([&wakes] { wakes++; });

            hr = machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, kSlot, kDrive, kPath, diagnosis, error);
            AssertSucceeded (hr, error.c_str());

            inserted = manager.PublishDriveStatus (false);
            shown    = manager.TakeLatestDriveStatus();
            idle     = manager.PublishDriveStatus (true);

            machine.GetStorage().FindFloppy35 (kSlot, kDrive)->SetRealSpeed (true);
            isMarked = manager.PublishDriveStatus (false);
            marked   = manager.TakeLatestDriveStatus();

            hr = machine.GetStorage().EjectFloppy35 (kSlot, kDrive);
            AssertSucceeded (hr, L"EjectFloppy35");
            ejected = manager.PublishDriveStatus (false);
            empty   = manager.TakeLatestDriveStatus();
        }

        Assert::IsTrue   (inserted == DriveStatusChange::Bays, L"the insert is published at once");
        Assert::IsTrue   (shown->GetFloppy35 (kSlot, kDrive).hasDisk);
        Assert::AreEqual (std::string (kPath), shown->GetFloppy35 (kSlot, kDrive).path);
        Assert::AreEqual (2, shown->GetFloppy35 (kSlot, kDrive).sides);
        Assert::IsFalse  (shown->GetFloppy35 (kSlot, kDrive).isWriteProtected);
        Assert::IsFalse  (shown->GetFloppy35 (kSlot, kDrive).isRealSpeed);
        Assert::AreEqual (0, shown->GetFloppy35Activity (kSlot, kDrive).track);
        Assert::IsFalse  (shown->GetFloppy35 (kSlot, 0).hasDisk, L"the card's other drive is empty");
        Assert::IsTrue   (idle == DriveStatusChange::None, L"a publish with nothing changed changes nothing");
        Assert::IsTrue   (isMarked == DriveStatusChange::Bays && marked->GetFloppy35 (kSlot, kDrive).isRealSpeed, L"the real speed setting is published at once");
        Assert::IsTrue   (ejected == DriveStatusChange::Bays && !empty->GetFloppy35 (kSlot, kDrive).hasDisk, L"and so is the eject");
        Assert::AreEqual (3, wakes, L"each woke the window");
    }


    //  A hard disk's image, a Sider's geometry and a drive's lamp are
    //  published with the bays, from the drives.
    TEST_METHOD (AHardDiskIsPublishedWithTheBays)
    {
        static constexpr int           kScsiSlot  = 7;
        static constexpr int           kSiderSlot = 2;
        static constexpr int           kScsiId    = 1;
        static constexpr uint32_t      kBlocks    = 4096;
        static constexpr uint64_t      kCycles    = 1000;
        static constexpr const char *  kPath      = "shown.hdv";

        FakeDiskFileIo                      io;
        TestMachine::BlockCard              scsi      { .slot = kScsiSlot,  .device = kpszAppleScsiCardDevice, .ports = std::vector<PortConfig> (2) };
        TestMachine::BlockCard              sider     { .slot = kSiderSlot, .device = kpszSiderCardDevice,     .ports = std::vector<PortConfig> (1) };
        auto                                rig       = std::make_unique<DiskManagerRig>();
        DriveStatusChange                   attached  = DriveStatusChange::None;
        DriveStatusChange                   idle      = DriveStatusChange::None;
        DriveStatusChange                   resized   = DriveStatusChange::None;
        DriveStatusChange                   lit       = DriveStatusChange::None;
        DriveStatusChange                   dark      = DriveStatusChange::None;
        std::shared_ptr<const DriveStatus>  shown;
        std::shared_ptr<const DriveStatus>  larger;
        std::shared_ptr<const DriveStatus>  busy;
        std::shared_ptr<const DriveStatus>  quiet;
        std::wstring                        error;
        int                                 wakes     = 0;
        HRESULT                             hr        = S_OK;



        for (PortConfig & port : scsi.ports)
        {
            port.device = kpszHd20scDevice;
        }

        sider.ports[0].device = kpszSider10Device;

        io.files[kPath]  = std::vector<Byte> (kBlocks * BlockDeviceMedia::kBlockBytes, 0);
        io.stamps[kPath] = FileStamp { io.files[kPath].size(), 1 };

        TestMachine       machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { scsi, sider }, io);
        DiskImageStore  & store   = machine.GetDiskStore();
        uint64_t        & now     = *machine.GetCpu()->GetBusCyclePtr();

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            machine.GetRunner().RunCycles (kCycles);
            (void) manager.PublishDriveStatus (true);
            manager.SetStatusWake ([&wakes] { wakes++; });

            hr = machine.GetStorage().AttachHardDisk (kScsiSlot, kScsiId, kPath, error);
            AssertSucceeded (hr, error.c_str());

            attached = manager.PublishDriveStatus (false);
            shown    = manager.TakeLatestDriveStatus();
            idle     = manager.PublishDriveStatus (true);

            machine.GetRefs().siderCards.at (0)->GetDrive().SetGeometry (SiderCard::k20MbCylinders, SiderCard::k20MbHeads);
            resized = manager.PublishDriveStatus (false);
            larger  = manager.TakeLatestDriveStatus();

            machine.GetRefs().scsiCards.at (0)->GetTarget (kScsiId).RecordFastAccess (BlockDeviceOp::Read, 0, 0, {}, now);
            lit  = manager.PublishDriveStatus (true);
            busy = manager.TakeLatestDriveStatus();

            now  += machine.GetConfig().clockSpeed / DriveLamp::kWindowsPerSecond;
            dark  = manager.PublishDriveStatus (true);
            quiet = manager.TakeLatestDriveStatus();
        }

        Assert::IsTrue   (attached == DriveStatusChange::Bays, L"the image is published at once");
        Assert::IsTrue   (shown->GetHardDisk (kScsiSlot, kScsiId).hasImage);
        Assert::AreEqual (std::string (kPath), shown->GetHardDisk (kScsiSlot, kScsiId).path);
        Assert::AreEqual (kBlocks, shown->GetHardDisk (kScsiSlot, kScsiId).imageBlocks);
        Assert::AreEqual (0u, shown->GetHardDisk (kScsiSlot, kScsiId).capacityBlocks, L"an HD20SC's size is its image's");
        Assert::IsFalse  (shown->GetHardDisk (kScsiSlot, 0).hasImage, L"the card's other drive is empty");
        Assert::AreEqual (BlockDeviceMedia::kSider10MbBlocks, shown->GetHardDisk (kSiderSlot, 0).capacityBlocks);
        Assert::IsTrue   (idle == DriveStatusChange::None, L"a publish with nothing changed changes nothing");
        Assert::IsTrue   (resized == DriveStatusChange::Bays, L"the Sider's geometry is published at once");
        Assert::AreEqual (BlockDeviceMedia::kSider20MbBlocks, larger->GetHardDisk (kSiderSlot, 0).capacityBlocks);
        Assert::IsTrue   (lit == DriveStatusChange::Activity && busy->GetHardDiskActivity (kScsiSlot, kScsiId).isBusy, L"the lamp is lit after a read");
        Assert::IsFalse  (busy->GetHardDiskActivity (kScsiSlot, 0).isBusy, L"on that drive only");
        Assert::IsTrue   (dark == DriveStatusChange::Activity && !quiet->GetHardDiskActivity (kScsiSlot, kScsiId).isBusy, L"and dark a tenth of a second later");
        Assert::AreEqual (2, wakes, L"one callback for the image and one for the geometry");
    }


    //  The write-protect state DiskManager applies to an arriving disk goes
    //  through the store, so it moves the status generation.
    TEST_METHOD (ApplyingExternalWriteProtectMovesTheGeneration)
    {
        TestMachine       machine ("Apple2e");
        auto              rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore  & store   = machine.GetDiskStore();
        uint64_t          before  = 0;
        HRESULT           hr      = S_OK;



        hr = store.MountFromBytes (6, s_kShownDrive, "protect.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes");

        rig->writeProtect[s_kShownDrive] = true;
        before = store.GetStatusGeneration();

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            manager.ApplyExternalWriteProtect (s_kShownSlot, s_kShownDrive);
        }

        Assert::AreNotEqual (before, store.GetStatusGeneration(), L"the generation moved");
        Assert::IsTrue (store.GetBayStatus (6, s_kShownDrive).writeProtect.userSetting, L"and the bay has the user's setting");
    }


    //  A write-protect flag set on the image past the store does not move the
    //  generation, so the widget has the published bay until a publish after
    //  the store marks the change.
    TEST_METHOD (DriveWidgetsShowThePublishedBayNotTheLiveImage)
    {
        TestMachine       machine ("Apple2e");
        auto              rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore  & store   = machine.GetDiskStore();
        bool              isRaw   = false;
        bool              isShown = false;
        HRESULT           hr      = S_OK;



        hr = store.MountFromBytes (6, s_kShownDrive, "shown.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes");

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            store.GetImage (6, s_kShownDrive)->SetUserWriteProtected (true);
            manager.UpdateDriveWidgets();
            isRaw = rig->widgetState[s_kShownDrive].writeProtect.userSetting;

            store.MarkStatusChanged();
            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            isShown = rig->widgetState[s_kShownDrive].writeProtect.userSetting;
        }

        Assert::IsFalse (isRaw,  L"a write past the store does not reach the widget");
        Assert::IsTrue  (isShown, L"the published change does");
    }


    //  The machines and memory a WOZ declares, for the info icon, are in its
    //  drive's widget once the mount is published, and are gone after the
    //  eject is.
    TEST_METHOD (DriveWidgetsHaveThePublishedWozRequirements)
    {
        static constexpr uint16_t  kHardware = WozCompatibility::kApple2 | WozCompatibility::kApple2Plus;
        static constexpr uint16_t  kRamK     = 48;

        TestMachine        machine   ("Apple2e");
        auto               rig       = std::make_unique<DiskManagerRig>();
        DiskImageStore   & store     = machine.GetDiskStore();
        vector<Byte>       woz       = MakeWoz();
        WozLoader::Edits   edits;
        WozRequirements    early;
        WozRequirements    shown;
        WozRequirements    other;
        WozRequirements    late;
        WozRequirements    empty;
        WozRequirements    expected  { .compatibleHardware = kHardware, .requiredRamK = kRamK };
        HRESULT            hr        = S_OK;



        edits.compatibleHardware = kHardware;
        edits.requiredRamK       = kRamK;
        AssertSucceeded (WozLoader::ApplyEdits (woz, edits), L"ApplyEdits");

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            hr = store.MountFromBytes (6, s_kShownDrive, "declared.woz", DiskFormat::Woz, woz);
            AssertSucceeded (hr, L"MountFromBytes");
            manager.UpdateDriveWidgets();
            early = rig->widgetState[s_kShownDrive].wozRequirements;

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            shown = rig->widgetState[s_kShownDrive].wozRequirements;
            other = rig->widgetState[1].wozRequirements;

            store.Eject (6, s_kShownDrive);
            manager.UpdateDriveWidgets();
            late = rig->widgetState[s_kShownDrive].wozRequirements;

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            empty = rig->widgetState[s_kShownDrive].wozRequirements;
        }

        Assert::IsTrue (early == WozRequirements(), L"nothing before the mount is published");
        Assert::IsTrue (shown == expected,          L"what the disk declares, once it is");
        Assert::IsTrue (other == WozRequirements(), L"and nothing in the other drive's widget");
        Assert::IsTrue (late  == expected,          L"the same until the eject is published");
        Assert::IsTrue (empty == WozRequirements(), L"and nothing after it");
    }


    TEST_METHOD (DriveWidgetsShowThePublishedActivityNotTheLiveEngine)
    {
        TestMachine       machine  ("Apple2e");
        auto              rig      = std::make_unique<DiskManagerRig>();
        DiskImageStore  & store    = machine.GetDiskStore();
        bool              isLive   = false;
        bool              isShown  = false;



        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            (void) manager.PublishDriveStatus (true);

            (void) machine.GetRefs().diskController->Read (s_kShownMotorOn);
            manager.UpdateDriveWidgets();
            isLive = rig->widgetState[s_kShownDrive].motorOn.load();

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            isShown = rig->widgetState[s_kShownDrive].motorOn.load();
        }

        Assert::IsFalse (isLive,  L"the motor the engine has is not shown before a publish");
        Assert::IsTrue  (isShown, L"and is shown after one");
    }


    TEST_METHOD (AUserWriteProtectThroughTheStoreReachesTheWidget)
    {
        TestMachine       machine ("Apple2e");
        auto              rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore  & store   = machine.GetDiskStore();
        bool              isShown = false;
        HRESULT           hr      = S_OK;



        hr = store.MountFromBytes (6, s_kShownDrive, "protect.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes");

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            store.SetUserWriteProtectFlag (6, s_kShownDrive, true);
            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            isShown = rig->widgetState[s_kShownDrive].writeProtect.userSetting;
        }

        Assert::IsTrue (isShown, L"the padlock has the user's setting");
    }


    //  The widget has a mount made while paused once the service pass publishes it.
    TEST_METHOD (AMountWhilePausedShowsAfterTheServicePublish)
    {
        TestMachine       machine ("Apple2e");
        auto              rig     = std::make_unique<DiskManagerRig>();
        DiskImageStore  & store   = machine.GetDiskStore();
        std::wstring      shown;
        HRESULT           hr      = S_OK;



        PrepareStore (store);

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            hr = manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, s_kShownDrive, "C:\\work\\paused.nib");
            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            shown = rig->widgetState[s_kShownDrive].mountedImagePath;
        }

        AssertSucceeded (hr, L"MountFloppy");
        Assert::AreEqual (std::wstring (L"C:\\work\\paused.nib"), shown, L"the door closes on the disk");
    }

private:

    static void PrepareStore (DiskImageStore & store)
    {
        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
    }


    static std::vector<Byte> MakeImage()
    {
        std::vector<Byte>  bytes (NibbleImageCodec::kNibImageSize, 0);
        size_t             i     = 0;



        for (i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> ((i * s_kShownPattern) | s_kShownHighBit);
        }

        return bytes;
    }


    //  A write-protect toggle's file work -- the attribute's read and set, the
    //  save and the probe after -- is posted to the store's I/O queue, and the
    //  change is reported once the last completion has run.
    TEST_METHOD (AWriteProtectToggleRunsItsFileWorkOnTheIoQueue)
    {
        TestMachine          machine    ("Apple2e");
        auto                 rig        = std::make_unique<DiskManagerRig>();
        DiskImageStore     & store      = machine.GetDiskStore();
        DeferredDiskIoQueue  queue;
        int                  reports    = 0;
        bool                 isReadOnly = false;
        HRESULT              hr         = S_OK;



        hr = store.MountFromBytes (6, s_kShownDrive, "toggle.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes");

        AssertSucceeded (rig->fs.WriteAllText (L"toggle.nib", std::string()), L"the file exists");
        store.SetIoQueue (&queue);

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            manager.SetWriteProtectChangedCallback ([&reports] (const std::wstring &) { reports++; });

            hr = manager.ToggleImageWriteProtect (s_kShownSlot, s_kShownDrive);
            AssertSucceeded (hr, L"ToggleImageWriteProtect");

            Assert::AreEqual ((size_t) 1, queue.GetPostedCount(), L"the attribute's read is posted");
            Assert::AreEqual (0, reports, L"and nothing is reported before it runs");

            queue.RunAll();
        }

        AssertSucceeded (rig->fs.GetReadOnlyAttribute (L"toggle.nib", isReadOnly), L"GetReadOnlyAttribute");
        Assert::IsTrue   (isReadOnly, L"the file is read-only");
        Assert::AreEqual (1, reports, L"and the change is reported after the last completion");

        store.SetIoQueue (nullptr);
    }


    //  A write-enable of a WOZ with its flag and the read-only attribute, with
    //  another WOZ put in the drive between the attribute's read and its set:
    //  the toggle stops at the step that finds the other disk, and that file
    //  is not changed.
    TEST_METHOD (AWriteProtectToggleDoesNotChangeADiskInsertedDuringIt)
    {
        static constexpr const char *     kToggled     = "Q:\\casso-no-such-root\\toggled.woz";
        static constexpr const char *     kInserted    = "Q:\\casso-no-such-root\\inserted.woz";
        static constexpr const wchar_t *  kToggledWide = L"Q:\\casso-no-such-root\\toggled.woz";

        TestMachine          machine   ("Apple2e");
        auto                 rig       = std::make_unique<DiskManagerRig>();
        DiskImageStore     & store     = machine.GetDiskStore();
        DeferredDiskIoQueue  queue;
        FakeDiskFileIo       io;
        vector<Byte>         original  = MakeWoz (true);
        HRESULT              mounted   = E_PENDING;
        HRESULT              hr        = S_OK;



        UseFileIo (store, io);
        io.SeedDurable (kToggled,  original);
        io.SeedDurable (kInserted, original);

        AssertSucceeded (store.Mount (6, s_kShownDrive, kToggled), L"the disk the toggle starts on");
        AssertSucceeded (rig->fs.WriteAllText (kToggledWide, std::string()), L"its file exists");
        AssertSucceeded (rig->fs.SetReadOnlyAttribute (kToggledWide, true), L"and is read-only");
        store.SetIoQueue (&queue);

        {
            DiskManager  manager (machine, store, rig->audioSources, rig->audio, rig->widgets,
                                  rig->widgetState, rig->chrome, rig->cpuManager, rig->machineName,
                                  rig->config, rig->fs, rig->writeProtect, rig->workingDirectory);

            hr = manager.ToggleImageWriteProtect (s_kShownSlot, s_kShownDrive);
            AssertSucceeded (hr, L"ToggleImageWriteProtect");

            store.Mount (6, s_kShownDrive, kInserted, [&mounted] (HRESULT hrMount, const MountDiagnosis &) { mounted = hrMount; });

            queue.RunNextWork();
            store.DrainIo();
            queue.RunAll();
        }

        AssertSucceeded  (mounted, L"the other disk is in the drive");
        Assert::AreEqual (std::string (kInserted), store.GetSourcePath (6, s_kShownDrive), L"in place of the toggled one");
        Assert::IsTrue   (io.files[kInserted] == original, L"and its file is as it was");

        store.SetIoQueue (nullptr);
    }
};
