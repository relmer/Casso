#include "Pch.h"

#include "Shell/EmulatorShell.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ExitChoiceShellTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TestShell
    //
    //  A shell with no window. A list of results replaces the disk inspector
    //  confirmation.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TestShell : public EmulatorShell
    {
    public:
        using EmulatorShell::RequestExitForTest;
        using EmulatorShell::m_inspectorEditsFn;

        //  Each close takes the next result: whether it goes ahead, and
        //  whether a Save in the confirmation came first.
        struct Result
        {
            bool  isGoingOn = true;
            bool  isSaved   = false;
        };

        std::vector<Result>  results;
        size_t               closes = 0;



        TestShell()
        {
            m_inspectorDiscardFn = [this] (std::function<void()> afterSave)
            {
                Result  result = results.at (closes++);



                if (result.isSaved)
                {
                    afterSave();
                }

                return result.isGoingOn;
            };
        }



        //  The close and its result, with the WM_CLOSE that EXIT or a Save
        //  posts to the absent window taken back off this thread's queue.
        DxuiMessageResult Close()
        {
            DxuiMessageResult  result = static_cast<IDxuiHostClient &> (*this).OnClose();



            DrainPostedCloses();

            return result;
        }



        static void DrainPostedCloses()
        {
            MSG  msg = {};



            while (PeekMessageW (&msg, nullptr, WM_CLOSE, WM_CLOSE, PM_REMOVE))
            {
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ExitChoiceShellTests
    //
    //  The saved-state choice of a debugger EXIT applies to the close that
    //  EXIT starts, and to no later one.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ExitChoiceShellTests)
    {
    public:

        TEST_METHOD (ACloseThatGoesAheadAppliesTheExitChoice)
        {
            std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();



            shell->results = { { true, false } };
            shell->RequestExitForTest ({ SavedStateChoice::Keep, std::nullopt });
            TestShell::DrainPostedCloses();

            Assert::IsTrue (shell->Close() == DxuiMessageResult::NotHandled, L"the close goes ahead");
            Assert::IsTrue (shell->GetSavedStateChoice() == SavedStateChoice::Keep, L"with EXIT KEEP's choice");
        }


        TEST_METHOD (ACanceledCloseDropsTheExitChoice)
        {
            std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();



            shell->SetSavedStateChoice (SavedStateChoice::Ask);
            shell->results = { { false, false }, { true, false } };
            shell->RequestExitForTest ({ SavedStateChoice::Replace, std::nullopt });
            TestShell::DrainPostedCloses();

            Assert::IsTrue (shell->Close() == DxuiMessageResult::Handled, L"the user cancels the close");
            Assert::IsTrue (shell->GetSavedStateChoice() == SavedStateChoice::Ask, L"the canceled close applies nothing");

            Assert::IsTrue (shell->Close() == DxuiMessageResult::NotHandled, L"a later close from the menu goes ahead");
            Assert::IsTrue (shell->GetSavedStateChoice() == SavedStateChoice::Ask, L"with the launch's choice, not EXIT's");
        }


        TEST_METHOD (ASaveInTheConfirmationKeepsTheExitChoiceForTheCloseItPosts)
        {
            std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();



            shell->SetSavedStateChoice (SavedStateChoice::Ask);
            shell->results = { { false, true }, { true, false } };
            shell->RequestExitForTest ({ SavedStateChoice::Keep, std::nullopt });
            TestShell::DrainPostedCloses();

            Assert::IsTrue (shell->Close() == DxuiMessageResult::Handled, L"the Save posts the close again");
            Assert::IsTrue (shell->Close() == DxuiMessageResult::NotHandled, L"the posted close goes ahead");
            Assert::IsTrue (shell->GetSavedStateChoice() == SavedStateChoice::Keep, L"with EXIT KEEP's choice");
        }


        //  The confirmation would be a dialog no one may be there to answer.
        TEST_METHOD (AClientsExitWithInspectorEditsLeavesCassoOpen)
        {
            std::unique_ptr<TestShell>  shell    = std::make_unique<TestShell>();
            bool                        hasEdits = true;
            ExitOutcome                 outcome;



            shell->m_inspectorEditsFn = [&hasEdits] { return hasEdits; };

            outcome = shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Discard });
            Assert::IsFalse (outcome.IsClosing());

            hasEdits = false;
            outcome  = shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Discard });
            Assert::IsTrue (outcome.IsClosing());
            TestShell::DrainPostedCloses();

            hasEdits = true;
            Assert::IsTrue   (shell->Close() == DxuiMessageResult::Handled, L"an edit made after the reply");

            hasEdits = false;
            outcome  = shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Discard });
            TestShell::DrainPostedCloses();
            Assert::IsTrue   (shell->Close() == DxuiMessageResult::NotHandled);
            Assert::AreEqual ((size_t) 0, shell->closes, L"no confirmation in any of them");
        }
    };
}
