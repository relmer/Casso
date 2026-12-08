#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerBusyWork.h"
#include "CassoExplorer/Window/Panes/ExplorerStatusBar.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Devices/Disk/IDiskFileIo.h"





thread_local bool                           ExplorerBusyWork::s_isWorker = false;
std::mutex                                  ExplorerBusyWork::s_mutex;
std::vector<ExplorerBusyWork::Request *>    ExplorerBusyWork::s_queue;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::Run
//
//  The window's thread repaints and runs prompts until the work's thread is
//  done. Every other message stays in the queue, so a folder change or a
//  timer can't affect the browser while the work changes it.
//
////////////////////////////////////////////////////////////////////////////////

ExplorerBusyWork::Outcome ExplorerBusyWork::Run (ExplorerContext & context, const std::wstring & activity, const Work & work)
{
    Outcome      outcome;
    HANDLE       done     = nullptr;
    HANDLE       waits[2] = {};
    DWORD        woke     = 0;
    HCURSOR      prior    = nullptr;
    std::thread  worker;



    if (s_isWorker)
    {
        return work();
    }

    done = CreateEventW (nullptr, TRUE, FALSE, nullptr);

    if (done == nullptr)
    {
        return RunBatched (context, work);
    }

    context.statusBar.SetActivity (activity);
    context.window.Invalidate();
    prior = SetCursor (LoadCursorW (nullptr, IDC_WAIT));

    worker = std::thread ([&context, &work, &outcome, done] ()
    {
        s_isWorker = true;
        outcome    = RunBatched (context, work);
        SetEvent (done);
    });

    waits[0] = done;
    waits[1] = GetQueuedEvent();

    for (;;)
    {
        PumpPaint();

        woke = MsgWaitForMultipleObjects (2, waits, FALSE, s_kPumpMs, QS_PAINT | QS_SENDMESSAGE);

        if (woke == WAIT_OBJECT_0)
        {
            break;
        }

        if (woke == WAIT_OBJECT_0 + 1)
        {
            RunQueued();
        }
    }

    worker.join();
    CloseHandle (done);

    DiscardInput();
    SetCursor (prior);
    context.statusBar.Fill();
    context.window.Invalidate();

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::RunOnWindowThread
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBusyWork::RunOnWindowThread (const std::function<void()> & fn)
{
    Request  request;



    if (!s_isWorker)
    {
        fn();
        return;
    }

    request.fn   = &fn;
    request.done = CreateEventW (nullptr, TRUE, FALSE, nullptr);

    if (request.done == nullptr)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (s_mutex);

        s_queue.push_back (&request);
    }

    SetEvent (GetQueuedEvent());
    WaitForSingleObject (request.done, INFINITE);
    CloseHandle (request.done);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::RunBatched
//
//  A failure to save the images is reported in place of a success, and
//  after a failure the work already reported.
//
////////////////////////////////////////////////////////////////////////////////

ExplorerBusyWork::Outcome ExplorerBusyWork::RunBatched (ExplorerContext & context, const Work & work)
{
    IDiskFileIo  & fileIo  = context.browser.GetFileIo();
    Outcome        outcome;
    HRESULT        saved   = S_OK;
    std::wstring   line    = L"The changes couldn't be saved to the disk image.";



    fileIo.BeginBatch();
    outcome = work();
    saved   = fileIo.EndBatch();

    if (FAILED (saved))
    {
        if (saved == STG_E_NOTCURRENT)
        {
            line = L"The disk image changed while it was being written, so the changes weren't saved.";
        }

        if (outcome.Succeeded())
        {
            outcome.hr      = saved;
            outcome.message = line;
        }
        else
        {
            outcome.message += L"\n" + line;
        }
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::RunQueued
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBusyWork::RunQueued()
{
    std::vector<Request *>  requests;



    {
        std::lock_guard<std::mutex>  lock (s_mutex);

        requests.swap (s_queue);
    }

    for (Request * request : requests)
    {
        (*request->fn)();
        SetEvent (request->done);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::PumpPaint
//
//  Peeking also delivers the messages other threads send to this one.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBusyWork::PumpPaint()
{
    MSG  msg = {};



    while (PeekMessageW (&msg, nullptr, WM_PAINT, WM_PAINT, PM_REMOVE))
    {
        DispatchMessageW (&msg);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::DiscardInput
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBusyWork::DiscardInput()
{
    MSG  msg = {};



    while (PeekMessageW (&msg, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE))
    {
    }

    while (PeekMessageW (&msg, nullptr, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE))
    {
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBusyWork::GetQueuedEvent
//
//  Signaled when a work's thread queues a request for the window's thread.
//
////////////////////////////////////////////////////////////////////////////////

HANDLE ExplorerBusyWork::GetQueuedEvent()
{
    static HANDLE  s_event = CreateEventW (nullptr, FALSE, FALSE, nullptr);



    return s_event;
}
