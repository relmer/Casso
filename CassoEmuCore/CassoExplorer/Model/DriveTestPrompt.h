#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IDiskCheckPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt
//
//  A disk check's messages and confirmation, from the link's thread to the
//  window's. Each request is queued and the window is woken; the window
//  takes the request on its thread (TryTakeRequest) and displays it.
//  ConfirmErase then waits for the window's Answer, calling keepWaiting every
//  kKeepWaitingMs, which is well under the Apple's wait for the go-ahead.
//  The wait has no limit unless one is given, for the tests. Abandon ends a
//  wait unconfirmed, for a page that is going away.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPrompt : public IDiskCheckPrompt
{
public:
    static constexpr DWORD  kAnswerLimitMs = INFINITE;
    static constexpr DWORD  kKeepWaitingMs = 5000;

    enum class Kind
    {
        Blocked,
        WriteProtected,
        Confirm,
        Move,
        SameDisk,
        Swap,
    };

    struct Request
    {
        Kind          kind = Kind::Confirm;
        std::string   text;
    };

    using RequestFn = std::function<void()>;
    using WaitFn    = std::function<void (bool isWaiting)>;

    explicit DriveTestPrompt (DWORD answerLimitMs = kAnswerLimitMs, DWORD keepWaitingMs = kKeepWaitingMs);

    //  The function called after each request is queued, on the link's
    //  thread, so the window's next Refresh opens the request.
    void  SetOnRequest       (RequestFn onRequest);

    //  Called with true before the wait for an answer and with false after it,
    //  on the link's thread. Set it before the first request.
    void  SetOnWait          (WaitFn onWait) { m_onWait = std::move (onWait); }

    void  ShowBlocked        (const std::string & message) override;
    void  ShowWriteProtected (const std::string & message) override;
    bool  ConfirmErase       (const std::string & text, const KeepWaitingFn & keepWaiting) override;

    //  Abandon, and no answer in time, are Canceled.
    SameDiskAnswer  AskSameDisk (const std::string & text, const KeepWaitingFn & keepWaiting) override;

    //  The request to move the disk to another drive, waited for as the
    //  erase confirmation is. Only Continue returns true.
    bool  ConfirmMove        (const std::string & text);

    //  The request to put a different disk in the drive, waited for as the
    //  erase confirmation is. Only Continue returns true; Skip, Abandon, and
    //  no answer in time return false.
    bool  ConfirmSwap        (const std::string & text);

    //  On the window's thread.
    bool  TryTakeRequest     (Request & outRequest);
    void  Answer             (bool isConfirmed);
    void  AnswerSameDisk     (SameDiskAnswer answer);
    void  Abandon            ();

private:
    bool  Ask                (Kind kind, const std::string & text, const KeepWaitingFn & keepWaiting);
    void  SetAnswer          (bool isConfirmed, SameDiskAnswer sameDisk);
    void  Queue              (Kind kind, const std::string & text);

    std::mutex               m_lock;
    std::condition_variable  m_answered;
    std::deque<Request>      m_requests;
    RequestFn                m_onRequest;
    WaitFn                   m_onWait;
    DWORD                    m_answerLimitMs = kAnswerLimitMs;
    DWORD                    m_keepWaitingMs = kKeepWaitingMs;
    bool                     m_isAsking      = false;
    bool                     m_hasAnswer     = false;
    bool                     m_isConfirmed   = false;
    SameDiskAnswer           m_sameDisk      = SameDiskAnswer::Canceled;
    bool                     m_isAbandoned   = false;
};
