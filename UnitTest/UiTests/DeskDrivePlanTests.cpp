#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DriveImageRule.h"
#include "Ui/Scene/DeskDrivePlan.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeskDrivePlanTests
//
//  Where the desk puts each drive: under the monitor, in the left or right
//  stack, or on the drive bar, for the two classes' settings.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DeskDrivePlanTests)
{
public:

    static constexpr float  kMonitorII = 370.0f;
    static constexpr float  kMonitorC  = 241.0f;

    using M = DeskDriveModel;
    using S = DeskDriveSpot;
    using P = DeskClassPlace;


    static const DeskDrivePlacement & Find (const std::vector<DeskDrivePlacement> & plan, M model, int drive = 0)
    {
        for (const DeskDrivePlacement & placed : plan)
        {
            if (placed.drive.model == model && placed.drive.drive == drive)
            {
                return placed;
            }
        }

        Assert::Fail (L"the drive is in the plan");
    }


    //  Two Disk IIs sit under the monitor as now; the HD20SC, narrower than
    //  the //e's monitor, is on the left.
    TEST_METHOD (TwoFloppiesAndAnHd20sc_FloppiesUnderTheMonitor)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 }, { M::HardDisk20SC, 7, 6 } },
                                           P::Auto, P::Desk, kMonitorII);



        Assert::IsTrue (Find (plan, M::DiskII, 0).spot == S::UnderMonitor);
        Assert::AreEqual (0, Find (plan, M::DiskII, 0).level, L"drive 1 on the left");
        Assert::AreEqual (1, Find (plan, M::DiskII, 1).level);
        Assert::IsTrue (Find (plan, M::HardDisk20SC, 6).spot == S::LeftStack);
    }


    //  The //c's built-in drive and its external Disk IIc sit under the
    //  monitor.
    TEST_METHOD (CPair_UnderTheMonitor)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::Disk2c, 6, 0, true }, { M::Disk2c, 6, 1 } }, P::Auto, P::Auto, kMonitorC);



        Assert::IsTrue (Find (plan, M::Disk2c, 0).spot == S::UnderMonitor);
        Assert::IsTrue (Find (plan, M::Disk2c, 1).spot == S::UnderMonitor);
    }


    //  A pair that isn't two Disk IIs, such as the //c Plus's 3.5-inch drive
    //  and a Disk IIc, stacks beside the monitor.
    TEST_METHOD (MixedFloppyPair_StacksBesideTheMonitor)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::Disk2c, 6, 0 }, { M::Apple35Plus, 0, 0 } }, P::Auto, P::Auto, kMonitorC);



        Assert::IsTrue (Find (plan, M::Disk2c, 0).spot == S::RightStack);
        Assert::IsTrue (Find (plan, M::Apple35Plus, 0).spot == S::RightStack);
    }


    //  Only a Disk II pair under the monitor can move beside it.
    TEST_METHOD (DiskIiPairUnderMonitor_OnlyForTwoDiskIis)
    {
        auto  pair  = DeskDrivePlan::Place ({ { M::Disk2c, 6, 0, true }, { M::Disk2c, 6, 1 } }, P::Auto, P::Auto, kMonitorC);
        auto  one   = DeskDrivePlan::Place ({ { M::Disk2c, 6, 0, true } }, P::Auto, P::Auto, kMonitorC);
        auto  mixed = DeskDrivePlan::Place ({ { M::Disk2c, 6, 0 }, { M::Apple35Plus, 0, 0 } }, P::Auto, P::Auto, kMonitorC);
        auto  moved = DeskDrivePlan::Place ({ { M::Disk2c, 6, 0, true }, { M::Disk2c, 6, 1 } }, P::Auto, P::Auto, kMonitorC, true);



        Assert::IsTrue  (DeskDrivePlan::HasDiskIiPairUnderMonitor (pair));
        Assert::IsFalse (DeskDrivePlan::HasDiskIiPairUnderMonitor (one));
        Assert::IsFalse (DeskDrivePlan::HasDiskIiPairUnderMonitor (mixed));
        Assert::IsFalse (DeskDrivePlan::HasDiskIiPairUnderMonitor (moved));
    }


    //  The Apple ///'s drives go beside the monitor, with its case on the
    //  desk or hidden.
    TEST_METHOD (DiskIiPairUnderMonitor_NeverForTheApple3)
    {
        std::vector<DeskDrive>  drives = { { M::Apple3Body, 0, 0 }, { M::Disk3, 6, 0, true }, { M::Disk3, 6, 1 } };



        for (bool hideCase : { false, true })
        {
            auto  plan = DeskDrivePlan::Place (drives, P::Desk, P::Auto, kMonitorII, false, S::UnderMonitor, hideCase);



            Assert::IsFalse (DeskDrivePlan::HasDiskIiPairUnderMonitor (plan));
        }
    }


    //  The shipped //e: two Disk IIs and a UniDisk 3.5 are three floppies, so
    //  they go on the drive bar, and so does the HD20SC.
    TEST_METHOD (ThreeFloppies_GoOnTheDriveBarByDefault)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 }, { M::UniDisk35, 5, 0 }, { M::HardDisk20SC, 7, 6 } },
                                           P::Auto, P::Auto, kMonitorII);



        Assert::IsTrue (Find (plan, M::DiskII, 0).spot == S::DriveBar);
        Assert::IsTrue (Find (plan, M::UniDisk35).spot == S::DriveBar);
        Assert::AreEqual (2, Find (plan, M::UniDisk35).level, L"the narrowest at the top of the bar's stack");
        Assert::IsTrue (Find (plan, M::HardDisk20SC, 6).spot == S::DriveBar);
    }


    //  IN THE COMPACT THEMES every drive is on the drive bar when the machine
    //  has a drive other than its Disk II drives. With only Disk II drives
    //  the band has the Disk II widgets, and the plan has nothing on the bar.
    TEST_METHOD (Compact_DrivesBeyondTheDiskIiPair_GoOnTheBar)
    {
        std::vector<DeskDrive>  diskIi    = { { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 } };
        std::vector<DeskDrive>  withHd    = { { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 }, { M::HardDisk20SC, 7, 6 } };
        P                       floppies  = P::Auto;
        P                       hardDisks = P::Auto;



        DeskDrivePlan::GetCompactPlaces (diskIi, floppies, hardDisks);

        for (const DeskDrivePlacement & placed : DeskDrivePlan::Place (diskIi, floppies, hardDisks, kMonitorII))
        {
            Assert::IsTrue (placed.spot != S::DriveBar, L"the Disk II widgets, not the bar");
        }

        DeskDrivePlan::GetCompactPlaces (withHd, floppies, hardDisks);

        for (const DeskDrivePlacement & placed : DeskDrivePlan::Place (withHd, floppies, hardDisks, kMonitorII))
        {
            Assert::IsTrue (placed.spot == S::DriveBar, L"every drive on the bar");
        }
    }


    //  A single ProFile goes under the monitor, and the floppies stack on
    //  the right.
    TEST_METHOD (SingleProFile_UnderTheMonitorAndFloppiesOnTheRight)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 }, { M::ProFile, 2, 0 } },
                                           P::Auto, P::Desk, kMonitorII);



        Assert::IsTrue (Find (plan, M::ProFile).spot == S::UnderMonitor);
        Assert::IsTrue (Find (plan, M::DiskII, 0).spot == S::RightStack);
        Assert::IsTrue (Find (plan, M::DiskII, 1).spot == S::RightStack);
    }


    //  The HD20SC is as wide as the //c's monitor, so it goes under it.
    TEST_METHOD (Hd20sc_UnderTheMonitorCOnly)
    {
        auto  underC  = DeskDrivePlan::Place ({ { M::HardDisk20SC, 7, 6 } }, P::Auto, P::Desk, kMonitorC);
        auto  underII = DeskDrivePlan::Place ({ { M::HardDisk20SC, 7, 6 } }, P::Auto, P::Desk, kMonitorII);



        Assert::IsTrue (underC[0].spot == S::UnderMonitor);
        Assert::IsTrue (underII[0].spot == S::LeftStack);
    }


    //  With every floppy on the desk and more than two of them, the hard
    //  disks stack on the left and the floppies on the right, narrowest on
    //  top, and nothing is under the monitor.
    TEST_METHOD (ManyOfEach_StacksOnBothSidesNarrowestOnTop)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::UniDisk35, 5, 0 }, { M::Apple35Drive, 4, 0 },
                                             { M::HardDisk20SC, 7, 6 }, { M::ProFile, 2, 0 } },
                                           P::Desk, P::Desk, kMonitorII);



        for (const DeskDrivePlacement & placed : plan)
        {
            Assert::IsTrue (placed.spot != S::UnderMonitor);
        }

        Assert::AreEqual (0, Find (plan, M::DiskII).level, L"the widest at the bottom");
        Assert::AreEqual (1, Find (plan, M::UniDisk35).level);
        Assert::AreEqual (2, Find (plan, M::Apple35Drive).level, L"one width keeps the order given");
        Assert::IsTrue (Find (plan, M::Apple35Drive).spot == S::RightStack);

        Assert::AreEqual (0, Find (plan, M::ProFile).level);
        Assert::AreEqual (1, Find (plan, M::HardDisk20SC, 6).level);
        Assert::IsTrue (Find (plan, M::ProFile).spot == S::LeftStack);
    }


    //  The drives come from the Disk II count, the //c Plus's built-in drive
    //  and its chain, and the storage cards' ports; a disabled card and the
    //  chain's 5.25-inch drive, which the Disk II count covers, are left out.
    TEST_METHOD (Collect_ListsEveryDrive)
    {
        MachineConfig  config;
        PortConfig     internal;
        PortConfig     disk;
        SlotConfig     scsi;
        SlotConfig     liron;



        internal.name   = "internal";
        internal.device = kpszApple35DriveDevice;
        disk.name       = "disk";
        disk.chain.resize (2);
        disk.chain[0].device = kpszUniDisk35Device;
        disk.chain[1].device = kpszDiskIicDevice;
        config.ports  = { internal, disk };

        scsi.slot   = 7;
        scsi.device = kpszAppleScsiCardDevice;
        scsi.ports.resize (7);
        scsi.ports[6].device = kpszHd20scDevice;
        scsi.ports[2].device = kpszHd20scDevice;
        liron.slot    = 5;
        liron.device  = kpszLironCardDevice;
        liron.enabled = false;
        liron.ports.resize (1);
        liron.ports[0].device = kpszUniDisk35Device;
        config.slots = { scsi, liron };

        auto  drives = DeskDrivePlan::Collect (config, 1, DeskDriveModel::Disk2c);

        Assert::AreEqual ((size_t) 5, drives.size());
        Assert::IsTrue (drives[0].model == M::Disk2c);
        Assert::IsFalse (drives[0].builtIn, L"with a built-in 3.5-inch drive, the 5.25-inch drive is on the port");
        Assert::IsTrue (drives[1].model == M::Apple35Plus);
        Assert::IsTrue (drives[2].model == M::UniDisk35);
        Assert::AreEqual (1, drives[2].drive, L"after the built-in drive");
        Assert::AreEqual (2, drives[3].drive);
        Assert::AreEqual (6, drives[4].drive);
    }


    //  The Apple ///'s drive 1 is its built-in drive and the rest are Disk
    //  /// drives. The Apple /// itself goes under the monitor, and the
    //  drives stack on the right.
    TEST_METHOD (Collect_Apple3_Drive1IsBuiltIn)
    {
        MachineConfig  config;
        auto           drives = DeskDrivePlan::Collect (config, 2, DeskDriveModel::Disk3);
        auto           plan   = DeskDrivePlan::Place (drives, DeskClassPlace::Auto, DeskClassPlace::Auto, 400.0f);



        Assert::AreEqual ((size_t) 3, drives.size());
        Assert::IsTrue  (drives[0].model == M::Disk3);
        Assert::IsTrue  (drives[0].builtIn);
        Assert::IsFalse (drives[1].builtIn);
        Assert::IsFalse (drives[1].onPort);
        Assert::IsTrue  (drives[2].model == M::Apple3Body);
        Assert::IsFalse (DeskDrivePlan::HasDiskIiPairUnderMonitor (plan));
        Assert::IsTrue  (plan[0].drive.model == M::Apple3Body);
        Assert::IsTrue  (plan[0].spot == DeskDriveSpot::UnderMonitor);
        Assert::AreEqual ((size_t) 2, plan.size(), L"the body stands in for drive 1");
        Assert::AreEqual (1, plan[1].drive.drive);
        Assert::IsTrue  (plan[1].spot == DeskDriveSpot::RightStack);
        Assert::AreEqual (0, plan[1].level);
    }


    static MachineConfig MakeApple3WithProFile()
    {
        MachineConfig  config;
        SlotConfig     slot;
        PortConfig     port;



        port.name    = "drive";
        port.device  = kpszProFile5Device;
        slot.slot    = 4;
        slot.device  = kpszApple3ProFileCardDevice;
        slot.enabled = true;
        slot.ports   = { port };
        config.slots = { slot };

        return config;
    }


    static const DeskDrivePlacement & FindPlaced (const std::vector<DeskDrivePlacement> & plan, DeskDriveModel model, int drive)
    {
        auto  found = std::find_if (plan.begin(), plan.end(), [model, drive] (const DeskDrivePlacement & placed)
        {
            return placed.drive.model == model && placed.drive.drive == drive;
        });



        Assert::IsTrue (found != plan.end(), L"the drive is in the plan");

        return *found;
    }


    //  The ProFile goes on the Apple /// and the three Disk /// drives in one
    //  stack beside it, with drive 2 at the bottom.
    TEST_METHOD (Place_Apple3_ProFileOnTheComputerAndThreeDrivesBeside)
    {
        auto  drives = DeskDrivePlan::Collect (MakeApple3WithProFile(), 4, DeskDriveModel::Disk3);
        auto  plan   = DeskDrivePlan::Place (drives, DeskClassPlace::Auto, DeskClassPlace::Auto, 436.6f);



        Assert::AreEqual ((size_t) 5, plan.size());
        Assert::IsTrue   (FindPlaced (plan, M::Apple3Body, 0).spot == DeskDriveSpot::UnderMonitor);
        Assert::AreEqual (0, FindPlaced (plan, M::Apple3Body, 0).level);
        Assert::IsTrue   (FindPlaced (plan, M::ProFile, 0).spot == DeskDriveSpot::UnderMonitor);
        Assert::AreEqual (1, FindPlaced (plan, M::ProFile, 0).level);
        Assert::AreEqual (4, FindPlaced (plan, M::ProFile, 0).drive.slot);

        for (int drive = 1; drive < 4; drive++)
        {
            Assert::IsTrue   (FindPlaced (plan, M::Disk3, drive).spot == DeskDriveSpot::RightStack);
            Assert::AreEqual (drive - 1, FindPlaced (plan, M::Disk3, drive).level);
        }
    }


    //  With the case hidden, the built-in drive is a Disk /// at the bottom of
    //  the stack, and the ProFile is on the desk under the monitor.
    TEST_METHOD (Place_Apple3_CaseHidden_AllFourDrivesAreInTheStack)
    {
        auto  drives = DeskDrivePlan::Collect (MakeApple3WithProFile(), 4, DeskDriveModel::Disk3);
        auto  plan   = DeskDrivePlan::Place (drives, DeskClassPlace::Auto, DeskClassPlace::Auto, 436.6f, false, DeskDriveSpot::UnderMonitor, true);



        Assert::AreEqual ((size_t) 5, plan.size());
        Assert::IsTrue   (FindPlaced (plan, M::ProFile, 0).spot == DeskDriveSpot::UnderMonitor);
        Assert::AreEqual (0, FindPlaced (plan, M::ProFile, 0).level);

        for (int drive = 0; drive < 4; drive++)
        {
            Assert::IsTrue   (FindPlaced (plan, M::Disk3, drive).spot == DeskDriveSpot::RightStack);
            Assert::AreEqual (drive, FindPlaced (plan, M::Disk3, drive).level);
        }
    }


    //  The drive bar has nothing for the machine itself, so its built-in drive
    //  is there with the others.
    TEST_METHOD (GetCompactPlaces_Apple3_EveryDriveIsShown)
    {
        P     floppies  = P::Auto;
        P     hardDisks = P::Auto;
        auto  pair      = DeskDrivePlan::Collect (MachineConfig(), 2, DeskDriveModel::Disk3);
        auto  all       = DeskDrivePlan::Collect (MakeApple3WithProFile(), 4, DeskDriveModel::Disk3);



        DeskDrivePlan::GetCompactPlaces (all, floppies, hardDisks);

        auto  plan = DeskDrivePlan::Place (all, floppies, hardDisks, 436.6f, false, DeskDriveSpot::UnderMonitor, true);

        Assert::AreEqual ((size_t) 5, plan.size());

        for (const DeskDrivePlacement & placed : plan)
        {
            Assert::IsTrue (placed.spot == S::DriveBar);
        }

        DeskDrivePlan::GetCompactPlaces (pair, floppies, hardDisks);

        for (const DeskDrivePlacement & placed : DeskDrivePlan::Place (pair, floppies, hardDisks, 436.6f, false, DeskDriveSpot::UnderMonitor, true))
        {
            Assert::IsTrue (placed.spot != S::DriveBar, L"two drives are on the drive widgets, not the bar");
        }
    }


    TEST_METHOD (Place_Apple3_ProFileFollowsItsSetting)
    {
        auto  drives = DeskDrivePlan::Collect (MakeApple3WithProFile(), 1, DeskDriveModel::Disk3);
        auto  side   = DeskDrivePlan::Place (drives, DeskClassPlace::Auto, DeskClassPlace::Auto, 436.6f, false, DeskDriveSpot::LeftStack);
        auto  hidden = DeskDrivePlan::Place (drives, DeskClassPlace::Auto, DeskClassPlace::Auto, 436.6f, false, DeskDriveSpot::DriveBar);
        auto  bar    = DeskDrivePlan::Place (drives, DeskClassPlace::Auto, DeskClassPlace::Bar,  436.6f);



        Assert::IsTrue   (FindPlaced (side,   M::ProFile, 0).spot == DeskDriveSpot::LeftStack);
        Assert::AreEqual (0, FindPlaced (side, M::ProFile, 0).level);
        Assert::IsTrue   (FindPlaced (hidden, M::ProFile, 0).spot == DeskDriveSpot::DriveBar);
        Assert::IsTrue   (FindPlaced (bar,    M::ProFile, 0).spot == DeskDriveSpot::DriveBar, L"the drive bar's switch puts it there too");
    }


    //  The scene's pair has drives 1 and 2. All four drives are the main
    //  controller's.
    TEST_METHOD (IsPairDrive_LeavesOutDrives3And4)
    {
        for (int drive = 0; drive < 4; drive++)
        {
            DeskDrive  disk3 = { M::Disk3, 6, drive };

            Assert::IsTrue   (DeskDrivePlan::IsMainDiskII (disk3));
            Assert::AreEqual (drive < 2, DeskDrivePlan::IsPairDrive (disk3));
        }
    }


    TEST_METHOD (GetMountDrive_IsTheBuiltInDriveForTheApple3)
    {
        DeskDrive  built = DeskDrivePlan::GetMountDrive ({ M::Apple3Body, 6, 0, true });
        DeskDrive  disk2 = DeskDrivePlan::GetMountDrive ({ M::DiskII, 5, 1 });



        Assert::IsTrue   (built.model == M::Disk3 && built.builtIn);
        Assert::IsTrue   (DeskDrivePlan::IsMainDiskII (built));
        Assert::IsTrue   (disk2.model == M::DiskII);
        Assert::AreEqual (5, disk2.slot);
    }


    //  On the //c Plus port, drive 0 is the built-in drive, then the Apple
    //  3.5 Drives, then the UniDisks, and each drive's picker takes the
    //  images for its kind.
    TEST_METHOD (Collect_CPlusPort_Apple35DrivesComeFirst)
    {
        MachineConfig  config;
        PortConfig     internal;
        PortConfig     disk;



        internal.name   = "internal";
        internal.device = kpszApple35DriveDevice;
        disk.name       = "disk";
        disk.chain.resize (3);
        disk.chain[0].device = kpszApple35DriveDevice;
        disk.chain[1].device = kpszApple35DriveDevice;
        disk.chain[2].device = kpszUniDisk35Device;
        config.ports  = { internal, disk };

        auto  drives = DeskDrivePlan::Collect (config, 0, DeskDriveModel::Disk2c);

        Assert::AreEqual ((size_t) 4, drives.size());
        Assert::IsTrue   (drives[0].model == M::Apple35Plus);
        Assert::AreEqual (0, drives[0].drive);

        for (int i = 1; i <= 2; i++)
        {
            Assert::IsTrue   (drives[i].model == M::Apple35Drive);
            Assert::AreEqual (i, drives[i].drive);
            Assert::IsTrue   (DeskDrivePlan::GetReceivingKind (drives[i].model) == ReceivingDriveKind::Apple35);
        }

        Assert::IsTrue   (drives[3].model == M::UniDisk35);
        Assert::AreEqual (3, drives[3].drive);
        Assert::IsTrue   (DeskDrivePlan::GetReceivingKind (drives[3].model) == ReceivingDriveKind::UniDisk35);
    }


    //  BOTH OF A SIDER'S DRIVES ARE LISTED, as hard disks.
    TEST_METHOD (Collect_SiderListsBothDrives)
    {
        MachineConfig  config;
        SlotConfig     sider;



        sider.slot   = 7;
        sider.device = kpszSiderCardDevice;
        sider.ports.resize (2);
        sider.ports[0].device = kpszSider20Device;
        sider.ports[1].device = kpszSider10Device;
        config.slots = { sider };

        auto  drives = DeskDrivePlan::Collect (config, 0, M::DiskII);

        Assert::AreEqual ((size_t) 2, drives.size());

        for (int i = 0; i < 2; i++)
        {
            Assert::IsTrue   (drives[i].model == M::Sider);
            Assert::AreEqual (7, drives[i].slot);
            Assert::AreEqual (i, drives[i].drive);
            Assert::IsTrue   (DeskDrivePlan::GetClass (drives[i].model) == DeskDriveClass::HardDisk);
        }
    }


    //  A SIDER IS A NARROW TOWER: it stands on the left, beside the machine,
    //  with the Disk II pair under the monitor.
    TEST_METHOD (TwoFloppiesAndASider_SiderOnTheLeft)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 }, { M::Sider, 7, 0 } },
                                           P::Auto, P::Desk, kMonitorII);



        Assert::AreEqual (86.0f, DeskDrivePlan::GetCaseWidthMm (M::Sider), 0.01f);
        Assert::IsTrue   (DeskDrivePlan::GetClass (M::Sider) == DeskDriveClass::HardDisk);
        Assert::IsTrue   (Find (plan, M::DiskII, 0).spot == S::UnderMonitor);
        Assert::IsTrue   (Find (plan, M::Sider, 0).spot == S::LeftStack);
    }


    //  Two Sider towers share a level of the left stack, side by side, above
    //  a ProFile; on the drive bar they stack.
    TEST_METHOD (TwoSiders_SideBySideOnTheDesk)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::Sider, 7, 0 }, { M::Sider, 7, 1 }, { M::ProFile, 4, 0 } },
                                           P::Auto, P::Desk, kMonitorII);
        auto  bar  = DeskDrivePlan::Place ({ { M::Sider, 7, 0 }, { M::Sider, 7, 1 } }, P::Auto, P::Bar, kMonitorII);



        Assert::IsTrue   (DeskDrivePlan::IsTower (M::Sider));
        Assert::IsTrue   (Find (plan, M::Sider, 0).spot == S::LeftStack);
        Assert::IsTrue   (Find (plan, M::Sider, 1).spot == S::LeftStack);
        Assert::AreEqual (0, Find (plan, M::ProFile).level);
        Assert::AreEqual (1, Find (plan, M::Sider, 0).level);
        Assert::AreEqual (1, Find (plan, M::Sider, 1).level, L"beside drive 1, not on top of it");

        Assert::AreEqual (0, Find (bar, M::Sider, 0).level);
        Assert::AreEqual (1, Find (bar, M::Sider, 1).level);
    }


    //  A Sider's hard disks go to the drive bar with the other hard disks.
    TEST_METHOD (SiderOnTheBar_WhenHardDisksAreOnTheBar)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::Sider, 7, 0 }, { M::Sider, 7, 1 } },
                                           P::Auto, P::Bar, kMonitorII);



        Assert::IsTrue (Find (plan, M::Sider, 0).spot == S::DriveBar);
        Assert::IsTrue (Find (plan, M::Sider, 1).spot == S::DriveBar);
    }


    //  THE //C'S DRIVE 1 IS BUILT IN; its drive 2 is on the port.
    TEST_METHOD (Collect_TheCsFirstDriveIsBuiltIn)
    {
        MachineConfig  config;
        auto           drives = DeskDrivePlan::Collect (config, 2, DeskDriveModel::Disk2c);



        Assert::AreEqual ((size_t) 2, drives.size());
        Assert::IsTrue (drives[0].builtIn);
        Assert::IsFalse (drives[1].builtIn);
    }


    //  The //c Plus's 5.25-inch drives: the disk port's device with no chain,
    //  or the chain's last entries.
    TEST_METHOD (CountDiskPortFloppies_DeviceOrChain)
    {
        MachineConfig  config;
        PortConfig     disk;



        disk.name   = "disk";
        disk.device = kpszDiskIicDevice;
        config.ports = { disk };

        Assert::AreEqual (1, config.CountDiskPortFloppies());

        config.ports[0].device = "disk-iic-drive";

        Assert::AreEqual (1, config.CountDiskPortFloppies(), L"the //c's id for its external drive");

        config.ports[0].chain.resize (3);
        config.ports[0].chain[0].device = kpszUniDisk35Device;
        config.ports[0].chain[1].device = kpszDiskIicDevice;
        config.ports[0].chain[2].device = kpszDiskIicDevice;

        Assert::AreEqual (2, config.CountDiskPortFloppies(), L"a chain lists every drive on the port");
    }


    //  A //c has its internal drive always, and drive 2 only while a Disk IIc
    //  is on the disk port.
    TEST_METHOD (IsDiskDriveAttached_TracksTheIicDiskPort)
    {
        MachineConfig  config;
        PortConfig     disk;



        config.systemRom.romBankSize = 0x4000;
        disk.name    = "disk";
        config.ports = { disk };

        Assert::IsTrue  (config.IsDiskDriveAttached (6, 0));
        Assert::IsFalse (config.IsDiskDriveAttached (6, 1), L"nothing on the disk port");

        Assert::IsTrue (config.SetDiskPortAttached (true));
        Assert::IsTrue (config.IsDiskDriveAttached (6, 1));

        Assert::IsTrue  (config.SetDiskPortAttached (false));
        Assert::IsFalse (config.IsDiskDriveAttached (6, 1));
    }


    //  A Disk ][ card's drive is attached while its connector lists a drive.
    TEST_METHOD (IsDiskDriveAttached_TracksTheDiskIiConnectors)
    {
        MachineConfig  config;
        SlotConfig     card;



        card.slot    = 6;
        card.enabled = true;
        card.device  = kpszDiskIiDevice;
        config.slots = { card };

        Assert::IsTrue (config.IsDiskDriveAttached (6, 1), L"an undeclared card has both drives");

        Assert::IsTrue  (config.SetDiskIiPortAttached (1, false));
        Assert::IsTrue  (config.IsDiskDriveAttached (6, 0));
        Assert::IsFalse (config.IsDiskDriveAttached (6, 1));

        // The store has the drives in bay 6 whichever slot the card is in.
        config.slots[0].slot = 5;
        Assert::IsTrue  (config.IsDiskDriveAttached (6, 0));
        Assert::IsFalse (config.IsDiskDriveAttached (6, 1), L"a card in slot 5");
    }


    TEST_METHOD (Place_ParsesAndFormats)
    {
        Assert::IsTrue (DeskDrivePlan::ParsePlace ("desk") == P::Desk);
        Assert::IsTrue (DeskDrivePlan::ParsePlace ("bar") == P::Bar);
        Assert::IsTrue (DeskDrivePlan::ParsePlace ("") == P::Auto);
        Assert::AreEqual ("bar", DeskDrivePlan::FormatPlace (P::Bar));
    }


    //  A single floppy stands on the right rather than under the monitor.
    TEST_METHOD (SingleFloppy_GoesOnTheRight)
    {
        auto  plus = DeskDrivePlan::Place ({ { M::Apple35Plus, 0, 0 } }, P::Auto, P::Auto, kMonitorC);
        auto  iie  = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::HardDisk20SC, 7, 6 } }, P::Auto, P::Desk, kMonitorII);



        Assert::IsTrue (plus[0].spot == S::RightStack);
        Assert::IsTrue (Find (iie, M::DiskII).spot == S::RightStack);
        Assert::IsTrue (Find (iie, M::HardDisk20SC, 6).spot == S::LeftStack);
    }


    //  With the pair set beside the monitor, two floppies stack on the right.
    TEST_METHOD (FloppyPair_BesideTheMonitorWhenSet)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::DiskII, 6, 1 } }, P::Auto, P::Auto, kMonitorII, true);



        Assert::IsTrue (Find (plan, M::DiskII, 0).spot == S::RightStack);
        Assert::IsTrue (Find (plan, M::DiskII, 1).spot == S::RightStack);
    }


    //  A class set to the drive bar goes there whatever its size, and a
    //  class set to the desk stays there.
    TEST_METHOD (Settings_OverrideTheCount)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0 }, { M::HardDisk20SC, 7, 6 } }, P::Bar, P::Desk, kMonitorII);



        Assert::IsTrue (Find (plan, M::DiskII).spot == S::DriveBar);
        Assert::IsTrue (Find (plan, M::HardDisk20SC, 6).spot == S::LeftStack);
        Assert::IsTrue (DeskDrivePlan::IsOnDesk (P::Desk, 7));
        Assert::IsFalse (DeskDrivePlan::IsOnDesk (P::Auto, 3));
    }


    //  A machine with Disk II cards in slots 5 and 6 has four drives, with
    //  the slot in each one's label. Only the main card's are the Disk II pair.
    TEST_METHOD (TwoDiskIiCards_FourLabeledDrives)
    {
        MachineConfig           config;
        SlotConfig              card;
        std::vector<DeskDrive>  drives;



        card.device = kpszDiskIiDevice;
        card.slot   = 5;
        config.slots.push_back (card);
        card.slot   = 6;
        config.slots.push_back (card);

        drives = DeskDrivePlan::Collect (config, 2, M::DiskII);

        Assert::AreEqual ((size_t) 4, drives.size());

        for (size_t i = 0; i < drives.size(); i++)
        {
            Assert::IsTrue   (drives[i].model == M::DiskII);
            Assert::AreEqual ((i < 2) ? 6 : 5, drives[i].slot);
            Assert::AreEqual ((i < 2) ? 6 : 5, drives[i].labelSlot);
            Assert::AreEqual ((int) (i % 2), drives[i].drive);
            Assert::AreEqual (i < 2, DeskDrivePlan::IsMainDiskII (drives[i]));
        }
    }


    TEST_METHOD (OneDiskIiCardInSlot5_IsTheMainPairWithoutASlotLabel)
    {
        MachineConfig           config;
        SlotConfig              card;
        std::vector<DeskDrive>  drives;



        card.device = kpszDiskIiDevice;
        card.slot   = 5;
        config.slots.push_back (card);

        drives = DeskDrivePlan::Collect (config, 2, M::DiskII);

        Assert::AreEqual ((size_t) 2, drives.size());
        Assert::AreEqual (0, drives[0].labelSlot);
        Assert::IsTrue   (DeskDrivePlan::IsMainDiskII (drives[0]));
    }


    //  Two cards with one drive each are not the pair under the monitor.
    TEST_METHOD (ADriveOnEachCard_IsNotTheDiskIiPair)
    {
        auto  plan = DeskDrivePlan::Place ({ { M::DiskII, 6, 0, false, false, 6 }, { M::DiskII, 5, 0, false, false, 5 } }, P::Auto, P::Auto, kMonitorII);



        Assert::IsFalse (DeskDrivePlan::HasDiskIiPairUnderMonitor (plan));
    }
};
