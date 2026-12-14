#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::DriveTestPrompt
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPrompt::DriveTestPrompt (DWORD answerLimitMs) :
    m_answerLimitMs (answerLimitMs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::SetOnRequest
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::SetOnRequest (RequestFn onRequest)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_onRequest = std::move (onRequest);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::ShowBlocked
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::ShowBlocked (const std::string & message)
{
    Queue (Kind::Blocked, message);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::ShowWriteProtected
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::ShowWriteProtected (const std::string & message)
{
    Queue (Kind::WriteProtected, message);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::ConfirmErase
//
//  An answer that arrives after the limit is dropped, since the run has
//  gone on without it.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::ConfirmErase (const std::string & text)
{
    return Ask (Kind::Confirm, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::ConfirmMove
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::ConfirmMove (const std::string & text)
{
    return Ask (Kind::Move, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::Ask
//
//  The request queued and the answer waited for. An answer that arrives
//  after the limit is dropped, since the run has gone on without it.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::Ask (Kind kind, const std::string & text)
{
    std::unique_lock<std::mutex>  lock (m_lock);
    bool                          isConfirmed = false;



    if (!m_isAbandoned)
    {
        m_isAsking    = true;
        m_hasAnswer   = false;
        m_isConfirmed = false;

        lock.unlock();
        Queue (kind, text);
        lock.lock();

        m_answered.wait_for (lock, std::chrono::milliseconds (m_answerLimitMs), [this] () { return m_hasAnswer || m_isAbandoned; });

        isConfirmed = m_hasAnswer && m_isConfirmed && !m_isAbandoned;
        m_isAsking  = false;
        m_hasAnswer = false;
    }

    return isConfirmed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::TryTakeRequest
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::TryTakeRequest (Request & outRequest)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    bool                         hasRequest = !m_requests.empty();



    if (hasRequest)
    {
        outRequest = std::move (m_requests.front());
        m_requests.pop_front();
    }

    return hasRequest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::Answer
//
//  An answer with no confirmation waiting, as after the limit, is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::Answer (bool isConfirmed)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        if (m_isAsking)
        {
            m_hasAnswer   = true;
            m_isConfirmed = isConfirmed;
        }
    }

    m_answered.notify_all();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::Abandon
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::Abandon()
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_isAbandoned = true;
        m_requests.clear();
    }

    m_answered.notify_all();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::Queue
//
//  The window is woken outside the lock, since waking it can post to its
//  thread, which takes the lock to read the request.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::Queue (Kind kind, const std::string & text)
{
    RequestFn  onRequest;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        if (!m_isAbandoned)
        {
            m_requests.push_back ({ kind, text });
        }

        onRequest = m_onRequest;
    }

    if (onRequest)
    {
        onRequest();
    }
}





