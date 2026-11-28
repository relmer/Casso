#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/FullSend/FullSendSession.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "FullSendTestDisks.h"
#include "FullSendRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace FullSendTestDisks;
using namespace FullSendRig;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendBlockTests
//
//  FullSendSession over 3.5-inch drives, read in blocks through a scripted
//  Apple with no Disk II drives.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FullSendBlockTests)
{
public:

    static constexpr uint32_t  kBlocks800K = 1600;

    //  An empty 800K ProDOS volume, with a byte past its directory so no two
    //  disks of one seed match.
    static Image  Disk800K (const char * volume, Byte seed = 1)
    {
        Image  disk ((size_t) kBlocks800K * FullSendDrive::kBlockBytes, 0);

        AssertSucceeded (ProDosSkeleton::Write (disk, volume));
        disk[(size_t) 200 * FullSendDrive::kBlockBytes] = seed;

        return disk;
    }

    static FullSendDrive  Drive35 (int number, Byte unit)
    {
        FullSendDrive  drive;

        drive.number = number;
        drive.slot   = 5;
        drive.unit   = unit;
        drive.blocks = kBlocks800K;

        return drive;
    }

    static void  UseBlockDrivesOnly (Rig & rig)
    {
        rig.link.present     = { false, false };
        rig.link.blockDrives = { Drive35 (3, 1), Drive35 (4, 2) };
    }



    TEST_METHOD (Drive_LabelsADiskIiDriveAndA35InchDrive)
    {
        FullSendDrive  disk2;

        disk2.number = 2;

        Assert::AreEqual (std::string ("D2"), disk2.GetLabel());
        Assert::AreEqual (std::string ("3.5 S5 U1"), Drive35 (3, 1).GetLabel());
        Assert::IsTrue (Drive35 (3, 1).IsBlock());
        Assert::IsFalse (disk2.IsBlock());
    }



    TEST_METHOD (TwoDrives_SendsBoth_EjectsEach_AndEndsOnQAtThePause)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDisks[3] = Disk800K ("FIRST", 1);
        rig.link.blockDisks[4] = Disk800K ("SECOND", 2);
        rig.link.keys          = { FullSendKey::Quit };

        Image  first   = rig.link.blockDisks[3];
        Image  second  = rig.link.blockDisks[4];
        auto   session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.io.files["C:\\Box\\0001 FIRST.po"] == first);
        Assert::IsTrue (rig.io.files["C:\\Box\\0002 SECOND.po"] == second);
        Assert::IsTrue (rig.link.ejects == std::vector<int> ({ 3, 4 }));
        Assert::AreEqual ((size_t) 1, rig.link.pauseLines.size());
        Assert::IsTrue (session->GetEndReason() == FullSendSession::EndReason::Quit);
        Assert::AreEqual ((size_t) 2, session->GetManifest().GetRows().size());
        Assert::AreEqual (3, session->GetManifest().GetRows()[0].drive);
        Assert::AreEqual (4, session->GetManifest().GetRows()[1].drive);
    }



    TEST_METHOD (DriveWhoseReadsFailWithNoDisk_IsWaitedOnUntilADiskIsInserted)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives      = { Drive35 (3, 1) };
        rig.link.statusSensesDisk = false;
        rig.link.keys             = { FullSendKey::Space, FullSendKey::Quit };
        rig.link.beforeKey[1]     = [] (ScriptedLink & link) { link.blockDisks[3] = Disk800K ("LATER"); };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0001 LATER.po"));
        Assert::AreEqual ((size_t) 2, rig.link.pauseLines.size());
        Assert::AreEqual ((size_t) 1, session->GetManifest().GetRows().size());
    }



    TEST_METHOD (WriteProtectedDisk_IsSent)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives       = { Drive35 (3, 1) };
        rig.link.blockDisks[3]     = Disk800K ("LOCKED");
        rig.link.writeProtected[2] = true;
        rig.link.keys              = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0001 LOCKED.po"));
        Assert::IsTrue (session->GetManifest().GetRows()[0].writeProtected);
    }



    TEST_METHOD (UnreadableBlock_IsSavedAsZeros_AndListedByItsBlock)
    {
        static constexpr uint32_t  kBadBlock = 100;

        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("DAMAGED");
        rig.link.badBlocks     = { kBadBlock };
        rig.link.keys          = { FullSendKey::Quit };

        std::fill_n (rig.link.blockDisks[3].begin() + (ptrdiff_t) (kBadBlock * FullSendDrive::kBlockBytes), FullSendDrive::kBlockBytes, (Byte) 0xEE);

        Image  expected = rig.link.blockDisks[3];
        auto   session  = rig.Run (IFullSendLink::kQuit);

        std::fill_n (expected.begin() + (ptrdiff_t) (kBadBlock * FullSendDrive::kBlockBytes), FullSendDrive::kBlockBytes, (Byte) 0);

        const Image  & list = rig.io.files[CassoLinkDiskTransfer::GetUnreadableListPath ("C:\\Box\\0001 DAMAGED.po")];
        std::string    text (list.begin(), list.end());

        Assert::IsTrue (rig.io.files["C:\\Box\\0001 DAMAGED.po"] == expected);
        Assert::AreEqual (1, session->GetManifest().GetRows()[0].unreadable);
        Assert::IsTrue (text.find ("Block 100") != std::string::npos);
    }



    TEST_METHOD (DiskIiDrives_ComeFirst_ThenThe35InchDrives)
    {
        Rig  rig;

        rig.link.drives[0]     = Dos ("APPLES", 1);
        rig.link.present[1]    = false;
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("BIG");
        rig.link.keys          = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::AreEqual ((size_t) 2, session->GetManifest().GetRows().size());
        Assert::AreEqual (1, session->GetManifest().GetRows()[0].drive);
        Assert::AreEqual (3, session->GetManifest().GetRows()[1].drive);
        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0002 BIG.po"));
    }
};
