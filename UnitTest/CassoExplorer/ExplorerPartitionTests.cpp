#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/PartitionCard.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/Actions/ActionsPartition.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/BrowserModel.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPartitionTests
//
//  A MicroDrive card image in a folder of the PC: its partitions as tree
//  nodes and as list rows, the address of an open partition, the partition
//  commands, a partition copied to an image file, and a partition replaced
//  from an image file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerPartitionTests)
{
public:

    static constexpr const wchar_t *  kSecondPath  = L"C:\\Disks\\card.po|#2.po";
    static constexpr const wchar_t *  kDamagedPath = L"C:\\Disks\\card.po|#3.po";
    static constexpr const wchar_t *  kNewPath     = L"C:\\Disks\\new.po";
    static constexpr const char *     kNewName     = "C:\\Disks\\new.po";


    struct CardHost
    {
        InMemoryFileSystem    fs;
        FakeDiskFileIo        io;
        ContainerDiskFileIo   nested  { io };
        CassoExplorerBrowser  browser { fs, nested };
        CassoExplorerActions  actions { browser, fs };
        std::vector<Byte>     card    = PartitionCard::MakeCard();

        CardHost()
        {
            Seed (PartitionCard::kCardPath, PartitionCard::kCardName, card);
        }

        void Seed (const wchar_t * path, const char * name, const std::vector<Byte> & bytes)
        {
            AssertSucceeded (fs.WriteAllText (path, std::string (bytes.begin(), bytes.end())));

            io.files[name]  = bytes;
            io.stamps[name] = FileStamp { bytes.size(), 100 };
        }

        void OpenCard()
        {
            browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (PartitionCard::kCardPath));
        }

        bool HasVerb (ActionsTypes::Verb verb)
        {
            std::vector<ActionsTypes::Verb>  verbs = actions.GetListVerbs();

            return std::find (verbs.begin(), verbs.end(), verb) != verbs.end();
        }
    };


    static int FindRow (const CassoExplorerBrowser & browser, const wchar_t * name)
    {
        for (size_t i = 0; i < browser.GetRows().size(); i++)
        {
            if (browser.GetRows()[i].name == name)
            {
                return (int) i;
            }
        }

        return -1;
    }


    static bool HasRow (const CassoExplorerBrowser & browser, const wchar_t * name)
    {
        return FindRow (browser, name) >= 0;
    }


    TEST_METHOD (Label_HasTheIndexTheVolumeNameAndTheSize)
    {
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind = PartitionLayoutKind::None;

        AssertSucceeded (PartitionAccess::List (PartitionCard::MakeCard(), PartitionCard::kCardName, kind, entries));

        Assert::AreEqual (std::string ("Partition 2: SECOND"), PartitionAccess::GetLabel (entries[1], false));
        Assert::AreEqual (std::string ("Partition 2: SECOND (") + PartitionAccess::FormatSize (PartitionCard::kSecondBytes) + ")",
                          PartitionAccess::GetLabel (entries[1], true));
    }


    //  Up from a partition's volume goes to its partition, and from a member
    //  of an archive to the folder.
    TEST_METHOD (Up_PartitionVolumeGoesToItsPartition)
    {
        Assert::IsTrue  (BrowserRowPaths::IsPartitionVolume (L"C:\\walk\\MultiPart.hdv|#1.po"));
        Assert::IsTrue  (BrowserRowPaths::IsPartitionVolume (L"C:\\walk\\MultiPart.hdv|#1.po|#3.do"));
        Assert::IsFalse (BrowserRowPaths::IsPartitionVolume (L"C:\\walk\\Masters.zip|Master.dsk"));
        Assert::IsFalse (BrowserRowPaths::IsPartitionVolume (L"C:\\walk\\MultiPart.hdv"));
    }


    //  Each partition is a node, and the volume in it is its child.
    TEST_METHOD (Tree_CardHasOneNodeForEachPartition)
    {
        CardHost                   host;
        std::vector<DxuiTreeNode>  nodes   = host.browser.GetTreeChildren (TreeModel::MakeImageId (false, PartitionCard::kCardPath));

        Assert::AreEqual ((size_t) 3, nodes.size());
        Assert::AreEqual (std::wstring (L"FLOPPY"), nodes[0].label);
        Assert::AreEqual (std::wstring (L"SECOND"), nodes[1].label);
        Assert::AreEqual (TreeModel::MakeImageId (false, kSecondPath), nodes[1].id);
        Assert::IsFalse (nodes[1].iconBroken);
        Assert::AreEqual (std::wstring (L"Partition 3"), nodes[2].label);
        Assert::IsTrue (nodes[2].iconBroken, L"The third partition ends past the end of the card");
    }


    TEST_METHOD (Address_OpenPartitionHasASegmentAfterTheCard)
    {
        std::vector<BrowserModel::AddressSegment>  segments = BrowserModel::GetAddressSegments (Location::MakeDiskImage (kSecondPath));

        Assert::IsTrue (segments.size() >= 2);
        Assert::AreEqual (std::wstring (L"Partition 2"), segments.back().label);
        Assert::AreEqual (std::wstring (L"card.po"), segments[segments.size() - 2].label);
        Assert::AreEqual (std::wstring (kSecondPath), segments.back().location.path);
    }


    TEST_METHOD (List_CardHasOneRowForEachPartition)
    {
        CardHost  host;
        Location  target;
        int       second  = 0;
        int       damaged = 0;

        host.OpenCard();

        second  = FindRow (host.browser, L"SECOND");
        damaged = FindRow (host.browser, L"Partition 3");

        Assert::IsTrue (host.browser.IsPartitionListLocation());
        Assert::AreEqual ((size_t) 3, host.browser.GetRows().size());
        Assert::IsTrue (second >= 0 && damaged >= 0);
        Assert::AreEqual (std::wstring (L"ProDOS volume in Partition 2"), host.browser.GetRows()[second].typeText);
        Assert::AreEqual (std::wstring (L"MicroDrive partition (damaged)"), host.browser.GetRows()[damaged].typeText);
        Assert::AreEqual ((uint64_t) PartitionCard::kSecondBytes, (uint64_t) host.browser.GetRows()[second].sizeBytes);

        //  A partition with a volume opens as the volume's catalog.
        Assert::IsTrue (BrowserRowPaths::TryGetRowLocation (host.browser.GetRowListing(), second, target));
        Assert::IsTrue (target.kind == Location::Kind::DiskImage);
        Assert::AreEqual (std::wstring (kSecondPath), target.path);
    }


    TEST_METHOD (List_PartitionRowOpensItsVolume)
    {
        CardHost  host;

        host.OpenCard();

        Assert::IsTrue (host.browser.OpenRow (FindRow (host.browser, L"SECOND")));
        Assert::IsFalse (host.browser.IsPartitionListLocation());
        Assert::IsTrue (HasRow (host.browser, L"HELLO"));
    }


    TEST_METHOD (List_SiderSystemGroupListsOnlyItsVolumes)
    {
        static constexpr const wchar_t *  kSiderPath = L"C:\\Disks\\sider.hdv";
        static constexpr const char *     kSiderName = "C:\\Disks\\sider.hdv";

        CardHost           host;
        std::vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));

        host.Seed (kSiderPath, kSiderName, bytes);
        host.browser.GetNavigator().NavigateToLocation (Location::MakeSystemGroup (kSiderPath, (int) VolumeKind::Cpm));

        Assert::AreEqual ((size_t) 4, host.browser.GetRows().size(), L"CP/M A to D only");

        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kSiderPath));
        Assert::IsTrue (host.browser.GetRows().size() > 4, L"the whole drive lists every volume");
    }


    //  A Sider's CP/M volume A opens with the disk parameter block of the
    //  Sider's map: 2K blocks, 16-bit block numbers, a 512-entry directory
    //  in blocks 0 to 7, and no skew. A file on it can be deleted.
    TEST_METHOD (List_SiderCpmPartitionListsItsFile)
    {
        static constexpr const wchar_t *  kSiderPath   = L"C:\\Disks\\sider.hdv";
        static constexpr const char *     kSiderName   = "C:\\Disks\\sider.hdv";
        static constexpr size_t           kVolumeBlock = 2048;
        static constexpr Word             kFileBlock   = 8;
        static constexpr const char       kName[]      = "HELLO   TXT";

        CardHost                     host;
        SiderDriveDescription        drive = SiderImageBuilder::DefaultDrive();
        std::vector<Byte>            bytes;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind  = PartitionLayoutKind::None;
        std::string                  step;
        size_t                       start = 0;

        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));

        start = SiderImageBuilder::GetSectorOffset (SiderImageBuilder::GetTrackSector (drive.cpm[0].off));

        //  User 0, one record, in block 8, the first past the directory.
        std::fill_n (bytes.begin() + (ptrdiff_t) start, 32, (Byte) 0);
        std::copy_n (kName, 11, bytes.begin() + (ptrdiff_t) (start + 1));

        bytes[start + 15] = 1;
        bytes[start + 16] = (Byte) kFileBlock;

        std::fill_n (bytes.begin() + (ptrdiff_t) (start + kFileBlock * kVolumeBlock), 128, (Byte) 'A');

        AssertSucceeded (PartitionAccess::List (bytes, kSiderName, kind, entries));
        Assert::IsTrue (kind == PartitionLayoutKind::Sider);

        for (const PartitionEntry & entry : entries)
        {
            if (step.empty() && entry.partition.cpm.has_value())
            {
                step = entry.step;
            }
        }

        Assert::IsFalse (step.empty(), L"The drive has a CP/M partition");

        host.Seed (kSiderPath, kSiderName, bytes);
        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (std::wstring (kSiderPath) + L"|" + TextEncoding::NarrowToWide (step)));

        Assert::IsTrue (host.browser.GetListError().empty(), host.browser.GetListError().c_str());
        Assert::IsTrue (HasRow (host.browser, L"HELLO.TXT"));

        CommandLineOptions  options = DiskOperations::MakeOptions (CommandLineOptions::DiskOptions::Command::Delete, std::string (kSiderName) + "|" + step);
        DiskCommandRunner   runner (host.nested);
        DiskCommandResult   result;

        options.disk.path = "HELLO.TXT";
        result            = runner.Run (options);

        Assert::AreEqual (0, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());

        Assert::AreEqual ((int) 0xE5, (int) host.io.files[kSiderName][start], L"the file's directory entry is erased");
    }


    //  A Sider drive in a file with the .sider extension opens as a block
    //  image, and the tree has a node for each operating system on it.
    TEST_METHOD (Tree_SiderDriveInDotSiderFileListsItsPartitions)
    {
        static constexpr const wchar_t *  kSiderPath = L"C:\\Disks\\drive.sider";
        static constexpr const char *     kSiderName = "C:\\Disks\\drive.sider";

        CardHost                     host;
        std::vector<Byte>            bytes;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind  = PartitionLayoutKind::None;
        std::set<VolumeKind>         systems;
        std::vector<DxuiTreeNode>    nodes;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));
        AssertSucceeded (PartitionAccess::List (bytes, kSiderName, kind, entries));
        Assert::IsTrue (kind == PartitionLayoutKind::Sider);
        Assert::IsFalse (entries.empty());

        host.Seed (kSiderPath, kSiderName, bytes);

        nodes = host.browser.GetTreeChildren (TreeModel::MakeImageId (false, kSiderPath));

        for (const PartitionEntry & entry : entries)
        {
            systems.insert (entry.partition.volumeKind);
        }

        Assert::AreEqual (systems.size(), nodes.size());
    }


    //  A file on a Sider's first large DOS 3.3 volume, 50 tracks of 32 sectors
    //  in sector order, appears in the volume's listing.
    TEST_METHOD (List_SiderLargeDosPartitionListsItsFile)
    {
        static constexpr const wchar_t *  kSiderPath    = L"C:\\Disks\\sider.hdv";
        static constexpr const char *     kSiderName    = "C:\\Disks\\sider.hdv";
        static constexpr size_t           kVolumeBytes  = (size_t) SiderImageBuilder::kLargeDosTracks * SiderImageBuilder::kLargeDosSectors * SiderImageBuilder::kSectorBytes;
        static constexpr size_t           kPayloadBytes = 20'000;

        CardHost                     host;
        SiderDriveDescription        drive  = SiderImageBuilder::DefaultDrive();
        int                          large  = drive.smallDosVolumes + 1;
        std::vector<Byte>            bytes;
        std::vector<Byte>            volume;
        std::vector<Byte>            written;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind   = PartitionLayoutKind::None;
        FilePayload                  payload;
        std::string                  step;
        size_t                       start  = 0;

        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));

        start = SiderImageBuilder::GetSectorOffset (SiderImageBuilder::GetDosVolumeSector (drive, large));
        volume.assign (bytes.begin() + (ptrdiff_t) start, bytes.begin() + (ptrdiff_t) (start + kVolumeBytes));

        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.assign (kPayloadBytes, 0x42);

        AssertSucceeded (Dos33Volume (volume).Write (FilePath::Parse ("BIGFILE"), payload, written));
        std::copy (written.begin(), written.end(), bytes.begin() + (ptrdiff_t) start);

        AssertSucceeded (PartitionAccess::List (bytes, kSiderName, kind, entries));
        Assert::IsTrue (kind == PartitionLayoutKind::Sider);

        for (const PartitionEntry & entry : entries)
        {
            if (step.empty() && entry.hasVolumeNumber && entry.volumeNumber == (Byte) large)
            {
                step = entry.step;
            }
        }

        Assert::IsFalse (step.empty(), L"The drive lists its first large DOS volume");

        host.Seed (kSiderPath, kSiderName, bytes);
        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (std::wstring (kSiderPath) + L"|" + TextEncoding::NarrowToWide (step)));

        Assert::IsTrue (host.browser.GetListError().empty(), host.browser.GetListError().c_str());
        Assert::IsTrue (HasRow (host.browser, L"BIGFILE"));
    }


    //  A Sider drive lists a row for each partition with its volume's name, its
    //  operating system as its type, and its size.
    TEST_METHOD (List_SiderDriveHasARowForEachPartitionByOperatingSystem)
    {
        static constexpr const wchar_t *  kSiderPath   = L"C:\\Disks\\sider.hdv";
        static constexpr const char *     kSiderName   = "C:\\Disks\\sider.hdv";
        static constexpr size_t           kPartitions  = 33;
        static constexpr uint64_t         kSmallBytes  = 280 * IBlockStore::kBlockBytes;
        static constexpr uint64_t         kCpmBytes    = 608 * 4 * IBlockStore::kBlockBytes;

        CardHost           host;
        std::vector<Byte>  bytes;
        int                volume1 = 0;
        int                cpmA    = 0;
        int                hard4   = 0;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));

        host.Seed (kSiderPath, kSiderName, bytes);
        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kSiderPath));

        volume1 = FindRow (host.browser, L"Volume 1");
        cpmA    = FindRow (host.browser, L"A:");
        hard4   = FindRow (host.browser, L"HARD4");

        Assert::IsTrue   (host.browser.IsPartitionListLocation(), host.browser.GetListError().c_str());
        Assert::AreEqual (kPartitions, host.browser.GetRows().size());
        Assert::IsTrue   (volume1 >= 0 && cpmA >= 0 && hard4 >= 0, L"Each partition is listed by its volume's name");
        Assert::AreEqual (std::wstring (L"DOS 3.3 volume"),      host.browser.GetRows()[volume1].typeText);
        Assert::AreEqual (std::wstring (L"CP/M volume"),         host.browser.GetRows()[cpmA].typeText);
        Assert::AreEqual (std::wstring (L"Apple Pascal volume"), host.browser.GetRows()[hard4].typeText);
        Assert::AreEqual (kSmallBytes, (uint64_t) host.browser.GetRows()[volume1].sizeBytes);
        Assert::AreEqual (kCpmBytes,   (uint64_t) host.browser.GetRows()[cpmA].sizeBytes);
    }


    //  A Sider partition that ends past the end of the image is listed as
    //  damaged, and the others are listed as volumes.
    TEST_METHOD (List_SiderPartitionPastTheEndIsDamaged)
    {
        static constexpr const wchar_t *  kSiderPath   = L"C:\\Disks\\sider.hdv";
        static constexpr const char *     kSiderName   = "C:\\Disks\\sider.hdv";
        static constexpr size_t           kStoreBlocks = 37000;

        CardHost           host;
        std::vector<Byte>  bytes;
        int                hard3   = 0;
        int                damaged = 0;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));
        bytes.resize (kStoreBlocks * IBlockStore::kBlockBytes);

        host.Seed (kSiderPath, kSiderName, bytes);
        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kSiderPath));

        hard3   = FindRow (host.browser, L"HARD3");
        damaged = FindRow (host.browser, L"HARD4 (Pascal)");

        Assert::IsTrue   (hard3 >= 0, L"The unit before the last opens as a volume");
        Assert::IsTrue   (damaged >= 0, L"The last unit is listed by its partition label");
        Assert::AreEqual (std::wstring (L"Sider partition (damaged)"), host.browser.GetRows()[damaged].typeText);
        Assert::IsFalse  (host.browser.GetRows()[damaged].hasVolume);
    }


    //  A zero-filled image of a 20 MB Sider's size opens as an unformatted
    //  Sider drive, and one of another size as an image with no file system.
    TEST_METHOD (List_ZeroFilledSiderSizedImageIsAnUnformattedSiderDrive)
    {
        static constexpr const wchar_t *  kBlankPath  = L"C:\\Disks\\blank.hdv";
        static constexpr const char *     kBlankName  = "C:\\Disks\\blank.hdv";
        static constexpr const wchar_t *  kOtherPath  = L"C:\\Disks\\other.hdv";
        static constexpr const char *     kOtherName  = "C:\\Disks\\other.hdv";
        static constexpr size_t           kSiderBytes = 20'054'016;

        CardHost      host;
        std::wstring  otherError;

        host.Seed (kBlankPath, kBlankName, std::vector<Byte> (kSiderBytes, 0));
        host.Seed (kOtherPath, kOtherName, std::vector<Byte> (kSiderBytes + IBlockStore::kBlockBytes, 0));

        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kOtherPath));
        otherError = host.browser.GetListError();

        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kBlankPath));

        Assert::AreEqual (std::wstring (L"Sider 20 MB (unformatted)"), host.browser.GetListError());
        Assert::IsFalse  (host.browser.IsPartitionListLocation());

        Assert::IsFalse  (otherError.empty());
        Assert::IsTrue   (otherError.find (L"Sider") == std::wstring::npos, otherError.c_str());
    }


    TEST_METHOD (List_DamagedPartitionOpensWithItsReason)
    {
        CardHost  host;

        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kDamagedPath));

        Assert::IsTrue (host.browser.GetRows().empty());
        Assert::IsFalse (host.browser.GetListError().empty());
    }


    TEST_METHOD (Problem_DamagedPartitionHasTheDamagedReason)
    {
        CardHost      host;
        std::wstring  problem = host.browser.GetLoader().GetImageProblem (kDamagedPath);

        Assert::IsTrue (problem.ends_with (DiskMessageText::kDamagedPartitionText), problem.c_str());
        Assert::IsTrue (problem.find (L'|') == std::wstring::npos, problem.c_str());
    }


    TEST_METHOD (List_DamagedPartitionRowOpensWithTheTreesReason)
    {
        CardHost  host;
        Location  target;

        host.OpenCard();
        Assert::IsTrue (BrowserRowPaths::TryGetRowLocation (host.browser.GetRowListing(), FindRow (host.browser, L"Partition 3"), target));

        host.browser.GetNavigator().NavigateToLocation (target);

        Assert::IsTrue (host.browser.GetRows().empty());
        Assert::IsTrue (host.browser.GetListError().ends_with (DiskMessageText::kDamagedPartitionText), host.browser.GetListError().c_str());
    }


    TEST_METHOD (Verbs_PartitionRowHasCopyAndReplace)
    {
        CardHost      host;
        std::wstring  partition;

        host.OpenCard();
        host.browser.GetSelection().SetSelectedRows ({ FindRow (host.browser, L"SECOND") });

        Assert::IsTrue (host.actions.TryGetPartition (partition));
        Assert::AreEqual (std::wstring (kSecondPath), partition);
        Assert::IsTrue (host.HasVerb (ActionsTypes::Verb::Open));
        Assert::IsTrue (host.HasVerb (ActionsTypes::Verb::CopyPartitionToImage));
        Assert::IsTrue (host.HasVerb (ActionsTypes::Verb::ReplacePartition));
        Assert::IsTrue (host.HasVerb (ActionsTypes::Verb::InspectDiskImage), L"a partition opens in the disk inspector");
        Assert::IsTrue (host.actions.CanInspect());
    }


    //  With no partition selected, the card image is what Inspect opens.
    TEST_METHOD (CanInspect_TheOpenCardWithNoPartitionSelected)
    {
        CardHost  host;

        host.OpenCard();

        Assert::IsTrue (host.browser.IsPartitionListLocation());
        Assert::IsTrue (host.browser.GetSelectedRows().empty());
        Assert::IsTrue (host.actions.CanInspect(), L"the card image itself");
    }


    TEST_METHOD (Verbs_OpenPartitionHasCopyAndReplaceAndNoFormat)
    {
        CardHost      host;
        std::wstring  partition;

        host.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kSecondPath));

        Assert::IsTrue (host.actions.TryGetPartition (partition));
        Assert::AreEqual (std::wstring (kSecondPath), partition);
        Assert::IsTrue (host.HasVerb (ActionsTypes::Verb::CopyPartitionToImage));
        Assert::IsTrue (host.HasVerb (ActionsTypes::Verb::ReplacePartition));
        Assert::IsFalse (host.HasVerb (ActionsTypes::Verb::Format));
    }


    //  The tree's menu on a partition node uses the same verbs as the list.
    TEST_METHOD (Verbs_SharedPartitionVerbsHaveCopyAndReplaceAndNoFormat)
    {
        std::vector<ActionsTypes::Verb>  writable;
        std::vector<ActionsTypes::Verb>  locked;

        ActionsPartition::AddVerbs (true,  writable);
        ActionsPartition::AddVerbs (false, locked);

        Assert::IsTrue  (ActionsPartition::IsPartitionPath (kSecondPath));
        Assert::IsFalse (ActionsPartition::IsPartitionPath (PartitionCard::kCardPath));
        Assert::IsTrue  (writable == std::vector<ActionsTypes::Verb> { ActionsTypes::Verb::CopyPartitionToImage, ActionsTypes::Verb::ReplacePartition });
        Assert::IsTrue  (locked   == std::vector<ActionsTypes::Verb> { ActionsTypes::Verb::CopyPartitionToImage });
    }


    TEST_METHOD (Verbs_FileOfAPartitionIsNotAPartition)
    {
        CardHost      host;
        std::wstring  partition;

        host.OpenCard();

        Assert::IsFalse (host.actions.TryGetPartition (partition), L"No row is selected");
        Assert::IsFalse (host.HasVerb (ActionsTypes::Verb::CopyPartitionToImage));
    }


    TEST_METHOD (Copy_WritesThePartitionBesideTheCard)
    {
        CardHost               host;
        ActionsTypes::Outcome  outcome;
        std::wstring           created;

        outcome = host.actions.CopyPartitionToImage (kSecondPath, created);

        AssertSucceeded (outcome.hr);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\card partition 2.po"), created);
        Assert::IsTrue (host.io.files["C:\\Disks\\card partition 2.po"] == PartitionCard::GetSecond (host.card));
        Assert::IsTrue (host.io.files[PartitionCard::kCardName] == host.card);
    }


    TEST_METHOD (Copy_DamagedPartitionFailsWithAMessage)
    {
        CardHost               host;
        ActionsTypes::Outcome  outcome;
        std::wstring           created;

        outcome = host.actions.CopyPartitionToImage (kDamagedPath, created);

        AssertFailed (outcome.hr);
        Assert::IsTrue (created.empty());
        Assert::IsFalse (outcome.message.empty());
    }


    TEST_METHOD (Replace_QuestionHasThePartitionTheCardAndTheImage)
    {
        CardHost               host;
        ActionsTypes::Outcome  outcome;
        std::wstring           question;

        host.Seed (kNewPath, kNewName, PartitionCard::MakeProDos (PartitionCard::kSecondBlocks, "FRESH"));

        outcome = host.actions.DescribePartitionReplace (kSecondPath, kNewPath, question);

        AssertSucceeded (outcome.hr);
        Assert::IsTrue (question.starts_with (L"Write new.po ("));
        Assert::IsTrue (question.find (L") to Partition 2: SECOND (") != std::wstring::npos);
        Assert::IsTrue (question.find (L") of card.po?") != std::wstring::npos);
        Assert::IsTrue (question.ends_with (L"Everything on the partition is overwritten. This can't be undone."));
    }


    TEST_METHOD (Replace_ChangesThatPartitionOnly)
    {
        CardHost               host;
        ActionsTypes::Outcome  outcome;
        std::vector<Byte>      fresh    = PartitionCard::MakeProDos (PartitionCard::kSecondBlocks, "FRESH");
        std::vector<Byte>      replaced = host.card;

        host.Seed (kNewPath, kNewName, fresh);
        PartitionCard::Place (replaced, PartitionCard::kSecondStart, fresh);

        outcome = host.actions.ReplacePartition (kSecondPath, kNewPath);

        AssertSucceeded (outcome.hr);
        Assert::IsTrue (host.io.files[PartitionCard::kCardName] == replaced);

        host.browser.GetNavigator().NavigateToLocation (Location::MakePartition (kSecondPath));

        Assert::AreEqual (std::wstring (L"FRESH"), host.browser.GetRows()[0].name);
    }


    TEST_METHOD (Replace_ImageLargerThanThePartitionFails)
    {
        CardHost               host;
        ActionsTypes::Outcome  outcome;
        std::wstring           question;

        host.Seed (kNewPath, kNewName, PartitionCard::MakeProDos (PartitionCard::kCardBlocks, "LARGE"));

        outcome = host.actions.DescribePartitionReplace (kSecondPath, kNewPath, question);

        AssertFailed (outcome.hr);
        Assert::IsTrue (question.empty());

        outcome = host.actions.ReplacePartition (kSecondPath, kNewPath);

        AssertFailed (outcome.hr);
        Assert::IsFalse (outcome.message.empty());
        Assert::IsTrue (host.io.files[PartitionCard::kCardName] == host.card);
    }


    static constexpr const wchar_t *  kSiderPath    = L"C:\\Disks\\sider.hdv";
    static constexpr const char *     kSiderName    = "C:\\Disks\\sider.hdv";
    static constexpr const wchar_t *  kFloppyPath   = L"C:\\Disks\\floppy.do";
    static constexpr const char *     kFloppyName   = "C:\\Disks\\floppy.do";
    static constexpr size_t           kFloppyBytes  = 143360;
    static constexpr Byte             kFloppyNumber = 100;


    //  The default Sider drive seeded beside the card, with its partitions.
    static std::vector<Byte> SeedSider (CardHost & host, std::vector<PartitionEntry> & outEntries)
    {
        std::vector<Byte>    bytes;
        PartitionLayoutKind  kind = PartitionLayoutKind::None;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));
        AssertSucceeded (PartitionAccess::List (bytes, kSiderName, kind, outEntries));
        Assert::IsTrue (kind == PartitionLayoutKind::Sider);

        host.Seed (kSiderPath, kSiderName, bytes);

        return bytes;
    }


    //  The first partition of a kind, and for DOS 3.3 of a size in blocks.
    static const PartitionEntry & FindSiderEntry (const std::vector<PartitionEntry> & entries, VolumeKind kind, uint32_t dosBlocks = 0)
    {
        for (const PartitionEntry & entry : entries)
        {
            if (entry.partition.volumeKind == kind && (dosBlocks == 0 || entry.partition.blockCount == dosBlocks))
            {
                return entry;
            }
        }

        Assert::Fail (L"The drive has no partition of that kind");

        return entries.front();
    }


    static std::wstring MakeSiderPartitionPath (const PartitionEntry & entry)
    {
        return std::wstring (kSiderPath) + L"|" + TextEncoding::NarrowToWide (entry.step);
    }


    //  A 140K DOS 3.3 image in DOS order with an empty catalog.
    static std::vector<Byte> MakeFloppy()
    {
        std::vector<Byte>  image (kFloppyBytes, 0);

        AssertSucceeded (Dos33Skeleton::Write (image, kFloppyNumber, Dos33Geometry::Make (SiderImageBuilder::kSmallDosTracks, SiderImageBuilder::kSmallDosSectors)));

        return image;
    }


    //  Each kind of Sider partition is copied out as the bytes ReadPartition
    //  returns: a small DOS 3.3 volume as a 140K DOS-order image, and a
    //  large one, a CP/M volume, a ProDOS drive and a Pascal unit as theirs.
    TEST_METHOD (Copy_SiderPartitionOfEachKindIsItsReadPartitionBytes)
    {
        static constexpr uint32_t  kSmallBlocks = 280;
        static constexpr uint32_t  kLargeBlocks = 800;

        CardHost                     host;
        std::vector<PartitionEntry>  entries;
        std::vector<Byte>            bytes = SeedSider (host, entries);
        MemoryBlockStore             store { std::vector<Byte> (bytes) };
        std::vector<PartitionEntry>  kinds;

        kinds.push_back (FindSiderEntry (entries, VolumeKind::Dos33, kSmallBlocks));
        kinds.push_back (FindSiderEntry (entries, VolumeKind::Dos33, kLargeBlocks));
        kinds.push_back (FindSiderEntry (entries, VolumeKind::Cpm));
        kinds.push_back (FindSiderEntry (entries, VolumeKind::ProDos));
        kinds.push_back (FindSiderEntry (entries, VolumeKind::Pascal));

        for (const PartitionEntry & entry : kinds)
        {
            ActionsTypes::Outcome  outcome;
            std::wstring           created;
            std::vector<Byte>      readBytes;
            std::wstring           where = TextEncoding::NarrowToWide (PartitionAccess::GetLabel (entry, false));

            AssertSucceeded (PartitionLayout::ReadPartition (store, entry.partition, readBytes));

            outcome = host.actions.CopyPartitionToImage (MakeSiderPartitionPath (entry), created);

            AssertSucceeded (outcome.hr, where.c_str());
            Assert::IsTrue (host.io.files[TextEncoding::WideToNarrow (created)] == readBytes, where.c_str());
        }

        Assert::AreEqual (kFloppyBytes, host.io.files["C:\\Disks\\sider partition 1.do"].size(), L"a small DOS 3.3 volume is a 140K image");
        Assert::IsTrue (host.io.files[kSiderName] == bytes);
    }


    //  A 140K DOS 3.3 image written to a small volume is that volume's bytes,
    //  and every other byte of the drive is the same after.
    TEST_METHOD (Replace_SiderSmallVolumeFromAFloppyImage_ChangesThatPartitionOnly)
    {
        CardHost                     host;
        std::vector<PartitionEntry>  entries;
        std::vector<Byte>            bytes    = SeedSider (host, entries);
        std::vector<Byte>            floppy   = MakeFloppy();
        std::vector<Byte>            after    = bytes;
        const PartitionEntry       & second   = entries[1];
        ActionsTypes::Outcome        outcome;

        Assert::IsTrue (second.partition.volumeKind == VolumeKind::Dos33 && second.partition.blockCount * IBlockStore::kBlockBytes == kFloppyBytes);

        host.Seed (kFloppyPath, kFloppyName, floppy);
        std::copy (floppy.begin(), floppy.end(), after.begin() + (ptrdiff_t) ((size_t) second.partition.firstBlock * IBlockStore::kBlockBytes));

        outcome = host.actions.ReplacePartition (MakeSiderPartitionPath (second), kFloppyPath);

        AssertSucceeded (outcome.hr, outcome.message.c_str());
        Assert::IsTrue (host.io.files[kSiderName] == after);
    }


    TEST_METHOD (Replace_SiderPartitionFromAnImageOfAnotherSize_IsDeclinedWithBothSizes)
    {
        static constexpr uint32_t  kLargeBlocks = 800;

        CardHost                     host;
        std::vector<PartitionEntry>  entries;
        std::vector<Byte>            bytes = SeedSider (host, entries);
        const PartitionEntry       & large = FindSiderEntry (entries, VolumeKind::Dos33, kLargeBlocks);
        ActionsTypes::Outcome        outcome;
        std::wstring                 question;

        host.Seed (kFloppyPath, kFloppyName, MakeFloppy());

        outcome = host.actions.DescribePartitionReplace (MakeSiderPartitionPath (large), kFloppyPath, question);

        AssertFailed (outcome.hr);
        Assert::IsTrue (question.empty());
        Assert::AreEqual (std::wstring (L"floppy.do is 140 KB and partition 18 is 400 KB. The disk image size must match the partition size."),
                          outcome.message);

        outcome = host.actions.ReplacePartition (MakeSiderPartitionPath (large), kFloppyPath);

        AssertFailed (outcome.hr);
        Assert::IsTrue (host.io.files[kSiderName] == bytes);
    }


    //  The replace is confirmed first, stating what is replaced and that it
    //  can't be undone.
    TEST_METHOD (Replace_SiderQuestionHasThePartitionAndCantBeUndone)
    {
        CardHost                     host;
        std::vector<PartitionEntry>  entries;
        std::vector<Byte>            bytes = SeedSider (host, entries);
        ActionsTypes::Outcome        outcome;
        std::wstring                 question;

        host.Seed (kFloppyPath, kFloppyName, MakeFloppy());

        outcome = host.actions.DescribePartitionReplace (MakeSiderPartitionPath (entries[1]), kFloppyPath, question);

        AssertSucceeded (outcome.hr);
        Assert::AreEqual (std::wstring (L"Write floppy.do (140 KB) to Partition 2: Volume 2 (140 KB) of sider.hdv?\r\n\r\n"
                                        L"Everything on the partition is overwritten. This can't be undone."),
                          question);
        Assert::IsTrue (host.io.files[kSiderName] == bytes);
    }




    //  A write to a whole Sider drive is confirmed with the image, its size
    //  and the drive, and that every operating system on it is overwritten.
    TEST_METHOD (AWholeDriveWrite_IsConfirmed_WithEveryOperatingSystemOverwritten)
    {
        Assert::AreEqual (std::wstring (L"Write Sider.raw (20 MB) to the Sider in slot 7?\r\n\r\n"
                                        L"Every partition and operating system on the drive is overwritten. This can't be undone."),
                          ActionsPartition::FormatDriveWriteQuestion (L"the Sider in slot 7", L"Sider.raw", 20ULL * 1024 * 1024));
    }
};