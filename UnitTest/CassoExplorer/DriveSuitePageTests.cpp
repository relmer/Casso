#include "Pch.h"

#include "../HResultAssert.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Window/DriveSuitePage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePageTests
//
//  The full suite's page with no window, in each state it is in: laid out
//  before and after its controls exist, walked with Tab through the options,
//  the running suite, and the ended suite, and the pages that start it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuitePageTests)
{
public:
    static constexpr RECT  kContent = { 0, 0, 900, 700 };


    //  Steps that end each step's feed.
    class EndingSteps : public IDriveSuiteSteps
    {
    public:
        explicit EndingSteps (DriveSuiteRun & run) : m_run (run) {}


        HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) override
        {
            CassoLinkStatus  status;



            outResult = {};

            if (step.kind == DriveSuiteStepKind::Speed)
            {
                m_run.GetFeed (index)->AddReading (1000, 300.0);

                outResult.hasSpeed = true;
                outResult.meanRpm  = 300.0;
            }

            m_run.GetFeed (index)->Finish (S_OK, status);

            return S_OK;
        }

    private:
        DriveSuiteRun  & m_run;
    };


    static std::wstring  MakeLinkId()
    {
        return TreeModel::MakeLinkDriveId (L"Home", DriveTestConnections::kDiskSlot, 1);
    }



    TEST_METHOD (SuitePage_LayoutBeforeCreate_AndAfterCreate_DoesNotFail)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<DriveSuitePage>  page = std::make_unique<DriveSuitePage> (rig.parts->context, host);



        page->Layout (kContent);
        page->Create();
        page->Layout (kContent);

        Assert::IsFalse (page->IsShowing());
    }



    TEST_METHOD (SuitePage_Open_ShowsTheOptionsAndRunFullSuite)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<DriveSuitePage>  page = std::make_unique<DriveSuitePage> (rig.parts->context, host);



        page->Create();
        page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Full, {});
        page->Layout (kContent);

        Assert::IsTrue (page->IsShowing());
        Assert::IsTrue (page->GetRun().GetState() == DriveSuiteRun::State::Setup);
        Assert::IsFalse (page->IsRunning());
        Assert::AreEqual (std::string ("Home"), page->GetLink());
    }



    TEST_METHOD (Walk_SuitePage_Options_WithAndWithoutALeaveFormat)
    {
        for (VerifyLeaveFormat format : { VerifyLeaveFormat::None, VerifyLeaveFormat::ProDos, VerifyLeaveFormat::Dos33 })
        {
            ExplorerWindowPartsRig           rig;
            FakeDriveTestHost                host;
            std::unique_ptr<DriveSuitePage>  page  = std::make_unique<DriveSuitePage> (rig.parts->context, host);
            std::wstring                     state = std::format (L"Suite options, leave format {}", (int) format);



            page->Create();
            page->GetRun().GetOptions().SelectLeaveFormat (DriveTestKind::Verify, (int) format);
            page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Full, {});
            page->Layout (kContent);

            DriveTestWalkAsserts::AssertPageWalk (*page, state.c_str());
            DriveTestWalkAsserts::AssertWindowWalk (*page, true, false, state.c_str());
        }
    }



    TEST_METHOD (Walk_SurfaceTest_OptionsAndRunning)
    {
        for (bool isVerified : { false, true })
        {
            ExplorerWindowPartsRig           rig;
            FakeDriveTestHost                host;
            std::unique_ptr<DriveSuitePage>  page = std::make_unique<DriveSuitePage> (rig.parts->context, host);



            page->Create();
            page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Surface, { 300.0, isVerified });
            page->Layout (kContent);

            DriveTestWalkAsserts::AssertPageWalk (*page, L"Surface test options");
            DriveTestWalkAsserts::AssertWindowWalk (*page, true, false, L"Surface test options");

            page->GetRun().Start();
            page->Refresh();
            page->ApplyPending();
            page->Layout (kContent);

            Assert::IsTrue (page->IsRunning());
            Assert::AreEqual (2, page->GetRun().GetSettings().passes);
            Assert::AreEqual (SurfaceTest::kReads, page->GetRun().GetSettings().reads);

            DriveTestWalkAsserts::AssertPageWalk (*page, L"Surface test running");
        }
    }



    //  The options left over from a full suite don't change the quick one.
    TEST_METHOD (Walk_QuickSuite_HasOnePassAndNoNeighborCheck)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<DriveSuitePage>  page = std::make_unique<DriveSuitePage> (rig.parts->context, host);



        page->Create();
        page->GetRun().GetOptions().SelectPassIndex (3);
        page->GetRun().GetOptions().SetNeighborCheck (true);
        page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Quick, {});
        page->Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk (*page, L"Quick suite options");
        DriveTestWalkAsserts::AssertWindowWalk (*page, true, false, L"Quick suite options");

        page->GetRun().Start();
        page->Refresh();
        page->ApplyPending();
        page->Layout (kContent);

        Assert::IsTrue (page->IsRunning());
        Assert::AreEqual (1, page->GetRun().GetSettings().passes);
        Assert::IsFalse (page->GetRun().GetSettings().isNeighborCheck);

        DriveTestWalkAsserts::AssertPageWalk (*page, L"Quick suite running");
    }



    TEST_METHOD (Walk_SuitePage_Running_HasTheStopButton)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<DriveSuitePage>  page = std::make_unique<DriveSuitePage> (rig.parts->context, host);



        page->Create();
        page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Full, {});
        page->GetRun().Start();
        page->Refresh();
        page->ApplyPending();
        page->Layout (kContent);

        Assert::IsTrue (page->IsRunning());

        DriveTestWalkAsserts::AssertPageWalk (*page, L"Suite running");
        DriveTestWalkAsserts::AssertWindowWalk (*page, true, false, L"Suite running");
    }



    TEST_METHOD (Walk_SuitePage_Ended_HasRunAgain_AndItReturnsToTheOptions)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<DriveSuitePage>  page  = std::make_unique<DriveSuitePage> (rig.parts->context, host);
        EndingSteps                      steps (page->GetRun());
        DxuiKeyEvent                     enter;
        int                              ended = 0;



        enter.kind = DxuiKeyEventKind::Down;
        enter.vk   = VK_RETURN;

        page->SetOnRunEnded ([&ended] (const std::string &, DriveSuiteRun &) { ended++; });
        page->Create();
        page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Full, {});
        page->GetRun().Start();

        AssertSucceeded (page->GetRun().RunSteps (steps, nullptr));

        page->Refresh();
        page->ApplyPending();
        page->Layout (kContent);

        Assert::AreEqual (1, ended, L"The end is passed to the window once");
        Assert::IsTrue (page->GetRun().GetState() == DriveSuiteRun::State::Ended);

        page->Refresh();

        Assert::AreEqual (1, ended, L"A second Refresh doesn't pass it again");

        DriveTestWalkAsserts::AssertPageWalk (*page, L"Suite ended");
        DriveTestWalkAsserts::AssertWindowWalk (*page, true, false, L"Suite ended");

        page->HandleFocusEntered (true);
        page->HandleKey (enter);
        page->ApplyPending();

        Assert::IsTrue (page->GetRun().GetState() == DriveSuiteRun::State::Setup, L"Run again returns to the options");
    }



    TEST_METHOD (Open_WhileTheSuiteRuns_KeepsTheRunningSuite)
    {
        ExplorerWindowPartsRig           rig;
        FakeDriveTestHost                host;
        std::unique_ptr<DriveSuitePage>  page = std::make_unique<DriveSuitePage> (rig.parts->context, host);



        page->Create();
        page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Full, {});
        page->GetRun().Start();
        page->Open (MakeLinkId(), L"Doug", DriveSuiteKind::Full, {});

        Assert::IsTrue (page->IsRunning());
    }



    TEST_METHOD (Walk_ComputerPage_CrossCheckIsTheLastStop_AndTestAllDrivesIsBeforeIt)
    {
        DriveTestPagesFixture   fixture;
        FakeDriveTestHost       host;
        ComputerPage            page (host, fixture.services);
        DxuiKeyEvent            enter;
        DxuiKeyEvent            shiftTab;
        std::string             picked;
        std::string             crossChecked;



        enter.kind = DxuiKeyEventKind::Down;
        enter.vk   = VK_RETURN;

        shiftTab.kind  = DxuiKeyEventKind::Down;
        shiftTab.vk    = VK_TAB;
        shiftTab.shift = true;

        page.SetOnTestAll    ([&picked] (const std::string & computerId) { picked = computerId; });
        page.SetOnCrossCheck ([&crossChecked] (const std::string & computerId) { crossChecked = computerId; });
        page.Create();
        page.Open (fixture.computerId);
        page.Layout (kContent);

        page.ClearFocus();
        page.HandleFocusEntered (false);

        Assert::IsNotNull (page.GetFocusedControl());
        Assert::IsTrue (page.HandleKey (enter));
        Assert::AreEqual (fixture.computerId, crossChecked);
        Assert::IsTrue (picked.empty(), L"the last stop is the cross-check");

        Assert::IsTrue (page.HandleTabKey (shiftTab));
        Assert::IsTrue (page.HandleKey (enter));
        Assert::AreEqual (fixture.computerId, picked);
    }
};
