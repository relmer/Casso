#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFramePacer
//
//  One call per screen refresh, from a thread of the pacer's, for an animation
//  drawn in step with the compositor. A window timer's period does not divide
//  into the refresh, so frames timed by one are doubled or skipped.
//
//  No call is made until EndFrame follows the one before, so a slow paint
//  skips refreshes and never queues frames behind it.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiFramePacer
{
public:
    //  Returns at the next refresh; the default waits for the compositor.
    using WaitFn  = std::function<void ()>;

    //  Posts a frame to the UI thread: false when it could not.
    using FrameFn = std::function<bool ()>;

    explicit DxuiFramePacer (WaitFn wait = WaitForComposition) : m_wait (std::move (wait)) {}
    ~DxuiFramePacer() { Stop(); }

    DxuiFramePacer             (const DxuiFramePacer &) = delete;
    DxuiFramePacer & operator= (const DxuiFramePacer &) = delete;

    //  Start has no effect on a pacer already running.
    void  Start     (FrameFn frame);
    void  Stop      ();
    void  EndFrame  () { m_isPending.store (false); }
    bool  IsRunning () const { return m_thread.joinable(); }

private:
    static void  WaitForComposition ();

    WaitFn             m_wait;
    std::thread        m_thread;
    std::atomic<bool>  m_isStopping { false };
    std::atomic<bool>  m_isPending  { false };
};
