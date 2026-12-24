#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/IDiskCheckLink.h"
#include "CassoLink/Diagnostics/IDiskCheckPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskCheckLink, FakeDiskCheckPrompt
//
//  An Apple's disk check and the user's answer, for DiskCheckGate's tests.
//  Each call is appended to one shared log, so a test can check the order:
//  "check", "go", "end", "blocked", "protected", "confirm", and "same disk".
//
////////////////////////////////////////////////////////////////////////////////

class FakeDiskCheckLink : public IDiskCheckLink
{
public:
    explicit FakeDiskCheckLink (std::vector<std::string> & log) : m_log (log) {}

    HRESULT  RunDiskCheck (Byte drive, DiskCheckReply & outReply, CassoLinkStatus & outStatus, bool & outIsWaiting) override
    {
        m_log.push_back ("check");
        checkedDrive = drive;
        outReply     = reply;
        outStatus    = checkStatus;
        outIsWaiting = isWaiting;
        return checkResult;
    }

    HRESULT  SendDiskCheckGo (Byte command, std::span<const Byte> request) override
    {
        m_log.push_back ("go");
        goCommand = command;
        goRequest.assign (request.begin(), request.end());
        return S_OK;
    }

    HRESULT  KeepDiskCheckWaiting() override
    {
        m_log.push_back ("keep");
        return S_OK;
    }

    HRESULT  EndDiskCheck (CassoLinkStatus & outStatus) override
    {
        m_log.push_back ("end");
        outStatus = {};
        return S_OK;
    }

    DiskCheckReply      reply;
    CassoLinkStatus     checkStatus;
    HRESULT             checkResult  = S_OK;
    bool                isWaiting    = true;
    Byte                checkedDrive = 0;
    Byte                goCommand    = 0;
    std::vector<Byte>   goRequest;

private:
    std::vector<std::string>  & m_log;
};



class FakeDiskCheckPrompt : public IDiskCheckPrompt
{
public:
    explicit FakeDiskCheckPrompt (std::vector<std::string> & log) : m_log (log) {}

    void  ShowBlocked (const std::string & message) override
    {
        m_log.push_back ("blocked");
        lastText = message;
    }

    void  ShowWriteProtected (const std::string & message) override
    {
        m_log.push_back ("protected");
        lastText = message;
    }

    bool  ConfirmErase (const std::string & text, const KeepWaitingFn & keepWaiting) override
    {
        m_log.push_back ("confirm");
        lastText = text;

        if (keepWaiting)
        {
            keepWaiting();
        }

        return answer;
    }

    SameDiskAnswer  AskSameDisk (const std::string & text, const KeepWaitingFn & keepWaiting) override
    {
        m_log.push_back ("same disk");
        lastText = text;

        if (keepWaiting)
        {
            keepWaiting();
        }

        return sameDisk;
    }

    bool            answer   = false;
    SameDiskAnswer  sameDisk = SameDiskAnswer::Canceled;
    std::string     lastText;

private:
    std::vector<std::string>  & m_log;
};
