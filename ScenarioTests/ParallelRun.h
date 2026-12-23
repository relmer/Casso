#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelRun
//
//  Calls `work` once for each index below `count`, on as many threads as the
//  PC has logical cores. A failed assertion on one of them ends the test
//  process, so `work` stores its result and the test checks the results after.
//
////////////////////////////////////////////////////////////////////////////////

class ParallelRun
{
public:
    static void  ForEach (size_t count, const std::function<void (size_t)> & work)
    {
        std::atomic<size_t>       next    { 0 };
        std::vector<std::thread>  threads;
        size_t                    workers = std::clamp<size_t> (std::thread::hardware_concurrency(), 1, std::max<size_t> (count, 1));



        for (size_t i = 0; i < workers; i++)
        {
            threads.emplace_back ([&]()
            {
                for (size_t at = next++; at < count; at = next++)
                {
                    work (at);
                }
            });
        }

        for (std::thread & thread : threads)
        {
            thread.join();
        }
    }
};
