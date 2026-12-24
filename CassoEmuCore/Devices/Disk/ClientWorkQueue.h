#pragma once

#include "Pch.h"

#include "IDiskIoQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ClientWorkQueue
//
//  The disk store's queue. Runs every job on the target queue, and runs the
//  completion of a job posted for a debugger client as unattended, whenever it
//  runs. A client can't answer a dialog, so what the completion reports goes to
//  an infobar, also after the client's command is over.
//
////////////////////////////////////////////////////////////////////////////////

class ClientWorkQueue : public IDiskIoQueue
{
public:
    explicit ClientWorkQueue (IDiskIoQueue & target) : m_target (&target) {}

    void     SetTarget        (IDiskIoQueue & target)                { m_target = &target; }

    //  Whether the command running on the store's thread is for a client. Set
    //  once, before any other thread calls IsUnattended.
    void     SetCommandTest   (std::function<bool ()> isForClient)   { m_isCommandForClient = std::move (isForClient); }

    //  Whether the command or the completion running on the store's thread is
    //  for a client. Any thread.
    bool     IsUnattended     () const;

    //  Calls work as unattended, or as attended unless the command running is
    //  for a client.
    void     Run              (bool isUnattended, const std::function<void ()> & work);

    void     Post             (Work work, Completion completion) override;
    void     DrainCompletions () override                            { m_target->DrainCompletions(); }
    bool     IsBusy           () const override                      { return m_target->IsBusy(); }
    HRESULT  WaitUntilIdle    (DWORD timeoutMs) override             { return m_target->WaitUntilIdle (timeoutMs); }
    HRESULT  WaitUntil        (const std::function<bool ()> & isDone, DWORD timeoutMs) override { return m_target->WaitUntil (isDone, timeoutMs); }

private:
    IDiskIoQueue            * m_target;
    std::function<bool ()>    m_isCommandForClient;
    std::atomic<bool>         m_isWorkForClient    { false };
};
