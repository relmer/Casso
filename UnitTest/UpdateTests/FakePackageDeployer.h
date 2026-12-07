#pragma once

#include "Pch.h"

#include "Update/IPackageDeployer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakePackageDeployer
//
//  With `waitsForStop`, a deploy returns only after a stop, as a real
//  deploy Now does until Casso exits.
//
////////////////////////////////////////////////////////////////////////////////

class FakePackageDeployer : public IPackageDeployer
{
public:
    HRESULT            result       = S_OK;
    std::wstring       deployedPath;
    std::wstring       restartArgs;
    DeployTiming       timing       = DeployTiming::Now;
    int                deploys      = 0;
    bool               waitsForStop = false;
    std::atomic<bool>  isWaiting    = false;

    HRESULT DeployBundle (const std::wstring & bundlePath, DeployTiming deployTiming, const std::wstring & args, const std::atomic<bool> & isStopping) override
    {
        deployedPath = bundlePath;
        timing       = deployTiming;
        restartArgs  = args;
        deploys++;
        isWaiting    = waitsForStop;

        while (waitsForStop && !isStopping)
        {
            Sleep (1);
        }

        return waitsForStop ? E_ABORT : result;
    }
};
