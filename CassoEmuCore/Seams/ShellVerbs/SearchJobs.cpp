#include "Pch.h"

#include "Seams/ShellVerbs/SearchJobs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::SearchJobs
//
////////////////////////////////////////////////////////////////////////////////

SearchJobs::SearchJobs (size_t maxThreads, std::function<bool()> isStopped)
    : m_maxThreads ((std::max) ((size_t) 1, maxThreads)),
      m_isStopped  (std::move (isStopped))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::~SearchJobs
//
////////////////////////////////////////////////////////////////////////////////

SearchJobs::~SearchJobs()
{
    {
        std::lock_guard<std::mutex>  guard (m_lock);

        m_isClosing = true;
        m_waiting.clear();
    }

    m_added.notify_all();

    for (std::thread & thread : m_threads)
    {
        thread.join();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::Add
//
//  A thread is started for a job when every thread is busy, up to the most.
//
////////////////////////////////////////////////////////////////////////////////

void SearchJobs::Add (Job job)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_waiting.push_back (std::move (job));

    if (m_threads.size() < m_maxThreads && m_running + m_waiting.size() > m_threads.size())
    {
        m_threads.emplace_back ([this] () { Run(); });
    }

    m_added.notify_one();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::TakeFound
//
////////////////////////////////////////////////////////////////////////////////

void SearchJobs::TakeFound (size_t maxItems, Items & ioItems)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    for (IShellItemVerbs::ShellFolderItem & item : m_found)
    {
        if (ioItems.size() >= maxItems)
        {
            break;
        }

        ioItems.push_back (std::move (item));
    }

    m_found.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::WaitUntilDone
//
////////////////////////////////////////////////////////////////////////////////

bool SearchJobs::WaitUntilDone (std::chrono::milliseconds limit)
{
    return WaitUntilFewer (1, limit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::WaitUntilFewer
//
////////////////////////////////////////////////////////////////////////////////

bool SearchJobs::WaitUntilFewer (size_t count, std::chrono::milliseconds limit)
{
    std::unique_lock<std::mutex>  guard (m_lock);



    return m_finished.wait_for (guard, limit, [this, count] () { return m_waiting.size() + m_running < count; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs::Run
//
//  A thread's jobs, until there are no more to come. A stopped search's jobs are
//  taken without being run.
//
////////////////////////////////////////////////////////////////////////////////

void SearchJobs::Run()
{
    HRESULT                       hrCom = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    std::unique_lock<std::mutex>  guard (m_lock);



    for (;;)
    {
        Items  found;
        Job    job;

        m_added.wait (guard, [this] () { return m_isClosing || !m_waiting.empty(); });

        if (m_waiting.empty())
        {
            break;
        }

        job = std::move (m_waiting.front());
        m_waiting.pop_front();
        m_running++;

        guard.unlock();

        if (!m_isStopped || !m_isStopped())
        {
            job (found);
        }

        job = nullptr;

        guard.lock();

        std::move (found.begin(), found.end(), std::back_inserter (m_found));
        m_running--;

        m_finished.notify_all();
    }

    guard.unlock();

    if (SUCCEEDED (hrCom))
    {
        CoUninitialize();
    }
}
