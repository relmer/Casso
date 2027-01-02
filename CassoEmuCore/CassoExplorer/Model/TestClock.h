#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TestClock
//
//  The time a test has run. The clock stops while a message waits for the
//  user's answer (Pause and Resume), and when the test ends.
//
////////////////////////////////////////////////////////////////////////////////

class TestClock
{
public:
    using NowFn = std::function<int64_t()>;

    //  The time in milliseconds, in place of the system's, for a test.
    void  SetNow (NowFn fn) { m_now = std::move (fn); }

    void  Start  ();
    void  End    ();
    void  Clear  ();
    void  Pause  ();
    void  Resume ();

    //  The state a page has while a message is open over it.
    static constexpr const wchar_t * kPausedText = L"Waiting for your answer";

    bool     IsRunning    () const { return m_isRunning; }
    bool     IsPaused     () const { return m_isPaused; }
    bool     HasStarted   () const { return m_hasStarted; }
    int64_t  GetElapsedMs () const;

    //  "Elapsed 0:04" while the test runs and "Took 3:10" after it. Empty for a
    //  clock that hasn't started.
    std::wstring  GetText () const;

private:
    int64_t  GetNow () const { return m_now ? m_now() : (int64_t) GetTickCount64(); }

    NowFn    m_now;
    int64_t  m_sinceMs    = 0;
    int64_t  m_countedMs  = 0;
    bool     m_isRunning  = false;
    bool     m_isPaused   = false;
    bool     m_hasStarted = false;
};
