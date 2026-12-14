#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "DriveRunFixtures.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Window/DrivePage.h"
#include "CassoExplorer/Window/DriveTestPage.h"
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
    using End = DriveRunFixtures::End;

    static constexpr const wchar_t *  kRoot    = L"C:/Profile";
    static constexpr const char *     kNow     = "2026-12-12T10:00:00Z";
    static constexpr const char *     kLink    = "Home";
    static constexpr RECT             kContent = { 0, 0, 900, 700 };


    struct Fixture
    {
        InMemoryFileSystem         fs;
        DiagnosticStore            store;
        DriveTestConnections       connections;
        DriveRunRecorder           recorder;
        DriveRunsByDrive           runs;
        DriveTestServices          services;
        std::string                computerId;
        std::string                driveId;
        std::vector<std::wstring>  changes;


        Fixture() : store (fs, kRoot), connections (store), recorder (store, connections)
        {
            DriveTestLinkInfo  info;
            bool               isChanged = false;



            info.link      = kLink;
            info.model     = "Apple //e";
            info.isReady   = true;
            info.positions = DriveTestConnections::GetDetectedPositions (info.model, DriveController::DiskII, DriveRunFixtures::kBothDrives);

            connections.Sync ({ info }, kNow, isChanged);

            computerId = store.GetCatalog().computers[0].id;

            services.store       = &store;
            services.connections = &connections;
            services.getRuns     = [this]() -> const DriveRunsByDrive & { return runs; };
            services.getNow      = []() { return std::string (kNow); };
            services.onChanged   = [this] (const std::wstring & nodeId) { changes.push_back (nodeId); };
        }


        //  Saves a run of the kind and end, and returns its id.
        std::string  Save (DriveTestKind kind, End end)
        {
            DriveTestPageModel  model = (kind == DriveTestKind::Speed)  ? DriveRunFixtures::MakeSpeed (end) :
                                        (kind == DriveTestKind::Verify) ? DriveRunFixtures::MakeVerify (end) : DriveRunFixtures::MakeCapture (end);
            std::vector<DiagnosticRun>  saved;
            size_t                      unreadable = 0;



            recorder.Record (kLink, kind, model, kNow, driveId);
            store.ListRuns (driveId, saved, unreadable);

            runs[driveId] = saved;

            return saved.back().id;
        }
    };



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
        for (DriveTestKind kind : { DriveTestKind::Speed, DriveTestKind::Verify, DriveTestKind::Capture })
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



    TEST_METHOD (RunPage_Tab_VisitsTheGoToDriveLinkOnly)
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
        Assert::IsFalse (page.HandleTabKey (tab), L"the link is the only stop");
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
};
