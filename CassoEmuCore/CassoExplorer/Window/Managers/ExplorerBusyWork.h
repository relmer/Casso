#pragma once

#include "Pch.h"

#include "CassoExplorer/CassoExplorerActions.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork
//
//  Runs a copy, move or delete on a separate thread, so the window repaints
//  while it runs, and saves each disk image it changed once at the end
//  rather than after every file. Mouse and keyboard input that arrives
//  meanwhile is discarded. A prompt displayed during the work runs on the
//  window's thread.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerBusyWork
{
public:
    using Outcome = CassoExplorerActions::Outcome;
    using Work    = std::function<Outcome()>;

    //  The work's outcome. The activity text is in the status bar until it
    //  ends. Called from the work's thread, it runs the work there.
    static Outcome  Run (ExplorerContext & context, const std::wstring & activity, const Work & work);

    //  Runs fn on the window's thread and returns when it's done: directly
    //  there, and from a work's thread by queuing it for the window's thread.
    static void  RunOnWindowThread (const std::function<void()> & fn);

private:
    struct Request
    {
        const std::function<void()>  * fn   = nullptr;
        HANDLE                         done = nullptr;
    };

    static Outcome  RunBatched      (ExplorerContext & context, const Work & work);
    static void     RunQueued       ();
    static void     PumpPaint       ();
    static void     DiscardInput    ();
    static HANDLE   GetQueuedEvent  ();

    static constexpr DWORD          s_kPumpMs = 100;

    static thread_local bool        s_isWorker;
    static std::mutex               s_mutex;
    static std::vector<Request *>   s_queue;
};
