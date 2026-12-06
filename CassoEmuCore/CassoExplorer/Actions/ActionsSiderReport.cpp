#include "Pch.h"

#include "CassoExplorer/Actions/ActionsSiderReport.h"
#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/CassoLinkSettings.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockTransfer.h"
#include "CassoLink/Session/CassoLinkSessionTypes.h"
#include "CassoLink/Session/ISiderReportOutput.h"
#include "CassoLink/Session/SiderReportBlockIo.h"
#include "CassoLink/Session/SiderReportLink.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Version.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::ActionsSiderReport
//
////////////////////////////////////////////////////////////////////////////////

ActionsSiderReport::ActionsSiderReport (
    std::shared_ptr<IDiskFileIo>          io,
    std::unique_ptr<ISiderReportOutput>   output,
    const std::wstring                  & folder,
    const SiderReportInfo               & info,
    SiderReport::ClockFn                  clock) :
    m_io     (std::move (io)),
    m_output (std::move (output)),
    m_folder (folder),
    m_info   (info),
    m_clock  (std::move (clock))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::~ActionsSiderReport
//
////////////////////////////////////////////////////////////////////////////////

ActionsSiderReport::~ActionsSiderReport() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::Start
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ActionsSiderReport::Start (CassoLinkConnections & links, const LinkCompletionGuard & guard, const std::string & link, std::shared_ptr<ActionsSiderReport> job, OfferFn offer, FinishFn finish)
{
    HRESULT  hr     = S_OK;
    bool     hasJob = job != nullptr;



    CBRAEx (hasJob, E_INVALIDARG);

    hr = links.Submit (link, [job] (CassoLinkSession & session)
    {
        return session.RunSiderReport ([job] (CassoLinkHost & host, LinkOperation & operation, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return RunOnHost (job, false, host, operation, report, isCanceled);
        });
    },
    guard.Guard ([&links, &guard, link, job, offer, finish] (const LinkOperation & operation) -> std::wstring
    {
        return FinishReport (links, guard, link, job, operation, offer, finish);
    }));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::RunOnHost
//
//  The link lasts for this part alone. The report reads only in Run, so
//  the whole drive's section is appended after the link it read through is
//  gone.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ActionsSiderReport::RunOnHost (
    const std::shared_ptr<ActionsSiderReport>   & job,
    bool                                          pull,
    CassoLinkHost                               & host,
    LinkOperation                               & operation,
    const std::function<void (int percent)>     & report,
    const CancelFn                              & isCanceled)
{
    HRESULT          hr       = S_OK;
    SiderReportLink  link (host);
    ProgressFn       progress = [&operation, &report] (const std::string & step, int percent)
    {
        operation.SetDetail (step);
        report (percent);
    };



    hr = pull ? job->PullWholeDrive (link, progress, isCanceled) : job->RunReport (link, progress, isCanceled);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::FinishReport
//
//  On the window's thread. With a whole-drive unit, the pull is offered and
//  queued when accepted; otherwise "not pulled" is appended to the text and
//  the finish message appears. Returns a failure's text for the error
//  message, or empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsSiderReport::FinishReport (
    CassoLinkConnections                        & links,
    const LinkCompletionGuard                   & guard,
    const std::string                           & link,
    const std::shared_ptr<ActionsSiderReport>   & job,
    const LinkOperation                         & operation,
    const OfferFn                               & offer,
    const FinishFn                              & finish)
{
    HRESULT       hr       = S_OK;
    std::wstring  failure;
    bool          canceled = IsCanceled (operation);
    bool          pull     = false;



    if (canceled)
    {
        finish (kpszCanceled);
    }

    BAIL_OUT_IF (canceled, S_OK);

    hr = operation.result;
    CHR (hr);

    pull = job->CanPullWholeDrive() && offer && offer (job->GetOfferText());

    if (!pull)
    {
        hr = job->SkipWholeDrive();
        finish (job->GetFinishText (hr));
        BAIL_OUT_IF (true, S_OK);
    }

    hr = links.Submit (link, [job] (CassoLinkSession & session)
    {
        return session.RunSiderReport ([job] (CassoLinkHost & host, LinkOperation & pulled, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return RunOnHost (job, true, host, pulled, report, isCanceled);
        });
    },
    guard.Guard ([job, finish] (const LinkOperation & pulled) -> std::wstring
    {
        return FinishPull (job, pulled, finish);
    }));
    CHRF (hr, failure = kpszNotStarted);

Error:
    if (FAILED (hr) && failure.empty())
    {
        failure = CassoLinkConnectionText::DescribeFailure (operation);
    }

    return failure;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::FinishPull
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsSiderReport::FinishPull (const std::shared_ptr<ActionsSiderReport> & job, const LinkOperation & operation, const FinishFn & finish)
{
    bool  failed = FAILED (operation.result) && !IsCanceled (operation);



    if (!failed)
    {
        finish (job->GetFinishText (operation.result));
    }

    return failed ? CassoLinkConnectionText::DescribeFailure (operation) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::IsCanceled
//
////////////////////////////////////////////////////////////////////////////////

bool ActionsSiderReport::IsCanceled (const LinkOperation & operation)
{
    return operation.state == LinkOperationState::Canceled || operation.result == HRESULT_FROM_WIN32 (ERROR_CANCELLED);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::RunReport
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ActionsSiderReport::RunReport (ISiderReportLink & link, const ProgressFn & progress, const CancelFn & isCanceled)
{
    static constexpr double  kPercent = 100.0;
    HRESULT                  hr       = S_OK;
    SiderReport::ProgressFn  report   = [progress] (const std::string & step, double fraction)
    {
        if (progress)
        {
            progress (step, (int) (fraction * kPercent));
        }
    };



    m_unread.clear();
    m_report = std::make_unique<SiderReport> (link, *m_output, m_info, m_clock, report, isCanceled);

    hr = m_report->Run();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::PullWholeDrive
//
//  The whole-drive unit read into SiderDrive.img, past any block that fails:
//  a failed block is zeros in the image, and its two sectors are listed as
//  unread. The section is appended whether the pull finished or not.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ActionsSiderReport::PullWholeDrive (ISiderReportLink & link, const ProgressFn & progress, const CancelFn & isCanceled)
{
    static constexpr uint64_t           kPercent         = 100;
    static constexpr uint32_t           kSectorsPerBlock = 2;
    HRESULT                             hr               = S_OK;
    HRESULT                             pulled           = S_OK;
    SiderReportBlockIo                  blocks (link);
    CassoLinkBlockTransfer::Result      result;
    CassoLinkBlockTransfer::ProgressFn  report;
    CassoLinkBlockTransfer::ContinueFn  goOn             = [] (const CassoLinkBlockTransfer::Result & failure) { UNREFERENCED_PARAMETER (failure); return true; };
    bool                                canPull          = CanPullWholeDrive();
    double                              started          = 0;
    double                              seconds          = 0;



    CBRAEx (canPull, E_UNEXPECTED);

    report = [&progress] (uint32_t done, uint32_t total)
    {
        if (progress && total > 0)
        {
            progress (kpszPullStep, (int) ((uint64_t) done * kPercent / total));
        }
    };

    m_unread.clear();
    started = m_clock();

    pulled  = CassoLinkBlockTransfer::ReadDevice (blocks, *m_io, m_report->GetWholeDrive(), GetImagePath(), false, false, report, isCanceled, goOn, result);
    seconds = m_clock() - started;

    for (uint32_t block : result.skippedBlocks)
    {
        m_unread.push_back (block * kSectorsPerBlock);
        m_unread.push_back (block * kSectorsPerBlock + 1);
    }

    hr = m_report->AppendWholeDrive (SUCCEEDED (pulled), seconds, m_unread);
    CHR (hr);

    CHR (pulled);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::SkipWholeDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ActionsSiderReport::SkipWholeDrive()
{
    HRESULT  hr        = S_OK;
    bool     hasReport = m_report != nullptr;



    CBRAEx (hasReport, E_UNEXPECTED);

    hr = m_report->AppendWholeDrive (false, 0, {});
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::CanPullWholeDrive
//
////////////////////////////////////////////////////////////////////////////////

bool ActionsSiderReport::CanPullWholeDrive() const
{
    return m_report != nullptr && m_report->HasWholeDrive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::GetOfferText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsSiderReport::GetOfferText() const
{
    uint64_t      bytes = (m_report != nullptr) ? m_report->GetDriveBytes() : 0;
    std::wstring  size  = FormatSize (bytes);



    return std::vformat (kpszOffer, std::make_wformat_args (size));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::GetFinishText
//
//  The folder for a report that finished, whether or not it found a Sider.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsSiderReport::GetFinishText (HRESULT hr) const
{
    bool  found = m_report != nullptr && m_report->HasSider();



    return (hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED)) ? std::wstring (kpszCanceled)
                                                        : std::vformat (found ? kpszFinished : kpszNoSider, std::make_wformat_args (m_folder));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::GetImagePath
//
////////////////////////////////////////////////////////////////////////////////

std::string ActionsSiderReport::GetImagePath() const
{
    return (std::filesystem::path (TextEncoding::WideToNarrow (m_folder)) / kImageFile).string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string ActionsSiderReport::GetText() const
{
    return (m_report != nullptr) ? m_report->GetText() : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::FormatSize
//
//  In decimal units, as drive makers measure a size: a Sider's 20 MB.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsSiderReport::FormatSize (uint64_t bytes)
{
    static constexpr uint64_t  kKilobyte = 1000;
    static constexpr uint64_t  kMegabyte = kKilobyte * kKilobyte;



    return (bytes >= kMegabyte) ? std::format (L"{} MB", (bytes + kMegabyte / 2) / kMegabyte)
                                : std::format (L"{} KB", (bytes + kKilobyte / 2) / kKilobyte);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsSiderReport::MakeInfo
//
////////////////////////////////////////////////////////////////////////////////

SiderReportInfo ActionsSiderReport::MakeInfo (const CassoLinkSettings & settings, const SYSTEMTIME & date)
{
    SiderReportInfo  info;



    info.explorerVersion    = TextEncoding::WideToNarrow (L"" VERSION_STRING);
    info.date               = std::format ("{:04}-{:02}-{:02}", date.wYear, date.wMonth, date.wDay);
    info.linkKind           = CassoLinkSettings::GetTransportName (settings.transport);
    info.linkSpeed          = TextEncoding::WideToNarrow (CassoLinkConnectionText::FormatBaud (settings.baud));
    info.programVersion     = std::to_string (LinkProgram::kProgramVersion);
    info.blockModuleVersion = std::to_string (LinkProgram::kBlockModuleVersion);

    return info;
}
