#pragma once

#include "Pch.h"

#include "CassoLink/Session/SiderReport.h"

class CassoLinkConnections;
class CassoLinkHost;
class IDiskFileIo;
class ISiderReportLink;
class ISiderReportOutput;
class LinkCompletionGuard;
struct CassoLinkSettings;
struct LinkOperation;





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport
//
//  One run of the Sider report on a linked Apple: the report's reads and its
//  two files, then, when the user accepts, the whole drive read into
//  SiderDrive.img in the same folder and its section appended to the text
//  file. Each part runs on the link's session thread; the offer and the
//  finish message are on the window's thread, from the parts' completions.
//  The drive is only read.
//
////////////////////////////////////////////////////////////////////////////////

class ActionsSiderReport
{
public:
    static constexpr const char    *  kImageFile     = "SiderDrive.img";

    //  The command's text, in one place for review.
    static constexpr const wchar_t *  kpszMenuLabel  = L"Sider &report...";
    static constexpr const wchar_t *  kpszTitle      = L"Sider report";
    static constexpr const wchar_t *  kpszOffer      = L"Pull the whole drive too? It is {} and can take a long time.";
    static constexpr const wchar_t *  kpszFinished   = L"The Sider report is in {}.";
    static constexpr const wchar_t *  kpszNoSider    = L"No Sider was found. The report is in {}.";
    static constexpr const wchar_t *  kpszCanceled   = L"The Sider report was canceled.";
    static constexpr const wchar_t *  kpszNotStarted = L"CassoLink could not be started.";
    static constexpr const char    *  kpszPullStep   = "Reading the whole drive";

    //  The step's text and the part done in percent; true to stop; the
    //  user's answer to the offer; and the finish message to display.
    using ProgressFn = std::function<void (const std::string & step, int percent)>;
    using CancelFn   = std::function<bool ()>;
    using OfferFn    = std::function<bool (const std::wstring & text)>;
    using FinishFn   = std::function<void (const std::wstring & text)>;

    ActionsSiderReport (std::shared_ptr<IDiskFileIo> io, std::unique_ptr<ISiderReportOutput> output, const std::wstring & folder, const SiderReportInfo & info, SiderReport::ClockFn clock);
    ~ActionsSiderReport ();

    //  The report queued on the link; the offer, the pull and the finish
    //  message follow from its completion.
    static HRESULT  Start (CassoLinkConnections & links, const LinkCompletionGuard & guard, const std::string & link, std::shared_ptr<ActionsSiderReport> job, OfferFn offer, FinishFn finish);

    //  The report's steps and files, and the whole drive pulled or not with
    //  its section appended. On the session's thread.
    HRESULT  RunReport      (ISiderReportLink & link, const ProgressFn & progress, const CancelFn & isCanceled);
    HRESULT  PullWholeDrive (ISiderReportLink & link, const ProgressFn & progress, const CancelFn & isCanceled);
    HRESULT  SkipWholeDrive ();

    bool                           CanPullWholeDrive () const;
    std::wstring                   GetOfferText      () const;
    std::wstring                   GetFinishText     (HRESULT hr) const;
    std::string                    GetImagePath      () const;
    std::string                    GetText           () const;
    const std::vector<uint32_t>  & GetUnreadSectors  () const { return m_unread; }

    //  A drive's size for the offer, in megabytes, or in kilobytes under one.
    static std::wstring     FormatSize (uint64_t bytes);

    //  The Report section's facts: this build, the date, the link's
    //  transport and speed, and the link program's and block module's
    //  versions.
    static SiderReportInfo  MakeInfo   (const CassoLinkSettings & settings, const SYSTEMTIME & date);

private:
    static HRESULT       RunOnHost    (const std::shared_ptr<ActionsSiderReport> & job, bool pull, CassoLinkHost & host, LinkOperation & operation,
                                       const std::function<void (int percent)> & report, const CancelFn & isCanceled);
    static std::wstring  FinishReport (CassoLinkConnections & links, const LinkCompletionGuard & guard, const std::string & link, const std::shared_ptr<ActionsSiderReport> & job,
                                       const LinkOperation & operation, const OfferFn & offer, const FinishFn & finish);
    static std::wstring  FinishPull   (const std::shared_ptr<ActionsSiderReport> & job, const LinkOperation & operation, const FinishFn & finish);
    static bool          IsCanceled   (const LinkOperation & operation);

    std::shared_ptr<IDiskFileIo>          m_io;
    std::unique_ptr<ISiderReportOutput>   m_output;
    std::wstring                          m_folder;
    SiderReportInfo                       m_info;
    SiderReport::ClockFn                  m_clock;
    std::unique_ptr<SiderReport>          m_report;
    std::vector<uint32_t>                 m_unread;
};
