#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPrompt.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPromptTests
//
//  A disk check's messages and confirmation, queued on the link's thread
//  and taken on the window's: the window's answer, Cancel, no answer in time,
//  and a page that goes away.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestPromptTests)
{
public:

    static constexpr DWORD  kShortLimitMs = 50;
    static constexpr DWORD  kLongLimitMs  = 10000;


    //  The confirmation, asked on another thread and answered with nswer`r
    //  once it is queued.
    static bool  RunConfirm (DriveTestPrompt & prompt, bool answer)
    {
        DriveTestPrompt::Request  request;
        std::atomic<bool>         isQueued { false };
        bool                      result   = false;
        std::thread               asker;



        prompt.SetOnRequest ([&isQueued] () { isQueued = true; });

        asker = std::thread ([&prompt, &result] () { result = prompt.ConfirmErase ("Erase?", nullptr); });

        while (!isQueued)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue (prompt.TryTakeRequest (request), L"the confirmation is queued");
        Assert::IsTrue (request.kind == DriveTestPrompt::Kind::Confirm, L"its kind");
        Assert::AreEqual (std::string ("Erase?"), request.text, L"its text");

        prompt.Answer (answer);
        asker.join();

        return result;
    }


    TEST_METHOD (Confirm_ReturnsTheAnswer)
    {
        DriveTestPrompt  confirmed (kLongLimitMs);
        DriveTestPrompt  canceled  (kLongLimitMs);



        Assert::IsTrue  (RunConfirm (confirmed, true),  L"Erase and test");
        Assert::IsFalse (RunConfirm (canceled,  false), L"Cancel");
    }


    TEST_METHOD (Confirm_ReportsTheStartAndTheEndOfTheWait)
    {
        DriveTestPrompt    prompt (kLongLimitMs);
        std::vector<bool>  waits;



        prompt.SetOnWait ([&waits] (bool isWaiting) { waits.push_back (isWaiting); });
        (void) RunConfirm (prompt, true);

        Assert::IsTrue (waits == std::vector<bool> { true, false });

        prompt.Abandon();
        Assert::IsFalse (prompt.ConfirmErase ("Erase?", nullptr));
        Assert::AreEqual<size_t> (2, waits.size(), L"no wait after Abandon");
    }


    TEST_METHOD (Move_QueuesAMoveRequest_AndReturnsTheAnswer)
    {
        DriveTestPrompt           prompt (kLongLimitMs);
        DriveTestPrompt::Request  request;
        std::atomic<bool>         isQueued { false };
        bool                      result   = false;
        std::thread               asker;



        prompt.SetOnRequest ([&isQueued] () { isQueued = true; });

        asker = std::thread ([&prompt, &result] () { result = prompt.ConfirmMove ("Move the disk."); });

        while (!isQueued)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue (prompt.TryTakeRequest (request), L"the request is queued");
        Assert::IsTrue (request.kind == DriveTestPrompt::Kind::Move, L"its kind");
        Assert::AreEqual (std::string ("Move the disk."), request.text, L"its text");

        prompt.Answer (true);
        asker.join();

        Assert::IsTrue (result, L"Continue");
    }


    TEST_METHOD (ConfirmSwap_IsASwapRequest_AndSkipIsFalse)
    {
        DriveTestPrompt           prompt;
        DriveTestPrompt::Request  request;
        std::atomic<int>          queued  { 0 };
        bool                      first   = false;
        bool                      second  = true;
        std::thread               asker;



        prompt.SetOnRequest ([&queued] () { queued++; });

        asker = std::thread ([&prompt, &first, &second] ()
        {
            first  = prompt.ConfirmSwap ("Insert a disk.");
            second = prompt.ConfirmSwap ("Insert a disk.");
        });

        while (queued < 1)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue (prompt.TryTakeRequest (request), L"the request is queued");
        Assert::IsTrue (request.kind == DriveTestPrompt::Kind::Swap, L"its kind");
        Assert::AreEqual (std::string ("Insert a disk."), request.text, L"its text");

        prompt.Answer (true);

        while (queued < 2)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue (prompt.TryTakeRequest (request), L"the second request");

        prompt.Answer (false);
        asker.join();

        Assert::IsTrue  (first,  L"Continue");
        Assert::IsFalse (second, L"Skip");
    }


    TEST_METHOD (SameDisk_ReturnsTheAnswer_AndStopIsCanceled)
    {
        for (SameDiskAnswer expected : { SameDiskAnswer::Same, SameDiskAnswer::Different, SameDiskAnswer::Canceled })
        {
            DriveTestPrompt           prompt (kLongLimitMs);
            DriveTestPrompt::Request  request;
            std::atomic<bool>         isQueued { false };
            SameDiskAnswer            result   = SameDiskAnswer::Canceled;
            std::thread               asker;



            prompt.SetOnRequest ([&isQueued] () { isQueued = true; });

            asker = std::thread ([&prompt, &result] () { result = prompt.AskSameDisk ("Same?", nullptr); });

            while (!isQueued)
            {
                std::this_thread::yield();
            }

            Assert::IsTrue (prompt.TryTakeRequest (request), L"the request is queued");
            Assert::IsTrue (request.kind == DriveTestPrompt::Kind::SameDisk, L"its kind");

            if (expected == SameDiskAnswer::Canceled)
            {
                prompt.Answer (false);
            }
            else
            {
                prompt.AnswerSameDisk (expected);
            }

            asker.join();

            Assert::IsTrue (expected == result, L"the answer");
        }
    }


    TEST_METHOD (Move_WithNoAnswerInTime_AndAfterAbandon_IsCancel)
    {
        DriveTestPrompt  slow (kShortLimitMs);
        DriveTestPrompt  gone (kLongLimitMs);



        Assert::IsFalse (slow.ConfirmMove ("Move?"), L"no answer");

        gone.Abandon();

        Assert::IsFalse (gone.ConfirmMove ("Move?"), L"abandoned");
    }


    TEST_METHOD (Confirm_WithNoAnswerInTime_IsNo)
    {
        DriveTestPrompt  prompt (kShortLimitMs);



        Assert::IsFalse (prompt.ConfirmErase ("Erase?", nullptr), L"no answer");

        prompt.Answer (true);
        Assert::IsFalse (prompt.ConfirmErase ("Erase?", nullptr), L"a late answer doesn't confirm the next one");
    }


    TEST_METHOD (Confirm_KeepsTheAppleWaiting_UntilAnswered)
    {
        static constexpr DWORD  kSliceMs = 10;

        DriveTestPrompt           prompt (INFINITE, kSliceMs);
        DriveTestPrompt::Request  request;
        std::atomic<int>          kept   = 0;
        bool                      result = false;
        std::thread               asker ([&] () { result = prompt.ConfirmErase ("Erase?", [&kept] () { kept++; }); });



        while (kept < 3)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kSliceMs));
        }

        Assert::IsTrue (prompt.TryTakeRequest (request), L"the confirmation is queued");
        prompt.Answer (true);
        asker.join();

        Assert::IsTrue (result, L"an answer after many keepalives still confirms");
    }


    TEST_METHOD (Confirm_AfterAbandon_IsNo)
    {
        DriveTestPrompt           prompt (kLongLimitMs);
        DriveTestPrompt::Request  request;



        prompt.Abandon();

        Assert::IsFalse (prompt.ConfirmErase ("Erase?", nullptr), L"abandoned");
        Assert::IsFalse (prompt.TryTakeRequest (request), L"nothing is queued");
    }


    TEST_METHOD (Messages_AreQueuedInOrder_WithoutWaiting)
    {
        DriveTestPrompt           prompt (kLongLimitMs);
        DriveTestPrompt::Request  request;
        int                       requests = 0;



        prompt.SetOnRequest ([&requests] () { requests++; });
        prompt.ShowBlocked ("blocked");
        prompt.ShowWriteProtected ("protected");

        Assert::AreEqual (2, requests, L"each calls the function");
        Assert::IsTrue (prompt.TryTakeRequest (request));
        Assert::IsTrue (request.kind == DriveTestPrompt::Kind::Blocked);
        Assert::IsTrue (prompt.TryTakeRequest (request));
        Assert::IsTrue (request.kind == DriveTestPrompt::Kind::WriteProtected);
        Assert::IsFalse (prompt.TryTakeRequest (request));
    }
};





