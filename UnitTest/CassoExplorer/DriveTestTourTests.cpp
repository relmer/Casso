#include "Pch.h"

#include "../HResultAssert.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "DriveTestPagesFixture.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/DriveTestExample.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Model/DriveTestWalkthrough.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoExplorer/Window/DriveTestTour.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTourTests
//
//  The drive test window's tour with no window: its example computer, its steps,
//  when it opens by itself, and the user's results, which it never changes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestTourTests)
{
public:

    static constexpr std::chrono::sys_seconds  kNow { std::chrono::sys_days { std::chrono::year (2026) / 12 / 15 } };

    static DriveRunsByDrive  ListRuns (const DiagnosticStore & store, const DiagnosticCatalogData & catalog)
    {
        DriveRunsByDrive  runs;
        size_t            unreadable = 0;



        for (const Drive & drive : catalog.drives)
        {
            AssertSucceeded (const_cast<DiagnosticStore &> (store).ListRuns (drive.id, runs[drive.id], unreadable));
        }

        return runs;
    }


    //  The window's side of the tour: what was called, in order.
    struct Rig
    {
        DriveTestPagesFixture      fixture;
        CassoExplorerPrefs         prefs;
        std::vector<std::wstring>  calls;
        int                        saves = 0;
        DriveTestTour              tour;

        Rig() : tour (fixture.store, fixture.connections, prefs, MakeHost())
        {
            AssertSucceeded (fixture.store.Save());
        }

        DriveTestTour::Host  MakeHost()
        {
            return { [this]() { calls.push_back (L"aside"); },
                     [this] (const std::wstring & nodeId, DriveTestTourArea) { calls.push_back (L"show " + nodeId); },
                     [this] (const std::wstring & nodeId) { calls.push_back (L"restore " + nodeId); },
                     [] (DriveTestTourArea) { return RECT {}; },
                     [this]() { saves++; } };
        }
    };


    TEST_METHOD (Example_HasAVerifiedDrive_ASlowDrive_AndADamagedDisk)
    {
        InMemoryFileSystem      fs;
        DiagnosticStore         store (fs, L"C:/Profile");
        DriveTestExample::Data  data;
        DriveRunsByDrive        runs;
        DiagnosticCatalogData   catalog;
        DiskDiagnosis           diagnosis;



        AssertSucceeded (DriveTestExample::Build (kNow, data));

        catalog = data.catalog;
        store.StartExample (data.catalog, data.runs);
        runs      = ListRuns (store, catalog);
        diagnosis = DiskDiagnosis::Build (runs, catalog);

        Assert::AreEqual ((size_t) 1, catalog.computers.size());
        Assert::AreEqual ((size_t) 3, catalog.drives.size());
        Assert::AreEqual (std::string (DriveTestExample::kGoodDriveId), catalog.drives[0].id);
        Assert::AreEqual (std::string (DriveTestExample::kSpareDriveId), catalog.drives[2].id);
        Assert::IsTrue   (catalog.drives[2].computerId.empty(), L"the spare drive is under Not attached");
        Assert::IsFalse  (runs[DriveTestExample::kSpareDriveId].empty(), L"with a run from when it was attached");

        Assert::AreEqual (std::wstring (L"Example Apple //c (COM3)"), DriveTestTreeModel::GetComputerText (catalog.computers[0], data.link.link));

        Assert::IsTrue (DriveVerification::IsVerified (runs[DriveTestExample::kGoodDriveId], diagnosis), L"the built-in drive is verified");
        Assert::IsTrue (DriveTestTreeModel::GetDriveHealth (catalog.drives[0], runs[DriveTestExample::kGoodDriveId], diagnosis) == DriveHealth::Good);
        Assert::IsTrue (DriveTestTreeModel::GetDriveHealth (catalog.drives[1], runs[DriveTestExample::kSlowDriveId], diagnosis) == DriveHealth::Warning);

        for (const DiagnosticRun & run : data.runs)
        {
            Assert::IsTrue (run.timestamp < data.catalog.computers[0].lastConnection, L"each run is in the past");
        }
    }


    TEST_METHOD (EveryStep_HasText_AndANodeInTheExample)
    {
        InMemoryFileSystem      fs;
        DiagnosticStore         store (fs, L"C:/Profile");
        DriveTestExample::Data  data;
        DriveRunsByDrive        runs;
        DxuiTreeView            tree;



        AssertSucceeded (DriveTestExample::Build (kNow, data));
        store.StartExample (data.catalog, data.runs);
        runs = ListRuns (store, data.catalog);

        tree.SetNodes (DriveTestTreeModel::Build (store.GetCatalog(), {}, runs));

        Assert::AreEqual (DriveTestWalkthrough::GetSteps().size(), DriveTestWalkthrough::BuildSteps().size());

        for (const DriveTestWalkthrough::Step & step : DriveTestWalkthrough::GetSteps())
        {
            DriveTestSelection  selection;
            std::wstring        nodeId = DriveTestWalkthrough::GetNodeId (step.node);

            Assert::IsTrue (wcslen (step.title) > 0 && wcslen (step.body) > 0);
            Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (nodeId, selection), step.title);

            for (const std::wstring & id : DriveTestTreeModel::ListAncestors (store.GetCatalog(), selection, runs))
            {
                tree.SetRowExpanded (tree.FindRowById (id), true);
            }

            Assert::IsTrue (tree.FindRowById (nodeId) >= 0, step.title);
        }
    }


    TEST_METHOD (Close_RestoresTheCatalogTheConnectionsAndTheSelection)
    {
        Rig                            rig;
        const DiagnosticCatalogData  & catalog    = rig.fixture.store.GetCatalog();
        std::string                    text;
        std::string                    after;
        std::string                    computerId = rig.fixture.computerId;
        size_t                         drives     = catalog.drives.size();



        AssertSucceeded (rig.fixture.fs.ReadAllText (rig.fixture.store.GetCatalogPath(), text));
        AssertSucceeded (rig.tour.Open (kNow, L"mine"));

        Assert::IsTrue   (rig.tour.IsOpen());
        Assert::IsTrue   (rig.fixture.store.IsExample());
        Assert::AreEqual (std::string (DriveTestExample::kComputerId), catalog.computers[0].id);
        Assert::AreEqual (std::string (DriveTestExample::kComputerId), rig.fixture.connections.FindComputerOfLink (DriveTestExample::kLink));
        Assert::AreEqual (std::string(), rig.fixture.connections.FindComputerOfLink (DriveTestPagesFixture::kLink));
        Assert::AreEqual ((size_t) 2, rig.calls.size());
        Assert::AreEqual (std::wstring (L"aside"), rig.calls[0]);

        rig.tour.Close();

        Assert::IsFalse  (rig.fixture.store.IsExample());
        Assert::AreEqual (computerId, catalog.computers[0].id);
        Assert::AreEqual (drives, catalog.drives.size());
        Assert::AreEqual (computerId, rig.fixture.connections.FindComputerOfLink (DriveTestPagesFixture::kLink));
        Assert::AreEqual (std::wstring (L"restore mine"), rig.calls.back());

        AssertSucceeded  (rig.fixture.fs.ReadAllText (rig.fixture.store.GetCatalogPath(), after));
        Assert::AreEqual (text, after, L"the catalog's file isn't written");
    }


    TEST_METHOD (Example_NeverWritesOrDeletesAFile)
    {
        Rig                           rig;
        DiagnosticStore             & store      = rig.fixture.store;
        std::string                   text;
        std::string                   after;
        std::vector<DiagnosticRun>    runs;
        DiagnosticRun                 run;
        size_t                        unreadable = 0;
        std::string                   savedId;



        rig.fixture.driveId = store.GetCatalog().drives[0].id;
        savedId             = rig.fixture.Save (DriveTestKind::Speed, DriveTestPagesFixture::End::Complete);

        AssertSucceeded (rig.fixture.fs.ReadAllText (store.GetCatalogPath(), text));
        AssertSucceeded (rig.tour.Open (kNow, L""));

        AssertSucceeded (store.ListRuns (DriveTestExample::kGoodDriveId, runs, unreadable));
        Assert::IsFalse (runs.empty(), L"the example's runs are listed");
        Assert::IsTrue  (std::ranges::is_sorted (runs, std::greater(), &DiagnosticRun::timestamp), L"newest first");

        run         = runs.front();
        run.driveId = rig.fixture.driveId;

        AssertSucceeded (store.SaveRun   (run));
        AssertSucceeded (store.DeleteRun (rig.fixture.driveId, savedId));
        AssertSucceeded (store.Save());

        rig.tour.Close();

        AssertSucceeded  (rig.fixture.fs.ReadAllText (store.GetCatalogPath(), after));
        Assert::AreEqual (text, after);
        AssertSucceeded  (store.ListRuns (rig.fixture.driveId, runs, unreadable));
        Assert::AreEqual ((size_t) 1, runs.size(), L"the saved run is there, and no other");
        Assert::AreEqual (savedId, runs[0].id);
    }


    TEST_METHOD (IsDue_UntilItIsClosedOrPutOff)
    {
        Rig  closed;
        Rig  later;
        Rig  off;



        Assert::IsTrue  (closed.tour.IsDue());
        AssertSucceeded (closed.tour.Open (kNow, L""));
        Assert::IsFalse (closed.tour.IsDue(), L"it is open");
        closed.tour.Close();
        Assert::IsFalse  (closed.tour.IsDue());
        Assert::IsTrue   (closed.prefs.walkthroughsSeen.contains (DriveTestTour::kSeenKey));
        Assert::AreEqual (1, closed.saves);

        AssertSucceeded (later.tour.Open (kNow, L""));
        later.tour.GetWalkthrough().Later();
        Assert::IsFalse  (later.tour.IsOpen());
        Assert::IsFalse  (later.tour.IsDue());
        Assert::IsFalse  (later.fixture.store.IsExample());
        Assert::IsFalse  (later.prefs.walkthroughsSeen.contains (DriveTestTour::kSeenKey), L"it opens again in the next session");

        off.prefs.autoWalkthroughs = false;
        Assert::IsFalse (off.tour.IsDue());
    }


    TEST_METHOD (Next_ShowsEachStepsNode)
    {
        Rig  rig;



        AssertSucceeded (rig.tour.Open (kNow, L""));

        for (const DriveTestWalkthrough::Step & step : DriveTestWalkthrough::GetSteps())
        {
            Assert::AreEqual (L"show " + DriveTestWalkthrough::GetNodeId (step.node), rig.calls.back());
            rig.tour.GetWalkthrough().Next();
        }

        Assert::IsFalse (rig.tour.IsOpen(), L"Done closes the tour");
        Assert::IsFalse (rig.fixture.store.IsExample());
    }
};





