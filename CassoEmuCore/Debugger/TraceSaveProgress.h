#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveProgress
//
//  How far a HISTORY SAVE is, and a request to cancel it. The thread that
//  runs the machine updates it while the save runs; the window's thread
//  reads it for the infobar and sets the cancel. Every member locks, so
//  either thread can call any of them.
//
////////////////////////////////////////////////////////////////////////////////

class TraceSaveProgress
{
public:
    struct State
    {
        bool          isRunning = false;
        std::wstring  path;
        uint64_t      saved     = 0;
        uint64_t      total     = 0;
    };

    //  Begin clears the counts and marks a save under way; End marks it over
    //  and clears a cancel request.
    void   Begin              (const std::wstring & path, uint64_t total);
    void   Update             (uint64_t saved);
    void   End                ();

    //  A cancel request for the save under way; false with none running.
    bool   TryRequestCancel   ();
    bool   IsCancelRequested  () const;

    State  GetState           () const;

    //  The percentage of total saved, 0 for an empty total.
    static int  GetPercent    (uint64_t saved, uint64_t total);

private:
    mutable std::mutex  m_mutex;
    State               m_state;
    bool                m_isCancelRequested = false;
};
