#include "Pch.h"
#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "DriveTestWalkAsserts.h"
#include "FakeDriveTestHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "../ThreadCpuTime.h"
#include "CassoExplorer/Model/FocusRing.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowPartsTests
//
//  The Casso Explorer window's creation, private messages and timers, run
//  through ExplorerWindowParts with no window: what the window sets up when
//  it opens, and where each of its messages goes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerWindowPartsTests)
{
public:

    using Rig = ExplorerWindowPartsRig;



    //  The walk of the page alone, and the window's walk across the tree, the Back
    //  button of the test, the Export report button, and the page.
    static void  AssertTabWalk (DriveTestPage & page, const wchar_t * state, bool mayHaveNoStops = false)
    {
        DriveTestWalkAsserts::AssertPageWalk (page, state, mayHaveNoStops);
        DriveTestWalkAsserts::AssertWindowWalk (page, true, true, state);
    }


    //  The drive test page for the rig's Apple, its drives read from Ready.
    static void  OpenDriveTest (Rig & rig, DriveTestPage & page)
    {
        bool  isReady = false;



        rig.apple.drives[0] = std::vector<Byte> (NibbleFormat::kImageByteSize, 0);
        rig.apple.drives[1] = std::vector<Byte> (NibbleFormat::kImageByteSize, 0);

        rig.Open();
        AssertSucceeded (rig.links->Start ("Test"));

        isReady = Rig::WaitFor (rig, [&rig] ()
        {
            CassoLinkSession  * session = rig.links->GetSession ("Test");

            return session != nullptr && session->GetDriveMap() != 0;
        });

        Assert::IsTrue (isReady, L"The Apple is connected");

        page.Create();
        page.Update (TreeModel::MakeLinkId (L"Test"), true);
        page.Layout (RECT { 0, 0, 900, 700 });
    }


    //  Tab moves the focus to the page's enabled button `label`, and Enter
    //  presses it.
    static void  ClickButton (DriveTestPage & page, const wchar_t * label)
    {
        DxuiKeyEvent  key;



        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_TAB;

        page.HandleFocusEntered (true);

        while (page.GetFocusedControl()->GetAccessibleName() != label)
        {
            Assert::IsTrue (page.HandleTabKey (key), std::format (L"Tab moves the focus to {}", label).c_str());
        }

        key.vk = VK_RETURN;
        Assert::IsTrue (page.HandleKey (key), std::format (L"Enter presses {}", label).c_str());
    }


    //  Waits until the link has no job queued or running, then runs the
    //  jobs' completions and refreshes the page, which takes the run's end.
    static void  AwaitEnd (Rig & rig, DriveTestPage & page)
    {
        auto  until = std::chrono::steady_clock::now() + std::chrono::seconds (20);



        while (!rig.links->GetPendingJobs().empty() && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }

        Assert::IsTrue (rig.links->GetPendingJobs().empty(), L"The test ends");

        rig.links->RunCompletions();
        page.Refresh();
    }


    //  In each state of the drive test page, Tab moves the focus to every control
    //  that is visible and enabled (FR-015), and the window's walk visits the
    //  tree, Back, Export report, and the page.
    TEST_METHOD (DriveTestPage_TabReachesEveryControl_WithNoTestRunning)
    {
        Rig                rig;
        FakeDriveTestHost  host;
        DriveTestPage      page (rig.parts->context, host);



        page.SetOnHelp ([] (const std::string &) {});
        OpenDriveTest (rig, page);

        for (DriveTestKind kind : { DriveTestKind::Speed, DriveTestKind::Verify, DriveTestKind::Stepper, DriveTestKind::Alignment, DriveTestKind::Capture })
        {
            page.ShowTest (kind);
            AssertTabWalk (page, DriveTestPage::GetTitle (kind).c_str());
        }

        //  Each format shows its field, so the walk has it.
        page.ShowTest          (DriveTestKind::Verify);
        page.SelectLeaveFormat (DriveTestKind::Verify, VerifyLeaveFormat::ProDos);
        AssertTabWalk (page, L"Read/write test, leaving a ProDOS disk");

        page.ShowTest          (DriveTestKind::Stepper);
        page.SelectLeaveFormat (DriveTestKind::Stepper, VerifyLeaveFormat::Dos33);
        AssertTabWalk (page, L"Stepper test, leaving a DOS 3.3 disk");
    }


    //  The page takes a run's end at its next refresh, so each walk straight
    //  after a button press is of the page with its test running.
    TEST_METHOD (DriveTestPage_TabReachesEveryControl_InASpeedTestAndAVerify)
    {
        Rig                rig;
        FakeDriveTestHost  host;
        DriveTestPage      page (rig.parts->context, host);



        OpenDriveTest (rig, page);

        page.ShowTest (DriveTestKind::Speed);
        ClickButton (page, L"Start");
        AssertTabWalk (page, L"The speed test running");
        ClickButton (page, L"Cancel");
        AwaitEnd (rig, page);
        AssertTabWalk (page, L"The speed test stopped");

        //  The verify's confirmation opens only after the disk check on the
        //  Apple, so no box opens when Start is pressed.
        rig.boxes->answer = IDOK;
        page.ShowTest (DriveTestKind::Verify);
        ClickButton (page, L"Start");
        Assert::AreEqual (size_t (0), rig.boxes->captions.size(), L"No box opens before the disk check");
        AssertTabWalk (page, L"The verify running");
        ClickButton (page, L"Stop");
        AwaitEnd (rig, page);
        AssertTabWalk (page, L"The verify stopped");
    }


    TEST_METHOD (DriveTestPage_TabReachesEveryControl_InAStepperTestAndACapture)
    {
        Rig                rig;
        FakeDriveTestHost  host;
        DriveTestPage      page (rig.parts->context, host);



        OpenDriveTest (rig, page);

        rig.boxes->answer = IDOK;

        page.ShowTest (DriveTestKind::Stepper);
        ClickButton (page, L"Start");
        Assert::AreEqual (size_t (0), rig.boxes->captions.size(), L"No box opens before the disk check");
        AssertTabWalk (page, L"The stepper test running");
        ClickButton (page, L"Stop");
        AwaitEnd (rig, page);
        AssertTabWalk (page, L"The stepper test stopped");

        page.ShowTest (DriveTestKind::Capture);
        ClickButton (page, L"Start");
        AssertTabWalk (page, L"The capture running", true);
        AwaitEnd (rig, page);
        AssertTabWalk (page, L"The capture ended");
    }



    //  Whether `items` has a command labeled `label`.
    static bool  HasCommand (const std::vector<DxuiPopupMenuItem> & items, const wchar_t * label)
    {
        return std::any_of (items.begin(), items.end(), [label] (const DxuiPopupMenuItem & item) { return item.command != nullptr && item.command->label == label; });
    }


    //  A connected Apple's menu, and each of its 5.25-inch drives' menus,
    //  in the tree and the list, have Drive test.
    TEST_METHOD (CassoLinkMenus_HaveDriveTest_ForTheConnectionAndItsDrives)
    {
        Rig                             rig;
        FakeDriveTestHost               host;
        DriveTestPage                   page (rig.parts->context, host);
        std::vector<DxuiPopupMenuItem>  connection;
        std::vector<DxuiPopupMenuItem>  drive;
        Location                        apple;
        Location                        disk;



        OpenDriveTest (rig, page);

        apple.kind = Location::Kind::Root;
        apple.path = TreeModel::MakeLinkId (L"Test");
        disk.kind  = Location::Kind::AppleDrive;
        disk.path  = TreeModel::MakeLinkDriveId (L"Test", 6, 1);

        rig.parts->cassoLinkManager.AddConnectionRows (connection, true, apple);
        rig.parts->cassoLinkManager.AddConnectionRows (drive,      true, disk);

        Assert::IsTrue (HasCommand (connection, L"Drive &test"), L"The connection's menu has Drive test");
        Assert::IsTrue (HasCommand (drive,      L"Drive &test"), L"The drive's menu has Drive test");
    }


    //  A connection that isn't live, and the CassoLink root, have Drive
    //  test, so the window opens with nothing connected.
    TEST_METHOD (CassoLinkMenus_HaveDriveTest_WithNothingConnected)
    {
        Rig                             rig;
        std::vector<DxuiPopupMenuItem>  connection;
        std::vector<DxuiPopupMenuItem>  root;
        Location                        apple;
        Location                        cassoLink;



        apple.kind     = Location::Kind::Root;
        apple.path     = TreeModel::MakeLinkId (L"Offline");
        cassoLink.kind = Location::Kind::Root;
        cassoLink.path = TreeModel::kCassoLinkRootId;

        rig.parts->cassoLinkManager.AddConnectionRows (connection, true, apple);
        rig.parts->cassoLinkManager.AddConnectionRows (root,       true, cassoLink);

        Assert::IsTrue (HasCommand (connection, L"Drive &test"), L"The connection's menu has Drive test");
        Assert::IsTrue (HasCommand (root,       L"Drive &test"), L"The CassoLink root's menu has Drive test");
    }


    //  ShowTest creates a page with only that test and focuses its first control,
    //  and ClearFocus takes the focus off every control.
    TEST_METHOD (DriveTestPage_ShowTest_HasOnlyThatTest)
    {
        Rig                rig;
        FakeDriveTestHost  host;
        DriveTestPage      page (rig.parts->context, host);



        OpenDriveTest (rig, page);

        page.SelectDrive (1);
        page.ShowTest    (DriveTestKind::Speed);

        Assert::IsTrue   (page.GetKind() == DriveTestKind::Speed);
        Assert::IsTrue   (page.GetFocusedControl() == page.GetActionButton(), L"the speed test has no settings, so Start is the first stop");
        Assert::AreEqual (std::wstring (L"Start"), page.GetActionButton()->GetAccessibleName());

        page.ShowTest (DriveTestKind::Verify);
        Assert::IsFalse (page.GetFocusedControl() == page.GetActionButton(), L"the verify's settings are before Start");

        page.ClearFocus();
        Assert::IsNull (page.GetFocusedControl());
    }



    TEST_METHOD (StatusZoom_IsHiddenWithNoPreview)
    {
        Rig  rig;



        rig.Open();

        Assert::IsFalse (rig.parts->statusBar.IsZoomVisible());
    }



    TEST_METHOD (StatusZoom_IsShownOnlyForAPreviewThatZooms)
    {
        Rig                rig;
        std::vector<Byte>  variables = BuildVariablesFile();
        std::string        note      = "HELLO\r";
        RECT               box       = {};
        POINT              point     = {};



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Drop\\NOTE#040000", note));
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Drop\\SAVED#FD95AE", std::string (variables.begin(), variables.end())));
        rig.io.files["C:\\Drop\\NOTE#040000"]   = std::vector<Byte> (note.begin(), note.end());
        rig.io.stamps["C:\\Drop\\NOTE#040000"]  = FileStamp { note.size(), 100 };
        rig.io.files["C:\\Drop\\SAVED#FD95AE"]  = variables;
        rig.io.stamps["C:\\Drop\\SAVED#FD95AE"] = FileStamp { variables.size(), 100 };
        rig.Open();

        for (const char * source : { "C:\\Drop\\NOTE#040000", "C:\\Drop\\SAVED#FD95AE" })
        {
            Assert::IsTrue (rig.browser.GetOperations().Put ("C:\\Disks\\prodos.po", source, std::string(), std::string(), false, 0,
                                                             DiskOperations::Encoding::Verbatim).Succeeded());
        }

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"NOTE"));
        rig.parts->preview.FillPreview();
        rig.parts->layout.RecomputeLayout();
        Assert::IsTrue (rig.parts->statusBar.IsZoomVisible(), L"A text preview zooms");

        box   = rig.parts->statusBar.GetZoomButton();
        point = { (box.left + box.right) / 2, (box.top + box.bottom) / 2 };
        Assert::IsTrue (rig.parts->input.GetCursorForPoint (point) == IDC_ARROW, L"The zoom has the arrow");

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"SAVED"));
        rig.parts->preview.FillPreview();
        Assert::IsFalse (rig.parts->statusBar.IsZoomVisible(), L"A list of variables does not zoom");
    }



    TEST_METHOD (Open_ListsTheSavedConnectionsAsRoots)
    {
        Rig  rig;



        rig.Open();

        Assert::AreEqual ((size_t) 1, rig.browser.GetTreeModel().GetLinks().size());
        Assert::AreEqual (std::wstring (L"Test"), rig.browser.GetTreeModel().GetLinks()[0].name);
    }



    TEST_METHOD (Open_TakesTheTypedPathsFromThePrefs)
    {
        Rig  rig;



        rig.Open();

        Assert::IsTrue (rig.browser.GetNavigator().GetTypedPaths().GetEntries() == rig.prefs.typedPaths);
    }



    TEST_METHOD (Open_StartsTheServicesWithTheWindowsMessages)
    {
        Rig  rig;



        rig.Open();

        Assert::AreEqual ((UINT) AppMessage::ExplorerRecycleBin, rig.verbs->recycleBinMessage);
        Assert::AreEqual ((UINT) AppMessage::ExplorerInfoTip,    rig.tips->startMessage);
        Assert::IsTrue   (rig.icons->sizePx > 0);
    }



    //  A card reader with a card Windows can't read, counting each query of
    //  its volumes, since each such query reads the card.
    struct CountingCardHost : public IPhysicalCardHost
    {
        int  volumeQueries = 0;

        HRESULT ListDrives (std::vector<PhysicalDrive> & outDrives) override
        {
            PhysicalDrive  drive;

            drive.number    = 5;
            drive.bytes     = 2'048'094'720;
            drive.bus       = "USB";
            drive.removable = true;
            outDrives       = { drive };

            return S_OK;
        }

        HRESULT HasUnmountedPartition (int, bool & outHasUnmounted) override             { volumeQueries++; outHasUnmounted = true; return S_OK; }
        HRESULT ListVolumes           (int, std::vector<WindowsVolume> & outVolumes) override { volumeQueries++; outVolumes.clear(); return S_OK; }
        HRESULT FindVolumeDrive       (const std::wstring &, int &) override                { return E_NOTIMPL; }
        HRESULT InitializeDrive       (int, HWND, uint64_t, const WriteProgress &) override { return E_NOTIMPL; }
        HRESULT FormatFirstPartition  (int, const WriteProgress &, bool &) override         { return E_NOTIMPL; }
        bool    IsBrokerRunning       () override                                           { return false; }
        HRESULT OpenDrive             (int, HWND, PhysicalDrive &, std::unique_ptr<IBlockStore> &) override { return E_NOTIMPL; }
    };


    TEST_METHOD (DrivePoll_AsksAboutTheCardsVolumesOnlyAfterADeviceChange)
    {
        Rig               rig;
        CountingCardHost  host;
        PhysicalCards     cards (host);



        rig.app.cards = &cards;
        rig.Open();

        //  Until the media check's first pass ends, every drive counts as
        //  having media. A drive found empty then changes the media mask and
        //  lists the cards, so the polls start after that pass.
        for (int wait = 0; wait < 500 && !rig.parts->folderSync.HasCheckedMedia(); wait++)
        {
            Sleep (10);
        }

        Assert::IsTrue (rig.parts->folderSync.HasCheckedMedia(), L"the media check's first pass ends");

        rig.parts->folderSync.PollDrives();
        host.volumeQueries = 0;

        for (int tick = 0; tick < 5; tick++)
        {
            rig.parts->folderSync.PollDrives();
        }

        Assert::AreEqual (0, host.volumeQueries, L"a poll with the same drive letters doesn't query the card");

        rig.parts->folderSync.HandleDeviceTimer ((UINT_PTR) AppTimerId::ExplorerDeviceSoon);
        Assert::IsTrue (host.volumeQueries > 0, L"a device attached or removed lists the cards again");
    }


    TEST_METHOD (Open_ListsACardAlreadyInTheReader)
    {
        Rig               rig;
        CountingCardHost  host;
        PhysicalCards     cards (host);



        rig.app.cards = &cards;
        rig.Open();

        Assert::IsTrue (host.volumeQueries > 0, L"a card in the reader when the window opens is listed");
    }


    TEST_METHOD (Open_StartsTheFolderWatch)
    {
        Rig  rig;



        rig.Open();

        Assert::IsTrue (rig.parts->folderSync.IsWatching());
    }



    TEST_METHOD (TreeReveal_KeepsADirectoryInsideAnImageHighlighted)
    {
        Rig             rig;
        std::wstring    image    = L"C:\\Disks\\prodos.po";
        std::wstring    folderId = TreeModel::MakeDirectoryId (true, image, "SUBDIR");
        DxuiTreeView  * tree     = nullptr;



        rig.Seed ("CassoExplorer/prodos.po", image.c_str());
        rig.Open();
        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();
        rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks"));
        rig.parts->treePane.ExpandNode (TreeModel::MakeImageId (true, image));

        tree = static_cast<DxuiTreeView *> (rig.parts->treePane.GetControl());
        Assert::IsTrue (tree->FindRowById (folderId) >= 0, L"the image's directory is in the tree");

        AssertSucceeded (rig.browser.SelectTreeNode (folderId));
        tree->HighlightRow (tree->FindRowById (folderId));
        rig.parts->treePane.RevealLocationInTree();

        Assert::AreEqual (folderId, tree->GetHighlightedId(), L"the clicked directory stays highlighted");
    }



    TEST_METHOD (FolderOptionChange_KeepsTheTreeWhereItWas)
    {
        Rig             rig;
        std::wstring    subId = TreeModel::MakeFolderId (true, L"C:\\Disks\\Sub");
        DxuiTreeView  * tree  = nullptr;
        FolderOptions   options;
        int             top   = 0;



        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\Sub\\Deeper\\note.txt", "x"));
        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();
        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();
        rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks"));
        rig.parts->treePane.ExpandNode (subId);

        tree = static_cast<DxuiTreeView *> (rig.parts->treePane.GetControl());
        tree->SelectRow (tree->FindRowById (subId));
        top = tree->GetTopRow();

        options.showHidden = !rig.browser.GetFolderOptions().showHidden;
        rig.browser.SetFolderOptions (options);
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();

        Assert::AreEqual (subId, tree->GetHighlightedId(), L"the highlight stays");
        Assert::IsTrue   (tree->FindNodeById (subId) != nullptr && tree->FindNodeById (subId)->expanded, L"an open folder stays open");
        Assert::AreEqual (top, tree->GetTopRow(), L"the tree stays scrolled where it was");
    }



    //  A delete that fails or is canceled watches the folder again.
    TEST_METHOD (DeletingAFolder_ClosesTheWatchesInsideItUntilItReturns)
    {
        Rig                        rig;
        std::wstring               subId    = TreeModel::MakeFolderId (true, L"C:\\Disks\\Sub");
        std::vector<std::wstring>  during;
        auto                       isInside = [] (const std::wstring & path) { return path.starts_with (L"c:\\disks\\sub"); };



        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\Sub\\Deeper\\Deepest\\note.txt", "x"));
        rig.Open();
        rig.parts->folderSync.StartWatch();
        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();
        rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks"));
        rig.parts->treePane.ExpandNode (subId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks\\Sub\\Deeper"));
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        rig.parts->listPane.FillList();
        rig.parts->folderSync.UpdateWatchedFolders();

        Assert::AreEqual ((ptrdiff_t) 2, std::count_if (rig.watcher.watched.begin(), rig.watcher.watched.end(), isInside), L"Both open folders are watched");

        rig.verbs->onRecycle = [&] () { during = rig.watcher.watched; };
        rig.browser.GetSelection().SetSelectedRows ({ 0 });
        rig.parts->deletion.DeleteSelected();

        Assert::AreEqual ((size_t) 1, rig.verbs->recycled.size());
        Assert::IsFalse  (during.empty(), L"The parent is watched during the delete");
        Assert::IsTrue   (std::none_of (during.begin(), during.end(), isInside), L"No folder inside is watched during the delete");
        Assert::AreEqual ((ptrdiff_t) 2, std::count_if (rig.watcher.watched.begin(), rig.watcher.watched.end(), isInside), L"Both are watched again");
    }



    TEST_METHOD (AnImageWrittenOutside_IsReadAgainInTheTree)
    {
        Rig             rig;
        std::wstring    image    = L"C:\\Disks\\prodos.po";
        std::wstring    folderId = TreeModel::MakeDirectoryId (true, image, "SUBDIR");
        DxuiTreeView  * tree     = nullptr;



        rig.Seed ("CassoExplorer/prodos.po", image.c_str());
        rig.Open();
        rig.parts->folderSync.StartWatch();
        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();
        rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks"));
        rig.parts->treePane.ExpandNode (TreeModel::MakeImageId (true, image));
        rig.parts->folderSync.UpdateWatchedFolders();

        tree = static_cast<DxuiTreeView *> (rig.parts->treePane.GetControl());
        Assert::IsTrue (tree->FindRowById (folderId) >= 0, L"the image's directory is in the tree");

        rig.Seed ("CassoExplorer/dos33.dsk", image.c_str());
        rig.watcher.Fire (L"c:\\disks", { { FolderChange::Kind::Modified, L"prodos.po" } });
        rig.parts->folderSync.RefreshChangedFolders();

        Assert::IsTrue (tree->FindRowById (folderId) < 0, L"the image has other contents now");
    }



    TEST_METHOD (AFolderRenamedOutside_StaysOpenInTheTree)
    {
        Rig             rig;
        std::wstring    disksId = TreeModel::MakeFolderId (true, L"C:\\Disks");
        std::wstring    oldId   = TreeModel::MakeFolderId (true, L"C:\\Disks\\Old");
        std::wstring    newId   = TreeModel::MakeFolderId (true, L"C:\\Disks\\New");
        std::wstring    deepId  = TreeModel::MakeFolderId (true, L"C:\\Disks\\New\\Deeper");
        DxuiTreeView  * tree    = nullptr;



        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\Old\\Deeper\\Deepest\\note.txt", "x"));
        rig.Open();
        rig.parts->folderSync.StartWatch();
        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();
        rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
        rig.parts->treePane.ExpandNode (disksId);
        rig.parts->treePane.ExpandNode (oldId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks\\Old\\Deeper"));
        rig.parts->folderSync.UpdateWatchedFolders();

        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\New\\Deeper\\Deepest\\note.txt", "x"));
        AssertSucceeded (rig.fs.Delete       (L"C:\\Disks\\Old\\Deeper\\Deepest\\note.txt"));
        rig.watcher.Fire (L"c:\\disks",             { { FolderChange::Kind::Renamed, L"New", L"Old" } });
        rig.watcher.Fire (L"c:\\disks\\old",        { FolderChange() });
        rig.watcher.Fire (L"c:\\disks\\old\\deeper", { FolderChange() });
        rig.parts->folderSync.RefreshChangedFolders();

        tree = static_cast<DxuiTreeView *> (rig.parts->treePane.GetControl());

        Assert::IsTrue   (tree->FindNodeById (oldId) == nullptr);
        Assert::IsTrue   (tree->FindNodeById (newId) != nullptr && tree->FindNodeById (newId)->expanded, L"The renamed folder is open");
        Assert::AreEqual (std::wstring (L"New"), tree->FindNodeById (newId)->label);
        Assert::IsTrue   (tree->FindNodeById (deepId) != nullptr && tree->FindNodeById (deepId)->expanded, L"So is the folder open inside it");
        Assert::IsTrue   (std::find (rig.watcher.watched.begin(), rig.watcher.watched.end(), L"c:\\disks\\new\\deeper") != rig.watcher.watched.end(), L"It is watched at its new path");
    }



    //  The list is in a folder inside the renamed one, so it moves up to the
    //  nearest folder that exists. A rename reported as a deletion and an
    //  addition closes the folder in the tree.
    TEST_METHOD (AFolderRenamedOutside_AboveTheOneListed_IsStillInTheTree)
    {
        for (bool isPaired : { true, false })
        {
            Rig             rig;
            std::wstring    disksId = TreeModel::MakeFolderId (true, L"C:\\Disks");
            std::wstring    oldId   = TreeModel::MakeFolderId (true, L"C:\\Disks\\Old");
            std::wstring    newId   = TreeModel::MakeFolderId (true, L"C:\\Disks\\New");
            DxuiTreeView  * tree   = nullptr;
            bool            isGone = false;



            AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\Old\\Deeper\\Deepest\\note.txt", "x"));
            rig.Open();
            rig.parts->folderSync.StartWatch();
            rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
            rig.browser.GetTreeModel().SetDirectoryProbe ([&isGone] (const std::wstring & path) { return path.find (L"Old") == std::wstring::npos || !isGone; });
            rig.browser.GetTreeModel().InvalidateAll();
            rig.parts->treePane.RefreshTree();
            rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
            rig.parts->treePane.ExpandNode (disksId);
            rig.parts->treePane.ExpandNode (oldId);
            rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\Old\\Deeper");
            rig.parts->listPane.FillList();
            rig.parts->folderSync.UpdateWatchedFolders();

            isGone = true;
            AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\New\\Deeper\\Deepest\\note.txt", "x"));
            AssertSucceeded (rig.fs.Delete       (L"C:\\Disks\\Old\\Deeper\\Deepest\\note.txt"));

            if (isPaired)
            {
                rig.watcher.Fire (L"c:\\disks", { { FolderChange::Kind::Renamed, L"New", L"Old" } });
            }
            else
            {
                rig.watcher.Fire (L"c:\\disks", { { FolderChange::Kind::Removed, L"Old" }, { FolderChange::Kind::Added, L"New" } });
            }

            rig.watcher.Fire (L"c:\\disks\\old",         { FolderChange() });
            rig.watcher.Fire (L"c:\\disks\\old\\deeper", { FolderChange() });
            rig.parts->folderSync.RefreshChangedFolders();

            tree = static_cast<DxuiTreeView *> (rig.parts->treePane.GetControl());

            Assert::AreEqual (std::wstring (L"C:\\Disks"), rig.browser.GetLocation().path);
            Assert::IsTrue   (tree->FindNodeById (oldId) == nullptr);
            Assert::IsTrue   (tree->FindNodeById (newId) != nullptr);
            Assert::AreEqual (isPaired, tree->FindNodeById (newId)->expanded);
            Assert::IsTrue   (!tree->FindNodeById (newId)->childrenLoaded || !tree->FindNodeById (newId)->children.empty(), L"The renamed folder has an expander");
        }
    }



    TEST_METHOD (FilesChangedOutside_LeaveTheSelectionOnTheSameFile)
    {
        Rig   rig;
        int   reads       = 0;
        auto  getSelected = [&rig] ()
        {
            const std::vector<int>  & rows = rig.browser.GetSelectedRows();

            return rows.size() == 1 ? rig.browser.GetRows()[(size_t) rows[0]].name : std::wstring();
        };



        for (const wchar_t * name : { L"b.txt", L"m.txt", L"z.txt" })
        {
            AssertSucceeded (rig.fs.WriteAllText (std::wstring (L"C:\\Disks\\") + name, "x"));
        }

        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.Open();
        rig.parts->folderSync.StartWatch();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        rig.parts->listPane.FillList();
        rig.parts->listPane.SelectRowNamed (L"m.txt");
        rig.parts->folderSync.UpdateWatchedFolders();
        Assert::AreEqual (std::wstring (L"m.txt"), getSelected());

        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\a.txt", "x"));
        AssertSucceeded (rig.fs.Delete       (L"C:\\Disks\\b.txt"));
        reads = rig.fs.GetFullListingCount();
        rig.watcher.Fire (L"c:\\disks", { { FolderChange::Kind::Added, L"a.txt" }, { FolderChange::Kind::Removed, L"b.txt" } });
        rig.parts->folderSync.RefreshChangedFolders();

        Assert::AreEqual (reads, rig.fs.GetFullListingCount(), L"The folder isn't read");
        Assert::AreEqual ((size_t) 3, rig.browser.GetRows().size());
        Assert::AreEqual (std::wstring (L"m.txt"), getSelected());

        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\renamed.txt", "x"));
        AssertSucceeded (rig.fs.Delete       (L"C:\\Disks\\m.txt"));
        rig.watcher.Fire (L"c:\\disks", { { FolderChange::Kind::Renamed, L"renamed.txt", L"m.txt" } });
        rig.parts->folderSync.RefreshChangedFolders();

        Assert::AreEqual (std::wstring (L"renamed.txt"), getSelected(), L"A renamed file stays selected");
    }



    //  Windows drops its record of the changes when there are too many, and the
    //  folder is read again.
    TEST_METHOD (LostChanges_ReadTheFolderAgainOnce)
    {
        Rig  rig;
        int  reads = 0;



        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\a.txt", "x"));

        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.Open();
        rig.parts->folderSync.StartWatch();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        rig.parts->listPane.FillList();
        rig.parts->folderSync.UpdateWatchedFolders();

        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\b.txt", "x"));
        reads = rig.fs.GetFullListingCount();
        rig.watcher.Fire (L"c:\\disks");
        rig.parts->folderSync.RefreshChangedFolders();

        Assert::AreEqual ((size_t) 2, rig.browser.GetRows().size());
        Assert::IsTrue   (rig.fs.GetFullListingCount() > reads);

        reads = rig.fs.GetFullListingCount();
        rig.parts->folderSync.RefreshChangedFolders();
        Assert::AreEqual (reads, rig.fs.GetFullListingCount(), L"The read doesn't cause another");
    }



    TEST_METHOD (TreeSelect_MarksAnImageThatDoesNotOpen)
    {
        Rig                   rig;
        std::wstring          image   = L"C:\\Disks\\bad.dsk";
        std::wstring          imageId = TreeModel::MakeImageId (true, image);
        std::string           text    = "this is not a disk image";
        DxuiTreeView        * tree    = nullptr;
        const DxuiTreeNode  * node    = nullptr;



        AssertSucceeded (rig.fs.WriteAllText (image, text));
        rig.io.files["C:\\Disks\\bad.dsk"] = std::vector<Byte> (text.begin(), text.end());
        rig.Open();
        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.parts->treePane.RefreshTree();
        rig.parts->treePane.ExpandNode (TreeModel::kCassoRootId);
        rig.parts->treePane.ExpandNode (TreeModel::MakeFolderId (true, L"C:\\Disks"));

        tree = static_cast<DxuiTreeView *> (rig.parts->treePane.GetControl());
        node = tree->FindNodeById (imageId);
        Assert::IsTrue (node != nullptr && DxuiTreeView::CanExpand (*node), L"an image has an expander before it is read");

        tree->SelectRow (tree->FindRowById (imageId));
        node = tree->FindNodeById (imageId);

        Assert::IsTrue  (node->iconBroken, L"an image that doesn't open is marked once it is read");
        Assert::IsFalse (DxuiTreeView::CanExpand (*node), L"and loses its expander");
    }



    TEST_METHOD (Open_CreatesTheControlsAsChildren)
    {
        Rig  rig;



        rig.Open();

        Assert::IsTrue (rig.window.panel.GetChildCount() > 10);
    }



    TEST_METHOD (HandleAppMessage_TakesEveryExplorerMessageButALaunch)
    {
        Rig  rig;



        rig.Open();

        for (AppMessage message : { AppMessage::ExplorerFolderChanged, AppMessage::ExplorerShellListed, AppMessage::ExplorerCassoLink,
                                    AppMessage::ExplorerInfoTip, AppMessage::ExplorerContentDetails, AppMessage::ExplorerIconsLoaded,
                                    AppMessage::ExplorerNewChoices, AppMessage::ExplorerAssocChanged, AppMessage::ExplorerReply, AppMessage::ExplorerRecycleBin,
                                    AppMessage::ExplorerCardProgress })
        {
            Assert::IsTrue (rig.parts->HandleAppMessage ((UINT) message, 0, 0));
        }

        Assert::IsFalse (rig.parts->HandleAppMessage ((UINT) AppMessage::ExplorerLaunch, 0, 0));
        Assert::IsFalse (rig.parts->HandleAppMessage (WM_APP + 0x7F, 0, 0));
    }



    TEST_METHOD (HandleAppMessage_RunCommandDispatchesTheCommand)
    {
        Rig  rig;



        rig.Open();
        rig.parts->HandleAppMessage ((UINT) AppMessage::ExplorerRunCommand, CassoExplorerCommands::kExit, 0);

        Assert::IsTrue (rig.window.closed);
    }



    TEST_METHOD (CtrlV_InADiskImage_RunsPaste)
    {
        Rig           rig;
        DxuiKeyEvent  key;
        int           checks = 0;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\dos33.dsk"));
        Assert::IsTrue (rig.browser.IsVolumeLocation());

        rig.parts->input.SetFocusPane (ExplorerPane::List);
        checks   = rig.verbs->clipboardChecks;
        key.kind = DxuiKeyEventKind::Down;
        key.vk   = 'V';
        key.ctrl = true;

        Assert::IsTrue (rig.parts->listPane.HandleShortcutKey (key));
        Assert::IsTrue (rig.verbs->clipboardChecks > checks, L"Paste asks whether the clipboard has files");
    }



    //  A VAR file with A = 1, N% = -2, S$ = "HI", FN F, B%(2) and C(1,2),
    //  whose copy of memory starts at $95AE and ends at HIMEM, $9600.
    static std::vector<Byte> BuildVariablesFile()
    {
        std::vector<Byte>  file =
        {
            80, 0, 28, 0, 0x96,
            0x41, 0x00,  0x81, 0x00, 0x00, 0x00, 0x00,
            0xCE, 0x80,  0xFF, 0xFE, 0x00, 0x00, 0x00,
            0x53, 0x80,  0x02, 0xFE, 0x95, 0x00, 0x00,
            0xC6, 0x00,  0x01, 0x08, 0x10, 0x90, 0xB0,
            0xC2, 0x80,  13, 0,  1,  0x00, 0x03,  0x00, 0x01,  0x00, 0x02,  0x00, 0x03,
            0x43, 0x00,  39, 0,  2,  0x00, 0x03,  0x00, 0x02,
            0x00, 0x00, 0x00, 0x00, 0x00,  0x81, 0x00, 0x00, 0x00, 0x00,  0x82, 0x00, 0x00, 0x00, 0x00,
            0x82, 0x40, 0x00, 0x00, 0x00,  0x83, 0x00, 0x00, 0x00, 0x00,  0x83, 0x20, 0x00, 0x00, 0x00,
            0x48, 0x49,
        };

        file.resize (file.size() + 256);

        return file;
    }



    //  The preview's search box, clicked and typed into through the window's
    //  input handlers, filters a VAR file's variables.
    TEST_METHOD (VarPreview_SearchBox_TakesAClickAndFiltersAsTyped)
    {
        Rig                            rig;
        std::vector<Byte>              bytes = BuildVariablesFile();
        RECT                           box   = {};
        DxuiMouseEvent                 mouse;
        DxuiKeyEvent                   key;
        int                            all   = 0;
        std::vector<std::wstring>      names;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Drop\\SAVED#FD95AE", std::string (bytes.begin(), bytes.end())));
        rig.io.files["C:\\Drop\\SAVED#FD95AE"]  = bytes;
        rig.io.stamps["C:\\Drop\\SAVED#FD95AE"] = FileStamp { bytes.size(), 100 };
        rig.Open();

        //  The name's suffix sets the file's type and aux type, as in CiderPress.
        Assert::IsTrue (rig.browser.GetOperations().Put ("C:\\Disks\\prodos.po", "C:\\Drop\\SAVED#FD95AE", std::string(), std::string(), false, 0,
                                                         DiskOperations::Encoding::Verbatim).Succeeded());

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"SAVED"));

        rig.parts->preview.FillPreview();
        rig.parts->layout.RecomputeLayout();

        Assert::IsTrue (rig.parts->preview.GetListing().IsVariables(), L"A VAR file's preview is its variables");

        all = rig.parts->preview.GetListing().GetList()->GetRowCount();

        for (int row = 0; row < all; row++)
        {
            names.push_back (rig.parts->preview.GetListing().GetVariableNameAt (row));
        }

        Assert::IsTrue (names == std::vector<std::wstring> { L"A", L"B%(2)", L"C(1,2)", L"FN F", L"N%", L"S$" },
                        L"The arrays, closed, sort in among the simple variables by name");
        box = rig.parts->preview.GetFind().GetSearchBox()->GetRect();
        Assert::IsTrue (box.right > box.left, L"The search box is on the preview's toolbar");

        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.button      = DxuiMouseButton::Left;
        mouse.positionDip = { (box.left + box.right) / 2, (box.top + box.bottom) / 2 };
        rig.parts->input.HandleMouse (mouse);
        mouse.kind = DxuiMouseEventKind::Up;
        rig.parts->input.HandleMouse (mouse);

        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::Search, L"A click in the search box gives it focus");

        for (wchar_t ch : std::wstring (L"hi"))
        {
            key.kind = DxuiKeyEventKind::Char;
            key.vk   = ch;
            rig.parts->input.HandleKey (key);
        }

        Assert::AreEqual (std::wstring (L"hi"), rig.parts->preview.GetFind().GetSearchBox()->GetText());
        Assert::IsTrue   (rig.parts->preview.GetListing().GetList()->GetRowCount() < all, L"The rows are filtered as the search is typed");
        Assert::AreEqual (1, rig.parts->preview.GetListing().GetList()->GetRowCount(), L"Only S$, whose value has HI in it");

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_ESCAPE;
        rig.parts->input.HandleKey (key);

        Assert::AreEqual (all, rig.parts->preview.GetListing().GetList()->GetRowCount(), L"Escape clears the search and every row is back");
    }



    //  Only a folder of Casso's whose label is its name gets its path as its
    //  tip: not one labeled with its path, nor a folder or image below one.
    TEST_METHOD (TreeTip_IsTheFullPathOfCassosFoldersShownByName)
    {
        auto                       owned = std::make_unique<Rig>();
        Rig                      & rig   = *owned;
        std::vector<DxuiTreeNode>  roots;
        std::vector<DxuiTreeNode>  folders;
        std::wstring               disksId;
        std::wstring               tipOfSub;
        std::wstring               tipOfImage;
        std::wstring               tipOfDisks;
        std::wstring               tipOfShared;
        std::wstring               tipOfPath = L"unset";



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\Sub\\note.txt", "x"));
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\A\\games\\a.txt", "x"));
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\B\\games\\b.txt", "x"));
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Music\\c.txt", "x"));
        AssertSucceeded (rig.fs.WriteAllText (L"D:\\Music\\d.txt", "x"));
        rig.Open();

        rig.browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks", L"C:\\A\\games", L"C:\\B\\games", L"C:\\Music", L"D:\\Music" });
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring &) { return true; });
        rig.browser.GetTreeModel().InvalidateAll();
        rig.browser.GetTreeRoots (roots);

        for (const DxuiTreeNode & root : roots)
        {
            if (root.id == TreeModel::kCassoRootId)
            {
                folders = rig.browser.GetTreeChildren (root.id);
            }
        }

        for (const DxuiTreeNode & folder : folders)
        {
            if (folder.label == L"Disks")
            {
                disksId    = folder.id;
                tipOfDisks = rig.parts->treePane.GetFullPathTip (folder);
            }
            else if (folder.label == L"A\\games")
            {
                tipOfShared = rig.parts->treePane.GetFullPathTip (folder);
            }
            else if (folder.label == L"C:\\Music")
            {
                tipOfPath = rig.parts->treePane.GetFullPathTip (folder);
            }
        }

        Assert::IsFalse (disksId.empty(), L"Casso has the Disks folder");

        for (const DxuiTreeNode & child : rig.browser.GetTreeChildren (disksId))
        {
            if (child.label == L"Sub")
            {
                tipOfSub = rig.parts->treePane.GetFullPathTip (child);
            }
            else if (child.label == L"prodos.po")
            {
                tipOfImage = rig.parts->treePane.GetFullPathTip (child);
            }
        }

        Assert::AreEqual (std::wstring (L"C:\\Disks"), tipOfDisks, L"A folder shown by its name has its path");
        Assert::AreEqual (std::wstring (L"C:\\A\\games"), tipOfShared, L"and so has one labeled with the folder above, to tell it from another");
        Assert::IsTrue   (tipOfPath.empty(),            L"A folder labeled with its path has no tip");
        Assert::IsTrue   (tipOfSub.empty(),             L"nor has a folder inside one");
        Assert::IsTrue   (tipOfImage.empty(),           L"nor a disk image inside one");
    }



    TEST_METHOD (Rename_InADiskImage_SelectsTheRowUnderItsNewName)
    {
        Rig           rig;
        DxuiKeyEvent  key;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\dos33.dsk"));
        rig.parts->listPane.FillList();
        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"HELLO"));

        rig.parts->rename.BeginRename();

        for (wchar_t ch : std::wstring (L"BYE"))
        {
            key.kind = DxuiKeyEventKind::Char;
            key.vk   = ch;
            rig.parts->rename.HandleRenameKey (key);
        }

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_RETURN;
        rig.parts->rename.HandleRenameKey (key);

        Assert::AreEqual ((size_t) 1, rig.browser.GetSelectedRows().size());
        Assert::AreEqual (std::wstring (L"BYE"), rig.browser.GetRows()[(size_t) rig.browser.GetSelectedRows()[0]].name);
    }



    //  An image renamed in a Full Send folder is renamed in the folder's
    //  manifest as well.
    //  When an A2Pico card's drive image is renamed in the list, A2retroNET.txt
    //  is written with the drive set to the new name.
    TEST_METHOD (Rename_OfAnA2PicoDriveImage_RenamesItsDrive)
    {
        Rig           rig;
        DxuiKeyEvent  key;
        std::string   text = "# card\n[drives]\n1=games/zork.po\n";



        rig.Seed ("CassoExplorer/prodos.po", L"E:\\games\\zork.po");
        AssertSucceeded (rig.fs.WriteAllText (L"E:\\A2retroNET.txt", text));
        rig.io.files["E:\\A2retroNET.txt"].assign (text.begin(), text.end());
        rig.verbs->onRename = [] (const std::wstring &, const std::wstring &) { return S_OK; };

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"E:\\games"));
        rig.parts->listPane.FillList();
        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"zork.po"));

        //  The name without its extension is selected, as in File Explorer.
        rig.parts->rename.BeginRename();

        for (wchar_t ch : std::wstring (L"zork1"))
        {
            key.kind = DxuiKeyEventKind::Char;
            key.vk   = ch;
            rig.parts->rename.HandleRenameKey (key);
        }

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_RETURN;
        rig.parts->rename.HandleRenameKey (key);

        Assert::AreEqual (std::string ("# card\n[drives]\n1=games/zork1.po\n"), std::string (rig.io.files["E:\\A2retroNET.txt"].begin(), rig.io.files["E:\\A2retroNET.txt"].end()));
    }


    TEST_METHOD (Rename_OfAnImageInAFullSendFolder_RenamesItInTheManifest)
    {
        auto               owned = std::make_unique<Rig>();
        Rig              & rig   = *owned;
        DxuiKeyEvent       key;
        FullSendManifest   manifest;
        FullSendRow        row;
        FullSendManifest   read;
        std::wstring       renamed;
        std::string        path    = "C:\\Sends\\" + std::string (FullSendManifest::kFileName);



        row.sequence    = 1;
        row.file        = "Disk 001.dsk";
        row.fingerprint = std::string (64, 'a');
        row.hash        = std::string (64, 'b');
        row.time        = "2026-11-08T10:00:00";
        row.status      = FullSendManifest::kStatusSent;
        manifest.Add (row);

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Sends\\Disk 001.dsk");
        rig.io.files[path] = manifest.Format();
        rig.verbs->onRename = [&renamed] (const std::wstring &, const std::wstring & name) { renamed = name; return S_OK; };

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Sends"));
        rig.parts->listPane.FillList();
        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"Disk 001.dsk"));

        rig.parts->rename.BeginRename();

        for (wchar_t ch : std::wstring (L"Archon"))
        {
            key.kind = DxuiKeyEventKind::Char;
            key.vk   = ch;
            rig.parts->rename.HandleRenameKey (key);
        }

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_RETURN;
        rig.parts->rename.HandleRenameKey (key);

        AssertSucceeded (read.Parse (rig.io.files[path]));
        Assert::IsFalse  (renamed.empty(), L"the image is renamed");
        Assert::AreEqual (TextEncoding::WideToNarrow (renamed), read.GetRows()[0].file, L"and the manifest has its new name");
    }



    //  An image deleted from a Full Send folder is removed from its manifest,
    //  and put back when it is restored.
    TEST_METHOD (Delete_OfAnImageInAFullSendFolder_RemovesItFromTheManifestUntilRestored)
    {
        auto               owned = std::make_unique<Rig>();
        Rig              & rig   = *owned;
        FullSendManifest   manifest;
        FullSendRow        row;
        FullSendManifest   read;
        std::string        path  = "C:\\Sends\\" + std::string (FullSendManifest::kFileName);
        std::wstring       image = L"C:\\Sends\\Disk 001.dsk";



        row.sequence    = 1;
        row.file        = "Disk 001.dsk";
        row.fingerprint = std::string (64, 'a');
        row.hash        = std::string (64, 'b');
        row.time        = "2026-11-08T10:00:00";
        row.status      = FullSendManifest::kStatusSent;
        manifest.Add (row);

        rig.io.files[path] = manifest.Format();
        rig.Open();

        rig.parts->manifestSync.NoteDeletes ({ image });
        AssertSucceeded (read.Parse (rig.io.files[path]));
        Assert::IsTrue (read.GetRows().empty(), L"the deleted image's row is removed");

        rig.parts->manifestSync.NoteRestores ({ L"c:\\sends\\disk 001.DSK" });
        AssertSucceeded (read.Parse (rig.io.files[path]));
        Assert::AreEqual ((size_t) 1, read.GetRows().size(), L"and put back when it is restored");
        Assert::AreEqual (std::string ("Disk 001.dsk"), read.GetRows()[0].file);
    }


    //  The manifest isn't changed for a file Windows didn't delete, as when
    //  its confirmation was canceled.
    TEST_METHOD (Delete_ThatLeftTheImage_LeavesTheManifest)
    {
        auto               owned = std::make_unique<Rig>();
        Rig              & rig   = *owned;
        FullSendManifest   manifest;
        FullSendRow        row;
        std::string        path  = "C:\\Sends\\" + std::string (FullSendManifest::kFileName);
        std::vector<Byte>  before;



        row.sequence    = 1;
        row.file        = "Disk 001.dsk";
        row.fingerprint = std::string (64, 'a');
        row.hash        = std::string (64, 'b');
        row.status      = FullSendManifest::kStatusSent;
        manifest.Add (row);

        before = manifest.Format();
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Sends\\Disk 001.dsk");
        rig.io.files[path] = before;
        rig.Open();

        rig.parts->manifestSync.NoteDeletes ({ L"C:\\Sends\\Disk 001.dsk" });

        Assert::IsTrue (rig.io.files[path] == before);
    }


    //  After a delete the row now in the deleted row's place is selected, and
    //  the last row when the deleted one was last.
    TEST_METHOD (Delete_SelectsTheRowThatTakesTheDeletedRowsPlace)
    {
        Rig  rig;



        for (const wchar_t * name : { L"C:\\Disks\\a.dsk", L"C:\\Disks\\b.dsk", L"C:\\Disks\\c.dsk" })
        {
            rig.Seed ("CassoExplorer/dos33.dsk", name);
        }

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();
        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"b.dsk"));

        AssertSucceeded (rig.fs.Delete (L"C:\\Disks\\b.dsk"));
        AssertSucceeded (rig.browser.Reload (true));

        Assert::AreEqual ((size_t) 1, rig.browser.GetSelectedRows().size());
        Assert::AreEqual (std::wstring (L"c.dsk"), rig.browser.GetRows()[(size_t) rig.browser.GetSelectedRows()[0]].name, L"the next row moves up into its place");

        AssertSucceeded (rig.fs.Delete (L"C:\\Disks\\c.dsk"));
        AssertSucceeded (rig.browser.Reload (true));

        Assert::AreEqual ((size_t) 1, rig.browser.GetSelectedRows().size());
        Assert::AreEqual (std::wstring (L"a.dsk"), rig.browser.GetRows()[(size_t) rig.browser.GetSelectedRows()[0]].name, L"the last row, when the deleted one was last");
    }


    //  The disk inspector's buttons are on the command bar while disk images
    //  are selected or one is open: Inspect, and Compare for two images.
    TEST_METHOD (CommandBar_HasInspectForDiskImages_AndCompareForTwo)
    {
        Rig   rig;
        auto  isShown = [&rig] (int id)
        {
            DxuiToolbar &  bar = rig.parts->toolbars.GetCommandBar();

            for (int i = 0; i < bar.GetEntryCount(); i++)
            {
                if (bar.GetEntryCommandId (i) == id)
                {
                    return true;
                }
            }

            return false;
        };
        auto  isEnabled = [&rig] (int id) { return rig.parts->commands.Find (id)->IsEnabled(); };



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\b.dsk");
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\readme.txt", "hello"));

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();

        Assert::IsFalse (isShown (CassoExplorerCommands::kInspectDiskImage), L"nothing selected");
        Assert::IsFalse (isEnabled (CassoExplorerCommands::kInspectDiskImage));

        Assert::IsTrue  (rig.parts->listPane.SelectRowNamed (L"a.dsk"));
        Assert::IsTrue  (isShown (CassoExplorerCommands::kInspectDiskImage), L"one image");
        Assert::IsFalse (isShown (CassoExplorerCommands::kCompareDiskImages));
        Assert::IsTrue  (isEnabled (CassoExplorerCommands::kInspectDiskImage));
        Assert::IsFalse (isEnabled (CassoExplorerCommands::kCompareDiskImages));

        Assert::IsTrue  (rig.parts->listPane.SelectRowNamed (L"readme.txt"));
        Assert::IsFalse (isShown (CassoExplorerCommands::kInspectDiskImage), L"a text file");

        Assert::IsTrue  (rig.parts->listPane.SelectRowNamed (L"a.dsk"));
        rig.browser.GetSelection().SetSelectedRows ({ rig.browser.GetSelectedRows()[0], rig.browser.GetSelectedRows()[0] + 1 });
        rig.parts->toolbars.UpdateCommandBar();
        Assert::AreEqual (std::wstring (L"b.dsk"), rig.browser.GetRows()[(size_t) rig.browser.GetSelectedRows()[1]].name);
        Assert::IsTrue  (isShown (CassoExplorerCommands::kInspectDiskImage), L"two images");
        Assert::IsTrue  (isShown (CassoExplorerCommands::kCompareDiskImages));
        Assert::IsTrue  (isEnabled (CassoExplorerCommands::kCompareDiskImages));

        Assert::IsTrue  (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\a.dsk"));
        rig.parts->listPane.FillList();
        Assert::IsTrue  (isShown (CassoExplorerCommands::kInspectDiskImage), L"inside an image");
        Assert::IsFalse (isShown (CassoExplorerCommands::kCompareDiskImages));
    }


    TEST_METHOD (CreateImage_FromADrivesMenu_LeavesTheListWhereItIs)
    {
        Rig                 rig;
        FakeHostDialogs   * dialogs = nullptr;
        Location            drive   = Location::MakeAppleDrive (TreeModel::MakeLinkDriveId (L"Test", 6, 1), std::string());



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\dos33.dsk"));

        dialogs        = static_cast<FakeHostDialogs *> (rig.parts->services.dialogs.get());
        dialogs->picks = false;

        rig.parts->linkDrives.ReadDiskToImage (drive);

        Assert::AreEqual (1, dialogs->saves);
        Assert::IsTrue   (dialogs->lastSpec.title.starts_with (L"Create image from"));
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), rig.browser.GetLocation().path);
    }




    TEST_METHOD (WriteImage_FromADrivesMenu_LeavesTheListWhereItIs)
    {
        Rig                 rig;
        FakeHostDialogs   * dialogs = nullptr;
        Location            drive   = Location::MakeAppleDrive (TreeModel::MakeLinkDriveId (L"Test", 6, 2), std::string());



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\dos33.dsk"));

        dialogs        = static_cast<FakeHostDialogs *> (rig.parts->services.dialogs.get());
        dialogs->picks = false;

        rig.parts->linkDrives.WriteImageToDisk (drive);

        Assert::AreEqual (1, dialogs->opens);
        Assert::IsTrue   (dialogs->lastSpec.title.starts_with (L"Write image to"));
        Assert::IsTrue   (dialogs->lastSpec.receivingDrive == ReceivingDrive { ReceivingDriveKind::Floppy525, 0, true }, L"the picker lists the images a real 5.25-inch drive can use");
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), rig.browser.GetLocation().path);
    }




    //  A file that sorts ahead of the image the drag is over takes its row,
    //  and a file is no drop target.
    TEST_METHOD (DropHighlight_FollowsTheRowUnderTheDrag_WhenTheListRefills)
    {
        Rig    rig;
        POINT  at  = {};
        bool   hit = false;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\m.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();

        for (at.x = 640, at.y = 0; at.y < 800 && !hit; at.y += 2)
        {
            hit = rig.parts->listPane.HitTestRow (at) == 0;
        }

        Assert::IsTrue (hit);
        at.y -= 2;

        rig.parts->dragDrop.ShowDropTarget (CassoExplorerWindow::kDropTagList, at, true);
        Assert::AreEqual (0, rig.parts->listPane.GetDropRow());

        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\a.txt", "text"));
        AssertSucceeded (rig.browser.Refresh());
        rig.parts->listPane.FillList();

        Assert::AreEqual (std::wstring (L"a.txt"), rig.browser.GetRows()[0].name);
        Assert::AreEqual (-1, rig.parts->listPane.GetDropRow());
    }




    //  The rows of the files in the list, in list order.
    static std::vector<int> GetFileRows (Rig & rig)
    {
        std::vector<int>  rows;



        for (size_t row = 0; row < rig.browser.GetRows().size(); row++)
        {
            if (!rig.browser.GetRows()[row].isDirectory)
            {
                rows.push_back ((int) row);
            }
        }

        return rows;
    }


    static void PressKey (Rig & rig, WPARAM vk, bool alt = false, bool shift = false)
    {
        DxuiKeyEvent  key;



        key.kind  = DxuiKeyEventKind::Down;
        key.vk    = vk;
        key.alt   = alt;
        key.shift = shift;
        rig.parts->input.HandleKey (key);
    }


    //  Alt+Shift+P lays the preview over the tab below the tab strip, Right
    //  moves the list's selection to the next file, and Esc puts the panes
    //  back as they were with the selection on the file last previewed.
    TEST_METHOD (ExpandedPreview_FillsTheTabStepsAndCollapses)
    {
        Rig               rig;
        std::vector<int>  files;
        RECT              listBefore = {};
        RECT              preview    = {};
        RECT              list       = {};



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        files = GetFileRows (rig);
        Assert::IsTrue (files.size() >= 2, L"The fixture has two files to step between");

        rig.parts->listPane.SetListSelection ({ files[0] });
        rig.parts->layout.RecomputeLayout();
        listBefore = rig.parts->listPane.GetBounds();

        Assert::IsTrue (rig.parts->preview.IsShown());
        Assert::IsFalse (rig.parts->preview.CanStep (true), L"Previous and next are for an expanded preview");

        PressKey (rig, 'P', true, true);

        preview = rig.parts->preview.GetRect();
        list    = rig.parts->listPane.GetBounds();

        Assert::IsTrue (rig.parts->preview.IsExpanded());
        Assert::AreEqual (0L, preview.left);
        Assert::AreEqual (1280L, preview.right);
        Assert::AreEqual (800L, preview.bottom, L"The status bar is hidden");
        Assert::IsTrue (list.right <= list.left, L"The list is laid out empty");
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::Preview);
        Assert::IsFalse (rig.parts->preview.CanStep (false), L"The first file has no previous");

        PressKey (rig, VK_RIGHT);

        Assert::IsTrue (rig.browser.GetSelectedRows() == std::vector<int> { files[1] });
        Assert::IsTrue (rig.parts->preview.CanStep (false));

        PressKey (rig, VK_ESCAPE);

        list = rig.parts->listPane.GetBounds();

        Assert::IsFalse (rig.parts->preview.IsExpanded());
        Assert::IsTrue (list.left == listBefore.left && list.right == listBefore.right && list.top == listBefore.top && list.bottom == listBefore.bottom);
        Assert::IsTrue (rig.browser.GetSelectedRows() == std::vector<int> { files[1] });
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::List);
    }


    //  With files selected together, expanding selects the first of them alone
    //  and the steps go only through them. A selection made in the list ends
    //  the set.
    TEST_METHOD (ExpandedPreview_StepsThroughTheSelectedFiles)
    {
        Rig               rig;
        std::vector<int>  files;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        files = GetFileRows (rig);
        Assert::IsTrue (files.size() >= 3, L"The fixture has three files");

        rig.parts->listPane.SetListSelection ({ files[0], files[2] });
        rig.parts->preview.SetExpanded (true);

        Assert::IsTrue (rig.browser.GetSelectedRows() == std::vector<int> { files[0] }, L"The first selected file is selected alone");
        Assert::IsTrue (rig.parts->preview.IsExpanded());

        rig.parts->preview.Step (true);

        Assert::IsTrue (rig.browser.GetSelectedRows() == std::vector<int> { files[2] }, L"The step skips the file not selected");
        Assert::IsFalse (rig.parts->preview.CanStep (true), L"The set ends at its last file");

        rig.parts->listPane.SetListSelection ({ files[0] });

        Assert::IsTrue (rig.parts->preview.CanStep (true), L"A selection made in the list ends the set");
    }


    //  View as switches a BASIC program to its bytes and checks that choice,
    //  and the next file opens in its default view.
    TEST_METHOD (ViewAs_ShowsTheChosenViewUntilAnotherFile)
    {
        Rig               rig;
        std::vector<int>  files;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"HELLO"));
        rig.parts->preview.FillPreview();

        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Listing);
        Assert::IsTrue (rig.parts->commandManager.IsEnabled (CassoExplorerCommands::kViewAs));
        Assert::IsTrue (rig.parts->commandManager.IsChecked (CassoExplorerCommands::kViewAsDefault));
        Assert::AreEqual (std::wstring (L"BASIC listing (default)"), rig.parts->commandManager.GetCommandLabel (CassoExplorerCommands::kViewAsDefault));

        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kViewAsHex);

        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Hex);
        Assert::IsTrue (rig.parts->commandManager.IsChecked (CassoExplorerCommands::kViewAsHex));

        files = GetFileRows (rig);
        rig.parts->listPane.SetListSelection ({ files[0] == rig.browser.GetSelectedRows()[0] ? files[1] : files[0] });

        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().viewAs == ViewChoice::Default, L"Another file opens in its default view");
    }


    //  Save as offers the picture first, and writes the type of the name
    //  picked: the picture as a PNG, or the file's original bytes.
    TEST_METHOD (SaveAs_WritesTheTypeOfTheNamePicked)
    {
        Rig          rig;
        std::string  png;
        std::string  raw;
        HRESULT      read = S_OK;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"PICTURE"));
        rig.parts->preview.FillPreview();

        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Picture);
        Assert::IsTrue (rig.parts->commandManager.IsEnabled (CassoExplorerCommands::kSavePreviewAs));

        rig.dialogs->path = L"C:\\Out\\picture.png";
        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kSavePreviewAs);

        Assert::AreEqual (std::wstring (L"png"), rig.dialogs->lastSpec.defaultExtension, L"The picture is the first type");
        AssertSucceeded (rig.fs.ReadAllText (L"C:\\Out\\picture.png", png));
        Assert::IsTrue (png.starts_with ("\x89PNG"));

        rig.dialogs->path = L"C:\\Out\\picture.bin";
        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kSavePreviewAs);

        Assert::IsTrue (rig.window.messages.empty());

        //  Get's host name for the file is PICTURE.bin, so the .bin type is
        //  Get's copy, which is written through the disk I/O.
        read = rig.fs.ReadAllText (L"C:\\Out\\picture.bin", raw);

        if (FAILED (read))
        {
            raw.assign (rig.io.files["C:\\Out\\picture.bin"].begin(), rig.io.files["C:\\Out\\picture.bin"].end());
        }

        Assert::AreEqual ((size_t) 8192, raw.size());
    }


    //  A pane automatic preview opened closes on opening the selected image,
    //  and opens again on going back to it.
    TEST_METHOD (AutoPreview_ReopensOnGoingBackToTheSelectedImage)
    {
        Rig  rig;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();
        rig.parts->preview.FillPreview();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"prodos.po"));
        rig.parts->preview.FillPreview();
        Assert::IsTrue (rig.prefs.previewVisible, L"selecting an image opens the pane");

        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();
        rig.parts->preview.FillPreview();
        Assert::IsFalse (rig.prefs.previewVisible, L"opening the image closes the pane");

        Assert::IsTrue (rig.browser.GetNavigator().GoBack());
        rig.parts->listPane.FillList();
        rig.parts->preview.FillPreview();
        Assert::IsFalse (rig.browser.GetSelectedRows().empty(), L"going back selects the image");
        Assert::IsTrue (rig.prefs.previewVisible, L"the pane opens again");
    }


    //  With Options' setting on, Enter on a file in the list expands its
    //  preview, turning the pane on.
    TEST_METHOD (Enter_ExpandsTheFilesPreviewWhenOptionsSetsIt)
    {
        Rig  rig;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        rig.prefs.previewVisible      = false;
        rig.prefs.enterExpandsPreview = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"HELLO"));
        rig.parts->input.SetFocusPane (ExplorerPane::List);

        PressKey (rig, VK_RETURN);

        Assert::IsTrue (rig.prefs.previewVisible);
        Assert::IsTrue (rig.parts->preview.IsExpanded());
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::Preview);
    }


    //  SC-063: each step of the expanded preview, through a disk's files and a
    //  64 KB binary, fills the preview within half a second of CPU time. Under
    //  AddressSanitizer a step's time varies with the runner's load, past two
    //  seconds on CI, so that build steps through the files without a limit.
    TEST_METHOD (ExpandedPreview_StepsWithinHalfASecond)
    {
        static constexpr size_t  kBigBytes = 65536;
        static constexpr double  kLimitMs  = 500.0;

        Rig                rig;
        std::vector<Byte>  big (kBigBytes, 0x5A);
        double             slowest = 0.0;
        double             longest = 0.0;
        int                steps   = 0;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Drop\\BIG#064000", std::string (big.begin(), big.end())));
        rig.io.files["C:\\Drop\\BIG#064000"]  = big;
        rig.io.stamps["C:\\Drop\\BIG#064000"] = FileStamp { big.size(), 100 };
        rig.Open();

        Assert::IsTrue (rig.browser.GetOperations().Put ("C:\\Disks\\prodos.po", "C:\\Drop\\BIG#064000", std::string(), std::string(), false, 0,
                                                         DiskOperations::Encoding::Verbatim).Succeeded());

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\prodos.po"));
        rig.parts->listPane.FillList();

        rig.parts->listPane.SetListSelection ({ GetFileRows (rig)[0] });
        rig.parts->preview.SetExpanded (true);

        while (rig.parts->preview.CanStep (true))
        {
            auto    start    = std::chrono::steady_clock::now();
            double  startCpu = ThreadCpuTime::GetMs();

            rig.parts->preview.Step (true);
            rig.parts->layout.RecomputeLayout();

            slowest = std::max (slowest, ThreadCpuTime::GetMs() - startCpu);
            longest = std::max (longest, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count());
            steps++;
        }

        Logger::WriteMessage (std::format ("{} steps, the slowest {:.1f} ms of CPU time, {:.1f} ms elapsed\n", steps, slowest, longest).c_str());
        Assert::IsTrue (steps >= 6);
#ifndef __SANITIZE_ADDRESS__
        Assert::IsTrue (slowest < kLimitMs, std::format (L"A step took {:.1f} ms of CPU time; the longest elapsed was {:.1f} ms", slowest, longest).c_str());
#endif
    }


    //  A file in a host folder has View as: a plain 8 KB file is offered as a
    //  hi-res picture, and a file exported with its type in its name previews
    //  as it does in its disk.
    TEST_METHOD (ViewAs_WorksOnFilesInAHostFolder)
    {
        Rig                     rig;
        std::vector<Byte>       picture (8192, 0x55);
        DiskOperations::Result  hello;



        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.Open();

        hello = rig.browser.GetOperations().Get ("C:\\Disks\\prodos.po", "HELLO", DiskOperations::Encoding::Verbatim, "");
        Assert::IsTrue (hello.Succeeded());

        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Host\\screen.bin",   std::string (picture.begin(), picture.end())));
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Host\\HELLO#FC0801", std::string (hello.payload.begin(), hello.payload.end())));

        rig.prefs.previewVisible = true;
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Host"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"screen.bin"));
        rig.parts->preview.FillPreview();

        Assert::IsTrue (rig.parts->commandManager.IsEnabled (CassoExplorerCommands::kViewAs));
        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kViewAsHiRes);

        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Picture);
        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().viewAs == ViewChoice::HiRes);

        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"HELLO#FC0801"));
        rig.parts->preview.FillPreview();

        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Listing, L"An exported BASIC program lists");
        Assert::IsTrue (rig.browser.GetPreviewer().GetPreview().viewAs == ViewChoice::Default, L"Another file opens in its default view");
    }


    //  At an A2Pico card's root, the infobar has its drives in a sentence,
    //  and Repair for a settings file with CR LF line ends writes it with LF
    //  line ends. Another folder has no such bar.
    TEST_METHOD (CardBar_SummarizesAnA2PicoCardAndRepairsItsSettings)
    {
        Rig          rig;
        std::string  text = "[drives]\r\nnumber=2\r\n1=system.po\r\n";



        rig.Seed ("CassoExplorer/prodos.po", L"E:\\system.po");
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        AssertSucceeded (rig.fs.WriteAllText (L"E:\\A2retroNET.txt", text));
        rig.io.files["E:\\A2retroNET.txt"].assign (text.begin(), text.end());

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"E:\\"));
        rig.parts->listPane.FillList();

        DxuiInfoBar &  bar = rig.parts->listPane.GetBars().GetCardBar();

        Assert::IsTrue   (bar.IsVisible(), rig.browser.GetLocation().path.c_str());
        Assert::IsTrue   (bar.GetSeverity() == DxuiInfoBar::Severity::Warning, bar.GetText().c_str());
        Assert::IsTrue   (bar.GetText().starts_with (L"This A2Pico card is using 1 of its 2 drives.\n"), bar.GetText().c_str());
        Assert::AreEqual ((size_t) 2, bar.GetActionCount(), L"A2retroNET drives and Repair");

        //  After a second fill the buttons are laid out. New buttons were
        //  made on each fill before, with no bounds, and weren't drawn.
        rig.parts->listPane.FillList();
        Assert::IsTrue (bar.GetAction (0)->GetBounds().right > bar.GetAction (0)->GetBounds().left, L"the button has a place in the bar");

        //  Tab stops on each button, just before the list.
        rig.parts->input.SetFocusPane (ExplorerPane::List);
        PressKey (rig, VK_TAB, false, true);
        Assert::IsTrue   (rig.parts->input.GetFocusPane() == ExplorerPane::ListBar);
        Assert::AreEqual (2, bar.GetFocusStop(), L"the close box is last");
        PressKey (rig, VK_TAB, false, true);
        Assert::AreEqual (1, bar.GetFocusStop());
        PressKey (rig, VK_RETURN);

        Assert::AreEqual (std::string ("[drives]\nnumber=2\n1=system.po\n"), std::string (rig.io.files["E:\\A2retroNET.txt"].begin(), rig.io.files["E:\\A2retroNET.txt"].end()));

        //  The repaired file isn't on the in-memory file system the bar reads
        //  through IsA2PicoCard, so it is written there too.
        AssertSucceeded (rig.fs.WriteAllText (L"E:\\A2retroNET.txt", "[drives]\nnumber=2\n1=system.po\n"));
        rig.parts->listPane.FillList();
        Assert::IsTrue   (bar.GetSeverity() == DxuiInfoBar::Severity::Info, bar.GetText().c_str());
        Assert::AreEqual ((size_t) 1, bar.GetActionCount(), L"A2retroNET drives alone");

        rig.parts->input.SetFocusStop (FocusStop { FocusStop::Kind::ListBar, 1 });
        PressKey (rig, VK_ESCAPE);
        Assert::IsFalse (bar.IsVisible(), L"Esc closes the infobar");
        Assert::IsTrue  (rig.parts->input.GetFocusPane() == ExplorerPane::List);

        Assert::IsTrue  (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();
        Assert::IsFalse (bar.IsVisible());
    }


    //  In a folder on an A2Pico card, where a copy lands, an image with a
    //  ProDOS volume in DOS order is offered as a .po, which Convert to .po
    //  writes in its place. The .po is then offered as a free drive, which Set
    //  as drive sets.
    TEST_METHOD (CardBar_OffersAPoForAnImageA2retroNetDoesntRead)
    {
        Rig                rig;
        FixtureProvider    fixtures;
        std::vector<Byte>  po;
        std::vector<Byte>  dsk (NibbleFormat::kImageByteSize, 0);
        std::string        text = "[drives]\n";



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/prodos.po", po));

        for (size_t at = 0; at < po.size(); at++)
        {
            dsk[ProDosSkeleton::GetBlockByteOffset ((int) (at / 512), at % 512)] = po[at];
        }

        AssertSucceeded (rig.fs.WriteAllText (L"E:\\A2retroNET.txt", text));
        rig.io.files["E:\\A2retroNET.txt"].assign (text.begin(), text.end());
        AssertSucceeded (rig.fs.WriteAllText (L"E:\\games\\zork.dsk", std::string (dsk.begin(), dsk.end())));
        rig.io.files["E:\\games\\zork.dsk"]  = dsk;
        rig.io.stamps["E:\\games\\zork.dsk"] = FileStamp { dsk.size(), 100 };

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"E:\\games"));
        rig.parts->listPane.FillList();

        DxuiInfoBar &  bar = rig.parts->listPane.GetBars().GetCardBar();

        Assert::IsTrue   (bar.IsVisible());
        Assert::AreEqual (std::wstring (L"Only .po images can be mounted as drives. Convert \"zork.dsk\" to .po?"), bar.GetText());
        Assert::AreEqual ((size_t) 1, bar.GetActionCount());

        rig.Click (bar.GetAction (0)->GetBounds());

        Assert::IsTrue   (rig.io.files["E:\\games\\zork.po"] == po);
        Assert::IsFalse  (rig.io.files.contains ("E:\\games\\zork.dsk"), L"the .po replaces the .dsk");

        //  The .po isn't on the in-memory file system the bar lists the
        //  folder through, so it is written there too.
        AssertSucceeded (rig.fs.WriteAllText (L"E:\\games\\zork.po", std::string (po.begin(), po.end())));
        rig.io.stamps["E:\\games\\zork.po"] = FileStamp { po.size(), 100 };
        rig.parts->listPane.FillList();

        Assert::AreEqual (std::wstring (L"Drive 1 is free. Set \"zork.po\" as drive 1?"), bar.GetText());
        Assert::AreEqual ((size_t) 1, bar.GetActionCount());

        rig.parts->listPane.FillList();
        rig.Click (bar.GetAction (0)->GetBounds());

        Assert::AreEqual (std::string ("[drives]\n1=games/zork.po\n"), std::string (rig.io.files["E:\\A2retroNET.txt"].begin(), rig.io.files["E:\\A2retroNET.txt"].end()));
        Assert::IsFalse  (bar.IsVisible(), L"the .po is a drive");
    }


    //  Several images to convert are counted, rather than listed.
    TEST_METHOD (CardBar_CountsSeveralImagesToConvert)
    {
        Rig                rig;
        FixtureProvider    fixtures;
        std::vector<Byte>  po;
        std::vector<Byte>  dsk (NibbleFormat::kImageByteSize, 0);
        std::string        text = "[drives]\n";



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/prodos.po", po));

        for (size_t at = 0; at < po.size(); at++)
        {
            dsk[ProDosSkeleton::GetBlockByteOffset ((int) (at / 512), at % 512)] = po[at];
        }

        AssertSucceeded (rig.fs.WriteAllText (L"E:\\A2retroNET.txt", text));
        rig.io.files["E:\\A2retroNET.txt"].assign (text.begin(), text.end());

        for (const wchar_t * path : { L"E:\\games\\zork.dsk", L"E:\\games\\karateka.dsk", L"E:\\games\\choplifter.dsk" })
        {
            AssertSucceeded (rig.fs.WriteAllText (path, std::string (dsk.begin(), dsk.end())));
            rig.io.files[TextEncoding::WideToNarrow (path)]  = dsk;
            rig.io.stamps[TextEncoding::WideToNarrow (path)] = FileStamp { dsk.size(), 100 };
        }

        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"E:\\games"));
        rig.parts->listPane.FillList();

        DxuiInfoBar &  bar = rig.parts->listPane.GetBars().GetCardBar();

        Assert::IsTrue   (bar.IsVisible());
        Assert::AreEqual (std::wstring (L"Only .po images can be mounted as drives. Convert 3 images to .po?"), bar.GetText());
        Assert::AreEqual ((size_t) 1, bar.GetActionCount());
    }


    //  A control made with the window's CreateChild takes clicks with no
    //  routing written for it.
    TEST_METHOD (HandleMouse_RoutesToAControlNoPaneRoutes)
    {
        Rig              rig;
        DxuiButton     * plain   = nullptr;
        DxuiMouseEvent   mouse;
        RECT             list    = {};
        RECT             place   = {};
        int              clicks  = 0;



        rig.Open();

        plain = rig.window.CreateChild<DxuiButton> (L"Plain");

        plain->SetOnClick ([&clicks]() { clicks++; });

        //  In front of the list.
        list  = rig.parts->listPane.GetListView()->GetBounds();
        place = { list.left + 10, list.top + 10, list.left + 110, list.top + 40 };

        mouse.button      = DxuiMouseButton::Left;
        mouse.positionDip = { place.left + 5, place.top + 5 };

        plain->Layout (place, rig.scaler);

        for (DxuiMouseEventKind kind : { DxuiMouseEventKind::Down, DxuiMouseEventKind::Up })
        {
            mouse.kind = kind;
            Assert::IsTrue (rig.parts->input.HandleMouse (mouse));
        }

        Assert::AreEqual (1, clicks, L"the press and release went to the control");

        //  A press on the control, then a release off it: no click, and the
        //  control has the release.
        mouse.kind = DxuiMouseEventKind::Down;
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse));

        mouse.kind        = DxuiMouseEventKind::Up;
        mouse.positionDip = { place.right + 200, place.bottom + 200 };
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse), L"the release goes to the control pressed");
        Assert::AreEqual (1, clicks);
    }


    //  A pane's mouse handler is called in place of its control's OnMouse,
    //  and a press it takes has the release, wherever the pointer is.
    TEST_METHOD (HandleMouse_CallsAPaneMouseHandlerForItsControl)
    {
        Rig                              rig;
        DxuiButton                     * button = nullptr;
        DxuiMouseEvent                   mouse;
        RECT                             list   = {};
        RECT                             place  = {};
        int                              clicks = 0;
        std::vector<DxuiMouseEventKind>  seen;



        rig.Open();

        button = rig.window.CreateChild<DxuiButton> (L"Handled");
        button->SetOnClick ([&clicks]() { clicks++; });
        rig.window.SetMouseHandler (button, [&seen] (const DxuiMouseEvent & ev)
        {
            seen.push_back (ev.kind);
            return ev.kind != DxuiMouseEventKind::Move;
        });

        list  = rig.parts->listPane.GetListView()->GetBounds();
        place = { list.left + 10, list.top + 10, list.left + 110, list.top + 40 };
        button->Layout (place, rig.scaler);

        mouse.button      = DxuiMouseButton::Left;
        mouse.positionDip = { place.left + 5, place.top + 5 };
        mouse.kind        = DxuiMouseEventKind::Down;
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse));

        mouse.kind        = DxuiMouseEventKind::Up;
        mouse.positionDip = { place.right + 200, place.bottom + 200 };
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse));

        Assert::IsTrue  (std::find (seen.begin(), seen.end(), DxuiMouseEventKind::Down) != seen.end());
        Assert::IsTrue  (std::find (seen.begin(), seen.end(), DxuiMouseEventKind::Up)   != seen.end(), L"the release goes to the handler of the control pressed");
        Assert::AreEqual (0, clicks, L"the control's OnMouse isn't called");
    }


    //  A button on the navigation toolbar and one on the command bar under
    //  it each take a click through the window's input, each from its row.
    TEST_METHOD (HandleMouse_ClicksTheNavigationToolbarAndTheCommandBar)
    {
        Rig    rig;
        RECT   up      = {};
        RECT   preview = {};
        bool   shown   = false;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));

        Assert::IsTrue (rig.parts->toolbars.GetNavToolbar().TryGetEntryRect (CassoExplorerCommands::kUp, up));
        rig.Click (up);
        Assert::AreEqual (std::wstring (L"C:\\"), rig.browser.GetLocation().path, L"Up went to the folder above");

        shown = rig.parts->commands.Find (CassoExplorerCommands::kTogglePreview)->IsChecked();

        Assert::IsTrue (rig.parts->toolbars.GetCommandBar().TryGetEntryRect (CassoExplorerCommands::kTogglePreview, preview));
        rig.Click (preview);
        Assert::AreNotEqual (shown, rig.parts->commands.Find (CassoExplorerCommands::kTogglePreview)->IsChecked(), L"Preview turned the pane on or off");
    }


    //  While a rename is open, a press outside the box ends it, and goes on
    //  to what is under the pointer.
    TEST_METHOD (HandleMouse_APressOutsideARenameEndsIt)
    {
        Rig             rig;
        DxuiMouseEvent  mouse;
        RECT            tree  = {};



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();
        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"a.dsk"));

        rig.parts->rename.BeginRename();
        Assert::IsTrue (rig.parts->rename.IsRenaming());

        tree              = rig.parts->treePane.GetBounds();
        mouse.button      = DxuiMouseButton::Left;
        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.positionDip = { (tree.left + tree.right) / 2, tree.bottom - 10 };

        Assert::IsTrue  (rig.parts->input.HandleMouse (mouse), L"the tree under the pointer takes the press");
        Assert::IsFalse (rig.parts->rename.IsRenaming(), L"and the rename is over");
        Assert::IsTrue  (rig.parts->input.GetFocusPane() == ExplorerPane::Tree);
    }


    //  F10 moves the keyboard to the command bar's first button, +New, and
    //  Esc returns it to the list.
    TEST_METHOD (HandleKey_F10_FocusesNew_AndEscReturns)
    {
        Rig  rig;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();
        rig.parts->input.SetFocusPane (ExplorerPane::List);

        PressKey (rig, VK_F10);

        Assert::IsTrue   (rig.parts->input.GetFocusPane() == ExplorerPane::CommandBar);
        Assert::AreEqual ((int) CassoExplorerCommands::kNew, rig.parts->toolbars.GetCommandBar().GetEntryCommandId (rig.parts->toolbars.GetCommandBar().GetFocusIndex()));

        PressKey (rig, VK_ESCAPE);

        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::List, L"Esc returns the keyboard to the list");
    }


    //  The pane turned on with no file selected is open, with File
    //  Explorer's message in it.
    TEST_METHOD (Preview_OnWithNoFileSelected_IsOpenWithItsMessage)
    {
        Rig  rig;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();
        rig.parts->listPane.SetListSelection ({});

        rig.prefs.previewVisible = true;
        rig.parts->preview.FillPreview();

        Assert::IsTrue   (rig.parts->preview.IsShown());
        Assert::AreEqual (std::wstring (L"Select a file to preview."), rig.parts->preview.GetMessageText());
    }


    //  The label of the first row of the menu last built; empty when none was.
    static std::wstring GetMenuLabel (Rig & rig)
    {
        auto &  commands = rig.parts->menus.GetMenuCommands();



        return commands.empty() ? std::wstring() : commands.front()->label;
    }


    //  A right press at `at`, then its release or the pointer leaving the
    //  window, returning the label of the menu built at each step.
    static std::pair<std::wstring, std::wstring> RightClick (Rig & rig, POINT at, bool leave)
    {
        DxuiMouseEvent  mouse;
        std::wstring    afterPress;



        rig.parts->menus.GetMenuCommands().clear();

        mouse.button      = DxuiMouseButton::Right;
        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.positionDip = at;
        rig.parts->input.HandleMouse (mouse);
        afterPress = GetMenuLabel (rig);

        if (leave)
        {
            mouse.kind = DxuiMouseEventKind::Leave;
            rig.parts->input.HandleMouse (mouse);
        }

        mouse.kind = DxuiMouseEventKind::Up;
        rig.parts->input.HandleMouse (mouse);

        return { afterPress, GetMenuLabel (rig) };
    }


    //  A right-click on a tab or on the address bar opens its menu as the
    //  button comes up, and none when the pointer left the window first.
    TEST_METHOD (RightClick_TabAndAddressBar_OpenTheirMenusOnTheRelease)
    {
        Rig             rig;
        DxuiHwndSource  popup;
        RECT            tab     = {};
        RECT            address = {};



        rig.window.popupHost = &popup;
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));

        tab     = rig.parts->tabManager.GetTabRect (0);
        address = rig.parts->addressBar.GetAddressBounds();

        for (const std::pair<RECT, std::wstring> & place : { std::pair { tab, std::wstring (L"&Close tab") }, std::pair { address, std::wstring (L"&Copy Address") } })
        {
            const RECT                            & r       = place.first;
            POINT                                   at      = { (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
            std::pair<std::wstring, std::wstring>   clicked = RightClick (rig, at, false);
            std::pair<std::wstring, std::wstring>   left    = RightClick (rig, at, true);

            Assert::AreEqual (std::wstring(), clicked.first, L"no menu on the press");
            Assert::AreEqual (place.second, clicked.second);
            Assert::AreEqual (std::wstring(), left.second, L"no menu once the pointer left the window");
        }
    }


    //  The Menu key and Shift+F10 open the tab strip's and the address bar's
    //  menus, and the address bar's goes to its text box while it is edited.
    TEST_METHOD (MenuKey_TabsAndAddressBar_OpenTheirMenus)
    {
        Rig             rig;
        DxuiHwndSource  popup;



        rig.window.popupHost = &popup;
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));

        rig.parts->menus.GetMenuCommands().clear();
        rig.parts->input.SetFocusPane (ExplorerPane::Tabs);
        PressKey (rig, VK_APPS);
        Assert::AreEqual (std::wstring (L"&Close tab"), GetMenuLabel (rig));

        rig.parts->menus.GetMenuCommands().clear();
        rig.parts->input.SetFocusPane (ExplorerPane::Address);
        PressKey (rig, VK_F10, false, true);
        Assert::AreEqual (std::wstring (L"&Copy Address"), GetMenuLabel (rig));

        rig.parts->addressBar.BeginEdit();
        Assert::IsFalse (rig.parts->addressBar.ShowKeyboardMenu());
    }


    //  With the navigation pane hidden, Tab goes from the tab strip to the
    //  list and back.
    TEST_METHOD (HandleKey_TabPassesOverAHiddenNavigationPane)
    {
        Rig           rig;
        DxuiKeyEvent  tab;



        rig.prefs.navigationPane = false;
        rig.Open();
        rig.parts->input.SetFocusPane (ExplorerPane::Tabs);

        tab.kind = DxuiKeyEventKind::Down;
        tab.vk   = VK_TAB;
        Assert::IsTrue (rig.parts->input.HandleKey (tab));
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::List);

        tab.shift = true;
        Assert::IsTrue (rig.parts->input.HandleKey (tab));
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::Tabs);
    }


    //  Hiding the navigation pane moves focus from the tree to the list, and
    //  the tree can't take focus until the pane is visible.
    TEST_METHOD (NavigationPane_HiddenWithTheFocus_MovesItToTheList)
    {
        Rig  rig;



        rig.Open();
        rig.parts->input.SetFocusPane (ExplorerPane::Tree);

        rig.prefs.navigationPane = false;
        rig.parts->layout.RecomputeLayout();
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::List);

        rig.parts->input.SetFocusPane (ExplorerPane::Tree);
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::List);

        rig.prefs.navigationPane = true;
        rig.parts->layout.RecomputeLayout();
        rig.parts->input.SetFocusPane (ExplorerPane::Tree);
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::Tree);
    }


    //  A press in the list or the tree moves focus to it, through the
    //  window's input with no routing in the pane.
    TEST_METHOD (HandleMouse_PressInTheListOrTreeMovesFocusToIt)
    {
        Rig             rig;
        RECT            list  = {};
        RECT            tree  = {};
        DxuiMouseEvent  mouse;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
        rig.Open();
        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
        rig.parts->listPane.FillList();

        list = rig.parts->listPane.GetListView()->GetBounds();
        tree = rig.parts->treePane.GetBounds();

        rig.parts->input.SetFocusPane (ExplorerPane::Tree);

        mouse.button      = DxuiMouseButton::Left;
        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.positionDip = { (list.left + list.right) / 2, list.bottom - 10 };
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse));
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::List);

        mouse.kind = DxuiMouseEventKind::Up;
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse));

        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.positionDip = { (tree.left + tree.right) / 2, tree.bottom - 10 };
        Assert::IsTrue (rig.parts->input.HandleMouse (mouse));
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::Tree);
    }


    //  In the large icon view, at 100% and at 150%, a disk image in a folder
    //  has its picture in place of the floppy, made at a size that covers
    //  the view's icon.
    TEST_METHOD (IconViews_DrawADiskImagesThumbnail_At100And150Percent)
    {
        for (UINT dpi : { 96u, 144u })
        {
            Rig               rig;
            FakeDiskPictures  pictures;
            bool              loaded  = false;
            int               iconPx  = 0;



            rig.app.pictures = &pictures;
            rig.scaler.SetDpi (dpi);
            rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
            rig.Open();
            Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));

            rig.parts->listPane.GetColumns().SetView (DxuiListView::View::LargeIcons);
            rig.parts->layout.RecomputeLayout();
            rig.parts->listPane.FillList();

            iconPx = rig.parts->listPane.GetListView()->GetViewIconPx();
            Assert::IsTrue (iconPx > 0);

            loaded = Rig::WaitFor (rig, [&rig]()
            {
                const std::vector<DxuiListView::Cell> &  cells = rig.parts->listPane.GetListRowCells (0);

                return !cells.empty() && cells[0].icon != nullptr && !cells[0].icon->bgraPremul.empty()
                    && cells[0].icon->bgraPremul[0] == FakeDiskPictures::kColor;
            });

            Assert::IsTrue (loaded, std::format (L"The row's icon is the picture at {} dpi", dpi).c_str());
            Assert::IsFalse (pictures.GetLoaded().empty());
            Assert::AreEqual (std::wstring (L"C:\\Disks\\a.dsk"), pictures.GetLoaded()[0].first);
            Assert::IsTrue (pictures.GetLoaded()[0].second >= iconPx, std::format (L"A picture of {} px for an icon of {} px at {} dpi", pictures.GetLoaded()[0].second, iconPx, dpi).c_str());
        }
    }


    TEST_METHOD (HandleTimer_TakesTheWindowsTimersButTheTick)
    {
        Rig  rig;



        rig.Open();

        for (AppTimerId timer : { AppTimerId::ExplorerFolder, AppTimerId::ExplorerRecycleBin, AppTimerId::ExplorerRefresh })
        {
            Assert::IsTrue (rig.parts->HandleTimer ((UINT_PTR) timer));
        }

        Assert::IsFalse (rig.parts->HandleTimer ((UINT_PTR) AppTimerId::ExplorerTooltip));
    }


    //  A move that stays on one tree row doesn't repaint the window; a move to
    //  another row does.
    TEST_METHOD (TreeHover_RepaintsOnlyWhenTheRowChanges)
    {
        Rig             rig;
        DxuiMouseEvent  mouse;
        RECT            tree   = {};
        POINT           other  = {};
        int             before = 0;



        rig.Open();
        rig.parts->layout.RecomputeLayout();

        tree  = rig.parts->treePane.GetBounds();
        other = { tree.left + 40, tree.top + 4 };

        Assert::IsTrue (rig.parts->treePane.GetVisibleCount() >= 2, L"the tree has rows");

        mouse.kind        = DxuiMouseEventKind::Move;
        mouse.positionDip = { tree.left + 40, tree.top + 4 };
        rig.parts->input.HandleMouse (mouse);

        mouse.positionDip.x += 3;
        before = rig.window.invalidates;
        rig.parts->input.HandleMouse (mouse);
        Assert::AreEqual (before, rig.window.invalidates, L"the same row");

        while (other.y < tree.bottom && rig.parts->treePane.HitTestRow (other) == rig.parts->treePane.HitTestRow (mouse.positionDip))
        {
            other.y++;
        }

        mouse.positionDip = other;
        rig.parts->input.HandleMouse (mouse);
        Assert::IsTrue (rig.window.invalidates > before, L"another row");
    }
};
