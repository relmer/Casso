#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeployWait
//
//  The wait for a package deployment to end, apart from the Windows Runtime
//  calls, so a test can run it with no real time and no real deployment.
//
////////////////////////////////////////////////////////////////////////////////

class DeployWait
{
public:
    using WaitFn   = std::function<DWORD (DWORD timeoutMs)>;    // as WaitForSingleObject
    using ResultFn = std::function<HRESULT()>;

    static HRESULT  Run (const WaitFn             & waitForEnd,
                         const ResultFn           & readResult,
                         const std::atomic<bool>  & isStopping);

private:
    static constexpr DWORD  kPollMs = 100;
};
