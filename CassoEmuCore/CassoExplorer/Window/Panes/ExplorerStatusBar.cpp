#include "Pch.h"

#include "CassoExplorer/Window/Panes/ExplorerStatusBar.h"
#include "CassoExplorer/Window/Panes/DriveTestHomePage.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerBar.h"
#include "CassoExplorer/Picker/PickerRequest.h"
#include "Seams/IDiskPictures.h"
#include "CassoExplorer/Model/CrossVolumeCopy.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/FullSendWindowManager.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/CassoExplorerCommands.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "CassoExplorer/Window/Managers/CassoLinkJobManager.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::ExplorerStatusBar
//
////////////////////////////////////////////////////////////////////////////////

ExplorerStatusBar::ExplorerStatusBar (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::Create
//
//  Explorer's status bar runs on from the list above it, with no lines.
//
//  The bar, as a child of the window, and its fields.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::Create()
{
    m_status = m_context.window.CreateChild<DxuiStatusBar>();

    m_context.window.SetMouseHandler (m_status, [this] (const DxuiMouseEvent & ev)
    {
        return HandleSummaryClick (ev) || HandleActivityClick (ev) || m_status->OnMouse (ev);
    });

    //  The preview's zoom, over the bar's last field, with the preferences'
    //  range and the zoom commands' step.
    m_zoom = m_context.window.CreateChild<DxuiZoomControl>();
    m_zoom->SetRange     (CassoExplorerPrefs::kMinPreviewZoom / 100.0, CassoExplorerPrefs::kMaxPreviewZoom / 100.0, false);
    m_zoom->SetResetZoom (CassoExplorerPrefs::kDefaultPreviewZoom / 100.0);
    m_zoom->SetShowBox   (false);
    m_zoom->SetOnStep    ([] (double zoom, int steps) { return zoom + steps * ExplorerCommandManager::kPreviewZoomStep / 100.0; });
    m_zoom->SetOnZoom    ([this] (double zoom) { m_context.preview.SetPreviewZoom ((int) std::lround (zoom * 100.0)); });

    m_status->SetDividers (false);
    m_status->SetLeadDip  (ExplorerMetrics::kStatusLeadDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::Configure
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::Configure()
{
    m_status->SetFields ({ { L"", 0, false, -1, true }, { L"", 0, false, -1, true }, { L"", 0, false, -1, true }, { L"", 0, true },
                           { L"", 0, false, -1, true }, { L"", kStatusDetailDip, false }, { L"", kStatusZoomDip, false, -1, false, true } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::Tick
//
//  The zoom's panel opens and closes by where the cursor is; true while it
//  moves.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerStatusBar::Tick (int64_t nowMs)
{
    return m_zoom->Follow (m_context.window.GetHwnd(), m_context.preview.GetShownZoom() / 100.0, nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::HandleSummaryClick
//
//  A Full Send's line opens the Full Send window, and a disk job's opens the
//  job window.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerStatusBar::HandleSummaryClick (const DxuiMouseEvent & ev)
{
    bool  isFullSend = false;



    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || !ExplorerLayout::Contains (m_status->GetFieldRect (kStatusDetail), ev.positionDip))
    {
        return false;
    }

    isFullSend = m_context.fullSendWindows.IsFullSendRunning();

    if (!isFullSend && !m_context.linkJobs.HasJobs())
    {
        return false;
    }

    if (isFullSend)
    {
        m_context.fullSendWindows.ShowFullSendWindow (true);
    }
    else
    {
        m_context.linkJobs.ShowWindow();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::HandleActivityClick
//
//  The CassoLink line opens the whole activity log.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerStatusBar::HandleActivityClick (const DxuiMouseEvent & ev)
{
    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left
        || !ExplorerLayout::Contains (m_status->GetFieldRect (kStatusFill), ev.positionDip) || m_context.cassoLinkManager.GetLatestActivity().empty())
    {
        return false;
    }

    m_context.cassoLinkManager.ShowActivityLog();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::WantsZoom
//
//  The zoom is for a preview that can zoom. A picker doesn't have one.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerStatusBar::WantsZoom() const
{
    return !m_context.IsPicker() && m_context.preview.CanZoom();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::Fill
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::Fill()
{
    const CassoExplorerBrowser::Status &  status = m_context.browser.GetStatus();
    std::wstring                          detail = status.detail;
    std::wstring                          count  = status.selection;



    //  A picker's confirm button follows the selection, as the counts do.
    m_context.pickerBar.Update();

    //  Bytes or characters selected in the preview take the detail section.
    m_context.preview.TryGetSelectionDetail (detail);

    //  A link operation's progress has the field while one is pending, so a
    //  refill on a hover or a selection does not replace it between its
    //  updates.
    if (m_context.app.links != nullptr && !m_context.app.links->GetPendingJobs().empty())
    {
        detail                   = m_context.cassoLinkManager.DescribeJobs();
        m_context.cassoLinkManager.MarkJobsShown();
    }

    //  A job starting or ending changes the detail field's width, and so does
    //  the zoom appearing or going away with the preview.
    if ((m_widened != (m_context.app.links != nullptr && !m_context.app.links->GetPendingJobs().empty()) || m_hasZoom != WantsZoom())
        && m_band.right > m_band.left)
    {
        Layout (m_band);
        return;
    }

    if (m_context.IsPicker())
    {
        count = DescribePickerCount (status.selection, m_context.browser.GetRows().size(), m_context.browser.GetScopedOutCount(), m_context.app.picker->IsForDrive(),
                                     m_context.browser.GetLocation() == Location::MakeRoot (TreeModel::kCassoRootId));
    }

    //  The Drive Test page has no items to count.
    if (DriveTestHomePage::IsDriveTest (m_context.browser.GetLocation()))
    {
        count.clear();
    }

    m_status->SetText (kStatusCount,    count);
    m_status->SetText (kStatusSelected, status.selected);
    m_status->SetText (kStatusThumbnails, m_context.app.pictures != nullptr ? DescribeThumbnails (m_context.app.pictures->GetQueued(), m_context.app.pictures->GetCurrent()) : std::wstring());
    m_status->SetText (kStatusFree,     status.freeSpace);
    m_status->SetText (kStatusDetail,   detail);
    m_zoom->SetZoom   (m_context.preview.GetShownZoom() / 100.0);
    m_status->SetText (kStatusFill,     m_context.cassoLinkManager.GetLatestActivity());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::SetDetail
//
//  A job starting or ending changes the detail field's width, so the band
//  is laid out again then.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::SetDetail (const std::wstring & text)
{
    bool  job = m_context.app.links != nullptr && !m_context.app.links->GetPendingJobs().empty();



    m_status->SetText (kStatusDetail, text);

    if (job != m_widened && m_band.right > m_band.left)
    {
        Layout (m_band);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::SetShimmer
//
//  The detail field, where a CassoLink job's progress is, lit by the disk
//  inspector's shimmer: a band of light at 45 degrees that sweeps across its
//  cell.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::SetShimmer (bool on)
{
    if (!on)
    {
        m_status->SetOverlay (kStatusDetail, nullptr);
        return;
    }

    m_status->SetOverlay (kStatusDetail, [] (IDxuiPainter & painter, const RECT & cell)
    {
        InspectorMarquee::PaintShimmer (painter, (float) cell.left, (float) cell.top, (float) (cell.right - cell.left), (float) (cell.bottom - cell.top),
                                        InspectorMarquee::GetClockMs(), cell);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::DescribePickerCount
//
//  A picker's count with how many files its scope left out, so a short list
//  is not taken for a nearly empty folder.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerStatusBar::DescribePickerCount (const std::wstring & count, size_t listed, size_t scopedOut, bool isForDrive, bool isCassoList)
{
    if (isCassoList && listed == 0 && scopedOut == 0)
    {
        return L"No recent folders. Browse from This PC.";
    }

    if (scopedOut == 0)
    {
        return count;
    }

    return std::format (L"{} ({} more hidden because they don't match {})", count, scopedOut, isForDrive ? L"this drive" : L"the filter");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::DescribeThumbnails
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerStatusBar::DescribeThumbnails (size_t queued, const std::wstring & current)
{
    std::wstring  text;



    //  The count waiting includes the image being booted.
    if (queued > 0 && !current.empty())
    {
        text = std::format (L"Capturing thumbnail for {}, {} remaining", CrossVolumeCopy::FormatName (TextEncoding::WideToNarrow (std::filesystem::path (current).filename().wstring())), queued - 1);
    }
    else if (queued > 0)
    {
        text = std::format (L"Capturing thumbnails, {} remaining", queued);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::Layout
//
//  The activity field stretches. The free space, with any directory damage,
//  is as wide as its text. The preview's two
//  fields together are as wide as the preview pane, so they begin at its
//  left edge; with the preview hidden they keep a fixed width.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::Layout (const RECT & band)
{
    bool   preview = m_context.preview.IsShown() && (m_context.preview.GetRect().right > m_context.preview.GetRect().left);
    RECT   sash    = m_context.layout.GetPreviewSplitter()->GetSashRect();
    int    seam    = (int) (DxuiSplitter::GetSeam (sash.left, sash.right, m_context.scaler) + DxuiSplitter::GetLinePx (m_context.scaler));
    bool   hasZoom = WantsZoom();
    int    zoomDip = hasZoom ? kStatusZoomDip : 0;
    int    zoomPx  = m_context.scaler.ToPx (zoomDip);
    int    detail  = preview ? (std::max) ((int) band.right - seam - zoomPx, 0) : m_context.scaler.ToPx (kStatusDetailDip);
    bool   job     = m_context.app.links != nullptr && !m_context.app.links->GetPendingJobs().empty();
    RECT   zoom    = {};



    m_band    = band;
    m_widened = job;
    m_hasZoom = hasZoom;

    if (job)
    {
        detail = (std::max) (detail, (int) (band.right - band.left) / kJobShareDivisor);
    }

    //  The detail field starts on the splitter's visible line: the lighter of
    //  the two it draws in the middle of its sash, since the darker one is the
    //  color of the panes beside it. The two dividers then meet.
    m_status->SetFields ({ { L"", 0, false, -1, true },
                           { L"", 0, false, -1, true },
                           { L"", 0, false, -1, true },
                           { L"", 0, true },
                           { L"", 0, false, -1, true },
                           { L"", 0, false, detail },
                           { L"", zoomDip, false, -1, false, true } });
    m_status->Layout (band, m_context.scaler);

    zoom = m_status->GetFieldRect (kStatusZoom);
    m_zoom->SetVisible (hasZoom && m_status->IsVisible());
    m_zoom->PlaceInRow ({ zoom.left, band.top, zoom.right - m_context.scaler.ToPx (kStatusZoomPadDip), band.bottom }, RECT {}, m_context.scaler);

    Fill();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar::UpdateTip
//
//  The free space of a disk image has a tip with the disk it counts, and a
//  CassoLink job's progress cut short has its whole text.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerStatusBar::UpdateTip (const DxuiMouseEvent & ev, POINT point)
{
    const std::wstring &  tip      = m_context.browser.GetStatus().freeSpaceTip;
    RECT                  anchor   = m_status->GetFieldRect (kStatusFree);
    RECT                  activity = m_status->GetFieldRect (kStatusFill);
    RECT                  detail   = m_status->GetFieldRect (kStatusDetail);



    //  The CassoLink line's tip has the latest entries of the log.
    if (ev.kind == DxuiMouseEventKind::Move && ExplorerLayout::Contains (activity, point) && !m_context.cassoLinkManager.GetLatestActivity().empty())
    {
        m_activityTip = m_context.cassoLinkManager.FormatActivity (kActivityTipLines) + L"\nClick for the whole log.";
        m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::Status, activity, m_activityTip.c_str(), kActivityTipWidthDip);
        return;
    }

    //  A job's progress cut short is shown whole.
    if (ev.kind == DxuiMouseEventKind::Move && ExplorerLayout::Contains (detail, point) && m_status->IsElided (kStatusDetail))
    {
        m_detailTip = m_status->GetField (kStatusDetail).text;
        m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::Status, detail, m_detailTip.c_str(), kActivityTipWidthDip);
        return;
    }

    if (ev.kind != DxuiMouseEventKind::Move || tip.empty() || !ExplorerLayout::Contains (anchor, point))
    {
        m_context.tips.HideHoverTip (ExplorerTips::TipOwner::Status);
        return;
    }

    m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::Status, anchor, tip.c_str());
}
