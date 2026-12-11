#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWizardTests
//
//  The wizard is built and driven without a window: a test subclass calls
//  OnCreate for the buttons and the first page, then GoNext and GoBack, and
//  checks the history and the button state.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiWizardTests)
{
public:
    class TestPage : public DxuiWizardPage
    {
    public:
        explicit TestPage (std::wstring title) : DxuiWizardPage (std::move (title)) {}

        bool  OnNext() override             { ++m_nextCalls; return m_allowNext; }
        void  OnBack() override             { ++m_backCalls; }
        void  OnEnter() override            { ++m_enterCalls; }
        int   GetNextPage() const override { return m_nextPage; }
        bool  HasBack() const override     { return m_hasBack; }

        bool  m_allowNext  = true;
        bool  m_hasBack    = true;
        int   m_nextPage   = kNextInOrder;
        int   m_nextCalls  = 0;
        int   m_backCalls  = 0;
        int   m_enterCalls = 0;
    };


    class TestWizard : public DxuiWizard
    {
    public:
        TestPage *  AddPage (int step) { TestPage * page = CreatePage<TestPage> (L"Page"); page->SetStep (step); return page; }
        void        Build   ()         { OnCreate(); }
        void        LayOut  (const RECT & boundsPx) { DxuiDpiScaler scaler; scaler.SetDpi (96); Layout (boundsPx, scaler); }
        void        DrawTo  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) { Paint (painter, text, theme); }

        void  OnFinish() override { ++m_finishCalls; }
        void  OnCancel() override { ++m_cancelCalls; }

        int  m_finishCalls = 0;
        int  m_cancelCalls = 0;
    };


    TEST_METHOD (Next_GoesInRegistrationOrder)
    {
        TestWizard  wizard;

        wizard.AddPage (0);
        wizard.AddPage (1);
        wizard.AddPage (2);
        wizard.Build();

        Assert::AreEqual (0, wizard.GetActiveIndex());

        wizard.GoNext();
        Assert::AreEqual (1, wizard.GetActiveIndex());

        wizard.GoNext();
        Assert::AreEqual (2, wizard.GetActiveIndex());
    }


    TEST_METHOD (Next_FollowsGetNextPage)
    {
        TestWizard   wizard;
        TestPage   * first = wizard.AddPage (0);

        wizard.AddPage (1);
        wizard.AddPage (2);
        first->m_nextPage = 2;
        wizard.Build();

        wizard.GoNext();

        Assert::AreEqual (2, wizard.GetActiveIndex());
        Assert::AreEqual ((size_t) 1, wizard.GetHistory().size());
        Assert::AreEqual (0, wizard.GetHistory()[0]);
    }


    TEST_METHOD (Back_ReturnsAlongTheHistory)
    {
        TestWizard   wizard;
        TestPage   * first = wizard.AddPage (0);
        TestPage   * last  = nullptr;

        wizard.AddPage (1);
        last = wizard.AddPage (2);
        first->m_nextPage = 2;
        wizard.Build();

        wizard.GoNext();
        wizard.GoBack();

        Assert::AreEqual (0, wizard.GetActiveIndex(), L"Back skips the page Next skipped");
        Assert::AreEqual (1, last->m_backCalls);
        Assert::IsFalse  (wizard.CanGoBack());
        Assert::AreEqual (2, first->m_enterCalls, L"OnEnter on opening and on returning");
    }


    TEST_METHOD (OnNextFalse_StaysOnThePage)
    {
        TestWizard   wizard;
        TestPage   * first = wizard.AddPage (0);

        wizard.AddPage (1);
        first->m_allowNext = false;
        wizard.Build();

        wizard.GoNext();

        Assert::AreEqual (0, wizard.GetActiveIndex());
        Assert::AreEqual (1, first->m_nextCalls);
        Assert::IsTrue   (wizard.GetHistory().empty());
    }


    TEST_METHOD (NextEnabled_FollowsThePage)
    {
        TestWizard   wizard;
        TestPage   * first = wizard.AddPage (0);

        wizard.AddPage (1);
        wizard.Build();

        first->SetNextEnabled (false);
        Assert::IsFalse (wizard.IsNextEnabled());

        wizard.GoNext();
        Assert::AreEqual (0, wizard.GetActiveIndex(), L"Next does nothing while disabled");
        Assert::AreEqual (0, first->m_nextCalls);

        first->SetNextEnabled (true);
        Assert::IsTrue (wizard.IsNextEnabled());
    }


    TEST_METHOD (LastPage_ReadsFinishAndHidesCancel)
    {
        TestWizard  wizard;

        wizard.AddPage (0);
        wizard.AddPage (1);
        wizard.Build();

        Assert::IsFalse  (wizard.IsLastPage());
        Assert::AreEqual (DxuiWizard::kpszNext, wizard.GetNextText().c_str());
        Assert::IsTrue   (wizard.IsCancelVisible());

        wizard.GoNext();

        Assert::IsTrue   (wizard.IsLastPage());
        Assert::AreEqual (DxuiWizard::kpszFinish, wizard.GetNextText().c_str());
        Assert::IsFalse  (wizard.IsCancelVisible());
    }


    TEST_METHOD (FinishPage_EndsTheWizardEarly)
    {
        TestWizard   wizard;
        TestPage   * first = wizard.AddPage (0);

        wizard.AddPage (1);
        first->m_nextPage = DxuiWizardPage::kFinishPage;
        wizard.Build();

        Assert::IsTrue (wizard.IsLastPage());
    }


    TEST_METHOD (Finish_CallsOnNextThenOnFinish)
    {
        TestWizard   wizard;
        TestPage   * only = wizard.AddPage (0);

        wizard.Build();
        wizard.GoNext();

        Assert::AreEqual (1, only->m_nextCalls);
        Assert::AreEqual (1, wizard.m_finishCalls);
        Assert::AreEqual (0, wizard.GetActiveIndex());
    }


    TEST_METHOD (Finish_BlockedByOnNextDoesNotFinish)
    {
        TestWizard   wizard;
        TestPage   * only = wizard.AddPage (0);

        only->m_allowNext = false;
        wizard.Build();
        wizard.GoNext();

        Assert::AreEqual (0, wizard.m_finishCalls);
    }


    TEST_METHOD (Back_DisabledOnTheFirstPage)
    {
        TestWizard  wizard;
        TestPage  * last = nullptr;

        wizard.AddPage (0);
        last = wizard.AddPage (1);
        wizard.Build();

        Assert::IsFalse (wizard.IsBackEnabled());
        Assert::IsFalse (wizard.CanGoBack());

        wizard.GoNext();
        Assert::IsTrue (wizard.IsBackEnabled());

        wizard.GoBack();
        Assert::IsFalse (wizard.IsBackEnabled());

        last->m_hasBack = false;
        wizard.GoNext();
        Assert::IsFalse (wizard.IsBackEnabled(), L"a page without Back");
    }


    TEST_METHOD (SetSteps_RelabelsTheStepList)
    {
        TestWizard            wizard;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        bool                  sawNew = false;

        wizard.AddPage (1);
        wizard.Build();
        wizard.LayOut (RECT { 0, 0, 800, 600 });

        wizard.SetSteps ({ L"Choose", L"Connect", L"Done" });
        wizard.SetSteps ({ L"Choose", L"Send", L"Done" });
        Assert::AreEqual (L"Send", wizard.GetSteps()[1].c_str());

        wizard.DrawTo (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.text == L"Send")
            {
                sawNew = true;
                Assert::IsTrue (call.weight == DxuiFontWeight::Bold, L"the current step is bold");
                Assert::AreEqual (theme.Foreground(), call.argb);
            }

            Assert::IsTrue (call.text != L"Connect", L"the old label is gone");

            if (call.text == L"Done")
            {
                Assert::AreEqual (theme.ForegroundMuted(), call.argb, L"a later step is dimmed");
            }
        }

        Assert::IsTrue (sawNew);
    }


    TEST_METHOD (Layout_PageRightOfStepListButtonsAlongTheBottom)
    {
        DxuiDpiScaler  scaler;
        RECT           bounds   = { 0, 0, 800, 600 };
        RECT           steps    = {};
        RECT           pageArea = {};
        RECT           back     = {};
        RECT           next     = {};
        RECT           cancel   = {};

        scaler.SetDpi (96);
        DxuiWizard::LayoutChrome (bounds, scaler, steps, pageArea, back, next, cancel);

        Assert::AreEqual ((LONG) DxuiWizard::kStepListWidthDip, steps.right);
        Assert::IsTrue   (pageArea.left >= steps.right, L"the page area is right of the step list");
        Assert::IsTrue   (pageArea.bottom <= back.top,  L"the buttons are below the page area");
        Assert::AreEqual (bounds.right - DxuiButtonRow::kEdgePadDip, cancel.right, L"Cancel at the right edge");
        Assert::AreEqual (back.right, next.left, L"Back and Next side by side");
        Assert::AreEqual ((LONG) DxuiButtonRow::kGapDip, cancel.left - next.right, L"the standard gap before Cancel");
        Assert::AreEqual (bounds.bottom - DxuiButtonRow::kEdgePadDip, back.bottom);
    }
};
