#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "DriveRunFixtures.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Window/DriveHistoryList.h"
#include "CassoExplorer/Window/DriveHistoryPage.h"
#include "CassoExplorer/Window/DrivePage.h"
#include "CassoExplorer/Window/DriveTestBadge.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Window/DriveTestWalk.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/Window/RunPage.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPagesTests
//
//  The pages of the drive test window with no window: each is laid out before
//  its controls exist, after they do, and when it is opened, since the window
//  lays out every page when it opens, and a saved run's page shows every kind
//  of run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestPagesTests)
{
public:
    using End     = DriveRunFixtures::End;
    using Fixture = DriveTestPagesFixture;

    static constexpr RECT  kContent = { 0, 0, 900, 700 };



    TEST_METHOD (ComputerPage_LayoutBeforeCreate_AndAfterCreate_DoesNotFail)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        ComputerPage       page (host, fixture.services);



        page.Layout (kContent);
        page.Create();
        page.Layout (kContent);
        page.Open (fixture.computerId);
        page.Layout (kContent);

        Assert::IsTrue (page.IsShowing());
    }



    TEST_METHOD (DrivePage_LayoutBeforeCreate_AndAfterCreate_DoesNotFail)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        DrivePage          page (host, fixture.services);



        fixture.Save (DriveTestKind::Speed, End::Complete);

        page.Layout (kContent);
        page.Create();
        page.Layout (kContent);
        page.Open (fixture.driveId);
        page.Layout (kContent);

        Assert::IsTrue (page.IsShowing());
    }



    TEST_METHOD (RunPage_LayoutBeforeCreate_AndAfterCreateWithNoRun_DoesNotFail)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        RunPage            page (host, fixture.services);



        page.Layout (kContent);
        page.Create();
        page.Layout (kContent);

        Assert::IsFalse (page.IsShowing());
    }



    TEST_METHOD (RunPage_EachKindAndEnd_OpensAndLaysOut)
    {
        for (DriveTestKind kind : { DriveTestKind::Speed, DriveTestKind::Verify, DriveTestKind::Capture, DriveTestKind::Stepper })
        {
            for (End end : { End::Complete, End::Canceled, End::Failed })
            {
                Fixture            fixture;
                FakeDriveTestHost  host;
                RunPage            page (host, fixture.services);
                std::string        runId = fixture.Save (kind, end);



                page.Create();
                page.Open (fixture.driveId, runId);
                page.Layout (kContent);

                Assert::IsTrue (page.IsShowing());
                Assert::IsTrue (page.GetModel().IsValid());
                Assert::AreEqual<size_t> (1, page.GetModel().GetSections().size());
            }
        }
    }



    TEST_METHOD (RunPage_ARunThatIsNotSaved_HasTheMissingNote)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        RunPage            page (host, fixture.services);



        fixture.Save (DriveTestKind::Speed, End::Complete);

        page.Create();
        page.Open (fixture.driveId, "gone");
        page.Layout (kContent);

        Assert::IsTrue (page.IsShowing());
        Assert::IsFalse (page.GetModel().IsValid());
    }



    TEST_METHOD (RunPage_Tab_VisitsTheGoToDriveLink_TheTestButton_AndTheGrid)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        RunPage            page (host, fixture.services);
        DxuiKeyEvent       tab;
        std::string        runId = fixture.Save (DriveTestKind::Verify, End::Complete);



        tab.vk = VK_TAB;

        page.Create();
        page.Open (fixture.driveId, runId);
        page.Layout (kContent);
        page.HandleFocusEntered (true);

        Assert::IsNotNull (page.GetFocusedControl());
        Assert::IsTrue (page.HandleTabKey (tab), L"the button that picks the disk is a stop after the link");
        Assert::IsTrue (page.GetFocusedControl() == page.GetDiskView().GetButton (0));
        Assert::IsTrue (page.HandleTabKey (tab), L"the button that tests the drive again is next");
        Assert::IsNotNull (dynamic_cast<DxuiButton *> (page.GetFocusedControl()));
        Assert::IsTrue (page.HandleTabKey (tab), L"the sectors are a stop after the button");
        Assert::IsNotNull (dynamic_cast<DriveVerifyGrid *> (page.GetFocusedControl()));

        tab.vk = VK_RIGHT;
        Assert::IsTrue (page.HandleKey (tab));
        Assert::AreEqual (1, dynamic_cast<DriveVerifyGrid *> (page.GetFocusedControl())->GetTips().GetSelectedCol(), L"an arrow key moves between the sectors");
    }



    TEST_METHOD (RunPage_TheScrollKeys_AreHandledOnlyWhileShowing)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        RunPage            page (host, fixture.services);
        DxuiKeyEvent       key;
        std::string        runId = fixture.Save (DriveTestKind::Speed, End::Complete);



        key.vk = VK_NEXT;

        page.Create();
        Assert::IsFalse (page.HandleKey (key), L"before the page is shown");

        page.Open (fixture.driveId, runId);
        page.Layout (kContent);
        Assert::IsTrue (page.HandleKey (key));

        key.vk = VK_F5;
        Assert::IsFalse (page.HandleKey (key));
    }



    TEST_METHOD (RunPage_HasNoRename)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        RunPage            page (host, fixture.services);



        Assert::IsFalse (page.BeginRename());
    }



    TEST_METHOD (DriveTestPage_LayoutBeforeCreate_AndWhenNoPageHasBeenShown_DoesNotFail)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        DriveTestPage           page (rig.parts->context, host);



        page.Layout (kContent);
        page.Create();
        page.Layout (kContent);

        Assert::IsFalse (page.IsShowing());
    }



    TEST_METHOD (DriveTestPage_LaidOutWithNoRunEnded_CallsNoRunEndedFunction)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        DriveTestPage           page (rig.parts->context, host);
        int                     ended = 0;



        page.SetOnRunEnded ([&ended] (const std::string &, DriveTestKind, const DriveTestPageModel &) { ended++; });
        page.Create();
        page.Layout (kContent);

        Assert::AreEqual (0, ended, L"no run ended");
    }



    //  The window's walk, from a state of the computer page, with the Export
    //  report button when the computer has one to export: none, as a computer
    //  is not a drive.
    TEST_METHOD (Walk_ComputerPage_ConnectedAndNot)
    {
        for (bool isConnected : { true, false })
        {
            Fixture            fixture;
            FakeDriveTestHost  host;
            ComputerPage       page (host, fixture.services);
            std::wstring       state = isConnected ? L"Computer connected" : L"Computer not connected";



            if (!isConnected)
            {
                fixture.Disconnect();
            }

            page.Create();
            page.Open (fixture.computerId);
            page.Layout (kContent);

            DriveTestWalkAsserts::AssertPageWalk (page, state.c_str(), true);
            DriveTestWalkAsserts::AssertWindowWalk (page, false, false, state.c_str());
        }
    }



    TEST_METHOD (ComputerPage_EscapeInAnOpenDropDown_ClosesTheListOnly)
    {
        DriveTestPagesFixture  fixture;
        FakeDriveTestHost      host;
        ComputerPage           page (host, fixture.services);
        DxuiComboBox         * combo = nullptr;
        DxuiKeyEvent           tab;
        DxuiKeyEvent           enter;
        DxuiKeyEvent           escape;



        tab.kind    = DxuiKeyEventKind::Down;
        tab.vk      = VK_TAB;
        enter.kind  = DxuiKeyEventKind::Down;
        enter.vk    = VK_RETURN;
        escape.kind = DxuiKeyEventKind::Down;
        escape.vk   = VK_ESCAPE;

        page.Create();
        page.Open (fixture.computerId);
        page.Layout (kContent);
        page.ClearFocus();
        page.HandleFocusEntered (true);

        combo = dynamic_cast<DxuiComboBox *> (page.GetFocusedControl());

        while (combo == nullptr && page.HandleTabKey (tab))
        {
            combo = dynamic_cast<DxuiComboBox *> (page.GetFocusedControl());
        }

        Assert::IsNotNull (combo);
        Assert::IsFalse (page.IsEditing());

        Assert::IsTrue (page.HandleKey (enter));
        Assert::IsTrue (combo->IsOpen());
        Assert::IsTrue (page.IsEditing());

        Assert::IsTrue (page.HandleKey (escape));
        Assert::IsFalse (combo->IsOpen());
        Assert::IsFalse (page.IsEditing());
    }



    TEST_METHOD (ComputerPage_RefreshDuringARename_WaitsForItsEnd)
    {
        DriveTestPagesFixture  fixture;
        FakeDriveTestHost      host;
        ComputerPage           page (host, fixture.services);
        DxuiKeyEvent           escape;



        escape.kind = DxuiKeyEventKind::Down;
        escape.vk   = VK_ESCAPE;

        page.Create();
        page.Open (fixture.computerId);
        page.Layout (kContent);

        Assert::IsTrue (page.BeginRename());

        page.Refresh();
        page.ApplyPending();
        Assert::IsTrue (page.IsEditing(), L"the name being typed isn't lost");

        page.HandleKey (escape);
        host.invalidates = 0;
        page.ApplyPending();

        Assert::IsFalse (page.IsEditing());
        Assert::AreNotEqual (0, host.invalidates, L"the rebuild is made after the rename");
    }



    TEST_METHOD (ComputerPage_PositionWithNoDrive_HasNothingSelected)
    {
        DriveTestPagesFixture  fixture;
        FakeDriveTestHost      host;
        ComputerPage           page (host, fixture.services);
        DxuiComboBox         * combo = nullptr;
        DxuiKeyEvent           tab;



        tab.kind = DxuiKeyEventKind::Down;
        tab.vk   = VK_TAB;

        AssertSucceeded (DriveAssignment::MoveToNotAttached (fixture.store, fixture.FindDriveAt (DrivePositionKind::Slot, 1)));

        page.Create();
        page.Open (fixture.computerId);
        page.Layout (kContent);
        page.ClearFocus();
        page.HandleFocusEntered (true);

        combo = dynamic_cast<DxuiComboBox *> (page.GetFocusedControl());

        while (combo == nullptr && page.HandleTabKey (tab))
        {
            combo = dynamic_cast<DxuiComboBox *> (page.GetFocusedControl());
        }

        Assert::IsNotNull (combo);
        Assert::AreEqual (-1, combo->GetSelectedIndex());
    }



    TEST_METHOD (Walk_ComputerPageOfAnIIc_SkipsTheBuiltInDrive)
    {
        Fixture            fixture ("Apple //c");
        FakeDriveTestHost  host;
        ComputerPage       page (host, fixture.services);



        page.Create();
        page.Open (fixture.computerId);
        page.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk (page, L"Apple //c computer", true);
        DriveTestWalkAsserts::AssertWindowWalk (page, false, false, L"Apple //c computer");
    }



    TEST_METHOD (Walk_DrivePage_WithAndWithoutTests_ExternalAndBuiltIn)
    {
        for (const char * model : { "Apple //e", "Apple //c" })
        {
            for (bool hasRun : { false, true })
            {
                Fixture            fixture (model);
                FakeDriveTestHost  host;
                DrivePage          page (host, fixture.services);
                std::wstring       state = std::format (L"{} drive{}", (model[8] == 'c') ? L"Apple //c" : L"Apple //e", hasRun ? L" with a saved run" : L" with no run");
                std::vector<Drive> drives = fixture.store.GetCatalog().drives;



                for (const Drive & drive : drives)
                {
                    fixture.driveId = drive.id;

                    if (hasRun)
                    {
                        fixture.Save (DriveTestKind::Speed,   End::Complete);
                        fixture.Save (DriveTestKind::Stepper, End::Complete);
                    }

                    page.Create();
                    page.Open (drive.id);
                    page.Layout (kContent);

                    DriveTestWalkAsserts::AssertPageWalk (page, state.c_str());
                    DriveTestWalkAsserts::AssertWindowWalk (page, false, true, state.c_str());
                }
            }
        }
    }



    //  Enter on the tile and on Retest call their handlers once the page
    //  applies what is pending.
    TEST_METHOD (DrivePage_ATileAndItsRetestButton_CallTheirHandlers)
    {
        Fixture                  fixture;
        FakeDriveTestHost        host;
        DrivePage                page (host, fixture.services);
        DxuiKeyEvent             enter;
        DxuiKeyEvent             tab;
        std::vector<DriveCheck>  opened;
        std::vector<DriveCheck>  retested;
        int                      stops       = 0;
        bool                     isBadgeStop = false;



        fixture.driveId = fixture.store.GetCatalog().drives[0].id;
        fixture.Save (DriveTestKind::Verify, End::Complete);

        enter.vk = VK_RETURN;
        tab.vk   = VK_TAB;

        page.SetOnHistory ([&opened]   (DriveCheck check) { opened.push_back (check); });
        page.SetOnRetest  ([&retested] (DriveCheck check) { retested.push_back (check); });
        page.Create();
        page.Open (fixture.driveId);
        page.Layout (kContent);
        page.HandleFocusEntered (true);

        while (dynamic_cast<DriveTestTile *> (page.GetFocusedControl()) == nullptr && stops++ < 20)
        {
            isBadgeStop = isBadgeStop || dynamic_cast<DriveTestBadge *> (page.GetFocusedControl()) != nullptr;
            page.HandleTabKey (tab);
        }

        Assert::IsTrue (isBadgeStop, L"the badge of a drive that isn't verified has a tooltip, so Tab visits it");
        Assert::IsTrue (page.HandleKey (enter));
        Assert::IsTrue (opened.empty(), L"the page isn't replaced while a control handles the key");

        page.ApplyPending();

        Assert::AreEqual<size_t> (1, opened.size());
        Assert::IsTrue (DriveCheck::ReadWrite == opened[0]);

        page.HandleTabKey (tab);

        Assert::IsTrue (page.HandleKey (enter), L"Retest is the stop after its tile");
        page.ApplyPending();

        Assert::AreEqual<size_t> (1, retested.size());
        Assert::IsTrue (DriveCheck::ReadWrite == retested[0]);
    }



    TEST_METHOD (Walk_DriveHistoryPage_TheListIsAStop_AndEnterSelectsTheRun)
    {
        Fixture                  fixture;
        FakeDriveTestHost        host;
        DriveHistoryPage         page (host, fixture.services);
        DxuiKeyEvent             enter;
        DxuiKeyEvent             down;
        std::string              runId;



        fixture.driveId = fixture.store.GetCatalog().drives[0].id;
        runId           = fixture.Save (DriveTestKind::Speed, End::Complete);
        fixture.Save (DriveTestKind::Speed, End::Complete);

        enter.vk = VK_RETURN;
        down.vk  = VK_DOWN;

        page.Create();
        page.Open (fixture.driveId, DriveCheck::Speed);
        page.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk   (page, L"Speed runs");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, true, L"Speed runs");

        page.ClearFocus();
        page.HandleFocusEntered (true);

        Assert::AreEqual<size_t> (2, page.GetList()->GetRows().size());
        Assert::IsTrue (page.HandleKey (down));
        Assert::AreEqual (1, page.GetList()->GetSelected());

        fixture.changes.clear();
        Assert::IsTrue (page.HandleKey (enter));
        Assert::AreEqual<size_t> (1, fixture.changes.size());
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (fixture.driveId, page.GetList()->GetRows()[1].runId), fixture.changes[0]);
    }



    TEST_METHOD (Walk_DrivePage_OfADriveThatCannotBeTested_HasOnlyTheHeader)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        DrivePage          page (host, fixture.services);
        std::string        id = fixture.store.AddDrive ("Unidisk", DriveKind::Unidisk35, false);



        page.Create();
        page.Open (id);
        page.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk (page, L"Drive with no tests", true);
        DriveTestWalkAsserts::AssertWindowWalk (page, false, true, L"Drive with no tests");
    }



    TEST_METHOD (Walk_RunPage_EachKind_StopsAtTheLinkAndTheResults)
    {
        for (DriveTestKind kind : { DriveTestKind::Speed, DriveTestKind::Verify, DriveTestKind::Capture, DriveTestKind::Stepper })
        {
            Fixture            fixture;
            FakeDriveTestHost  host;
            RunPage            page (host, fixture.services);
            std::string        runId = fixture.Save (kind, End::Complete);



            page.Create();
            page.Open (fixture.driveId, runId);
            page.Layout (kContent);

            DriveTestWalkAsserts::AssertPageWalk (page, L"Run page");
            DriveTestWalkAsserts::AssertWindowWalk (page, false, true, L"Run page");

            std::vector<const IDxuiControl *>  stops;

            DriveTestWalkAsserts::WalkPage (page, DriveTestWalkAsserts::kMaxStops, true, stops);
            //  The speed test doesn't use a disk. The others have the button that
            //  picks the disk, and the verify's cause isn't determined, so it
            //  also has the button that tests the drive again. A capture has no
            //  map.
            Assert::AreEqual<size_t> ((kind == DriveTestKind::Verify) ? 4 : (kind == DriveTestKind::Stepper) ? 3 : 2, stops.size(), L"The link to the drive, then the test's chart or map");
        }
    }



    TEST_METHOD (Walk_RunPage_OfARunThatIsGone_IsSkipped)
    {
        Fixture            fixture;
        FakeDriveTestHost  host;
        RunPage            page (host, fixture.services);



        fixture.Save (DriveTestKind::Speed, End::Complete);

        page.Create();
        page.Open (fixture.driveId, "gone");
        page.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk (page, L"Run that is gone", true);
        DriveTestWalkAsserts::AssertWindowWalk (page, false, true, L"Run that is gone");
    }



    //  A page with a set number of stops, with no controls.
    class FakePane : public IDriveTestPane
    {
    public:
        int           stops   = 0;
        int           at      = -1;
        DxuiPanel     control;


        void            Layout             (const RECT &)            override {}
        void            Hide               ()                        override {}
        bool            IsShowing          () const                  override { return true; }
        bool            HandleKey          (const DxuiKeyEvent &)    override { return false; }
        void            FocusAtPoint       (POINT)                   override {}
        void            ApplyPending       ()                        override {}
        IDxuiControl  * GetFocusedControl  () const                  override { return (at >= 0) ? const_cast<DxuiPanel *> (&control) : nullptr; }
        void            ClearFocus         ()                        override { at = -1; }


        void  HandleFocusEntered (bool forward) override
        {
            at = (stops == 0) ? -1 : (forward ? 0 : stops - 1);
        }


        bool  HandleTabKey (const DxuiKeyEvent & ev) override
        {
            int  next = at + (ev.shift ? -1 : 1);



            if (next < 0 || next >= stops)
            {
                return false;
            }

            at = next;
            return true;
        }
    };



    static std::vector<DriveTestZone>  WalkZones (DriveTestWalk::Parts parts, bool isBackward, DriveTestZone from = DriveTestZone::Tree)
    {
        std::vector<DriveTestZone>  zones;
        DriveTestZone               zone = from;
        DxuiKeyEvent                key  = DriveTestWalkAsserts::MakeTab (isBackward);



        do
        {
            zone = DriveTestWalk::Move (zone, key, parts);
            zones.push_back (zone);
        }
        while (zone != DriveTestZone::Tree && zones.size() < 20);

        return zones;
    }



    TEST_METHOD (Walk_Move_VisitsTheTreeBackExportAndThePageInOrder)
    {
        FakePane                    pane;
        DriveTestWalk::Parts        parts = { true, true, &pane };
        std::vector<DriveTestZone>  forward;
        std::vector<DriveTestZone>  backward;



        pane.stops = 2;

        forward  = WalkZones (parts, false);
        backward = WalkZones (parts, true);

        Assert::IsTrue (forward == std::vector<DriveTestZone> { DriveTestZone::Back, DriveTestZone::Export, DriveTestZone::Page, DriveTestZone::Page, DriveTestZone::Tree });
        Assert::IsTrue (backward == std::vector<DriveTestZone> { DriveTestZone::Page, DriveTestZone::Page, DriveTestZone::Export, DriveTestZone::Back, DriveTestZone::Tree });
    }



    TEST_METHOD (Walk_Move_VisitsTourBeforeExport)
    {
        FakePane              pane;
        DriveTestWalk::Parts  parts = { true, true, &pane, true };



        pane.stops = 1;

        Assert::IsTrue (WalkZones (parts, false) == std::vector<DriveTestZone> { DriveTestZone::Back, DriveTestZone::Tour, DriveTestZone::Export, DriveTestZone::Page, DriveTestZone::Tree });
        Assert::IsTrue (WalkZones (parts, true)  == std::vector<DriveTestZone> { DriveTestZone::Page, DriveTestZone::Export, DriveTestZone::Tour, DriveTestZone::Back, DriveTestZone::Tree });
    }


    TEST_METHOD (Walk_Move_LeavesOutTheZonesThatAreNotThere)
    {
        FakePane                    pane;
        std::vector<DriveTestZone>  zones;



        pane.stops = 1;

        zones = WalkZones ({ false, true, &pane }, false);
        Assert::IsTrue (zones == std::vector<DriveTestZone> { DriveTestZone::Export, DriveTestZone::Page, DriveTestZone::Tree }, L"No Back");

        zones = WalkZones ({ true, false, &pane }, false);
        Assert::IsTrue (zones == std::vector<DriveTestZone> { DriveTestZone::Back, DriveTestZone::Page, DriveTestZone::Tree }, L"Export disabled");

        zones = WalkZones ({ false, false, nullptr }, false);
        Assert::IsTrue (zones == std::vector<DriveTestZone> { DriveTestZone::Tree }, L"Only the tree");

        zones = WalkZones ({ false, false, nullptr }, true);
        Assert::IsTrue (zones == std::vector<DriveTestZone> { DriveTestZone::Tree }, L"Only the tree, going back");
    }



    TEST_METHOD (Walk_Move_PassesOverAPageWithNoStops)
    {
        FakePane                    pane;
        std::vector<DriveTestZone>  zones;



        pane.stops = 0;

        zones = WalkZones ({ false, true, &pane }, false);
        Assert::IsTrue (zones == std::vector<DriveTestZone> { DriveTestZone::Export, DriveTestZone::Tree });
        Assert::IsNull (pane.GetFocusedControl(), L"No control has the focus in a page with no stop");

        zones = WalkZones ({ false, true, &pane }, true);
        Assert::IsTrue (zones == std::vector<DriveTestZone> { DriveTestZone::Export, DriveTestZone::Tree });
    }



    TEST_METHOD (Walk_Move_EntersThePageAtItsFirstStopGoingForwardAndItsLastGoingBack)
    {
        FakePane  pane;



        pane.stops = 3;

        DriveTestWalk::Move (DriveTestZone::Export, DriveTestWalkAsserts::MakeTab (false), { false, true, &pane });
        Assert::AreEqual (0, pane.at);

        pane.ClearFocus();
        DriveTestWalk::Move (DriveTestZone::Tree, DriveTestWalkAsserts::MakeTab (true), { false, true, &pane });
        Assert::AreEqual (2, pane.at);
    }
};
