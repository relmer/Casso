#pragma once

#include "Pch.h"

#include "Seams/IShellItemVerbs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobs
//
//  The slow part of a search, on background threads: a job reads one disk image,
//  zip or file and returns its matches. The search's thread adds jobs as it finds
//  files, and takes the matches of the jobs done so far. Each thread is in the
//  multithreaded apartment.
//
////////////////////////////////////////////////////////////////////////////////

class SearchJobs
{
public:
    using Items = std::vector<IShellItemVerbs::ShellFolderItem>;
    using Job   = std::function<void (Items & outItems)>;

    //  isStopped is called on the job threads.
    SearchJobs  (size_t maxThreads, std::function<bool()> isStopped);

    //  Jobs not started yet are dropped; a running one is waited for.
    ~SearchJobs();

    SearchJobs             (const SearchJobs &) = delete;
    SearchJobs & operator= (const SearchJobs &) = delete;

    void  Add       (Job job);

    //  Moves the matches found since the last call to the end of ioItems, up to
    //  maxItems in all.
    void  TakeFound (size_t maxItems, Items & ioItems);

    //  Whether every job is done, waiting up to that long for it.
    bool  WaitUntilDone (std::chrono::milliseconds limit);

    //  Whether fewer than that many jobs are waiting or running, waiting up to
    //  that long for it.
    bool  WaitUntilFewer (size_t count, std::chrono::milliseconds limit);

private:
    void  Run();

    size_t                    m_maxThreads = 1;
    std::function<bool()>     m_isStopped;
    std::mutex                m_lock;
    std::condition_variable   m_added;
    std::condition_variable   m_finished;
    std::deque<Job>           m_waiting;
    Items                     m_found;
    size_t                    m_running    = 0;
    bool                      m_isClosing  = false;
    std::vector<std::thread>  m_threads;
};
