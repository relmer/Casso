#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  ThreadCpuTime
//
//  The CPU time the calling thread has used, for a test that limits how long
//  something takes. Time the thread spends waiting for a processor doesn't
//  count, so builds and other tests running at the same time don't fail the
//  test. Time spent blocked, or used by another thread, doesn't count either.
//
////////////////////////////////////////////////////////////////////////////////

class ThreadCpuTime
{
public:

    static double GetMs();
};
