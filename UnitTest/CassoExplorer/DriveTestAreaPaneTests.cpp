#include "Pch.h"

#include "CassoExplorer/Window/DriveTestAreaPane.h"
#include "DriveTestWalkAsserts.h"
#include "FakeDriveTestHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPaneTests
//
//  The areas of a test's page, with a page of plain buttons: where the settings,
//  the results, and the action bar are, the status row, and the order of Tab.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestAreaPaneTests)
{
public:

    static constexpr RECT  kContent    = { 0, 0, 900, 600 };
    static constexpr int   kResultsPx  = 2000;
    static constexpr int   kSettingPx  = 200;

    class TestPane : public DriveTestAreaPane
    {
    public:
        explicit TestPane (IDriveTestHost & host) : DriveTestAreaPane (host) {}

        using DriveTestAreaPane::SetAction;
        using DriveTestAreaPane::SetNote;
        using DriveTestAreaPane::SetStatus;

        void  Show() { Rebuild(); }

        DxuiButton  * m_setting    = nullptr;
        DxuiButton  * m_result     = nullptr;
        DxuiButton  * m_followUp   = nullptr;
        int           m_settings   = 1;
        bool          m_hasSetting = true;

    protected:
        bool  HasSettings() const override { return m_hasSetting; }

        void  CreateSettings() override
        {
            m_setting = m_panel->CreateChild<DxuiButton> (L"Setting");
            AddStop (*m_setting);
        }

        int  PlaceSettings (int left, int right, int top) override
        {
            (void) right;

            for (int each = 0; each < m_settings; each++)
            {
                top = PlaceSetting (nullptr, *m_setting, kSettingPx, left, top);
            }

            return top;
        }

        void  CreateControls() override
        {
            m_result   = m_panel->CreateChild<DxuiButton> (L"Result");
            m_followUp = AddFollowUp (L"Follow-up", false, []() {});
            AddStop (*m_result);
        }

        void  PlaceControls (int left, int right, int top) override
        {
            m_panel->PlaceChild (*m_result, RECT { left, top, right, top + kResultsPx });
        }
    };



    static const IDxuiControl &  GetArea (const IDxuiControl & control)
    {
        const IDxuiControl  * area = DriveTestWalkAsserts::FindArea (control);



        Assert::IsNotNull (area);

        return *area;
    }



    TEST_METHOD (Layout_ActionBarIsAtTheBottom_AndResultsFillTheRest)
    {
        FakeDriveTestHost  host;
        TestPane           pane (host);
        RECT               settings;
        RECT               results;
        RECT               actions;



        pane.Create();
        pane.Show();
        pane.Layout (kContent);

        settings = GetArea (*pane.m_setting).GetBounds();
        results  = GetArea (*pane.m_result).GetBounds();
        actions  = GetArea (*pane.GetActionButton()).GetBounds();

        Assert::AreEqual (kContent.top, settings.top);
        Assert::IsTrue   (settings.bottom < results.top, L"a rule is between them");
        Assert::IsTrue   (results.bottom < actions.top,  L"a rule is between them");
        Assert::AreEqual (kContent.bottom, actions.bottom);
        Assert::IsTrue   (pane.GetActionButton()->GetBounds().bottom <= kContent.bottom, L"results taller than the pane don't move the button");
        Assert::IsTrue   (pane.m_followUp->GetBounds().right < pane.GetActionButton()->GetBounds().left);
    }



    TEST_METHOD (Layout_TallSettings_HaveAtMostHalfOfThePane)
    {
        FakeDriveTestHost  host;
        TestPane           pane (host);
        RECT               settings;



        pane.m_settings = 100;
        pane.Create();
        pane.Show();
        pane.Layout (kContent);

        settings = GetArea (*pane.m_setting).GetBounds();

        Assert::IsTrue (settings.bottom <= kContent.bottom / 2);
        Assert::IsTrue (GetArea (*pane.m_result).GetBounds().top < GetArea (*pane.GetActionButton()).GetBounds().top);
    }



    TEST_METHOD (NoSettings_ResultsStartAtTheTop)
    {
        FakeDriveTestHost  host;
        TestPane           pane (host);



        pane.m_hasSetting = false;
        pane.Create();
        pane.Show();
        pane.Layout (kContent);

        Assert::AreEqual (kContent.top, GetArea (*pane.m_result).GetBounds().top);
        Assert::IsFalse (DriveTestWalkAsserts::IsShown (*pane.m_setting));

        pane.HandleFocusEntered (true);
        Assert::IsTrue (pane.GetFocusedControl() == pane.m_result, L"a hidden setting isn't a stop");
    }



    TEST_METHOD (Walk_VisitsTheSettings_TheResults_ThenTheActionBar)
    {
        FakeDriveTestHost  host;
        TestPane           pane (host);



        pane.Create();
        pane.Show();
        pane.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk   (pane, L"Areas");
        DriveTestWalkAsserts::AssertWindowWalk (pane, true, false, L"Areas");

        pane.HandleFocusEntered (true);
        Assert::IsTrue (pane.GetFocusedControl() == pane.m_setting);

        pane.HandleFocusEntered (false);
        Assert::IsTrue (pane.GetFocusedControl() == pane.GetActionButton());
    }



    TEST_METHOD (SetStatus_TheTimeIsRightOfTheState_AndNoTextTakesNoRoom)
    {
        FakeDriveTestHost  host;
        TestPane           pane (host);
        LONG               emptyTop = 0;



        pane.Create();
        pane.Show();
        pane.Layout (kContent);

        emptyTop = pane.m_result->GetBounds().top;

        pane.SetStatus (L"Passed", false, L"Took 3:10", DriveHealth::Good);

        Assert::AreEqual (std::wstring (L"Passed"),    pane.GetStateLabel()->GetText());
        Assert::AreEqual (std::wstring (L"Took 3:10"), pane.GetTimeLabel()->GetText());
        Assert::IsTrue   (pane.GetStateLabel()->GetBounds().right <= pane.GetTimeLabel()->GetBounds().left);
        Assert::IsTrue   (pane.m_result->GetBounds().top > emptyTop, L"the results move down for the row");

        pane.SetStatus (L"", false, L"");
        Assert::AreEqual (emptyTop, pane.m_result->GetBounds().top);
    }



    //  A click can set the button's next one, as Start does with Stop.
    TEST_METHOD (SetAction_InItsOwnClick_IsTheNextClick)
    {
        FakeDriveTestHost  host;
        TestPane           pane (host);
        int                started = 0;
        int                stopped = 0;



        pane.Create();
        pane.Show();
        pane.SetAction (L"Start", true, true, [&]()
        {
            started++;
            pane.SetAction (L"Stop", false, true, [&stopped]() { stopped++; });
        });

        pane.GetActionButton()->Click();
        Assert::AreEqual (std::wstring (L"Stop"), pane.GetActionButton()->GetAccessibleName());

        pane.GetActionButton()->Click();
        Assert::AreEqual (1, started);
        Assert::AreEqual (1, stopped);
    }
};
