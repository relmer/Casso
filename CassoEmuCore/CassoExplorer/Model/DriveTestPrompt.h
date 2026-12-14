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
//  ConfirmErase then waits for the window's Answer for up to the answer
//  limit, which is under the Apple's wait for the go-ahead, and anything but
//  a confirmation in that time is no. Abandon ends a wait unconfirmed, for a
//  page that is going away.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPrompt : public IDiskCheckPrompt
{
public:
    static constexpr DWORD  kAnswerLimitMs = 55000;

    enum class Kind
    {
        Blocked,
        WriteProtected,
        Confirm,
        Move,
    };

    struct Request
    {
        Kind          kind = Kind::Confirm;
        std::string   text;
    };

    using RequestFn = std::function<void()>;

    explicit DriveTestPrompt (DWORD answerLimitMs = kAnswerLimitMs);

    //  The function called after each request is queued, on the link's
    //  thread, so the window's next Refresh opens the request.
    void  SetOnRequest       (RequestFn onRequest);

    void  ShowBlocked        (const std::string & message) override;
    void  ShowWriteProtected (const std::string & message) override;
    bool  ConfirmErase       (const std::string & text)    override;

    //  The request to move the disk to another drive, waited for as the
    //  erase confirmation is. Only Continue returns true.
    bool  ConfirmMove        (const std::string & text);

    //  On the window's thread.
    bool  TryTakeRequest     (Request & outRequest);
    void  Answer             (bool isConfirmed);
    void  Abandon            ();

private:
    bool  Ask                (Kind kind, const std::string & text);
    void  Queue              (Kind kind, const std::string & text);

    std::mutex               m_lock;
    std::condition_variable  m_answered;
    std::deque<Request>      m_requests;
    RequestFn                m_onRequest;
    DWORD                    m_answerLimitMs = kAnswerLimitMs;
    bool                     m_isAsking      = false;
    bool                     m_hasAnswer     = false;
    bool                     m_isConfirmed   = false;
    bool                     m_isAbandoned   = false;
};
