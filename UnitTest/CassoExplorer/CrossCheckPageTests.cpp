#include "Pch.h"

#include "../HResultAssert.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Window/CrossCheckPage.h"
#include "../CassoLink/Diagnostics/AlignmentFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckPageTests
//
//  The cross-check's page with no window, in each state it is in: laid out
//  before and after its controls exist, walked with Tab in its setup, while
//  it runs, and after it ends, and the button on the computer's page that
//  opens it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CrossCheckPageTests)
{
public:
    static constexpr RECT  kContent = { 0, 0, 900, 700 };
    static constexpr Byte  kSlot    = 6;


    class PassingSteps : public ICrossCheckSteps
    {
    public:
        HRESULT  RunStep (size_t, const CrossCheckStep & step, CrossCheckStepResult & outResult) override
        {
            outResult = {};

            if (step.kind == CrossCheckStepKind::Speed)
            {
                outResult.hasSpeed = true;
                outResult.meanRpm  = 300.0;
            }

            if (step.kind == CrossCheckStepKind::Read)
            {
                outResult.hasAlignment = true;
                outResult.alignment    = AlignmentFixtures::MakeRun (0.0, 0.0);
            }

            return S_OK;
        }
    };


    static void  OpenPage (CrossCheckPage & page)
    {
        CrossCheckRun::Drive  a;
        CrossCheckRun::Drive  b;



        a.number = 1;
        a.label  = L"Doug";
        b.number = 2;
        b.label  = L"Dee";

        page.Create();
        page.Open ("Home", kSlot, a, b);
    }


    TEST_METHOD (CrossCheckPage_LayoutBeforeCreate_AndAfterCreate_DoesNotFail)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        CrossCheckPage          page (rig.parts->context, host);



        page.Layout (kContent);
        page.Create();
        page.Layout (kContent);

        Assert::IsFalse (page.IsShowing());
    }


    TEST_METHOD (CrossCheckPage_Open_ShowsTheStepsAndStart)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        CrossCheckPage          page (rig.parts->context, host);



        OpenPage (page);
        page.Layout (kContent);

        Assert::IsTrue (page.IsShowing());
        Assert::IsFalse (page.IsRunning());
        Assert::AreEqual (std::string ("Home"), page.GetLink());
        Assert::IsTrue (page.GetRun().GetState() == CrossCheckRun::State::Setup);
        Assert::AreEqual (L"Dee", page.GetRun().GetDrive (CrossCheckSide::B).label.c_str());
    }


    TEST_METHOD (Walk_CrossCheckPage_Setup_HasTheStartButton)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        CrossCheckPage          page (rig.parts->context, host);



        OpenPage (page);
        page.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk (page, L"Cross-check setup");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Cross-check setup");
    }


    TEST_METHOD (Walk_CrossCheckPage_Running_HasTheStopButton)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        CrossCheckPage          page (rig.parts->context, host);



        OpenPage (page);
        page.GetRun().Start();
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);

        Assert::IsTrue (page.IsRunning());

        DriveTestWalkAsserts::AssertPageWalk (page, L"Cross-check running");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Cross-check running");
    }


    TEST_METHOD (Walk_CrossCheckPage_Ended_HasRunAgain_AndItReturnsToTheSteps)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        CrossCheckPage          page (rig.parts->context, host);
        PassingSteps            steps;
        DxuiKeyEvent            enter;
        int                     ended = 0;



        enter.kind = DxuiKeyEventKind::Down;
        enter.vk   = VK_RETURN;

        page.SetOnRunEnded ([&ended] (const std::string &, CrossCheckRun &) { ended++; });

        OpenPage (page);
        page.GetRun().Start();

        AssertSucceeded (page.GetRun().RunSteps (steps, nullptr));

        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);

        Assert::AreEqual (1, ended, L"The end is passed to the window once");
        Assert::IsTrue (page.GetRun().GetState() == CrossCheckRun::State::Ended);

        page.Refresh();

        Assert::AreEqual (1, ended, L"A second Refresh doesn't pass it again");

        DriveTestWalkAsserts::AssertPageWalk (page, L"Cross-check ended");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Cross-check ended");

        page.HandleFocusEntered (true);
        page.HandleKey (enter);
        page.ApplyPending();

        Assert::IsTrue (page.GetRun().GetState() == CrossCheckRun::State::Setup, L"Run again returns to the steps");
    }


    TEST_METHOD (Open_WhileTheCrossCheckRuns_KeepsTheRunningOne)
    {
        ExplorerWindowPartsRig  rig;
        FakeDriveTestHost       host;
        CrossCheckPage          page (rig.parts->context, host);



        OpenPage (page);
        page.GetRun().Start();
        OpenPage (page);

        Assert::IsTrue (page.IsRunning());
    }
};
