#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/FullSend/FullSendSession.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/CassoLinkFullSend.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/HfsWriter.h"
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

    //  The volume header's file count in an image: block 2, past its links,
    //  at $21.
    static constexpr size_t  kFileCountAt = 2 * FullSendDrive::kBlockBytes + 4 + 0x21;

    //  An 800K ProDOS volume with a file counted in its directory, or with
    //  none for a blank, and a seed in block 5 so no two disks of one seed
    //  match.
    static Image  Disk800K (const char * volume, Byte seed = 1, bool blank = false, uint32_t blocks = kBlocks800K)
    {
        Image  disk ((size_t) blocks * FullSendDrive::kBlockBytes, 0);

        AssertSucceeded (ProDosSkeleton::Write (disk, volume));
        disk[(size_t) 5 * FullSendDrive::kBlockBytes + 500] = seed;
        disk[kFileCountAt]                                  = blank ? 0 : 1;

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

    static bool  HasLine (const std::vector<std::string> & lines, const std::string & line)
    {
        return std::find (lines.begin(), lines.end(), line) != lines.end();
    }

    static void  UseBlockDrivesOnly (Rig & rig)
    {
        rig.link.present           = { false, false };
        rig.link.blockDrives       = { Drive35 (3, 1), Drive35 (4, 2) };
        rig.protection.blocksAs2mg = false;
    }



    TEST_METHOD (Drive_LabelsADiskIiDriveAndA35InchDrive)
    {
        FullSendDrive  disk2;

        disk2.number = 2;

        Assert::AreEqual (std::string ("D2"), disk2.GetLabel());
        Assert::AreEqual (std::string ("D3"), Drive35 (3, 1).GetLabel());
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



    //  The pause lists the empty drive, and the disk put in it ends the
    //  pause with no key and is sent.
    TEST_METHOD (DriveWhoseReadsFailWithNoDisk_IsSentWhenADiskIsInserted_WithNoKey)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives      = { Drive35 (3, 1) };
        rig.link.statusSensesDisk = false;
        rig.link.keys             = { FullSendKey::Quit };
        rig.link.beforeKey[1]     = [] (ScriptedLink & link) { link.blockDisks[3] = Disk800K ("LATER"); };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0001 LATER.po"));
        Assert::AreEqual ((size_t) 2, rig.link.pauseLines.size());
        Assert::IsTrue (rig.link.waitDrives[0] == std::vector<int> ({ 3 }));
        Assert::AreEqual ((size_t) 1, session->GetManifest().GetRows().size());
    }



    //  A 400K disk put in a drive that had an 800K disk when the Full Send
    //  started is sent at that disk's size.
    TEST_METHOD (DiskOfAnotherSize_PutInDuringTheFullSend_IsSentAtItsSize)
    {
        constexpr uint32_t  kBlocks400K = 800;

        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("FIRST");
        rig.link.reportsBlocks = true;
        rig.link.keys          = { FullSendKey::Quit };
        rig.link.beforeKey[1]  = [] (ScriptedLink & link) { link.blockDisks[3] = Disk800K ("SMALL", 2, false, kBlocks400K); };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0002 SMALL.po"));
        Assert::AreEqual ((size_t) kBlocks400K * FullSendDrive::kBlockBytes, rig.io.files["C:\\Box\\0002 SMALL.po"].size());
        Assert::AreEqual ((size_t) 2, session->GetManifest().GetRows().size());
    }



    //  The same disk in both drives: drive 3's is sent and ejected, and drive
    //  4's is a repeat, ejected too. Put in drive 4 again, it ends the pause,
    //  is listed and left in, and 4 sends it.
    TEST_METHOD (Duplicate_IsEjectedOnce_AndSentWhenInsertedAgainAndItsNumberPressed)
    {
        Rig    rig;
        Image  disk = Disk800K ("TWIN");

        UseBlockDrivesOnly (rig);
        rig.link.blockDisks[3] = disk;
        rig.link.blockDisks[4] = disk;
        rig.link.keys          = { FullSendKey::Drive4, FullSendKey::Quit };
        rig.link.beforeKey[1]  = [disk] (ScriptedLink & link) { link.blockDisks[4] = disk; };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.link.ejects == std::vector<int> ({ 3, 4, 4 }));
        Assert::AreEqual ((size_t) 3, rig.link.pauseLines.size());
        Assert::IsTrue (rig.link.waitDrives[1] == std::vector<int> ({ 3 }), L"drive 4 has the repeat, so only drive 3 is waited on");
        Assert::IsTrue (std::find (rig.link.pauseLines[1].begin(), rig.link.pauseLines[1].end(), "or press 4 to send D4 anyway.") != rig.link.pauseLines[1].end());
        Assert::AreEqual ((size_t) 2, session->GetManifest().GetRows().size());
    }



    //  An eject that fails, with the disk still in its drive: the pause's wait finds it,
    //  and the check after has the fingerprint ejected, so it is listed and
    //  not ejected again.
    TEST_METHOD (FailedEject_LeavesTheDiskListed_AndIsNotTriedAgain)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("STUCK");
        rig.link.failEject     = true;
        rig.link.keys          = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.link.ejects == std::vector<int> ({ 3 }));
        Assert::AreEqual ((size_t) 1, session->GetManifest().GetRows().size());
        Assert::IsTrue (std::find (rig.link.pauseLines.back().begin(), rig.link.pauseLines.back().end(), "or press 3 to send D3 anyway.") != rig.link.pauseLines.back().end());
    }



    //  Drive 4's disk is a repeat of drive 3's, ejected: the pause lists it,
    //  with how to send it anyway.
    TEST_METHOD (Pause_AfterADuplicateIsEjected_HasHowToSendItAnyway)
    {
        Rig    rig;
        Image  disk = Disk800K ("TWIN");

        UseBlockDrivesOnly (rig);
        rig.link.blockDisks[3] = disk;
        rig.link.blockDisks[4] = disk;
        rig.link.keys          = { FullSendKey::Quit };

        rig.Run (IFullSendLink::kQuit);

        const std::vector<std::string>  & lines = rig.link.pauseLines[0];

        Assert::IsTrue (HasLine (lines, "D4 may have already been sent."));
        Assert::IsTrue (HasLine (lines, "To send it anyway, put it back in"));
        Assert::IsTrue (HasLine (lines, "and press 4."));
        Assert::IsTrue (std::all_of (lines.begin(), lines.end(), [] (const std::string & line) { return line.size() <= 40; }), L"each line fits 40 columns");
    }



    TEST_METHOD (Pause_AfterABlankIsEjected_HasItsLine)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("EMPTY", 1, true);
        rig.link.keys          = { FullSendKey::Quit };

        rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (HasLine (rig.link.pauseLines[0], "D3 is blank, so it wasn't sent."));
        Assert::IsTrue (HasLine (rig.link.pauseLines[0], "and press 3."));
    }



    TEST_METHOD (BlankProDosDisk_IsEjected_AndNotSent)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("EMPTY", 1, true);
        rig.link.keys          = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.link.ejects == std::vector<int> ({ 3 }));
        Assert::AreEqual ((size_t) 0, session->GetManifest().GetRows().size());
    }



    //  Block 1 is a ProDOS disk's second boot block, which isn't in the
    //  fingerprint: two disks that differ only there are one disk.
    TEST_METHOD (Fingerprint_IsBlocks0And2To5)
    {
        Rig    rig;
        Image  first  = Disk800K ("SAME");
        Image  second = first;

        second[FullSendDrive::kBlockBytes + 7] ^= 0xFF;

        UseBlockDrivesOnly (rig);
        rig.link.blockDisks[3] = first;
        rig.link.blockDisks[4] = second;
        rig.link.keys          = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::AreEqual ((size_t) 1, session->GetManifest().GetRows().size(), L"drive 4's disk is a repeat");
    }



    TEST_METHOD (OnlyA35InchUnitWithA400KOr800KDisk_IsAFullSendDrive)
    {
        CassoLinkBlockDevice  device;

        device.isSmartPort = true;
        device.kind        = 0x01;
        device.blocks      = 1600;
        Assert::IsTrue (CassoLinkFullSend::IsDisk35 (device));

        device.blocks = 800;
        Assert::IsTrue (CassoLinkFullSend::IsDisk35 (device));

        device.kind   = 0x02;     // a hard disk
        device.blocks = 65535;
        Assert::IsFalse (CassoLinkFullSend::IsDisk35 (device));

        device.kind   = 0x00;     // a //c's RAM disk
        device.blocks = 2048;
        Assert::IsFalse (CassoLinkFullSend::IsDisk35 (device));

        device.kind        = CassoLinkBlockDevice::kNoKind;     // a ProDOS driver with no SmartPort
        device.blocks      = 1600;
        device.isSmartPort = false;
        Assert::IsFalse (CassoLinkFullSend::IsDisk35 (device));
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
        rig.link.present[1]        = false;
        rig.link.blockDrives       = { Drive35 (3, 1) };
        rig.link.blockDisks[3]     = Disk800K ("BIG");
        rig.link.keys              = { FullSendKey::Quit };
        rig.protection.blocksAs2mg = false;

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::AreEqual ((size_t) 2, session->GetManifest().GetRows().size());
        Assert::AreEqual (1, session->GetManifest().GetRows()[0].drive);
        Assert::AreEqual (3, session->GetManifest().GetRows()[1].drive);
        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0002 BIG.po"));
    }



    //  The image is a .2mg by default: its blocks after a 2MG header with
    //  their count, locked for a write-protected disk. The row has the disk's
    //  size and its unreadable blocks.
    TEST_METHOD (Image_IsA2mgByDefault_WithTheSizeAndBadBlocksInItsRow)
    {
        static constexpr uint32_t  kBadBlock = 340;

        Rig                rig;
        TwoImgHeader       header;
        std::vector<Byte>  payload;
        std::string        error;

        UseBlockDrivesOnly (rig);
        rig.protection.blocksAs2mg = true;
        rig.link.blockDrives       = { Drive35 (3, 1) };
        rig.link.blockDisks[3]     = Disk800K ("LOCKED");
        rig.link.writeProtected[2] = true;
        rig.link.badBlocks         = { kBadBlock };
        rig.link.keys              = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (rig.io.files.contains ("C:\\Box\\0001 LOCKED.2mg"));
        AssertSucceeded (TwoImgContainer::Parse (rig.io.files["C:\\Box\\0001 LOCKED.2mg"], header, payload, error));

        Assert::AreEqual (kBlocks800K, header.blockCount);
        Assert::AreEqual (TwoImgHeader::kFormatProDosOrder, header.format);
        Assert::IsTrue ((header.flags & TwoImgHeader::kFlagLocked) != 0, L"locked, as the disk is write-protected");
        Assert::AreEqual ((size_t) kBlocks800K * FullSendDrive::kBlockBytes, payload.size());
        Assert::AreEqual (800, session->GetManifest().GetRows()[0].sizeKb);
        Assert::AreEqual (std::string ("340"), session->GetManifest().GetRows()[0].badBlocks);
    }



    TEST_METHOD (Image_IsBootChecked_AndLikelyDamagedWithAnUnreadableBlock)
    {
        Rig  rig;

        UseBlockDrivesOnly (rig);
        rig.link.blockDrives   = { Drive35 (3, 1) };
        rig.link.blockDisks[3] = Disk800K ("DAMAGED");
        rig.link.badBlocks     = { 100 };
        rig.link.keys          = { FullSendKey::Quit };

        auto  session = rig.Run (IFullSendLink::kQuit);

        Assert::AreEqual ((size_t) 1, rig.link.noted.size(), L"the image is given to the boot check");
        Assert::AreEqual (std::string (FullSendManifest::kStatusDamaged), session->GetManifest().GetRows()[0].status);
    }



    TEST_METHOD (CatalogTitle_OfAnHfsDisk_IsItsVolumeName)
    {
        std::vector<Byte>  hfs;



        AssertSucceeded (HfsWriter::Format (hfs, kBlocks800K, "System Disk"));

        Assert::AreEqual (std::string ("System Disk"), FullSendDisk::GetCatalogTitle (hfs));
    }
};
