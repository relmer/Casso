#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../CassoLink/FakeApple.h"
#include "../CassoLink/InMemoryCassoLinkFolder.h"
#include "BrowserPartsFixture.h"
#include "CassoExplorer/Browser/BrowserArchives.h"
#include "CassoExplorer/Browser/BrowserHostInterfaces.h"
#include "CassoExplorer/Browser/BrowserLoader.h"
#include "CassoExplorer/Browser/BrowserSelection.h"
#include "CassoExplorer/Browser/IBrowserSelectionSource.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoaderLinkDriveTests
//
//  A linked Apple's drives from the tree to the list: each drive node the
//  tree has for a connection over FakeApple is loaded by
//  BrowserLoader::LoadAppleDrive, and its catalog is listed. The drives are a
//  Disk II drive with a DOS 3.3 disk and a block device with a ProDOS volume.
//  Each test goes through the tree's drive ids, the loader's parsing of them,
//  and the session's drive numbers.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BrowserLoaderLinkDriveTests)
{
public:

    class FakeLoaderHost : public IBrowserLoaderHost
    {
    public:
        HRESULT  Refresh            ()                       override { return S_OK; }
        void     QueueVolumeFacts   (const std::wstring &)   override {}
        void     NavigateToLocation (const Location &)       override {}
    };

    class FakeSelectionSource : public IBrowserSelectionSource
    {
    public:
        Location               GetLocation                  () const                       override { return Location(); }
        bool                   IsHomeLocation               () const                       override { return false; }
        bool                   IsImageLocation              () const                       override { return false; }
        bool                   IsVolumeLocation             () const                       override { return true; }
        const VolumeListing  & GetListing                   () const                       override { return listing; }
        bool                   TryGetSelectedCassoLinkPaths (std::vector<std::wstring> &) const override { return false; }
        void                   UpdatePreviewAndStatus       ()                             override {}

        VolumeListing  listing;
    };

    struct Rig
    {
        FakeApple                              apple;
        FakeAppleFactory                       factory   { apple };
        InMemoryCassoLinkFolder                folder;
        FakeDiskFileIo                         linkIo;
        std::unique_ptr<CassoLinkConnections>  links;
        BrowserPartsFixture                    fixture;
        FakeSelectionSource                    source;
        FakeLoaderHost                         host;
        BrowserSelection                       selection { fixture.model, fixture.list.rows, fixture.list.selectedRows, source };
        BrowserArchives                        archives  { fixture.parts, selection };
        BrowserLoader                          loader    { fixture.parts, archives, host };

        //  A DOS 3.3 disk in drive 1, an empty drive 2, and an 800K ProDOS
        //  volume as the block device.
        Rig()
        {
            std::vector<Byte>  disk   (NibbleFormat::kImageByteSize, 0);
            std::vector<Byte>  volume (1600 * 512, 0);
            CassoLinkSettings  settings;



            AssertSucceeded (Dos33Skeleton::Write (disk, 200));
            AssertSucceeded (ProDosSkeleton::Write (volume, "BIGDISK"));

            apple.drives[0] = disk;
            apple.drives[1] = std::vector<Byte> (NibbleFormat::kImageByteSize, 0);
            apple.blockDisk = volume;

            settings.name      = "Test";
            settings.transport = LinkTransport::Emulated;
            settings.address   = "127.0.0.1:6502";

            links = std::make_unique<CassoLinkConnections> (factory, folder, linkIo);
            links->SetLinks ({ settings });
            fixture.sources.links = links.get();
        }

        ~Rig()
        {
            links.reset();
        }

        //  The tree's drive nodes for the connection once every drive is
        //  read, block device included.
        std::vector<TreeNode>  WaitForDriveNodes()
        {
            std::vector<LinkTreeEntry>  entries;
            std::vector<TreeNode>       nodes;
            auto                        until = std::chrono::steady_clock::now() + std::chrono::seconds (20);



            AssertSucceeded (links->Start ("Test"));

            do
            {
                links->ProbeDrives();
                entries = links->BuildTreeEntries();
                std::this_thread::yield();
            }
            while ((entries[0].drives.size() < 3 || entries[0].drives.back().volume.empty()) && std::chrono::steady_clock::now() < until);

            fixture.tree.SetLinks (entries);
            AssertSucceeded (fixture.tree.GetChildren (TreeModel::MakeLinkId (L"Test"), nodes));

            return nodes;
        }

        //  LoadAppleDrive repeated until the listing arrives or fails.
        HRESULT  Load (const Location & location)
        {
            HRESULT  hr    = S_OK;
            auto     until = std::chrono::steady_clock::now() + std::chrono::seconds (20);



            do
            {
                fixture.list = BrowserListState();
                hr           = loader.LoadAppleDrive (location);
                std::this_thread::yield();
            }
            while (fixture.list.listError == CassoExplorerBrowser::s_kWorkingText && std::chrono::steady_clock::now() < until);

            return hr;
        }
    };



    TEST_METHOD (EachLinkedDrivesNode_LoadsItsCatalog)
    {
        Rig                    rig;
        std::vector<TreeNode>  nodes = rig.WaitForDriveNodes();
        bool                   block = false;



        Assert::AreEqual ((size_t) 3, nodes.size(), L"two Disk II drives and the block device");

        for (const TreeNode & node : nodes)
        {
            LinkTreeEntry::Drive  drive;



            Assert::IsTrue (rig.fixture.tree.TryGetLinkDrive (node.id, drive), node.label.c_str());

            if (drive.drive == 2)
            {
                continue;   // an empty disk
            }

            AssertSucceeded (rig.Load (node.location));
            Assert::IsTrue  (rig.fixture.list.listError.empty(), (node.label + L": " + rig.fixture.list.listError).c_str());
            Assert::IsTrue  (rig.fixture.list.isAppleDrive, node.label.c_str());

            block = block || drive.isBlockDevice;
        }

        Assert::IsTrue (block, L"the block device's node was loaded");
    }



    //  A drive read again has the same node in the tree while it is read,
    //  so the tree's selection stays on it.
    TEST_METHOD (ADriveReadAgain_HasTheSameNode)
    {
        Rig                    rig;
        std::vector<TreeNode>  nodes = rig.WaitForDriveNodes();
        std::vector<TreeNode>  again;



        AssertSucceeded (rig.Load (nodes[0].location));

        rig.links->Invalidate ("Test", 1);
        rig.fixture.tree.SetLinks (rig.links->BuildTreeEntries());
        AssertSucceeded (rig.fixture.tree.GetChildren (TreeModel::MakeLinkId (L"Test"), again));

        Assert::IsTrue (std::any_of (again.begin(), again.end(), [&nodes] (const TreeNode & node) { return node.id == nodes[0].id; }));
    }



    //  A disk changed in a block device is listed when the drive is visited
    //  again, as a Disk II drive's is.
    TEST_METHOD (ABlockDeviceVisitedAgain_ListsItsNewDisk)
    {
        Rig                    rig;
        std::vector<TreeNode>  nodes  = rig.WaitForDriveNodes();
        std::vector<Byte>      volume (1600 * 512, 0);
        VolumeListing          listing;
        VolumeKind             kind   = VolumeKind::Unknown;
        HRESULT                result = S_OK;
        std::string            message;
        bool                   listed = false;
        auto                   until  = std::chrono::steady_clock::now() + std::chrono::seconds (20);



        Assert::AreEqual ((size_t) 3, nodes.size());
        AssertSucceeded  (ProDosSkeleton::Write (volume, "NEWDISK"));

        //  The first disk is read before it is changed.
        AssertSucceeded  (rig.Load (nodes[2].location));
        Assert::AreEqual (std::string ("BIGDISK"), rig.fixture.list.listing.volumeName);

        rig.apple.blockDisk = volume;
        rig.loader.RevisitLink (nodes[2].location);

        do
        {
            rig.links->ProbeDrives();
            listed = rig.links->TryGetListing ("Test", CassoLinkBlockDevices::kFirstDrive, std::string(), listing, kind, result, message);
            IGNORE_RETURN_VALUE (listed, true);
            std::this_thread::yield();
        }
        while (listing.volumeName != "NEWDISK" && std::chrono::steady_clock::now() < until);

        Assert::AreEqual (std::string ("NEWDISK"), listing.volumeName);
    }



    TEST_METHOD (ABlockDevicesNode_ListsItsVolume)
    {
        Rig                    rig;
        std::vector<TreeNode>  nodes = rig.WaitForDriveNodes();



        Assert::AreEqual ((size_t) 3, nodes.size());

        AssertSucceeded (rig.Load (nodes[2].location));
        Assert::AreEqual (std::string ("BIGDISK"), rig.fixture.list.listing.volumeName);
    }
};
