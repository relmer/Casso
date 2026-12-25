#include "Pch.h"

#include "Debugger/TraceFindProgress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::Begin
//
////////////////////////////////////////////////////////////////////////////////

void TraceFindProgress::Begin()
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_isRunning         = true;
    m_isCancelRequested = false;
    m_searched          = 0;
    m_total             = 0;
    m_found             = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::Update
//
////////////////////////////////////////////////////////////////////////////////

void TraceFindProgress::Update (uint64_t searched, uint64_t total, size_t found)
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_searched = searched;
    m_total    = total;
    m_found    = found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::End
//
//  The counts stay, for a reader after the search.
//
////////////////////////////////////////////////////////////////////////////////

void TraceFindProgress::End()
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_isRunning         = false;
    m_isCancelRequested = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::TryRequestCancel
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFindProgress::TryRequestCancel()
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    if (m_isRunning)
    {
        m_isCancelRequested = true;
    }

    return m_isRunning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::IsCancelRequested
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFindProgress::IsCancelRequested() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    if (m_isCancelRequested)
    {
        return true;
    }

    return m_isStopRequested && m_isStopRequested();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::SetStopTest
//
////////////////////////////////////////////////////////////////////////////////

void TraceFindProgress::SetStopTest (std::function<bool()> isStopRequested)
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_isStopRequested = std::move (isStopRequested);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::IsRunning
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFindProgress::IsRunning() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return m_isRunning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::GetSearched
//
////////////////////////////////////////////////////////////////////////////////

uint64_t TraceFindProgress::GetSearched() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return m_searched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::GetTotal
//
////////////////////////////////////////////////////////////////////////////////

uint64_t TraceFindProgress::GetTotal() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return m_total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::GetFound
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceFindProgress::GetFound() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return m_found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::TryGetStatusText
//
//  "Searching history: 42% (420 of 1000 instructions), 3 matches. Press Esc
//  to cancel."
//
////////////////////////////////////////////////////////////////////////////////

bool TraceFindProgress::TryGetStatusText (std::string & outText) const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    if (!m_isRunning)
    {
        return false;
    }

    outText = std::format ("Searching history: {}% ({} of {} instructions), {} {}. Press Esc to cancel.",
                           GetPercent (m_searched, m_total),
                           m_searched,
                           m_total,
                           m_found,
                           (m_found == 1) ? "match" : "matches");
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress::GetPercent
//
////////////////////////////////////////////////////////////////////////////////

int TraceFindProgress::GetPercent (uint64_t searched, uint64_t total)
{
    constexpr uint64_t  kPercent = 100;



    if (total == 0)
    {
        return 0;
    }

    return (int) (std::min (searched, total) * kPercent / total);
}





