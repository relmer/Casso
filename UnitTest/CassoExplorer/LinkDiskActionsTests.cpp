#include "Pch.h"

#include "AppleDriveRig.h"
#include "CassoExplorer/CassoLinkDiskDialog.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskActionsTests
//
//  ActionsLinkDisk over a fake disk file system and a FakeApple: the boot
//  disk, the ProDOS and SOS disks and the cassette bootstrap, saved as files
//  or written to a drive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkDiskActionsTests)
{
public:

    using Rig = AppleDriveRig;

    //  A ProDOS disk with small files in place of PRODOS and BASIC.SYSTEM:
    //  140K in DOS 3.3 order, or `bytes` in block order.
    static std::vector<Byte>  MakeUsersProDos (size_t bytes = NibbleFormat::kImageByteSize)
    {
        static constexpr Byte  kSystemType = 0xFF;

        std::vector<Byte>  users (bytes, 0);

        AssertSucceeded (ProDosSkeleton::Write (users, "USERS"));
        AssertSucceeded (ProDosFileWriter::WriteFile (users, "PRODOS", kSystemType, 0x0000, std::vector<Byte> (3000, 0x4C)));
        AssertSucceeded (ProDosFileWriter::WriteFile (users, "BASIC.SYSTEM", kSystemType, 0x2000, std::vector<Byte> (10240, 0x60)));

        return users;
    }



    //  Waits until the queued operations are done, then runs their
    //  completions. The disk has no file system, so there is no catalog to
    //  list afterward.
    static void  FinishWrite (Rig & rig)
    {
        auto  until = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        while (!rig.links->GetPendingJobs().empty() && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue (rig.links->RunCompletions().empty());
    }




    TEST_METHOD (SaveLinkToDisk_WritesTheBootDiskToTheDrive)
    {
        Rig                rig;
        std::vector<Byte>  disk;
        LinkShimOptions    options;

        options.baud = CassoLinkSettings::kDefaultBaud;
        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));

        rig.Open (2);
        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkToDisk ("Test", 2).hr);
        FinishWrite (rig);

        Assert::IsTrue (rig.Drive (2) == disk, L"the drive is the universal boot disk");
        Assert::IsTrue (rig.io.files.empty(), L"the disk is made in memory, with no file");
    }




    TEST_METHOD (SaveLinkDiskImage_WritesTheImageOnThePc)
    {
        Rig                rig;
        std::vector<Byte>  disk;
        CassoLinkSettings  serial;
        LinkShimOptions    options;

        serial.baud  = 9600;
        options.baud = 9600;

        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkDiskImage (L"C:\\Disks\\link.dsk", serial).hr);

        Assert::IsTrue (rig.io.files["C:\\Disks\\link.dsk"] == disk);
    }




    TEST_METHOD (SaveLinkDiskImage_AsAPoImage_WritesThe35InchDisk)
    {
        Rig                rig;
        std::vector<Byte>  disk;
        CassoLinkSettings  serial;
        LinkShimOptions    options;

        serial.baud  = 9600;
        options.baud = 9600;

        AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk));
        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkDiskImage (L"C:\\Disks\\link.po", serial).hr);

        Assert::IsTrue (rig.io.files["C:\\Disks\\link.po"] == disk);
    }




    //  A block device gets the block boot disk at the device's size.
    TEST_METHOD (SaveLinkToDisk_OnABlockDevice_WritesTheBlockBootDisk)
    {
        Rig                rig;
        std::vector<Byte>  volume (BlockBootBuilder::k800KBlocks * BlockBootBuilder::kBlockSize, 0);
        std::vector<Byte>  disk;
        LinkShimOptions    options;

        AssertSucceeded (ProDosSkeleton::Write (volume, "BIGDISK"));
        rig.apple.blockDisk = volume;

        options.baud = CassoLinkSettings::kDefaultBaud;
        AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk));

        AssertSucceeded (rig.links->Start ("Test"));

        for (auto until = std::chrono::steady_clock::now() + std::chrono::seconds (20);
             rig.links->GetBlockDevices ("Test").empty() && std::chrono::steady_clock::now() < until; )
        {
            rig.links->ProbeDrives();
            rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }

        Assert::AreEqual ((size_t) 1, rig.links->GetBlockDevices ("Test").size(), L"the block device is listed");

        rig.browser->GetNavigator().NavigateToLocation (Location::MakeAppleDrive (TreeModel::MakeLinkDriveId (L"Test", 7, CassoLinkBlockDevices::kFirstDrive), std::string()));
        rig.Reload();

        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkToDisk ("Test", CassoLinkBlockDevices::kFirstDrive).hr);
        FinishWrite (rig);

        Assert::IsTrue (rig.apple.blockDisk == disk, L"the block device is the block boot disk");
    }




    TEST_METHOD (SaveLinkDiskImage_WriteFails_ReportsTheMessage)
    {
        Rig                    rig;
        CassoLinkSettings      serial;
        ActionsTypes::Outcome  outcome;

        rig.io.failNextWrite  = true;
        rig.io.nextWriteError = E_FAIL;

        outcome = rig.actions->GetLinkDisks().SaveLinkDiskImage (L"C:\\Disks\\link.dsk", serial);

        Assert::IsTrue   (outcome.hr == E_FAIL);
        Assert::AreEqual (std::wstring (L"The CassoLink disk could not be saved."), outcome.message);
        Assert::AreEqual (0, outcome.written);
    }



    //  The CassoLink ProDOS disk made from a user's ProDOS disk has its
    //  PRODOS and BASIC.SYSTEM, the installer and the STARTUP that runs it;
    //  a ProDOS disk with neither is turned down with the reason. The user's
    //  disk is made here, with small files in place of the two.
    TEST_METHOD (SaveLinkProDosDisk_WritesADiskWithTheUsersProDos)
    {
        Rig                rig;
        CassoLinkSettings  serial;
        std::vector<Byte>  users = MakeUsersProDos();
        std::vector<Byte>  blank (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  file;
        Byte               fileType = 0;
        Word               auxType  = 0;

        rig.io.files["C:/Disks/Users.dsk"]  = users;
        rig.io.stamps["C:/Disks/Users.dsk"] = FileStamp { users.size(), 1 };

        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkProDosDisk (L"C:/Disks/Users.dsk", L"C:/Disks/Link.dsk", serial).hr);

        for (const char * name : { "PRODOS", "BASIC.SYSTEM", "CASSOLINK", "STARTUP" })
        {
            AssertSucceeded (ProDosReader::ExtractFile (rig.io.files["C:/Disks/Link.dsk"], name, file, fileType, auxType));
        }

        AssertSucceeded (ProDosSkeleton::Write (blank, "EMPTY"));
        rig.io.files["C:/Disks/Empty.dsk"]  = blank;
        rig.io.stamps["C:/Disks/Empty.dsk"] = FileStamp { blank.size(), 1 };

        Assert::IsFalse (rig.actions->GetLinkDisks().SaveLinkProDosDisk (L"C:/Disks/Empty.dsk", L"C:/Disks/Link2.dsk", serial).Succeeded(), L"A disk without PRODOS is turned down");
    }




    //  The dialog's check of the user's disk: nothing for a disk with PRODOS
    //  and BASIC.SYSTEM, a reason for one without them or one not there.
    TEST_METHOD (CheckLinkProDosTemplate_ExplainsADiskThatCantBeUsed)
    {
        Rig                rig;
        std::vector<Byte>  users = MakeUsersProDos();
        std::vector<Byte>  blank (NibbleFormat::kImageByteSize, 0);

        rig.io.files["C:/Disks/Users.dsk"]  = users;
        rig.io.stamps["C:/Disks/Users.dsk"] = FileStamp { users.size(), 1 };

        AssertSucceeded (ProDosSkeleton::Write (blank, "EMPTY"));
        rig.io.files["C:/Disks/Empty.dsk"]  = blank;
        rig.io.stamps["C:/Disks/Empty.dsk"] = FileStamp { blank.size(), 1 };

        Assert::IsTrue  (rig.actions->GetLinkDisks().CheckLinkProDosTemplate (L"C:/Disks/Users.dsk").empty(), L"a disk with PRODOS and BASIC.SYSTEM");
        Assert::AreEqual (std::wstring (L"This disk must be a ProDOS disk with PRODOS and BASIC.SYSTEM."), rig.actions->GetLinkDisks().CheckLinkProDosTemplate (L"C:/Disks/Empty.dsk"));
        Assert::AreEqual (std::wstring (L"This disk can't be read."),                                     rig.actions->GetLinkDisks().CheckLinkProDosTemplate (L"C:/Disks/Gone.dsk"));
    }




    //  The path the virtual drives disk is saved to: a full path to a .dsk or
    //  .po file in a folder that exists.
    TEST_METHOD (ValidateSavePath_TakesAFullPathToADiskImage)
    {
        auto  isDirectory = [] (const std::wstring & path) { return path == L"C:\\Disks" || path == L"C:\\Disks\\Old"; };

        Assert::IsTrue  (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Link.po",  LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty());
        Assert::IsTrue  (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Link.DSK", LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty());
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"",                    LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty(), L"empty");
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"Link.po",             LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty(), L"not a full path");
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Old",      LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty(), L"a folder");
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Link.txt", LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty(), L"not .dsk or .po");
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Li?k.po",  LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty(), L"a character a file name can't have");
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Gone\\Link.po",   LinkDiskChoices::Kind::ProDosVirtualDrives, isDirectory).empty(), L"a folder that isn't there");
        Assert::IsTrue  (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Link.dsk", LinkDiskChoices::Kind::Apple3Boot,          isDirectory).empty(), L"an Apple /// disk as a .dsk");
        Assert::IsFalse (CassoLinkDiskDialog::ValidateSavePath (L"C:\\Disks\\Link.po",  LinkDiskChoices::Kind::Apple3Boot,          isDirectory).empty(), L"an Apple /// disk is 140K alone");
    }




    //  The disk written to the drive is the one made for the speed of the
    //  link it is written over, not the default speed.
    TEST_METHOD (SaveLinkProDosToDisk_UsesTheSpeedOfTheLink)
    {
        static constexpr DWORD  kSlowBaud = 9600;

        Rig                rig;
        CassoLinkSettings  slow;
        std::vector<Byte>  users = MakeUsersProDos();
        std::vector<Byte>  built;

        slow.name      = "Test";
        slow.transport = LinkTransport::Emulated;
        slow.address   = "127.0.0.1:6502";
        slow.baud      = kSlowBaud;

        rig.links->SetLinks ({ slow });
        rig.io.files["C:/Disks/Users.dsk"]  = users;
        rig.io.stamps["C:/Disks/Users.dsk"] = FileStamp { users.size(), 1 };

        AssertSucceeded (CassoLinkProDosDisk::Make (users, "C:/Disks/Users.dsk", kSlowBaud, CassoLinkProDosDisk::k140KBlocks, built));

        rig.Open (2);
        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkProDosToDisk ("Test", 2, L"C:/Disks/Users.dsk").hr);
        FinishWrite (rig);

        Assert::IsTrue (rig.Drive (2) == built, L"the drive has the disk made for the link's speed");
    }




    //  An 800K ProDOS disk makes the disk too, and a .po image is the 800K
    //  disk in block order, with the files on it.
    TEST_METHOD (SaveLinkProDosDisk_AsAPoImage_WritesThe35InchDisk)
    {
        static constexpr size_t  k800K = BlockBootBuilder::k800KBlocks * BlockBootBuilder::kBlockSize;

        Rig                rig;
        CassoLinkSettings  serial;
        std::vector<Byte>  users    = MakeUsersProDos (k800K);
        std::vector<Byte>  file;
        Byte               fileType = 0;
        Word               auxType  = 0;

        rig.io.files["C:/Disks/Users.po"]  = users;
        rig.io.stamps["C:/Disks/Users.po"] = FileStamp { users.size(), 1 };

        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkProDosDisk (L"C:/Disks/Users.po", L"C:/Disks/Link.po", serial).hr);

        Assert::AreEqual (k800K, rig.io.files["C:/Disks/Link.po"].size());
        Assert::AreEqual (BlockBootBuilder::k800KBlocks, (size_t) ProDosSkeleton::GetVolumeBlockCount (rig.io.files["C:/Disks/Link.po"]));

        for (const char * name : { "PRODOS", "BASIC.SYSTEM", "CASSOLINK", "STARTUP" })
        {
            AssertSucceeded (ProDosReader::ExtractFile (rig.io.files["C:/Disks/Link.po"], name, file, fileType, auxType));
        }

        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkProDosDisk (L"C:/Disks/Users.po", L"C:/Disks/Link.dsk", serial).hr);
        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, rig.io.files["C:/Disks/Link.dsk"].size(), L"the 800K disk makes a 140K .dsk too");
    }




    //  A block device gets the disk at its size, in block order.
    TEST_METHOD (SaveLinkProDosToDisk_OnABlockDevice_WritesTheDiskAtItsSize)
    {
        static constexpr size_t  k800K = BlockBootBuilder::k800KBlocks * BlockBootBuilder::kBlockSize;

        Rig                rig;
        std::vector<Byte>  volume (k800K, 0);
        std::vector<Byte>  users  = MakeUsersProDos();
        std::vector<Byte>  built;

        AssertSucceeded (ProDosSkeleton::Write (volume, "BIGDISK"));
        rig.apple.blockDisk = volume;

        rig.io.files["C:/Disks/Users.dsk"]  = users;
        rig.io.stamps["C:/Disks/Users.dsk"] = FileStamp { users.size(), 1 };

        AssertSucceeded (CassoLinkProDosDisk::Make (users, "C:/Disks/Users.dsk", CassoLinkSettings::kDefaultBaud, BlockBootBuilder::k800KBlocks, built));

        AssertSucceeded (rig.links->Start ("Test"));

        for (auto until = std::chrono::steady_clock::now() + std::chrono::seconds (20);
             rig.links->GetBlockDevices ("Test").empty() && std::chrono::steady_clock::now() < until; )
        {
            rig.links->ProbeDrives();
            rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }

        Assert::AreEqual ((size_t) 1, rig.links->GetBlockDevices ("Test").size(), L"the block device is listed");

        rig.browser->GetNavigator().NavigateToLocation (Location::MakeAppleDrive (TreeModel::MakeLinkDriveId (L"Test", 7, CassoLinkBlockDevices::kFirstDrive), std::string()));
        rig.Reload();

        AssertSucceeded (rig.actions->GetLinkDisks().SaveLinkProDosToDisk ("Test", CassoLinkBlockDevices::kFirstDrive, L"C:/Disks/Users.dsk").hr);
        FinishWrite (rig);

        Assert::IsTrue (rig.apple.blockDisk == built, L"the block device is the 800K virtual drives disk");
    }




    TEST_METHOD (SaveLinkProDosToDisk_WithoutAUsersDisk_ReportsAndWritesNothing)
    {
        Rig                    rig;
        std::vector<Byte>      before;
        ActionsTypes::Outcome  outcome;

        rig.Open (2);
        before  = rig.Drive (2);
        outcome = rig.actions->GetLinkDisks().SaveLinkProDosToDisk ("Test", 2, L"C:/Disks/Missing.dsk");

        Assert::IsFalse (outcome.Succeeded());
        Assert::IsTrue  (rig.links->GetPendingJobs().empty(), L"nothing was queued");
        Assert::IsTrue  (rig.Drive (2) == before);
    }
};
