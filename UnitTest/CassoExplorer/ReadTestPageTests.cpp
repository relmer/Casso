#include "Pch.h"

#include "../HResultAssert.h"
#include "../CassoLink/Diagnostics/FakeRecoveryLink.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Window/DiskFileList.h"
#include "CassoExplorer/Window/ReadTestPage.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "CassoExplorer/Window/RunPage.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPageTests
//
//  The read test's page with no window: its text and its walk before, during,
//  and after a test, the read of the same disk in another drive, the saved image,
//  and the saved run's page.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReadTestPageTests)
{
public:

    static constexpr RECT  kContent = { 0, 0, 900, 700 };


    static ReadTestPage::DriveRef  MakeDrive (const char * id, int number, const wchar_t * label)
    {
        ReadTestPage::DriveRef  drive;



        drive.id           = id;
        drive.link         = "Home";
        drive.drive.number = number;
        drive.drive.slot   = 6;
        drive.drive.label  = label;

        return drive;
    }


    static void  RunTest (ReadTestPage & page, bool hasErrors)
    {
        FakeRecoveryLink  link;



        if (hasErrors)
        {
            link.failures[{ 28, 3 }] = FakeRecoveryLink::kNeverReads;
            link.failures[{ 29, 4 }] = 1;
        }

        page.GetRun().Start();
        AssertSucceeded (page.GetRun().RunTest (link));
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);
    }


    static void  Press (ReadTestPage & page, const std::wstring & label)
    {
        DxuiButton  * button = nullptr;



        page.ClearFocus();
        page.HandleFocusEntered (true);

        for (int step = 0; step < 20 && button == nullptr; step++)
        {
            DxuiKeyEvent  tab;

            button = dynamic_cast<DxuiButton *> (page.GetFocusedControl());
            button = button != nullptr && button->GetAccessibleName() == label ? button : nullptr;

            tab.kind = DxuiKeyEventKind::Down;
            tab.vk   = VK_TAB;

            if (button == nullptr && !page.HandleTabKey (tab))
            {
                break;
            }
        }

        Assert::IsNotNull (button, (L"no button " + label).c_str());
        button->Click();
    }





    static void  PressKeyOnPicker (ReadTestPage & page, WPARAM vk)
    {
        DxuiKeyEvent  key;



        page.ClearFocus();
        page.HandleFocusEntered (true);

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_TAB;

        while (page.GetFocusedControl() != page.GetView().GetPicker())
        {
            Assert::IsTrue (page.HandleTabKey (key), L"Tab visits Disk | Grid");
        }

        key.vk = vk;
        Assert::IsTrue (page.HandleKey (key));
    }


    TEST_METHOD (Walk_EachState_VisitsEveryControl)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<ReadTestPage>    owner = std::make_unique<ReadTestPage> (rig.parts->context, host);
        ReadTestPage                   & page  = *owner;



        page.Create();
        page.Open   (MakeDrive ("d1", 1, L"Built-in"));
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk   (page, L"Read test setup");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Read test setup");

        page.GetRun().Start();
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);
        Assert::IsTrue (page.IsRunning());
        DriveTestWalkAsserts::AssertPageWalk   (page, L"Read test running");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Read test running");
    }


    TEST_METHOD (Ended_IsPassedToTheWindowOnce_AndEveryControlIsVisited)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<ReadTestPage>    owner = std::make_unique<ReadTestPage> (rig.parts->context, host);
        ReadTestPage                   & page  = *owner;
        int                              ended = 0;



        page.SetOnRunEnded ([&ended] (const std::string &, ReadTestRun &) { ended++; return std::string ("r1"); });
        page.SetGetOtherDrives ([] (const std::string &) { return std::vector { MakeDrive ("d2", 2, L"External") }; });
        page.SetOnVerify ([] (const std::string &) {});
        page.Create();
        page.Open (MakeDrive ("d1", 1, L"Built-in"));
        RunTest (page, true);
        page.Refresh();

        Assert::AreEqual (1, ended);
        Assert::IsNotNull (page.GetView().GetPicture (0));
        Assert::IsNull (page.GetView().GetPicture (1));
        DriveTestWalkAsserts::AssertPageWalk   (page, L"Read test ended");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Read test ended");
    }


    //  The verdict is in the status row, and Read again starts the test at once.
    //  The rig has no link, so the test can't start, and the status row has why.
    TEST_METHOD (Ended_StatusHasTheVerdict_AndReadAgainStartsAtOnce)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<ReadTestPage>    owner = std::make_unique<ReadTestPage> (rig.parts->context, host);
        ReadTestPage                   & page  = *owner;



        page.Create();
        page.Open (MakeDrive ("d1", 1, L"Built-in"));
        RunTest (page, true);

        Assert::AreEqual (ReadTestVerdict::GetHeading (page.GetRun().GetData()), page.GetStateLabel()->GetText());
        Assert::IsTrue (page.GetTimeLabel()->GetText().starts_with (L"Took "));
        Assert::IsTrue (page.GetHealth() == DriveTestTreeModel::GetReadHealth (page.GetRun().GetData()));
        Assert::IsTrue (page.GetHealth() != DriveHealth::Untested);

        Press (page, L"Read again");
        page.ApplyPending();
        Assert::IsTrue (page.GetRun().GetState() == ReadTestRun::State::Setup);
        Assert::AreEqual (std::wstring (L"The read test couldn't be started."), page.GetStateLabel()->GetText());
        Assert::IsTrue (page.GetTimeLabel()->GetText().empty());
    }



    TEST_METHOD (ReadInAnotherDrive_AfterOk_ComparesTheTwoTests)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<ReadTestPage>    owner  = std::make_unique<ReadTestPage> (rig.parts->context, host);
        ReadTestPage                   & page   = *owner;
        std::string                      opened;



        page.SetOnRunEnded     ([] (const std::string &, ReadTestRun &) { return std::string ("r1"); });
        page.SetGetOtherDrives ([] (const std::string &) { return std::vector { MakeDrive ("d2", 2, L"External") }; });
        page.SetOnReadOther    ([&] (const std::string & id) { opened = id; page.Open (MakeDrive ("d2", 2, L"External")); });
        page.Create();
        page.Open (MakeDrive ("d1", 1, L"Built-in"));
        RunTest (page, true);

        rig.boxes->answer = IDCANCEL;
        Press (page, L"Read in another drive");
        page.ApplyPending();
        Assert::IsTrue (opened.empty(), L"Cancel stays on the page");

        rig.boxes->answer = IDOK;
        Press (page, L"Read in another drive");
        page.ApplyPending();
        Assert::AreEqual (std::string ("d2"), opened);
        Assert::IsTrue (page.IsComparing());

        RunTest (page, true);
        Assert::IsNotNull (page.GetView().GetPicture (0));
        Assert::IsNotNull (page.GetView().GetPicture (1));
        Assert::IsTrue (page.GetView().GetPicture (1)->GetCells()[28 * 16 + 3].isCommon);
        Assert::AreEqual (std::string ("r1"), page.GetRun().GetData().comparedRunId);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Read test compared");
    }


    TEST_METHOD (DiskOrGrid_ChangesThePicture_ByTheArrowKeys)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<ReadTestPage>    owner = std::make_unique<ReadTestPage> (rig.parts->context, host);
        ReadTestPage                   & page  = *owner;



        page.Create();
        page.Open (MakeDrive ("d1", 1, L"Built-in"));
        RunTest (page, false);

        PressKeyOnPicker (page, VK_RIGHT);
        Assert::IsTrue (page.GetView().GetPicture (0)->IsGridShown());

        RunTest (page, false);
        Assert::IsTrue (page.GetView().GetPicture (0)->IsGridShown(), L"the next run's results are a grid too");

        Assert::AreEqual (1, page.GetView().GetPicker()->GetSelected());
        PressKeyOnPicker (page, VK_LEFT);
        Assert::IsFalse (page.GetView().GetPicture (0)->IsGridShown());
    }


    TEST_METHOD (GetMissingText_HasTheCountOfUnreadableSectors)
    {
        ReadCounts  counts;



        counts.unreadable = 1;
        Assert::AreEqual<std::wstring> (L"The image is saved. The unreadable sector was written as zeros.", DiskImageSaver::GetMissingText (counts));

        counts.unreadable = 13;
        Assert::AreEqual<std::wstring> (L"The image is saved. The 13 unreadable sectors were written as zeros.", DiskImageSaver::GetMissingText (counts));
    }


    TEST_METHOD (GetMissingText_AStoppedTest_HasTheCountNotRead)
    {
        ReadCounts  counts;



        counts.notRead = 464;
        Assert::AreEqual<std::wstring> (L"A partial image is saved. The 464 unread sectors were written as zeros.", DiskImageSaver::GetMissingText (counts));

        counts.unreadable = 13;
        Assert::AreEqual<std::wstring> (L"A partial image is saved. The 13 unreadable sectors and the 464 unread sectors were written as zeros.", DiskImageSaver::GetMissingText (counts));
    }


    //  The //c's drives have no slot in the catalog, and a report with slot
    //  zero can't be saved.
    TEST_METHOD (TryFind_AppleIIcDrive_IsInSlot6)
    {
        DriveTestPagesFixture     fixture;
        DiagnosticCatalogData     catalog = fixture.store.GetCatalog();
        ReadTestDrives::DriveRef  drive;
        std::string               id      = fixture.FindDriveAt (DrivePositionKind::Slot, 1);
        ReadTestRun               run;
        FakeRecoveryLink          link;
        DiagnosticRun             saved;



        for (Drive & each : catalog.drives)
        {
            if (each.id == id)
            {
                each.position            = {};
                each.position.kind       = DrivePositionKind::BuiltIn;
                each.position.controller = DriveController::Iwm;
            }
        }

        Assert::IsTrue (ReadTestDrives::TryFind (catalog, fixture.connections, id, drive));
        Assert::AreEqual<int> (6, drive.drive.slot);
        Assert::IsTrue (drive.drive.controller == DriveController::Iwm);

        run.SetDrive (drive.drive);
        run.Start();
        AssertSucceeded (run.RunTest (link));
        Assert::IsTrue (run.Refresh());
        AssertSucceeded (run.BuildRun (fixture.kNow, saved));
        Assert::IsTrue (saved.reports[0].drive.controller == DriveController::Iwm);
    }


    TEST_METHOD (GetText_DrivesWithTheSameLabel_HaveTheirComputers)
    {
        ReadTestDrives::DriveRef               self    = MakeDrive ("d1", 1, L"Built-in");
        ReadTestDrives::DriveRef               builtIn = MakeDrive ("d2", 1, L"Built-in");
        ReadTestDrives::DriveRef               doug    = MakeDrive ("d3", 2, L"Doug");
        std::vector<ReadTestDrives::DriveRef>  others;



        self.computer    = L"Desk";
        builtIn.computer = L"Den";
        doug.computer    = L"Den";
        others           = { builtIn, doug };

        Assert::AreEqual (std::wstring (L"Built-in on Den"), ReadTestDrives::GetText (builtIn, others, self));
        Assert::AreEqual (std::wstring (L"Doug"),            ReadTestDrives::GetText (doug,    others, self));
    }


    TEST_METHOD (Start_WithTheKeyboard_FocusesStop)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<ReadTestPage>    owner = std::make_unique<ReadTestPage> (rig.parts->context, host);
        ReadTestPage                   & page  = *owner;



        page.Create();
        page.Open   (MakeDrive ("d1", 1, L"Built-in"));
        page.Layout (kContent);
        page.HandleFocusEntered (true);

        page.GetRun().Start();
        page.Refresh();
        page.ApplyPending();

        Assert::IsNotNull (page.GetFocusedControl());
        Assert::AreEqual (std::wstring (L"Stop"), page.GetFocusedControl()->GetAccessibleName());
    }


    TEST_METHOD (SavedRun_OpensWithThePicture)
    {
        DriveTestPagesFixture   fixture;
        FakeDriveTestHost       host;
        RunPage                 page (host, fixture.services);
        ReadTestRun               run;
        FakeRecoveryLink          link;
        DiagnosticRun             saved;
        ReadTestDrives::DriveRef  drive;
        std::string               driveId;



        Assert::IsTrue (ReadTestDrives::TryFind (fixture.store.GetCatalog(), fixture.connections, fixture.FindDriveAt (DrivePositionKind::Slot, 1), drive));
        Assert::AreEqual<size_t> (1, ReadTestDrives::ListOthers (fixture.store.GetCatalog(), fixture.connections, drive.id).size());

        run.SetDrive (drive.drive);
        run.Start();
        link.failures[{ 28, 3 }] = FakeRecoveryLink::kNeverReads;
        AssertSucceeded (run.RunTest (link));
        Assert::IsTrue (run.Refresh());
        AssertSucceeded (run.BuildRun (fixture.kNow, saved));
        AssertSucceeded (fixture.recorder.RecordRun (fixture.kLink, 1, saved, driveId));
        Assert::AreEqual (drive.id, driveId);
        fixture.runs[driveId] = { saved };

        page.Create();
        page.Open   (driveId, saved.id);
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Saved read test");
        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (saved) == DriveHealth::Bad);
        Assert::IsTrue (RunPageModel::GetTitleText (saved).starts_with (L"Read test, "));

        fixture.Disconnect();
        Assert::IsFalse (ReadTestDrives::TryFind (fixture.store.GetCatalog(), fixture.connections, driveId, drive), L"a drive that isn't connected can't read");
    }
};





