#pragma once

#include "Pch.h"

#include "Core/ThreadOwnership.h"
#include "Devices/Disk/DiskImageStore.h"
#include "TestMachine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineLoan
//
//  A machine that a link session's thread runs while the test's thread waits.
//  The disk store and the Disk II controller assert that one thread uses them
//  at a time, and that is the thread that runs the machine. The store's token
//  is released by a MachineLoan's constructor, on the test's thread before the
//  session starts, and taken back by its destructor, which must run after the
//  session's thread has ended.
//
//  On the session's thread, the stream factory's open calls run
//  ClaimForThisThread before the machine first runs there. The token is
//  released when that thread ends.
//
////////////////////////////////////////////////////////////////////////////////

class MachineLoan
{
public:
    explicit MachineLoan (TestMachine & machine) : m_ownership (machine.GetDiskStore().GetThreadOwnership())
    {
        m_ownership.Release();
    }

    ~MachineLoan()
    {
        m_ownership.Claim();
    }

    MachineLoan (const MachineLoan &)              = delete;
    MachineLoan & operator= (const MachineLoan &)  = delete;

    static void  ClaimForThisThread (TestMachine & machine)
    {
        thread_local ThreadClaim  s_claim;
        ThreadOwnership         & ownership = machine.GetDiskStore().GetThreadOwnership();



        ownership.Claim();
        s_claim.ownership = &ownership;
    }

private:
    struct ThreadClaim
    {
        ThreadOwnership * ownership = nullptr;

        ~ThreadClaim()
        {
            if (ownership != nullptr)
            {
                ownership->Release();
            }
        }
    };

    ThreadOwnership & m_ownership;
};
