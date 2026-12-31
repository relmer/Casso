#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::DriveTestPrompt
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPrompt::DriveTestPrompt (DWORD answerLimitMs, DWORD keepWaitingMs) :
    m_answerLimitMs (answerLimitMs),
    m_keepWaitingMs (keepWaitingMs)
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
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::ConfirmErase (const std::string & text, const KeepWaitingFn & keepWaiting)
{
    return Ask (Kind::Confirm, text, keepWaiting);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::ConfirmMove
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::ConfirmMove (const std::string & text)
{
    return Ask (Kind::Move, text, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::ConfirmSwap
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::ConfirmSwap (const std::string & text)
{
    return Ask (Kind::Swap, text, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::AskWhichDisk
//
////////////////////////////////////////////////////////////////////////////////

DiskAnswer DriveTestPrompt::AskWhichDisk (const KeepWaitingFn & keepWaiting)
{
    bool                         isAnswered = Ask (Kind::WhichDisk, std::string(), keepWaiting);
    std::lock_guard<std::mutex>  lock (m_lock);



    return isAnswered ? DiskAnswer { true, m_diskId } : DiskAnswer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::Ask
//
//  The request queued and the answer waited for. An answer that arrives
//  after the limit is dropped, since the run has gone on without it.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPrompt::Ask (Kind kind, const std::string & text, const KeepWaitingFn & keepWaiting)
{
    std::unique_lock<std::mutex>  lock (m_lock);
    bool                          isConfirmed = false;
    bool                          isDone      = false;
    ULONGLONG                     startMs     = GetTickCount64();
    ULONGLONG                     waitedMs    = 0;
    DWORD                         sliceMs     = 0;



    if (!m_isAbandoned)
    {
        m_isAsking    = true;
        m_hasAnswer   = false;
        m_isConfirmed = false;

        lock.unlock();

        if (m_onWait)
        {
            m_onWait (true);
        }

        Queue (kind, text);
        lock.lock();

        while (!isDone)
        {
            sliceMs = m_keepWaitingMs;

            if (m_answerLimitMs != INFINITE)
            {
                waitedMs = GetTickCount64() - startMs;
                sliceMs  = (waitedMs >= m_answerLimitMs) ? 0 : std::min<DWORD> (sliceMs, (DWORD) (m_answerLimitMs - waitedMs));
            }

            isDone = m_answered.wait_for (lock, std::chrono::milliseconds (sliceMs), [this] () { return m_hasAnswer || m_isAbandoned; });
            isDone = isDone || (m_answerLimitMs != INFINITE && GetTickCount64() - startMs >= m_answerLimitMs);

            if (!isDone && keepWaiting)
            {
                lock.unlock();
                keepWaiting();
                lock.lock();
            }
        }

        isConfirmed = m_hasAnswer && m_isConfirmed && !m_isAbandoned;
        m_isAsking  = false;
        m_hasAnswer = false;

        lock.unlock();

        if (m_onWait)
        {
            m_onWait (false);
        }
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
//  For the choice of disk, a confirmation is a new disk.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::Answer (bool isConfirmed)
{
    SetAnswer (isConfirmed, std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::AnswerDisk
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::AnswerDisk (const DiskAnswer & answer)
{
    SetAnswer (answer.isChosen, answer.diskId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPrompt::SetAnswer
//
//  An answer with no request waiting, as after the limit, is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPrompt::SetAnswer (bool isConfirmed, const std::string & diskId)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        if (m_isAsking)
        {
            m_hasAnswer   = true;
            m_isConfirmed = isConfirmed;
            m_diskId      = diskId;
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





