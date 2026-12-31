#pragma once

#include "Pch.h"

#include "CassoExplorer/CassoLinkJobDialog.h"


struct ExplorerContext;
struct LinkOperation;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkJobManager
//
//  Each connection's latest disk job, and the job window that has a tab for
//  each. A job that ends opens the window on its tab, without activating it.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkJobManager
{
public:
    explicit CassoLinkJobManager (ExplorerContext & context);
    ~CassoLinkJobManager();

    //  The pending jobs looked at again: a new one takes its connection's
    //  tab, and one that ended opens the window there.
    void  Update     ();

    //  The window, on the newest job's tab, activated.
    void  ShowWindow    ();
    bool  IsWindowShown () const;
    bool  HasJobs       () const { return !m_jobs.empty(); }

    //  The next disk job on the connection opens no window when it starts or
    //  ends; its tab is listed when the window is opened.
    void  HideNextJobWindow (const std::string & link) { m_hideNext.insert (link); }

    //  A read that couldn't read every sector: its tab offers a raw capture
    //  of the disk or a read again with those sectors written as zeros. A
    //  later job on the connection doesn't get the offer.
    void  SetOffer   (const std::string & link, const LinkOperation & read, std::function<void()> captureRaw, std::function<void()> readAgain);

    //  The window on a connection's tab.
    void  Show       (const std::string & link, bool activate);

    //  The window's tabs, one for each connection's latest disk job.
    std::vector<CassoLinkJobView>  BuildViews ();

    //  The status bar's line for the running disk jobs, empty with none.
    std::wstring  DescribeJobs () const;

private:
    struct Job
    {
        std::shared_ptr<LinkOperation>  operation;
        ULONGLONG                       startedMs    = 0;   // once it runs
        ULONGLONG                       endedMs      = 0;   // once it ends
        ULONGLONG                       seenMs       = 0;   // when it was first seen
        bool                            isUnseen     = false;
        bool                            isCanceling  = false;
        bool                            isWindowless = false;   // opens no window when it starts or ends
    };

    struct Offer
    {
        const LinkOperation   * read       = nullptr;   // only compared with a job's operation
        std::function<void()>   captureRaw;
        std::function<void()>   readAgain;
    };

    //  The pending jobs looked at again, with outStarted and outEnded the
    //  connection of a job that started or ended since the last look. The
    //  window isn't touched, so the window's own refresh can call it.
    void                           Track      (std::string & outStarted, std::string & outEnded);
    CassoLinkJobView               MakeView   (const std::string & link, const LinkOperation & operation) const;
    void                           TakeOffer  (const std::string & link, bool captureRaw);
    void                           SelectFile (const std::wstring & imagePath, bool open);
    std::string                    GetNewest  () const;

    ExplorerContext                      & m_context;
    std::map<std::string, Job>             m_jobs;
    std::map<std::string, Offer>           m_offers;
    std::set<std::string>                  m_hideNext;     // connections whose next disk job opens no window
    std::string                            m_selected;
    std::unique_ptr<CassoLinkJobDialog>    m_window;
    bool                                   m_isShowing = false;    // Show is running, and the window's refresh can't show it again
};
