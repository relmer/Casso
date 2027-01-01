#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeRecycleBin.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DiskImageCatalog.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModelTests
//
//  The two roots over an in-memory host holding the scratch images, a file
//  wearing a disk extension that is no disk, and a folder that is gone.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TreeModelTests)
{
public:

    static constexpr const wchar_t *  kDisks   = L"C:\\Disks";
    static constexpr const wchar_t *  kGone    = L"D:\\Gone";
    static constexpr const wchar_t *  kDrive   = L"C:\\";



    static std::string FixtureContent (const char * name)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;

        AssertSucceeded (fixtures.OpenFixture (name, bytes));

        return std::string (bytes.begin(), bytes.end());
    }



    //  The disk I/O of the test's in-memory files, as the catalog reads them.
    struct FileSystemDiskIo : public FakeDiskFileIo
    {
        explicit FileSystemDiskIo (IFileSystem & fs) : m_fs (fs) {}

        HRESULT  ReadAllBytes (const std::string & path, vector<Byte> & outBytes) override
        {
            std::string  content;
            HRESULT      hr = m_fs.ReadAllText (TextEncoding::NarrowToWide (path), content);

            outBytes.assign (content.begin(), content.end());

            return hr;
        }

        HRESULT  Stat (const std::string & path, FileStamp & outStamp) override
        {
            std::string  content;
            HRESULT      hr = m_fs.ReadAllText (TextEncoding::NarrowToWide (path), content);

            outStamp = FileStamp { content.size(), 100 };

            return hr;
        }

        bool  Exists (const std::string & path) override
        {
            return m_fs.Exists (TextEncoding::NarrowToWide (path));
        }

        IFileSystem  & m_fs;
    };



    //  The tree's images, read through a catalog over the test's files.
    struct ImageCatalogRig
    {
        FileSystemDiskIo     io;
        ContainerDiskFileIo  nested     { io };
        DiskOperations       operations { nested };
        DiskImageCatalog     catalog    { operations };

        ImageCatalogRig (IFileSystem & fs, TreeModel & model) : io (fs)
        {
            model.GetImageNodes().SetCatalog (&catalog);
        }
    };



    static void SeedHost (InMemoryFileSystem & fs)
    {
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\dos33.dsk",    FixtureContent ("CassoExplorer/dos33.dsk")));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\prodos.po",    FixtureContent ("CassoExplorer/prodos.po")));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\notadisk.dsk", "this is not a disk image"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\readme.txt",   "plain file, not a node"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Sub\\x.txt",   "x"));
    }



    static void Configure (TreeModel & model)
    {
        model.SetKnownFolders ({ kDisks, kGone });
        model.SetDrives ({ kDrive });
        model.SetDirectoryProbe ([] (const std::wstring & path) { return _wcsicmp (path.c_str(), kDisks) == 0 || _wcsicmp (path.c_str(), kDrive) == 0; });
    }



    static const TreeNode & FindNode (const std::vector<TreeNode> & nodes, const wchar_t * label)
    {
        for (const TreeNode & node : nodes)
        {
            if (node.label == label)
            {
                return node;
            }
        }

        Assert::Fail (L"node not found");

        return nodes[0];
    }



    TEST_METHOD (Roots_CassoThisPcAndRecycleBin)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>      roots;
        std::vector<TreeNode>      binChildren;
        TreeModel::NavPaneOptions  options;

        //  Explorer's pane shows the bin only with all folders shown.
        model.GetRoots (roots);
        Assert::AreEqual ((size_t) 4, roots.size());
        Assert::IsTrue   (roots[0].kind == TreeNode::Kind::CassoLinkRoot, L"CassoLink at the top, with no machines yet");
        Assert::IsTrue   (roots[3].kind == TreeNode::Kind::CassoLinkRoot, L"and again after This PC");

        options.showAllFolders = true;
        model.SetNavPaneOptions (options);
        model.GetRoots (roots);

        Assert::AreEqual ((size_t) 5, roots.size());
        Assert::IsTrue   (roots[1].kind == TreeNode::Kind::CassoRoot);
        Assert::IsTrue   (roots[2].kind == TreeNode::Kind::ThisPcRoot);
        Assert::IsTrue   (roots[4].kind == TreeNode::Kind::RecycleBinRoot);
        Assert::AreEqual (std::wstring (TreeModel::kCassoRootId),  roots[1].id);
        Assert::AreEqual (std::wstring (TreeModel::kThisPcRootId), roots[2].id);
        Assert::IsTrue   (roots[4].location == Location::MakeRecycleBin());
        Assert::IsFalse  (roots[4].canExpand, L"The Recycle Bin has no folders under it in the tree");

        AssertSucceeded (model.GetChildren (roots[4].id, binChildren));
        Assert::IsTrue  (binChildren.empty());
    }



    //  Roots read ahead of time are listed in place of the shell's, until a
    //  refresh reads the shell again.
    TEST_METHOD (ShellRoots_ReadAhead_AreListedInPlaceOfTheShells)
    {
        InMemoryFileSystem                fs;
        HostFolderReader                  hostFolders;
        TreeModel                         model (fs, hostFolders);
        FakeRecycleBin                    shell;
        std::vector<TreeNode>             roots;
        IShellItemVerbs::ShellFolderItem  home  { L"::{HOME}", L"Home" };
        IShellItemVerbs::ShellFolderItem  ahead { L"::{AHEAD}", L"Read ahead" };
        auto                              hasLabel = [&roots] (const wchar_t * label)
        {
            return std::any_of (roots.begin(), roots.end(), [label] (const TreeNode & root) { return root.label == label; });
        };

        home.leading   = true;
        ahead.leading  = true;
        shell.navRoots = { home };

        model.SetShellRoots ({ ahead }, {});
        model.SetShellVerbs (&shell);
        model.GetRoots (roots);

        Assert::IsTrue  (hasLabel (L"Read ahead"));
        Assert::IsFalse (hasLabel (L"Home"));

        model.RefreshShellRoots();
        model.GetRoots (roots);

        Assert::IsTrue  (hasLabel (L"Home"), L"a refresh reads the shell");
        Assert::IsFalse (hasLabel (L"Read ahead"));
    }



    TEST_METHOD (CassoRoot_ListsKnownFoldersAndDimsTheMissingOne)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;

        SeedHost (fs);
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::kCassoRootId, nodes));

        Assert::AreEqual ((size_t) 2, nodes.size());
        Assert::IsTrue   (nodes[0].kind == TreeNode::Kind::KnownFolder);
        Assert::IsFalse  (nodes[0].missing);
        Assert::IsTrue   (nodes[0].canExpand);
        Assert::IsTrue   (nodes[1].missing, L"the folder that is gone is still listed, dimmed");
        Assert::IsFalse  (nodes[1].canExpand);
        Assert::IsTrue   (nodes[0].location == Location::MakeHostFolder (kDisks));
    }



    TEST_METHOD (ThisPc_ListsStorageCardsAfterItsDrives)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;

        SeedHost (fs);
        Configure (model);
        model.SetStorageCards ({ StorageCardTreeEntry { L"\\\\.\\PhysicalDrive2", L"Storage card (SanDisk Ultra, 29.7 GB)" } });

        AssertSucceeded (model.GetChildren (TreeModel::kThisPcRootId, nodes));

        Assert::AreEqual ((size_t) 2, nodes.size());
        Assert::IsTrue   (nodes[0].kind == TreeNode::Kind::Drive);
        Assert::IsTrue   (nodes[1].kind == TreeNode::Kind::DiskImage);
        Assert::AreEqual (std::wstring (L"Storage card (SanDisk Ultra, 29.7 GB)"), nodes[1].label);
        Assert::IsFalse  (nodes[1].canExpand, L"a card opens when selected, not when the tree is read");
        Assert::IsTrue   (nodes[1].location == Location::MakeDiskImage (L"\\\\.\\PhysicalDrive2"));
    }



    TEST_METHOD (ThisPc_LeavesOutADriveLetterTheCardNodeStandsFor)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        StorageCardTreeEntry   card { L"\\\\.\\PhysicalDrive2", L"Storage card (I:, Test, 64 MB)" };

        SeedHost (fs);
        Configure (model);
        model.SetDrives ({ kDrive, L"I:\\" });
        card.hiddenRoots = { L"I:\\" };
        model.SetStorageCards ({ card });

        AssertSucceeded (model.GetChildren (TreeModel::kThisPcRootId, nodes));

        Assert::AreEqual ((size_t) 2, nodes.size());
        Assert::IsTrue   (nodes[0].kind == TreeNode::Kind::Drive);
        Assert::AreEqual (std::wstring (L"Storage card (I:, Test, 64 MB)"), nodes[1].label);
    }



    TEST_METHOD (ThisPc_AnOpenStorageCardHasItsPartitionsAsChildren)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        StorageCardTreeEntry   card { L"\\\\.\\PhysicalDrive2", L"Storage card (Test, 64 MB)" };
        std::wstring           cardId;

        SeedHost (fs);
        Configure (model);
        card.partitions = { { L"#1.po", L"Partition 1: CARD1 (32 MB)" }, { L"#2.po", L"Partition 2: CARD2 (32 MB)" } };
        model.SetStorageCards ({ card });

        AssertSucceeded (model.GetChildren (TreeModel::kThisPcRootId, nodes));
        Assert::IsTrue (nodes.back().canExpand);

        cardId = nodes.back().id;
        AssertSucceeded (model.GetChildren (cardId, nodes));

        Assert::AreEqual ((size_t) 2, nodes.size());
        Assert::AreEqual (std::wstring (L"Partition 2: CARD2 (32 MB)"), nodes[1].label);
        Assert::IsTrue   (nodes[1].location == Location::MakeDiskImage (L"\\\\.\\PhysicalDrive2|#2.po"));
        Assert::IsTrue   (nodes[1].canExpand);
    }



    TEST_METHOD (ThisPc_ACardPartitionHasItsDirectoriesAsChildren)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        FakeDiskFileIo         io;
        DiskOperations         operations { io };
        DiskImageCatalog       catalog    { operations };
        std::vector<TreeNode>  nodes;
        StorageCardTreeEntry   card { L"\\\\.\\PhysicalDrive2", L"Storage card (Test, 64 MB)" };
        std::string            content = FixtureContent ("CassoExplorer/prodos.po");
        std::wstring           id;

        Configure (model);
        model.GetImageNodes().SetCatalog (&catalog);
        io.files["\\\\.\\PhysicalDrive2|#1.po"] = std::vector<Byte> (content.begin(), content.end());
        card.partitions = { { L"#1.po", L"Partition 1: CARD1 (32 MB)" } };
        model.SetStorageCards ({ card });

        AssertSucceeded (model.GetChildren (TreeModel::kThisPcRootId, nodes));
        id = nodes.back().id;
        AssertSucceeded (model.GetChildren (id, nodes));
        id = nodes[0].id;
        AssertSucceeded (model.GetChildren (id, nodes));

        Assert::AreEqual ((size_t) 1, nodes.size());
        Assert::AreEqual (std::wstring (L"SUBDIR"), nodes[0].label);
        Assert::IsTrue   (nodes[0].location == Location::MakeDiskDirectory (L"\\\\.\\PhysicalDrive2|#1.po", "SUBDIR"));
    }



    TEST_METHOD (ReadImageNode_LeavesAStorageCardUnread)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        FakeDiskFileIo         io;
        DiskOperations         operations { io };
        DiskImageCatalog       catalog    { operations };
        std::vector<TreeNode>  nodes;
        StorageCardTreeEntry   card { L"\\\\.\\PhysicalDrive5", L"Storage card (Test, 64 MB)" };
        TreeNode               cardNode;

        SeedHost (fs);
        Configure (model);
        model.GetImageNodes().SetCatalog (&catalog);
        card.partitions = { { L"#1.po", L"Partition 1: CARD1 (32 MB)" } };
        model.SetStorageCards ({ card });

        AssertSucceeded (model.GetChildren (TreeModel::kThisPcRootId, nodes));
        cardNode = nodes.back();

        AssertSucceeded (model.ReadImageNode (cardNode));

        Assert::IsTrue  (cardNode.loadError.empty(), cardNode.loadError.c_str());
        Assert::IsFalse (cardNode.broken, L"a card that is not open is not a broken image");
        Assert::IsTrue  (cardNode.canExpand);

        AssertSucceeded (model.GetChildren (cardNode.id, nodes));
        Assert::AreEqual ((size_t) 1, nodes.size());
    }



    TEST_METHOD (Folder_ListsSubfoldersThenImagesAndNotPlainFiles)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        ImageCatalogRig        images (fs, model);
        std::vector<TreeNode>  nodes;
        std::vector<TreeNode>  children;

        SeedHost (fs);
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::MakeFolderId (true, kDisks), nodes));

        Assert::AreEqual ((size_t) 4, nodes.size());
        Assert::AreEqual (std::wstring (L"Sub"),          nodes[0].label);
        Assert::IsTrue   (nodes[0].kind == TreeNode::Kind::HostFolder);
        Assert::AreEqual (std::wstring (L"dos33.dsk"),    nodes[1].label);
        Assert::AreEqual (std::wstring (L"notadisk.dsk"), nodes[2].label);
        Assert::AreEqual (std::wstring (L"prodos.po"),    nodes[3].label);

        //  An image isn't read until it is expanded, so each has an expander.
        Assert::IsTrue (nodes[1].kind == TreeNode::Kind::DiskImage);
        Assert::IsTrue (nodes[1].canExpand);
        Assert::IsTrue (nodes[2].canExpand);
        Assert::IsTrue (nodes[3].canExpand);
        Assert::IsTrue (nodes[3].location == Location::MakeDiskImage (L"C:\\Disks\\prodos.po"));

        //  Expanded: DOS 3.3 and the file that isn't a disk have no children,
        //  and ProDOS has its subdirectory.
        AssertSucceeded (model.GetChildren (nodes[1].id, children));
        Assert::IsTrue  (children.empty());
        AssertSucceeded (model.GetChildren (nodes[2].id, children));
        Assert::IsTrue  (children.empty());
        AssertSucceeded (model.GetChildren (nodes[3].id, children));
        Assert::IsFalse (children.empty());
    }



    TEST_METHOD (NetworkFolder_IsReadThroughTheFetchAndNothingIsKeptWhilePending)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        bool                   arrived = false;
        int                    fetches = 0;
        const wchar_t        * share   = L"\\\\server\\share";
        std::wstring           id      = TreeModel::MakeFolderId (false, share);

        model.SetHostFetch ([&] (const std::wstring & path, std::vector<FileSystemEntry> & outEntries, HRESULT & outResult)
        {
            FileSystemEntry  folder;

            fetches++;
            Assert::AreEqual (std::wstring (share), path);

            folder.name     = L"Games";
            folder.isFolder = true;
            outEntries      = { folder };
            outResult       = S_OK;

            return arrived;
        });

        Assert::AreEqual (S_FALSE, model.GetChildren (id, nodes), L"Being read: nothing yet");
        Assert::IsTrue   (nodes.empty());

        arrived = true;
        AssertSucceeded  (model.GetChildren (id, nodes));
        Assert::AreEqual ((size_t) 1, nodes.size(), L"The pending read was not cached, so the arrival is taken");
        Assert::AreEqual (std::wstring (L"Games"), nodes[0].label);
        Assert::IsTrue   (nodes[0].canExpand, L"A network folder has an expander without being looked into");
        Assert::AreEqual (2, fetches, L"and only the fetch is called for it, never the local file system");
    }



    TEST_METHOD (ProDosImage_ChildrenAreItsDirectories_Dos33HasNone)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        ImageCatalogRig        images (fs, model);
        std::vector<TreeNode>  folder;
        std::vector<TreeNode>  prodos;
        std::vector<TreeNode>  dos33;

        SeedHost (fs);
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::MakeFolderId (true, kDisks), folder));
        AssertSucceeded (model.GetChildren (FindNode (folder, L"prodos.po").id, prodos));
        AssertSucceeded (model.GetChildren (FindNode (folder, L"dos33.dsk").id, dos33));

        Assert::AreEqual ((size_t) 1, prodos.size());
        Assert::AreEqual (std::wstring (L"SUBDIR"), prodos[0].label);
        Assert::IsTrue   (prodos[0].kind == TreeNode::Kind::DiskDirectory);
        Assert::IsTrue   (prodos[0].location == Location::MakeDiskDirectory (L"C:\\Disks\\prodos.po", "SUBDIR"));
        Assert::IsFalse  (prodos[0].canExpand);

        Assert::AreEqual ((size_t) 0, dos33.size());
    }



    //  A Sider image in a folder, its nodes for the operating systems, and the
    //  partitions under one of them.
    struct SiderTree
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model  { fs, hostFolders };
        ImageCatalogRig        images { fs, model };
        std::vector<TreeNode>  folder;
        std::vector<TreeNode>  groups;

        explicit SiderTree (const std::vector<Byte> & bytes)
        {
            AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\sider.hdv", std::string (bytes.begin(), bytes.end())));
            Configure (model);

            AssertSucceeded (model.GetChildren (TreeModel::MakeFolderId (true, kDisks), folder));
            AssertSucceeded (model.GetChildren (FindNode (folder, L"sider.hdv").id, groups));
        }

        std::vector<TreeNode> ListGroup (const wchar_t * label)
        {
            std::vector<TreeNode>  partitions;

            AssertSucceeded (model.GetChildren (FindNode (groups, label).id, partitions));

            return partitions;
        }
    };



    //  The default drive, cut to `blocks` when it is not zero.
    static std::vector<Byte> MakeSiderBytes (size_t blocks = 0)
    {
        std::vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));

        if (blocks != 0)
        {
            bytes.resize (blocks * IBlockStore::kBlockBytes);
        }

        return bytes;
    }



    static std::wstring MakeSizedLabel (const char * name, uint64_t blocks)
    {
        return TextEncoding::NarrowToWide (std::string (name) + " (" + PartitionAccess::FormatSize (blocks * IBlockStore::kBlockBytes) + ")");
    }



    //  The drive is one node, with a node under it for each operating system
    //  in drive order, and each partition under its system's node with its
    //  name and size.
    TEST_METHOD (SiderImage_ListsItsPartitionsGroupedByOperatingSystem)
    {
        static constexpr uint64_t  kSmallDosBlocks = 280;
        static constexpr uint64_t  kLargeDosBlocks = 800;
        static constexpr uint64_t  kCpmBlocks      = 608 * 4;
        static constexpr uint64_t  kProDosBlocks   = 4880;
        static constexpr uint64_t  kLastUnitBlocks = 2304;

        SiderTree              sider (MakeSiderBytes());
        std::vector<TreeNode>  dos;
        std::vector<TreeNode>  cpm;
        std::vector<TreeNode>  prodos;
        std::vector<TreeNode>  units;

        Assert::AreEqual ((size_t) 1, (size_t) std::count_if (sider.folder.begin(), sider.folder.end(), [] (const TreeNode & node) { return node.label == L"sider.hdv"; }));

        Assert::AreEqual ((size_t) 4, sider.groups.size());
        Assert::AreEqual (std::wstring (L"DOS 3.3"),      sider.groups[0].label);
        Assert::AreEqual (std::wstring (L"CP/M"),         sider.groups[1].label);
        Assert::AreEqual (std::wstring (L"ProDOS"),       sider.groups[2].label);
        Assert::AreEqual (std::wstring (L"Apple Pascal"), sider.groups[3].label);
        Assert::IsTrue   (sider.groups[0].canExpand);
        Assert::IsTrue   (sider.groups[0].location == Location::MakeSystemGroup (L"C:\\Disks\\sider.hdv", (int) VolumeKind::Dos33), L"a group lists only its volumes");

        dos    = sider.ListGroup (L"DOS 3.3");
        cpm    = sider.ListGroup (L"CP/M");
        prodos = sider.ListGroup (L"ProDOS");
        units = sider.ListGroup (L"Apple Pascal");

        Assert::AreEqual ((size_t) 23, dos.size());
        Assert::AreEqual (MakeSizedLabel ("Volume 1",  kSmallDosBlocks), dos[0].label);
        Assert::AreEqual (MakeSizedLabel ("Volume 23", kLargeDosBlocks), dos[22].label);
        Assert::IsTrue   (dos[0].location == Location::MakeDiskImage (L"C:\\Disks\\sider.hdv|#1.do"));

        Assert::AreEqual ((size_t) 4, cpm.size());
        Assert::AreEqual (MakeSizedLabel ("A:", kCpmBlocks), cpm[0].label);

        Assert::AreEqual ((size_t) 2, prodos.size());
        Assert::AreEqual (MakeSizedLabel ("HARD2", kProDosBlocks), prodos[1].label);

        Assert::AreEqual ((size_t) 4, units.size());
        Assert::AreEqual (MakeSizedLabel ("HARD4", kLastUnitBlocks), units[3].label);
        Assert::IsFalse  (units[3].broken);
    }



    //  A partition that ends past the end of the image is marked, and the
    //  others in its group are not.
    TEST_METHOD (SiderImage_APartitionPastTheEndIsMarkedDamaged)
    {
        static constexpr size_t  kStoreBlocks = 37000;

        SiderTree              sider (MakeSiderBytes (kStoreBlocks));
        std::vector<TreeNode>  units;

        units = sider.ListGroup (L"Apple Pascal");

        Assert::AreEqual ((size_t) 4, units.size());
        Assert::IsFalse  (units[2].broken);
        Assert::IsTrue   (units[3].broken);
        Assert::IsTrue   (units[3].loadError.find (DiskMessageText::kDamagedPartitionText) != std::wstring::npos, units[3].loadError.c_str());
    }



    //  A zero-filled image the size of a 20 MB Sider is an unformatted Sider
    //  drive, and one of another size is an image with no file system.
    TEST_METHOD (ZeroFilledImage_OfASiderSizeIsAnUnformattedSiderDrive)
    {
        static constexpr size_t  kSiderBytes = 20'054'016;
        static constexpr size_t  kOtherBytes = kSiderBytes + IBlockStore::kBlockBytes;

        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        ImageCatalogRig        images (fs, model);
        std::vector<TreeNode>  folder;
        TreeNode               blank;
        TreeNode               other;

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\blank.hdv", std::string (kSiderBytes, '\0')));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\other.hdv", std::string (kOtherBytes, '\0')));
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::MakeFolderId (true, kDisks), folder));

        blank = FindNode (folder, L"blank.hdv");
        other = FindNode (folder, L"other.hdv");

        AssertSucceeded (model.ReadImageNode (blank));
        AssertSucceeded (model.ReadImageNode (other));

        Assert::AreEqual (std::wstring (L"Sider 20 MB (unformatted)"), blank.loadError);
        Assert::IsFalse  (blank.broken);
        Assert::IsFalse  (blank.canExpand);

        Assert::IsFalse  (other.loadError.empty());
        Assert::IsTrue   (other.loadError.find (L"Sider") == std::wstring::npos, other.loadError.c_str());
    }



    //  A directory inside an image expands to the directories inside it, each
    //  addressed by its full path from the volume directory, and can expand
    //  only when it has subdirectories.
    TEST_METHOD (ProDosDirectory_ChildrenAreTheDirectoriesInsideIt)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        ImageCatalogRig        images (fs, model);
        std::vector<TreeNode>  folder;
        std::vector<TreeNode>  image;
        std::vector<TreeNode>  inside;

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\merlin.dsk", FixtureContent ("Disks/Merlin-proProdos2.33-a.dsk")));
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::MakeFolderId (true, kDisks), folder));
        AssertSucceeded (model.GetChildren (FindNode (folder, L"merlin.dsk").id, image));

        Assert::IsFalse (image.empty(), L"this disk must have subdirectories");

        for (const TreeNode & directory : image)
        {
            AssertSucceeded  (model.GetChildren (directory.id, inside));
            Assert::AreEqual (!inside.empty(), directory.canExpand, L"a directory can expand only when it contains subdirectories");

            for (const TreeNode & child : inside)
            {
                const std::string &  parent   = directory.location.innerPath;
                const std::string &  actual   = child.location.innerPath;
                std::wstring         expected = TextEncoding::NarrowToWide (parent) + L"/" + child.label;

                Assert::IsTrue   (child.kind == TreeNode::Kind::DiskDirectory);
                Assert::AreEqual (expected, TextEncoding::NarrowToWide (actual));
            }
        }
    }



    //  A damaged directory holding two entries of the same name gives the
    //  second its own id, which still reaches the directory by that name.
    TEST_METHOD (ProDosDirectory_ADuplicateNameStillReachesTheDirectory)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        ImageCatalogRig        images (fs, model);
        std::vector<TreeNode>  folder;
        std::vector<TreeNode>  image;
        std::vector<TreeNode>  plain;
        std::vector<TreeNode>  second;
        std::wstring           path = L"C:\\Disks\\merlin.dsk";
        std::string            inner;

        AssertSucceeded (fs.WriteAllText (path, FixtureContent ("Disks/Merlin-proProdos2.33-a.dsk")));
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::MakeFolderId (true, kDisks), folder));
        AssertSucceeded (model.GetChildren (FindNode (folder, L"merlin.dsk").id, image));
        Assert::IsFalse (image.empty(), L"this disk must have subdirectories");

        inner = image[0].location.innerPath;

        Assert::AreNotEqual (TreeModel::MakeDirectoryId (true, path, inner), TreeModel::MakeDirectoryId (true, path, inner, 1));

        AssertSucceeded  (model.GetChildren (TreeModel::MakeDirectoryId (true, path, inner),    plain));
        AssertSucceeded  (model.GetChildren (TreeModel::MakeDirectoryId (true, path, inner, 1), second));
        Assert::AreEqual (plain.size(), second.size());
    }


    TEST_METHOD (Children_AreFetchedOnceUntilInvalidated)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  first;
        std::vector<TreeNode>  second;
        std::wstring           id = TreeModel::MakeFolderId (true, kDisks);

        SeedHost (fs);
        Configure (model);

        AssertSucceeded (model.GetChildren (id, first));
        AssertSucceeded (model.GetChildren (id, second));

        Assert::AreEqual (1, model.GetFetchCount());
        Assert::AreEqual (first.size(), second.size());

        model.Invalidate (id);

        AssertSucceeded (model.GetChildren (id, second));
        Assert::AreEqual (2, model.GetFetchCount());
    }


    TEST_METHOD (HostListing_StaysCurrentUntilANodeChanges)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        std::wstring           id = TreeModel::MakeFolderId (true, kDisks);

        SeedHost (fs);
        Configure (model);

        Assert::IsFalse (model.IsHostListingCurrent (id), L"nothing is cached before the first listing");

        AssertSucceeded (model.GetChildren (id, nodes));
        Assert::IsTrue  (model.IsHostListingCurrent (id));

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\readme.txt", "written again"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\notes.txt",  "a new plain file"));
        Assert::IsTrue  (model.IsHostListingCurrent (id), L"plain files aren't tree nodes");

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\New\\x.txt", "x"));
        Assert::IsFalse (model.IsHostListingCurrent (id), L"a new subfolder is a new node");

        model.Invalidate (id);
        AssertSucceeded (model.GetChildren (id, nodes));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\more.po", "an image by its extension"));
        Assert::IsFalse (model.IsHostListingCurrent (id), L"a new disk image is a new node");
    }



    static std::vector<std::wstring> GetLabels (TreeModel & model, const std::wstring & id)
    {
        std::vector<TreeNode>      nodes;
        std::vector<std::wstring>  labels;

        AssertSucceeded (model.GetChildren (id, nodes));

        for (const TreeNode & node : nodes)
        {
            labels.push_back (node.label);
        }

        return labels;
    }



    static FolderChanges MakeChanges (const std::wstring & directory, std::initializer_list<FolderChange> changes)
    {
        FolderChanges  merged (directory);

        for (const FolderChange & change : changes)
        {
            merged.Merge (change);
        }

        return merged;
    }



    TEST_METHOD (HostUpdate_OfAnOrdinaryFile_LeavesTheNodesAlone)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::wstring           id     = TreeModel::MakeFolderId (true, kDisks);
        int                    before = 0;

        SeedHost (fs);
        Configure (model);
        GetLabels (model, id);
        before = model.GetFetchCount();

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\notes.txt", "a new plain file"));

        Assert::IsTrue   (model.UpdateHostListing (id, MakeChanges (L"c:\\disks", { { FolderChange::Kind::Added, L"notes.txt" }, { FolderChange::Kind::Modified, L"readme.txt" }, { FolderChange::Kind::Removed, L"gone.txt" } })) == TreeModel::HostUpdate::Current);
        Assert::AreEqual (before, model.GetFetchCount());
    }



    TEST_METHOD (HostUpdate_ChangesOnlyTheNodesAffected_InOrder)
    {
        InMemoryFileSystem         fs;
        HostFolderReader           hostFolders;
        TreeModel                  model (fs, hostFolders);
        std::wstring               id = TreeModel::MakeFolderId (true, kDisks);
        std::vector<std::wstring>  labels;

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Alpha\\x.txt", "x"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Gamma\\x.txt", "x"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\b.dsk",       "b"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\d.dsk",       "d"));
        Configure (model);
        GetLabels (model, id);

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Beta\\x.txt", "x"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\c.dsk",      "c"));
        AssertSucceeded (fs.Delete       (L"C:\\Disks\\b.dsk"));

        Assert::IsTrue   (model.UpdateHostListing (id, MakeChanges (L"c:\\disks", { { FolderChange::Kind::Added, L"Beta" }, { FolderChange::Kind::Added, L"c.dsk" }, { FolderChange::Kind::Removed, L"b.dsk" } })) == TreeModel::HostUpdate::Updated);

        labels = GetLabels (model, id);
        Assert::IsTrue   (labels == std::vector<std::wstring> { L"Alpha", L"Beta", L"Gamma", L"c.dsk", L"d.dsk" });
        Assert::AreEqual (1, model.GetFetchCount(), L"The folder isn't read again");
        Assert::IsTrue   (model.IsHostListingCurrent (id), L"The nodes match a full read");
    }



    TEST_METHOD (HostUpdate_KeepsTheExpanderOfAFolderOpenedBeforeItsCheck)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::wstring           id = TreeModel::MakeFolderId (true, kDisks);
        std::vector<TreeNode>  nodes;

        model.GetChildChecks().SetManualRun (true);
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Alpha\\Inner\\x.txt", "x"));
        Configure (model);

        GetLabels (model, id);
        GetLabels (model, TreeModel::MakeFolderId (true, L"C:\\Disks\\Alpha"));
        model.GetChildChecks().RunQueued();
        model.ApplyChildChecks();

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Beta\\x.txt", "x"));
        Assert::IsTrue  (model.UpdateHostListing (id, MakeChanges (L"c:\\disks", { { FolderChange::Kind::Added, L"Beta" } })) == TreeModel::HostUpdate::Updated);

        AssertSucceeded  (model.GetChildren (id, nodes));
        Assert::AreEqual ((size_t) 2, nodes.size());
        Assert::IsTrue   (nodes[0].canExpand, L"Alpha is open");
    }



    TEST_METHOD (HostUpdate_WithoutTheEntries_HasToBeRead)
    {
        InMemoryFileSystem  fs;
        HostFolderReader    hostFolders;
        TreeModel           model (fs, hostFolders);
        std::wstring        id = TreeModel::MakeFolderId (true, kDisks);

        SeedHost (fs);
        Configure (model);

        Assert::IsTrue (model.UpdateHostListing (id, MakeChanges (kDisks, { { FolderChange::Kind::Modified, L"readme.txt" } })) == TreeModel::HostUpdate::Unread, L"Nothing is cached");

        GetLabels (model, id);
        Assert::IsTrue (model.UpdateHostListing (id, MakeChanges (kDisks, { FolderChange() })) == TreeModel::HostUpdate::Unread);
    }



    TEST_METHOD (MoveHostItem_MovesTheCachedNodesOfARenamedFolder)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        int                    fetches = 0;

        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\Old\\Sub\\x.txt", "x"));
        Configure (model);
        GetLabels (model, TreeModel::MakeFolderId (true, kDisks));
        GetLabels (model, TreeModel::MakeFolderId (true, L"C:\\Disks\\Old"));
        fetches = model.GetFetchCount();

        Assert::IsFalse  (model.MoveHostItem (HostPathMove (L"c:\\disks", L"Old", L"New")), L"No known folder was renamed");

        AssertSucceeded  (model.GetChildren (TreeModel::MakeFolderId (true, L"C:\\Disks\\New"), nodes));
        Assert::AreEqual ((size_t) 1, nodes.size());
        Assert::AreEqual (TreeModel::MakeFolderId (true, L"C:\\Disks\\New\\Sub"), nodes[0].id);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\New\\Sub"), nodes[0].location.path);
        Assert::AreEqual (fetches, model.GetFetchCount(), L"The renamed folder isn't read again");
    }



    TEST_METHOD (ThisPc_ListsDrivesAndTheirFolders)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  drives;
        std::vector<TreeNode>  folders;

        SeedHost (fs);
        Configure (model);

        AssertSucceeded (model.GetChildren (TreeModel::kThisPcRootId, drives));

        Assert::AreEqual ((size_t) 1, drives.size());
        Assert::IsTrue   (drives[0].kind == TreeNode::Kind::Drive);
        Assert::AreEqual (std::wstring (kDrive), drives[0].label);

        AssertSucceeded (model.GetChildren (drives[0].id, folders));

        Assert::AreEqual ((size_t) 1, folders.size());
        Assert::AreEqual (std::wstring (L"Disks"), folders[0].label);
        Assert::AreEqual (TreeModel::MakeFolderId (false, L"C:\\Disks"), folders[0].id);
    }



    TEST_METHOD (Ids_DistinguishTheRootTheSameFolderIsReachedUnder)
    {
        Assert::AreNotEqual (TreeModel::MakeFolderId (true, kDisks), TreeModel::MakeFolderId (false, kDisks));
        Assert::AreNotEqual (TreeModel::MakeImageId (true, L"C:\\a.dsk"), TreeModel::MakeImageId (false, L"C:\\a.dsk"));
    }



    TEST_METHOD (KnownFolderLabels_SameNamesTakeTheFoldersAboveThatMakeThemDiffer)
    {
        std::vector<std::wstring>  labels = TreeModel::GetKnownFolderLabels ({ L"C:\\Users\\Rob\\AppData\\Local\\Casso\\Disks",
                                                                               L"C:\\Users\\Rob\\Downloads\\ADTPro-2.1.0\\disks",
                                                                               L"C:\\Games", L"C:\\",
                                                                               L"C:\\X\\Same\\Art", L"D:\\Y\\Same\\Art",
                                                                               L"C:\\Music", L"D:\\Music" });

        Assert::AreEqual (std::wstring (L"Casso\\Disks"),        labels[0], L"One folder above tells the two Disks apart");
        Assert::AreEqual (std::wstring (L"ADTPro-2.1.0\\disks"), labels[1], L"whatever the case of the name");
        Assert::AreEqual (std::wstring (L"Games"),               labels[2], L"A name no other folder has stands alone");
        Assert::AreEqual (std::wstring (L"C:\\"),                labels[3], L"A drive's root is its path");
        Assert::AreEqual (std::wstring (L"X\\Same\\Art"),        labels[4], L"Two folders above, where one is the same");
        Assert::AreEqual (std::wstring (L"Y\\Same\\Art"),        labels[5]);
        Assert::AreEqual (std::wstring (L"C:\\Music"),           labels[6], L"Folders that differ only by drive are their paths");
        Assert::AreEqual (std::wstring (L"D:\\Music"),           labels[7]);
    }


    static std::vector<LinkTreeEntry>  TwoLinks()
    {
        LinkTreeEntry  replying;
        LinkTreeEntry  silent;

        replying.name     = L"Apple II (COM3)";
        replying.replying = true;
        replying.drives   = { { 6, 1, false, L"DOS 3.3 volume 254" }, { 6, 2, true, L"" } };

        silent.name   = L"Apple II (Casso)";
        silent.status = L"Not connected: Casso is not running on port 6502";

        return { replying, silent };
    }



    TEST_METHOD (Links_FollowThisPc_AsRoots_AfterCassoLink)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  roots;

        model.SetLinks (TwoLinks());
        model.GetRoots (roots);

        Assert::AreEqual ((size_t) 4, roots.size());
        Assert::IsTrue   (roots[0].kind == TreeNode::Kind::CassoLinkRoot);
        Assert::AreEqual (std::wstring (L"top:cassolink:"), roots[0].id);
        Assert::IsTrue   (roots[0].location == Location::MakeRoot (TreeModel::kCassoLinkRootId), L"both CassoLink nodes open the same list");
        Assert::IsTrue   (roots[2].kind == TreeNode::Kind::ThisPcRoot);
        Assert::IsTrue   (roots[2].dividerAbove);
        Assert::IsTrue   (roots[3].kind == TreeNode::Kind::CassoLinkRoot);
        Assert::AreEqual (std::wstring (TreeModel::kCassoLinkRootId), roots[3].id);
    }



    //  An ADTPro server lists the folder it shares under its root.
    TEST_METHOD (AnAdtProServer_ListsItsFolder)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        LinkTreeEntry          server;

        server.name   = L"ADTPro server on COM3";
        server.folder = L"C:\\Disks\\ADTPro";

        model.SetLinks ({ server });
        AssertSucceeded (model.GetChildren (TreeModel::MakeLinkId (server.name), nodes));

        Assert::AreEqual ((size_t) 1, nodes.size());
        Assert::AreEqual (std::wstring (L"adtpro:C:\\Disks\\ADTPro"), nodes[0].id, L"its id ends in its path");
        Assert::AreEqual (std::wstring (L"ADTPro"), nodes[0].label);
        Assert::IsTrue   (nodes[0].location == Location::MakeHostFolder (L"C:\\Disks\\ADTPro"));
    }


    //  A linked Sider is one node, its whole drive, with its partitions under
    //  it. Its tip has its slot, and its label its size.
    TEST_METHOD (ALinkedSider_IsOneNode_WithItsPartitionsUnderIt)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        std::vector<TreeNode>  partitions;
        LinkTreeEntry          apple;
        LinkTreeEntry::Drive   whole;
        LinkTreeEntry::Drive   dos;
        LinkTreeEntry::Drive   prodos;

        whole.slot          = 7;
        whole.drive         = 3;
        whole.isBlockDevice = true;
        whole.isWholeDrive  = true;
        whole.blocks        = 40960;
        whole.device        = L"Sider";

        dos              = whole;
        dos.drive        = 4;
        dos.partition    = 1;
        dos.blocks       = 280;
        dos.device       = L"Partition 1: DOS 3.3 volume 254 (140 KB)";

        prodos           = whole;
        prodos.drive     = 5;
        prodos.partition = 2;
        prodos.blocks    = 4880;
        prodos.volume    = L"/HARD1";
        prodos.device    = L"Partition 2: HARD1 (2.4 MB)";

        apple.name     = L"Apple //e";
        apple.replying = true;
        apple.drives   = { { 6, 1, false, L"DOS 3.3 volume 254" }, whole, dos, prodos };

        model.SetLinks ({ apple });
        AssertSucceeded (model.GetChildren (TreeModel::MakeLinkId (apple.name), nodes));

        Assert::AreEqual ((size_t) 2, nodes.size(), L"the floppy drive and the Sider, once");
        Assert::AreEqual (std::wstring (L"Sider (20 MB) S7"), nodes[1].label);
        Assert::IsTrue   (nodes[1].canExpand, L"the Sider expands to its partitions");
        Assert::AreEqual (std::wstring (L"Slot 7, Sider"), TreeModel::GetLinkDriveTip (whole));

        AssertSucceeded (model.GetChildren (nodes[1].id, partitions));

        Assert::AreEqual ((size_t) 2, partitions.size());
        Assert::AreEqual (std::wstring (L"Partition 1: DOS 3.3 volume 254 (140 KB)"), partitions[0].label);
        Assert::AreEqual (std::wstring (L"Partition 2: HARD1 (2.4 MB)"),              partitions[1].label, L"the label without the catalog's volume again");
        Assert::AreEqual (TreeModel::MakeLinkDriveId (apple.name, 7, 5),               partitions[1].id);
        Assert::IsTrue   (partitions[1].location == Location::MakeAppleDrive (partitions[1].id, std::string()));
        Assert::AreEqual (std::wstring (L"Slot 7, Sider partition 2"), TreeModel::GetLinkDriveTip (prodos));
    }


    //  CassoLink lists where every connection's Full Send sessions write, with no Apple
    //  connected, once the folder exists.
    TEST_METHOD (CassoLink_ListsTheFullSendFolder_OnceItExists)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        LinkTreeEntry          apple;

        apple.name = L"Apple //c";

        model.SetLinks ({ apple });
        model.SetFullSendFolder (L"C:\\Box");
        AssertSucceeded (model.GetChildren (TreeModel::kCassoLinkRootId, nodes));
        Assert::AreEqual ((size_t) 3, nodes.size(), L"the connection, Drive Test, and the row that adds one");

        AssertSucceeded (fs.WriteAllText (L"C:\\Box\\0001.dsk", "x"));

        model.SetFullSendFolder (L"C:\\Box");
        AssertSucceeded (model.GetChildren (TreeModel::kCassoLinkRootId, nodes));

        Assert::AreEqual ((size_t) 4, nodes.size());
        Assert::AreEqual (std::wstring (L"Full Send"), nodes[2].label);
        Assert::IsTrue   (nodes[2].location == Location::MakeHostFolder (L"C:\\Box"));
        Assert::IsTrue   (nodes[3].kind == TreeNode::Kind::AddLink);
    }


    //  Drive Test follows the connections, and is there with none.
    TEST_METHOD (CassoLink_ListsDriveTest_WithAndWithoutAConnection)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        std::vector<TreeNode>  children;



        AssertSucceeded (model.GetChildren (TreeModel::kCassoLinkRootId, nodes));

        Assert::AreEqual ((size_t) 2, nodes.size(), L"Drive Test and the row that adds a connection");
        Assert::IsTrue   (nodes[0].kind == TreeNode::Kind::DriveTest);
        Assert::AreEqual (std::wstring (L"Drive Test"), nodes[0].label);
        Assert::IsTrue   (nodes[0].location == Location::MakeRoot (TreeModel::kDriveTestId));
        Assert::IsFalse  (nodes[0].canExpand);

        AssertSucceeded (model.GetChildren (nodes[0].id, children));
        Assert::IsTrue (children.empty());

        model.SetLinks (TwoLinks());
        AssertSucceeded (model.GetChildren (TreeModel::kLinkCopyTag + std::wstring (TreeModel::kCassoLinkRootId), nodes));

        Assert::AreEqual ((size_t) 4, nodes.size());
        Assert::IsTrue   (nodes[2].kind == TreeNode::Kind::DriveTest, L"after the two connections");
        Assert::AreEqual (std::wstring (L"top:drivetest:"), nodes[2].id);
        Assert::IsTrue   (nodes[2].location == Location::MakeRoot (TreeModel::kDriveTestId), L"both copies open the same page");
    }



    //  "Sample disks" after the stock and demo disks, as a host folder, once
    //  the folder exists (FR-026).
    TEST_METHOD (Casso_ListsTheSampleDisksFolder_OnceItExists)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;



        model.SetStockDisksShown   (true);
        model.SetDemoDisksShown    (true);
        model.SetSampleDisksFolder (L"C:\\Casso\\Samples");
        AssertSucceeded (model.GetChildren (TreeModel::kCassoRootId, nodes));
        Assert::IsFalse (std::ranges::any_of (nodes, [] (const TreeNode & node) { return node.label == L"Sample disks"; }));

        AssertSucceeded (fs.WriteAllText (L"C:\\Casso\\Samples\\Samples.zip", "x"));

        model.SetSampleDisksFolder (L"C:\\Casso\\Samples");
        AssertSucceeded (model.GetChildren (TreeModel::kCassoRootId, nodes));

        Assert::IsTrue (nodes.size() >= 3);
        Assert::AreEqual (std::wstring (L"Sample disks"), nodes[2].label);
        Assert::IsTrue   (nodes[2].kind == TreeNode::Kind::HostFolder);
        Assert::IsTrue   (nodes[2].location == Location::MakeHostFolder (L"C:\\Casso\\Samples"));
    }

    TEST_METHOD (ATransfer_MarksTheConnectionAndItsReceivingFolder)
    {
        InMemoryFileSystem         fs;
        HostFolderReader           hostFolders;
        TreeModel                  model (fs, hostFolders);
        LinkTreeEntry              apple;
        LinkTreeEntry              server;
        std::vector<TreeNode>      roots;
        std::vector<TreeNode>      shared;

        AssertSucceeded (fs.WriteAllText (L"C:\\Box\\0001.dsk", "x"));
        AssertSucceeded (fs.WriteAllText (L"C:\\Disks\\ADTPro\\in.dsk", "x"));

        apple.name         = L"Apple //c";
        apple.replying     = true;
        apple.transferring = true;
        apple.fullSending  = true;
        server.name        = L"ADTPro server";
        server.folder      = L"C:\\Disks\\ADTPro";
        server.transferring = true;

        model.SetLinks ({ apple, server });
        model.SetFullSendFolder (L"C:\\Box");
        model.SetUnseenFiles (L"C:\\Box", 3);
        model.SetUnseenFiles (L"C:\\Disks\\ADTPro", 2);

        AssertSucceeded (model.GetChildren (TreeModel::kCassoLinkRootId, roots));
        AssertSucceeded (model.GetChildren (TreeModel::MakeLinkId (L"ADTPro server"), shared));

        auto  sent = std::find_if (roots.begin(), roots.end(), [] (const TreeNode & node) { return node.label == L"Full Send"; });

        Assert::IsTrue (roots[0].transferring);
        Assert::IsTrue (sent != roots.end());
        Assert::IsTrue (sent->transferring);
        Assert::AreEqual (3, sent->unseen);
        Assert::IsTrue (shared[0].transferring);
        Assert::AreEqual (2, shared[0].unseen);
    }

    TEST_METHOD (IsReceivedFile_LeavesOutTheFilesATransferDoesNotDeliver)
    {
        Assert::IsTrue  (TreeModel::IsReceivedFile (L"0001 GAMES.dsk"));
        Assert::IsTrue  (TreeModel::IsReceivedFile (L"FROM APPLE.PO"));
        Assert::IsFalse (TreeModel::IsReceivedFile (L"manifest.fullsend"));
        Assert::IsFalse (TreeModel::IsReceivedFile (L"full-send.csv"));
        Assert::IsFalse (TreeModel::IsReceivedFile (L"0001 GAMES.dsk.unreadable.txt"));
        Assert::IsFalse (TreeModel::IsReceivedFile (L"README.md"));
    }

    TEST_METHOD (IsLinkFolder_MatchesTheFullSendFolderAndAnAdtProServersFolder)
    {
        InMemoryFileSystem  fs;
        HostFolderReader    hostFolders;
        TreeModel           model (fs, hostFolders);
        LinkTreeEntry       server;

        server.name   = L"ADTPro server on COM3";
        server.folder = L"C:\\Disks\\ADTPro";

        model.SetLinks ({ server });
        model.SetFullSendFolder (L"C:\\Box");

        Assert::IsTrue  (model.IsLinkFolder (L"c:\\box"));
        Assert::IsTrue  (model.IsLinkFolder (L"C:\\Disks\\ADTPro"));
        Assert::IsFalse (model.IsLinkFolder (L"C:\\Disks"));
    }

    TEST_METHOD (AConnection_DoesNotListTheFullSendFolder)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  nodes;
        LinkTreeEntry          apple;

        AssertSucceeded (fs.WriteAllText (L"C:\\Box\\0001.dsk", "x"));

        apple.name     = L"Apple //c";
        apple.replying = true;

        model.SetLinks ({ apple });
        model.SetFullSendFolder (L"C:\\Box");
        AssertSucceeded (model.GetChildren (TreeModel::MakeLinkId (apple.name), nodes));

        Assert::IsTrue (nodes.empty());
    }


    TEST_METHOD (CassoLink_ListsEveryLink_UnderIdsOfItsOwn)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  links;

        model.SetLinks (TwoLinks());
        AssertSucceeded (model.GetChildren (TreeModel::kCassoLinkRootId, links));

        Assert::AreEqual ((size_t) 4, links.size(), L"the links, Drive Test, then Add a CassoLink connection");
        Assert::IsTrue   (links[0].kind == TreeNode::Kind::CassoLinkConnection);
        Assert::AreEqual (std::wstring (L"link:Apple II (COM3)"), links[0].id);
        Assert::IsTrue   (links[0].location == Location::MakeRoot (L"link:Apple II (COM3)"));
        Assert::AreEqual (std::wstring (L"Apple II (Casso)"), links[1].label);

        AssertSucceeded (model.GetChildren (TreeModel::kLinkCopyTag + std::wstring (TreeModel::kCassoLinkRootId), links));

        Assert::AreEqual ((size_t) 4, links.size());
        Assert::AreEqual (std::wstring (L"top:link:Apple II (COM3)"), links[0].id);
        Assert::IsTrue   (links[0].location == Location::MakeRoot (L"link:Apple II (COM3)"), L"both copies open the same link");
        Assert::AreEqual (std::wstring (L"Apple II (Casso)"), links[1].label);
    }



    TEST_METHOD (LinkCopies_ListTheSameDrives_UnderTheirOwnIds)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  drives;
        std::wstring           name;
        int                    slot  = 0;
        int                    drive = 0;

        model.SetLinks (TwoLinks());
        AssertSucceeded (model.GetChildren (L"top:link:Apple II (COM3)", drives));

        Assert::AreEqual ((size_t) 2, drives.size());
        Assert::AreEqual (std::wstring (L"top:link:Apple II (COM3)|6,1"), drives[0].id);
        Assert::IsTrue   (drives[0].location == Location::MakeAppleDrive (L"link:Apple II (COM3)|6,1", std::string()));
        Assert::IsTrue   (TreeModel::TryParseLinkId (drives[0].id, name, slot, drive));
        Assert::AreEqual (std::wstring (L"Apple II (COM3)"), name);
        Assert::AreEqual (6, slot);
        Assert::AreEqual (1, drive);
    }



    TEST_METHOD (Links_ListTheirDrives_WithSlotDriveAndVolume)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  drives;

        model.SetLinks (TwoLinks());
        AssertSucceeded (model.GetChildren (L"link:Apple II (COM3)", drives));

        Assert::AreEqual ((size_t) 2, drives.size());
        Assert::IsTrue   (drives[0].kind == TreeNode::Kind::AppleDrive);
        Assert::AreEqual (std::wstring (L"5.25 drive (140K) S6,D1: DOS 3.3 volume 254"), drives[0].label);
        Assert::AreEqual (std::wstring (L"link:Apple II (COM3)|6,1"), drives[0].id);
        Assert::IsTrue   (drives[0].location == Location::MakeAppleDrive (L"link:Apple II (COM3)|6,1", std::string()));
        Assert::AreEqual (std::wstring (L"5.25 drive (140K) S6,D2 (no disk or unformatted)"), drives[1].label);
        Assert::IsFalse  (drives[1].missing, L"a drive with no readable disk can be formatted, so it is not dimmed");
    }




    //  A linked Apple's drives are listed in the Apple's order: by slot, then
    //  by drive or unit, whatever order the link found them in.
    TEST_METHOD (Links_ListTheirDrives_InTheApplesOrder)
    {
        InMemoryFileSystem          fs;
        HostFolderReader            hostFolders;
        TreeModel                   model (fs, hostFolders);
        std::vector<LinkTreeEntry>  links = TwoLinks();
        std::vector<TreeNode>       drives;
        LinkTreeEntry::Drive        unit;

        unit.isBlockDevice = true;
        unit.slot          = 5;
        unit.blocks        = 1600;

        for (int number : { 3, 1, 2 })
        {
            unit.unit  = number;
            unit.drive = 2 + number;
            links[0].drives.push_back (unit);
        }

        model.SetLinks (links);
        AssertSucceeded (model.GetChildren (L"link:Apple II (COM3)", drives));

        Assert::AreEqual ((size_t) 5, drives.size());
        Assert::AreEqual (std::wstring (L"Disk (800K) S5,D1"),       drives[0].label);
        Assert::AreEqual (std::wstring (L"Disk (800K) S5,D2"),       drives[1].label);
        Assert::AreEqual (std::wstring (L"Disk (800K) S5, Unit 3"),  drives[2].label);
        Assert::IsTrue   (drives[3].label.starts_with (L"5.25 drive (140K) S6,D1"));
    }




    TEST_METHOD (ADriveWithA13SectorDisk_IsLabeledSo)
    {
        LinkTreeEntry::Drive  drive;

        drive.drive          = 2;
        drive.thirteenSector = true;

        Assert::AreEqual (std::wstring (L"5.25 drive (140K) S6,D2 (13-sector disk)"), TreeModel::GetLinkDriveLabel (drive));
    }




    //  A block device is labeled with its type, its size and where DOS and
    //  BASIC.SYSTEM find it. A slot's third unit has no S,D.
    TEST_METHOD (ABlockDevice_IsLabeledWithItsTypeSizeAndPlace)
    {
        LinkTreeEntry::Drive  drive;

        drive.isBlockDevice = true;
        drive.isSmartPort   = true;
        drive.slot          = 5;
        drive.unit          = 1;
        drive.blocks        = 1600;
        drive.kind          = 0x01;
        drive.device        = L"UNIDISK 3.5";
        drive.volume        = L"/CASSOLINK";

        Assert::AreEqual (std::wstring (L"UniDisk 3.5 (800K) S5,D1: /CASSOLINK"), TreeModel::GetLinkDriveLabel (drive));
        Assert::AreEqual (std::wstring (L"Slot 5, SmartPort unit 1"),          TreeModel::GetLinkDriveTip (drive));

        drive.device = L"DISK 3.5";
        drive.unit   = 3;
        drive.volume.clear();
        Assert::AreEqual (std::wstring (L"Apple 3.5 (800K) S5, Unit 3"), TreeModel::GetLinkDriveLabel (drive));

        drive.isSmartPort = false;
        drive.kind        = 0xFF;
        drive.device.clear();
        drive.slot        = 7;
        drive.unit        = 2;
        drive.blocks      = 280;
        Assert::AreEqual (std::wstring (L"5.25 drive (140K) S7,D2"), TreeModel::GetLinkDriveLabel (drive));
        Assert::AreEqual (std::wstring (L"Slot 7, ProDOS drive 2"),   TreeModel::GetLinkDriveTip (drive));

        drive.isSmartPort = true;
        drive.kind        = 0x02;
        drive.device      = L"PROFILE";
        drive.unit        = 1;
        drive.blocks      = 9728;
        Assert::AreEqual (std::wstring (L"ProFile (5 MB) S7,D1"), TreeModel::GetLinkDriveLabel (drive));

        drive.isInternal = true;
        drive.kind       = 0x01;
        drive.device     = L"DISK 3.5";
        drive.blocks     = 1600;
        Assert::AreEqual (std::wstring (L"Internal Apple 3.5 (800K) S7,D1"), TreeModel::GetLinkDriveLabel (drive));
    }



    TEST_METHOD (Links_WithNoAppleReplying_HaveNoChildren_AndTheirStateIsForTheList)
    {
        InMemoryFileSystem     fs;
        HostFolderReader       hostFolders;
        TreeModel              model (fs, hostFolders);
        std::vector<TreeNode>  children;
        std::wstring           status;

        model.SetLinks (TwoLinks());
        AssertSucceeded (model.GetChildren (L"link:Apple II (Casso)", children));

        Assert::IsTrue (children.empty(), L"no row under a machine that is not connected");
        Assert::IsTrue (model.GetLinkStatus (L"Apple II (Casso)", status));
        Assert::AreEqual (std::wstring (L"Not connected: Casso is not running on port 6502"), status);
    }



    TEST_METHOD (Links_SetAgain_ListTheirDrivesAgain)
    {
        InMemoryFileSystem          fs;
        HostFolderReader            hostFolders;
        TreeModel                   model (fs, hostFolders);
        std::vector<TreeNode>       children;
        std::vector<LinkTreeEntry>  links = TwoLinks();

        model.SetLinks (links);
        AssertSucceeded (model.GetChildren (L"link:Apple II (Casso)", children));

        links[1].replying = true;
        links[1].drives   = { { 6, 1, false, L"LINKED" } };
        model.SetLinks (links);
        AssertSucceeded (model.GetChildren (L"link:Apple II (Casso)", children));

        Assert::AreEqual ((size_t) 1, children.size());
        Assert::AreEqual (std::wstring (L"5.25 drive (140K) S6,D1: LINKED"), children[0].label);
    }



    TEST_METHOD (LinkIds_RoundTrip)
    {
        std::wstring  name;
        int           slot  = 0;
        int           drive = 0;

        Assert::IsTrue   (TreeModel::TryParseLinkId (TreeModel::MakeLinkDriveId (L"Apple", 6, 2), name, slot, drive));
        Assert::AreEqual (std::wstring (L"Apple"), name);
        Assert::AreEqual (6, slot);
        Assert::AreEqual (2, drive);

        Assert::IsTrue   (TreeModel::TryParseLinkId (TreeModel::MakeLinkId (L"Apple"), name, slot, drive));
        Assert::AreEqual (0, drive, L"a root has no drive");

        Assert::IsFalse  (TreeModel::TryParseLinkId (L"link:Apple|9,1", name, slot, drive));
        Assert::IsFalse  (TreeModel::TryParseLinkId (L"link:Apple|6,0", name, slot, drive));
        Assert::IsFalse  (TreeModel::TryParseLinkId (L"pc:C:\\", name, slot, drive));
    }



    //  A 3.5-inch drive is numbered from CassoLinkBlockDevices::kFirstDrive.
    TEST_METHOD (LinkIds_RoundTrip_ForA35InchDrive)
    {
        std::wstring  name;
        int           slot  = 0;
        int           drive = 0;



        Assert::IsTrue   (TreeModel::TryParseLinkId (TreeModel::MakeLinkDriveId (L"Apple", 5, CassoLinkBlockDevices::kFirstDrive + 1), name, slot, drive));
        Assert::AreEqual (5, slot);
        Assert::AreEqual (CassoLinkBlockDevices::kFirstDrive + 1, drive);
    }



    TEST_METHOD (IsUnderCasso_TakesItsFoldersImagesAndDirectories)
    {
        Assert::IsTrue  (TreeModel::IsUnderCasso (TreeModel::MakeFolderId    (true, L"C:\\Disks")));
        Assert::IsTrue  (TreeModel::IsUnderCasso (TreeModel::MakeImageId     (true, L"C:\\Disks\\a.po")));
        Assert::IsTrue  (TreeModel::IsUnderCasso (TreeModel::MakeDirectoryId (true, L"C:\\Disks\\a.po", "MP")), L"A directory inside an image");
        Assert::IsFalse (TreeModel::IsUnderCasso (TreeModel::kCassoRootId), L"but not the Casso node itself");
        Assert::IsFalse (TreeModel::IsUnderCasso (TreeModel::MakeImageId     (false, L"C:\\Disks\\a.po")), L"nor This PC's");
        Assert::IsFalse (TreeModel::IsUnderCasso (TreeModel::MakeDirectoryId (false, L"C:\\Disks\\a.po", "MP")));
    }
};
