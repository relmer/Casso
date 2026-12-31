#include "Pch.h"

#include "../HResultAssert.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/Model/DriveTestExample.h"
#include "CassoExplorer/Model/DriveTestHomeModel.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/Panes/DriveTestHomeList.h"
#include "CassoExplorer/Window/Panes/DriveTestHomePage.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePageTests
//
//  The page of the Drive Test node: the drives in its list, its place in the list
//  pane, and its Tab stops.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestHomePageTests)
{
public:

    using Stop = DriveTestHomePage::Stop;

    static DriveTestExample::Data  BuildExample()
    {
        DriveTestExample::Data  data;



        AssertSucceeded (DriveTestExample::Build (std::chrono::sys_days { std::chrono::year (2026) / 12 / 15 }, data));

        return data;
    }


    TEST_METHOD (Build_ListsOnlyTestedDrives_UnderTheirComputers)
    {
        DriveTestExample::Data         data = BuildExample();
        DriveRunsByDrive               runs;
        std::vector<DriveTestHomeRow>  rows;
        Computer                       untested;
        Drive                          spare;



        for (const DiagnosticRun & run : data.runs)
        {
            runs[run.driveId].insert (runs[run.driveId].begin(), run);
        }

        untested.id       = "untested";
        untested.label    = "Untested";
        spare.id          = "spare";
        spare.label       = "Spare";
        spare.computerId  = untested.id;

        data.catalog.computers.push_back (untested);
        data.catalog.drives.push_back    (spare);

        rows = DriveTestHomeModel::Build (data.catalog, runs);

        Assert::AreEqual ((size_t) 5, rows.size());
        Assert::IsTrue   (rows[0].IsComputer());
        Assert::AreEqual (std::wstring (L"Example Apple //c"), rows[0].label);
        Assert::AreEqual (std::string (DriveTestExample::kGoodDriveId), rows[1].driveId);
        Assert::IsTrue   (rows[1].health == DriveHealth::Good);
        Assert::IsFalse  (rows[1].lastTest.empty());
        Assert::AreEqual (std::string (DriveTestExample::kSlowDriveId), rows[2].driveId);
        Assert::IsTrue   (rows[2].health == DriveHealth::Warning);
        Assert::AreEqual (std::wstring (DriveTestHomeModel::kNotAttachedText), rows[3].label);
        Assert::AreEqual (std::string (DriveTestExample::kSpareDriveId), rows[4].driveId);

        //  A tested drive on no computer is under Not attached.
        data.catalog.drives[1].computerId.clear();
        rows = DriveTestHomeModel::Build (data.catalog, runs);

        Assert::AreEqual ((size_t) 5, rows.size());
        Assert::AreEqual (std::wstring (DriveTestHomeModel::kNotAttachedText), rows[2].label);
        Assert::AreEqual (std::string (DriveTestExample::kSlowDriveId), rows[3].driveId);

        Assert::IsTrue (DriveTestHomeModel::Build (data.catalog, {}).empty(), L"no results, no rows");
    }


    TEST_METHOD (Node_ShowsThePageInTheListsPlace)
    {
        ExplorerWindowPartsRig  rig;



        rig.SeedBytes ({ 1, 2, 3 }, L"C:\\Disks\\a.txt");
        rig.Open();
        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kDriveTestId));
        rig.parts->listPane.FillList();

        Assert::IsTrue  (rig.parts->listPane.GetDriveTestPage().IsVisible());
        Assert::IsFalse (rig.parts->listPane.IsVisible());

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (L"C:\\Disks"));
        rig.parts->listPane.FillList();

        Assert::IsFalse (rig.parts->listPane.GetDriveTestPage().IsVisible());
        Assert::IsTrue  (rig.parts->listPane.IsVisible());
    }


    TEST_METHOD (Tab_VisitsEachButton_ThenLeavesThePage)
    {
        ExplorerWindowPartsRig    rig;
        DxuiKeyEvent              tab  = DriveTestWalkAsserts::MakeTab (false);
        DxuiKeyEvent              back = DriveTestWalkAsserts::MakeTab (true);
        DriveTestHomePage       * page = nullptr;



        rig.Open();
        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kDriveTestId));
        rig.parts->listPane.FillList();

        page = &rig.parts->listPane.GetDriveTestPage();

        page->HandleFocusEntered (true);
        Assert::IsTrue  (page->GetFocusedStop() == Stop::Open);
        Assert::IsTrue  (page->HandleTabKey (tab));
        Assert::IsTrue  (page->GetFocusedStop() == Stop::Tour);
        Assert::IsTrue  (page->HandleTabKey (tab));
        Assert::IsTrue  (page->GetFocusedStop() == Stop::Help);
        Assert::IsFalse (page->HandleTabKey (tab), L"with no tested drives, Help is the last stop");

        page->HandleFocusEntered (false);
        Assert::IsTrue (page->GetFocusedStop() == Stop::Help);
        Assert::IsTrue (page->HandleTabKey (back));
        Assert::IsTrue (page->GetFocusedStop() == Stop::Tour);
    }


    TEST_METHOD (List_OpensTheDriveWithTheKeyboard)
    {
        DriveTestExample::Data  data = BuildExample();
        DriveTestHomeList       list;
        DriveRunsByDrive        runs;
        DxuiKeyEvent            key;
        std::string             opened;



        for (const DiagnosticRun & run : data.runs)
        {
            runs[run.driveId].insert (runs[run.driveId].begin(), run);
        }

        list.SetOnOpen  ([&opened] (const std::string & driveId) { opened = driveId; });
        list.SetRows    (DriveTestHomeModel::Build (data.catalog, runs));
        list.SetFocused (true);
        Assert::AreEqual (1, list.GetFocusRow(), L"the first drive, under its computer");

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_DOWN;
        Assert::IsTrue   (list.OnKey (key));
        Assert::AreEqual (2, list.GetFocusRow());

        key.vk = VK_RETURN;
        Assert::IsTrue   (list.OnKey (key));
        Assert::AreEqual (std::string (DriveTestExample::kSlowDriveId), opened);
    }
};





