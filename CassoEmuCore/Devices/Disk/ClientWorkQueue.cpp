#include "Pch.h"

#include "ClientWorkQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ClientWorkQueue::IsUnattended
//
////////////////////////////////////////////////////////////////////////////////

bool ClientWorkQueue::IsUnattended() const
{
    return m_isWorkForClient || (m_isCommandForClient && m_isCommandForClient());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClientWorkQueue::Run
//
////////////////////////////////////////////////////////////////////////////////

void ClientWorkQueue::Run (bool isUnattended, const std::function<void()> & work)
{
    bool  wasForClient = m_isWorkForClient.exchange (isUnattended);



    work();

    m_isWorkForClient = wasForClient;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClientWorkQueue::Post
//
////////////////////////////////////////////////////////////////////////////////

void ClientWorkQueue::Post (Work work, Completion completion)
{
    bool        isUnattended = IsUnattended();
    Completion  routed;



    if (completion)
    {
        routed = [this, isUnattended, completion = std::move (completion)] { Run (isUnattended, completion); };
    }

    m_target->Post (std::move (work), std::move (routed));
}
