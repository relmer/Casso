#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindProgress
//
//  How far a HISTORY FIND run from the console is, and a request to cancel
//  it. The thread that runs the machine updates it while the search runs;
//  the window's thread reads it for the console's status line and sets the
//  cancel on Escape. Every member locks, so either thread can call any of
//  them.
//
////////////////////////////////////////////////////////////////////////////////

class TraceFindProgress
{
public:
    //  Begin clears the counts and marks a search under way; End marks it
    //  over and clears a cancel request.
    void          Begin              ();
    void          Update             (uint64_t searched, uint64_t total, size_t found);
    void          End                ();

    //  A cancel request for the search under way; false with none running.
    bool          TryRequestCancel   ();
    bool          IsCancelRequested  () const;

    //  A test polled with the cancel request; true ends a search as a cancel
    //  does, so the search stops when the window closes or the machine stops.
    void          SetStopTest        (std::function<bool()> isStopRequested);

    bool          IsRunning          () const;
    uint64_t      GetSearched        () const;
    uint64_t      GetTotal           () const;
    size_t        GetFound           () const;

    //  The console's status line while a search runs; false with none.
    bool          TryGetStatusText   (std::string & outText) const;

    //  The percentage of total searched, 0 for an empty total.
    static int    GetPercent         (uint64_t searched, uint64_t total);

private:
    mutable std::mutex     m_mutex;
    bool                   m_isRunning         = false;
    bool                   m_isCancelRequested = false;
    uint64_t               m_searched          = 0;
    uint64_t               m_total             = 0;
    size_t                 m_found             = 0;
    std::function<bool()>  m_isStopRequested;
};
