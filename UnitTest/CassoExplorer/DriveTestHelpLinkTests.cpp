#include "Pch.h"

#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/DriveTestHelp.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/CrossCheckPage.h"
#include "CassoExplorer/Window/DriveSuitePage.h"
#include "CassoExplorer/Window/ReadTestPage.h"
#include "CassoExplorer/Window/RecoveryScanPage.h"
#include "CassoExplorer/Window/RunPage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHelpLinkTests
//
//  The link to the help page on each test's page and on a saved run's page: a Tab
//  stop in reading order, which opens the help at the test's section.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestHelpLinkTests)
{
public:

    static constexpr RECT  kContent = { 0, 0, 900, 700 };

    //  Tabs to the link, presses it, and compares the section it opens.
    static void  AssertLink (DriveTestFormPane & page, const std::string & opened, const std::string & section)
    {
        std::vector<const IDxuiControl *>  stops;
        const IDxuiControl               * link  = nullptr;
        std::wstring                       label = TextEncoding::NarrowToWide (section);
        DxuiKeyEvent                       key   = DriveTestWalkAsserts::MakeTab (false);



        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, label.c_str());

        page.ClearFocus();
        page.HandleFocusEntered (true);

        while (link == nullptr)
        {
            link = (page.GetFocusedControl()->GetAccessibleName() == DriveTestFormPane::kHelpLinkText) ? page.GetFocusedControl() : nullptr;

            Assert::IsTrue (link != nullptr || page.HandleTabKey (key), (label + L": Tab visits the link").c_str());
        }

        key.vk = VK_RETURN;
        Assert::IsTrue   (page.HandleKey (key), label.c_str());
        Assert::AreEqual (section, opened);
    }


    template <typename Page>
    struct Rig
    {
        ExplorerWindowPartsRig  parts;
        FakeDriveTestHost       host;
        std::unique_ptr<Page>   page = std::make_unique<Page> (parts.parts->context, host);
        std::string             opened;

        Rig()
        {
            page->SetOnHelp ([this] (const std::string & section) { opened = section; });
            page->Create();
        }
    };


    template <typename Ref>
    static Ref  MakeDrive()
    {
        Ref  drive;



        drive.id           = "d1";
        drive.link         = "Home";
        drive.drive.number = 1;
        drive.drive.slot   = 6;
        drive.drive.label  = L"Built-in";

        return drive;
    }


    static void  AssertSuite (DriveSuiteKind kind, const std::string & section)
    {
        std::unique_ptr<Rig<DriveSuitePage>>  rig = std::make_unique<Rig<DriveSuitePage>>();



        rig->page->Open (TreeModel::MakeLinkDriveId (L"Home", DriveTestConnections::kDiskSlot, 1), kind, {});
        AssertLink (*rig->page, rig->opened, section);
    }


    TEST_METHOD (Suites)
    {
        AssertSuite (DriveSuiteKind::Full,    DriveTestHelp::kFullSuiteSection);
        AssertSuite (DriveSuiteKind::Quick,   DriveTestHelp::kQuickSuiteSection);
        AssertSuite (DriveSuiteKind::Surface, "surface-test");
    }


    TEST_METHOD (CrossCheckPage_HasTheLink)
    {
        std::unique_ptr<Rig<CrossCheckPage>>  rig = std::make_unique<Rig<CrossCheckPage>>();
        CrossCheckRun::Drive                  a;
        CrossCheckRun::Drive                  b;



        a.number = 1;
        a.label  = L"Doug";
        b.number = 2;
        b.label  = L"Dee";

        rig->page->Open ("Home", DriveTestConnections::kDiskSlot, a, b);
        AssertLink (*rig->page, rig->opened, "cross-check");
    }


    TEST_METHOD (DiskReadPages_HaveTheLink)
    {
        std::unique_ptr<Rig<ReadTestPage>>      read = std::make_unique<Rig<ReadTestPage>>();
        std::unique_ptr<Rig<RecoveryScanPage>>  scan = std::make_unique<Rig<RecoveryScanPage>>();



        read->page->Open (MakeDrive<ReadTestPage::DriveRef>());
        AssertLink (*read->page, read->opened, "read-test");

        read->page->FocusOnOpen();
        Assert::AreEqual (std::wstring (L"Start"), read->page->GetFocusedControl()->GetAccessibleName(), L"Enter on the open page starts the test");

        scan->page->Open (MakeDrive<RecoveryScanPage::DriveRef>());
        AssertLink (*scan->page, scan->opened, "recovery-scan");
    }


    TEST_METHOD (SavedRun_HasTheLinkOfItsTest)
    {
        using End = DriveTestPagesFixture::End;

        for (const auto & [kind, section] : { std::pair (DriveTestKind::Speed,     "speed-test"),
                                              std::pair (DriveTestKind::Verify,    "read-write-test"),
                                              std::pair (DriveTestKind::Stepper,   "stepper-test"),
                                              std::pair (DriveTestKind::Alignment, "alignment-test"),
                                              std::pair (DriveTestKind::Capture,   "track-capture") })
        {
            DriveTestPagesFixture  fixture;
            FakeDriveTestHost      host;
            RunPage                page (host, fixture.services);
            std::string            opened;
            RECT                   grid = {};



            fixture.driveId = fixture.FindDriveAt (DrivePositionKind::Slot, 1);

            page.SetOnHelp ([&opened] (const std::string & to) { opened = to; });
            page.Create();
            page.Open (fixture.driveId, fixture.Save (kind, End::Complete));

            AssertLink (page, opened, section);
            grid = page.GetGridRect();
            Assert::AreEqual (kind == DriveTestKind::Verify, IsRectEmpty (&grid) == FALSE, L"only the read/write test's run has a grid");
        }
    }
};





