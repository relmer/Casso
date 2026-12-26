#include "Pch.h"

#include "Update/DeployWait.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeployWait::Run
//
//  Waits until the deployment ends, with no time limit, and returns its result.
//  The machine is stopped during an install, and must not run again until
//  Windows has finished.
//
//  Windows sends Casso its shutdown messages before it registers the new
//  version, and Casso's shutdown sets `isStopping` and joins this thread. So the
//  wait ends with E_ABORT within one poll of that, or each blocks the other
//  until Windows terminates the process.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeployWait::Run (
    const WaitFn             & waitForEnd,
    const ResultFn           & readResult,
    const std::atomic<bool>  & isStopping)
{
    HRESULT  hr   = S_OK;
    DWORD    wait = WAIT_TIMEOUT;



    while (wait == WAIT_TIMEOUT && !isStopping)
    {
        wait = waitForEnd (kPollMs);
    }

    CWRA (wait != WAIT_FAILED);
    BAIL_OUT_IF (wait != WAIT_OBJECT_0, E_ABORT);

    hr = readResult();
    CHR (hr);

Error:
    return hr;
}
