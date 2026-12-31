#include "Pch.h"

#include "Update/DeployWait.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeployWaitTests
//
//  The wait for Windows to install a package, on virtual time: each call of the
//  wait function adds its timeout to a counter.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DeployWaitTests)
{
public:

    static constexpr DWORD  kEndMs = 60 * 60000;    // an hour


    //  A deployment that takes an hour, and the result of the wait for it.
    static HRESULT RunLongDeploy (HRESULT hrDeploy, DWORD & waitedMs)
    {
        std::atomic<bool>  isStopping = false;



        return DeployWait::Run ([&waitedMs] (DWORD timeoutMs) -> DWORD
                                {
                                    waitedMs += timeoutMs;
                                    return (waitedMs >= kEndMs) ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
                                },
                                [hrDeploy] { return hrDeploy; },
                                isStopping);
    }


    TEST_METHOD (ALongDeployThatSucceedsIsASuccess)
    {
        DWORD    waitedMs = 0;
        HRESULT  hr       = RunLongDeploy (S_OK, waitedMs);



        AssertSucceeded  (hr, L"Run");
        Assert::AreEqual (kEndMs, waitedMs);
    }


    TEST_METHOD (ALongDeployThatFailsHasItsError)
    {
        DWORD    waitedMs = 0;
        HRESULT  hr       = RunLongDeploy (HRESULT_FROM_WIN32 (ERROR_INSTALL_FAILED), waitedMs);



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INSTALL_FAILED), hr);
        Assert::AreEqual (kEndMs, waitedMs);
    }


    //  Casso is closed during the third wait. The deployment hasn't ended, so
    //  its result isn't read.
    TEST_METHOD (AStopEndsTheWait)
    {
        std::atomic<bool>  isStopping = false;
        int                waits      = 0;
        bool               isRead     = false;
        HRESULT            hr         = S_OK;



        hr = DeployWait::Run ([&] (DWORD) -> DWORD
                              {
                                  waits++;
                                  isStopping = waits == 3;
                                  return WAIT_TIMEOUT;
                              },
                              [&isRead] { isRead = true; return S_OK; },
                              isStopping);

        Assert::AreEqual (E_ABORT, hr);
        Assert::AreEqual (3, waits);
        Assert::IsFalse  (isRead);
    }
};
