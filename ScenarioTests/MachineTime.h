#pragma once

#include "Pch.h"

#include "TestMachine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineTime
//
//  The emulated machine's time, in milliseconds, from its CPU's cycle count.
//  A link's deadlines and a test's waits measured against it give the guest
//  the same emulated time however busy the PC is. Measured in wall time, a
//  loaded PC runs fewer cycles before a deadline, and a guest that answers
//  in time on an idle PC misses it.
//
//  A test's wait that measures machine time also has a wall-time limit, a
//  multiple of its length, so a wait on a machine that nothing runs ends.
//
////////////////////////////////////////////////////////////////////////////////

class MachineTime
{
public:
    static constexpr uint64_t  kMsPerSecond   = 1000;
    static constexpr uint64_t  kWallFactor    = 4;
    static constexpr DWORD     kPollMs        = 100;
    static constexpr uint64_t  kIdleSliceMs   = 10;

    static uint64_t  GetMs (const TestMachine & machine)
    {
        return machine.GetCpu()->GetCycleCount() * kMsPerSecond / machine.GetConfig().clockSpeed;
    }

    //  Runs the machine for `ms` of its time, as a link's wait between
    //  attempts, or until `isReady` returns true or `stop` is requested. The
    //  lock is released while the machine runs.
    static void  RunIdle (
        TestMachine                   &  machine,
        std::unique_lock<std::mutex>  &  lock,
        std::stop_token                  stop,
        DWORD                            ms,
        const std::function<bool()>  &  isReady)
    {
        uint64_t  sliceCycles = kIdleSliceMs * machine.GetConfig().clockSpeed / kMsPerSecond;
        uint64_t  deadline    = GetMs (machine) + ms;



        while (!isReady() && !stop.stop_requested() && GetMs (machine) < deadline)
        {
            lock.unlock();
            machine.GetRunner().RunCycles (sliceCycles);
            lock.lock();
        }
    }

    //  Polls `done` from a thread that does not run the machine, until it
    //  returns true, or until both `ms` of wall time and `ms` of the machine's
    //  time pass. An idle PC runs the machine faster than an Apple, so the
    //  wall time ends the wait; a loaded one may run it slower, and the wait
    //  goes on until the machine's time passes too, up to kWallFactor times
    //  `ms` of wall time.
    static bool  WaitUntil (const TestMachine & machine, const std::function<bool()> & done, DWORD ms)
    {
        uint64_t  deadline = GetMs (machine) + ms;
        auto      now      = std::chrono::steady_clock::now();
        auto      wallEnd  = now + std::chrono::milliseconds (ms);
        auto      wallCap  = now + std::chrono::milliseconds ((uint64_t) ms * kWallFactor);



        while (!done() && (GetMs (machine) < deadline || std::chrono::steady_clock::now() < wallEnd) && std::chrono::steady_clock::now() < wallCap)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));
        }

        return done();
    }
};

