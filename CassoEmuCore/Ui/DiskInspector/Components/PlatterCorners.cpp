#include "Pch.h"

#include "Ui/DiskInspector/Components/PlatterCorners.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/DiskInspector/Components/IInspectorComponentHost.h"
#include "Ui/DiskInspector/Components/InspectorMetrics.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"
#include "Ui/DiskInspector/FloatingGroup.h"
#include "Ui/DiskInspector/OverlayChip.h"
#include "Ui/DiskInspector/PlatterLegendView.h"
#include "Ui/DiskInspector/PlatterView.h"
#include "Ui/DiskInspector/TiltButton.h"
#include "Ui/DiskInspector/ZoomStops.h"





static constexpr int      s_kGroupDip       = 36;
static constexpr int      s_kPadDip         = 4;
static constexpr int      s_kGapDip         = 6;
static constexpr int      s_kSliderDip      = 120;
static constexpr int      s_kSliderMarginDip = 16;
static constexpr int      s_kInsetDip       = 4;
static constexpr int64_t  s_kLegendReopenMs = 300;
static constexpr int      s_kLegendWidthDip = 480;
static constexpr double   s_kRadiansPerDeg  = 0.017453292519943295;
static constexpr LPCWSTR  s_kpszGlyphLegend = L"\xE790";
static constexpr LPCWSTR  s_kpszTiltTip     = L"Tilt: click for flat or tilted, drag the slider or right-drag the disk to set the angle";





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::PlatterCorners
//
////////////////////////////////////////////////////////////////////////////////

PlatterCorners::PlatterCorners (InspectorSession & session, IInspectorComponentHost & host, PlatterView & platter) :
    m_session (session),
    m_host    (host),
    m_platter (platter)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::Create
//
//  The groups are created after the platter, so they are in front of it and
//  take the pointer first.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::Create()
{
    DxuiPanel &  parent = m_host.GetControlParent();



    m_legendGroup  = parent.CreateChild<FloatingGroup>();
    m_tiltGroup    = parent.CreateChild<FloatingGroup>();
    m_chipsGroup   = parent.CreateChild<FloatingGroup>();
    m_zoomControl  = parent.CreateChild<DxuiZoomControl>();

    m_legendButton = m_legendGroup->CreateChild<DxuiIconButton>();
    m_legend       = parent.CreateChild<PlatterLegendView> (m_session.context);
    m_tilt         = m_tiltGroup->CreateChild<TiltButton>();
    m_tiltSlider   = m_tiltGroup->CreateChild<DxuiSlider>();
    m_issuesChip   = m_chipsGroup->CreateChild<OverlayChip> (L"Show issues");
    m_filesChip    = m_chipsGroup->CreateChild<OverlayChip> (L"Files");
    m_readsChip    = m_chipsGroup->CreateChild<OverlayChip> (L"Reads");
    m_writesChip   = m_chipsGroup->CreateChild<OverlayChip> (L"Writes");
    m_scansChip    = m_chipsGroup->CreateChild<OverlayChip> (L"Scans");
    m_alignChip    = m_chipsGroup->CreateChild<OverlayChip> (L"Track alignment");
    m_diffsChip    = m_chipsGroup->CreateChild<OverlayChip> (L"Differences");

    m_legend->SetVisible (false);

    m_legendButton->SetGlyph          (s_kpszGlyphLegend);
    m_legendButton->SetRound          (true);
    m_legendButton->SetAccessibleName (L"Legend");
    m_legendButton->SetOnClick ([this] ()
                                {
                                    if (m_isLegendPinned)
                                    {
                                        HideLegend();
                                    }
                                    else if (static_cast<int64_t> (GetTickCount64()) - m_legendClosedMs > s_kLegendReopenMs)
                                    {
                                        ShowLegend (true);
                                    }
                                });

    m_tilt->SetOnClick  ([this] () { ToggleTilt(); });
    m_tilt->SetIsTilted ([this] () { return m_session.GetActiveModel().IsTilted(); });

    m_tiltSlider->SetVertical   (true);
    m_tiltSlider->SetRange      (0.0f, static_cast<float> (InspectorViewModel::kMaxTilt / s_kRadiansPerDeg));
    m_tiltSlider->SetStep       (1.0f);
    m_tiltSlider->SetShowValue  (false);
    m_tiltSlider->SetShowTicks  (false);
    m_tiltSlider->SetVisible    (false);
    m_tiltSlider->SetOnChange   ([this] (float degrees)
    {
        m_session.GetActiveModel().SetTilt (degrees * s_kRadiansPerDeg);

        if (!m_tiltSlider->IsDragging())
        {
            m_session.GetActiveModel().RefitSelection();
        }
    });
    m_tiltSlider->SetOnDragEnd  ([this] () { m_session.GetActiveModel().RefitSelection(); });

    m_issuesChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Issues,     isOn); });
    m_filesChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Files,       isOn); });
    m_readsChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Reads,       isOn); });
    m_writesChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Writes,     isOn); });
    m_scansChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Scans,       isOn); });
    m_alignChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Alignment,   isOn); });
    m_diffsChip->SetOnChange ([this] (bool isOn) { SetOverlay (PlatterOverlay::Differences, isOn); });

    m_zoomControl->SetOnZoom ([this] (double zoom) { GetPlatter().ZoomAboutCenter (zoom / std::max (m_session.GetActiveModel().GetZoom(), 1.0)); });
    m_zoomControl->SetOnStep ([this] (double zoom, int steps) { return ZoomStops::Step (GetPlatter().GetZoomStops(), zoom, steps); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetChipsWidthPx
//
//  The overlay group's width with every chip offered now.
//
////////////////////////////////////////////////////////////////////////////////

int PlatterCorners::GetChipsWidthPx (const DxuiDpiScaler & scaler) const
{
    IDxuiTextRenderer  * text  = m_host.GetTextRenderer();
    int                  width = 2 * scaler.ToPx (s_kPadDip);
    int                  count = 0;



    for (const OverlayChip * chip : { m_issuesChip, m_filesChip, m_readsChip, m_writesChip, m_scansChip, m_alignChip, m_diffsChip })
    {
        if (chip->IsVisible() && text != nullptr)
        {
            width += chip->GetWidthPx (*text, scaler);
            count++;
        }
    }

    return width + std::max (0, count - 1) * scaler.ToPx (s_kGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetPlatter
//
////////////////////////////////////////////////////////////////////////////////

PlatterView & PlatterCorners::GetPlatter() const
{
    return (m_session.GetActivePlatter() != nullptr) ? *m_session.GetActivePlatter() : m_platter;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetZoomWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int PlatterCorners::GetZoomWidthPx (const DxuiDpiScaler & scaler) const
{
    return scaler.ToPx (DxuiZoomControl::kWidthDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetMinWidthPx
//
//  The platter column's least width: the bottom groups side by side, so the
//  overlay chips never run under the tilt button or the zoom group.
//
////////////////////////////////////////////////////////////////////////////////

int PlatterCorners::GetMinWidthPx (const DxuiDpiScaler & scaler) const
{
    return GetChipsWidthPx (scaler) + GetZoomWidthPx (scaler) + 2 * scaler.ToPx (s_kGroupDip) + 5 * scaler.ToPx (s_kInsetDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetBottomBandPx
//
////////////////////////////////////////////////////////////////////////////////

int PlatterCorners::GetBottomBandPx (const DxuiDpiScaler & scaler) const
{
    return scaler.ToPx (s_kGroupDip) + 2 * scaler.ToPx (s_kInsetDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::Layout
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::Layout (const RECT & area, const DxuiDpiScaler & scaler)
{
    m_areaPx = area;
    m_scaler = scaler;
    Place();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::Place
//
//  Each group inset in its corner of the platter column. The tilt group
//  grows downward to take the slider while the slider is out. The slider's
//  ends are inset by the largest puck, so at either end of its travel the puck
//  stays s_kPadDip from the group's edge and from the tilt button.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::Place()
{
    int                  inset  = m_scaler.ToPx (s_kInsetDip);
    int                  group  = m_scaler.ToPx (s_kGroupDip);
    int                  pad    = m_scaler.ToPx (s_kPadDip);
    int                  gap    = m_scaler.ToPx (s_kGapDip);
    int                  slider = m_isSliderOut ? m_scaler.ToPx (s_kSliderDip) : 0;
    int                  puck   = m_scaler.ToPx (DxuiSlider::kTrackInsetDip);
    int                  left   = m_areaPx.left + inset;
    int                  right  = m_areaPx.right - inset;
    int                  bottom = m_areaPx.bottom - inset;
    int                  chipsW = GetChipsWidthPx (m_scaler);
    int                  x      = 0;
    int                  w      = 0;
    IDxuiTextRenderer  * text   = m_host.GetTextRenderer();



    //  Along the bottom: the legend, the overlay chips, then at the right the
    //  tilt button, whose slider opens upward, and the zoom group.
    m_legendGroup->Layout  ({ left, bottom - group, left + group, bottom }, m_scaler);
    m_legendButton->Layout ({ left + pad, bottom - group + pad, left + group - pad, bottom - pad }, m_scaler);
    left += group + inset;

    x = right - GetZoomWidthPx (m_scaler) - inset - group;
    m_tiltGroup->Layout  ({ x, bottom - group - slider, x + group, bottom }, m_scaler);
    m_tilt->Layout       ({ x + pad, bottom - group + pad, x + group - pad, bottom - pad }, m_scaler);
    m_tiltSlider->Layout ({ x + pad, bottom - group - slider + pad + puck, x + group - pad, bottom - group - puck }, m_scaler);

    m_chipsGroup->Layout ({ left, bottom - group, left + chipsW, bottom }, m_scaler);
    x = left + pad;

    for (OverlayChip * chip : { m_issuesChip, m_filesChip, m_readsChip, m_writesChip, m_scansChip, m_alignChip, m_diffsChip })
    {
        w = (chip->IsVisible() && text != nullptr) ? chip->GetWidthPx (*text, m_scaler) : 0;
        chip->Layout ({ x, bottom - group + pad, x + w, bottom - pad }, m_scaler);
        x += (w > 0) ? w + gap : 0;
    }

    m_zoomControl->PlaceInRow ({ right - GetZoomWidthPx (m_scaler), bottom - group, right, bottom }, m_areaPx, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::Update
//
//  The groups are hidden with no disk; the chips match their overlays, so a
//  View menu change appears on them; and the slider is out while the tilt
//  button or the slider is under the pointer or has the focus. A legend open
//  across a change of zoom opens again at the new size.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::Update()
{
    bool            isShown      = m_session.context.hasDisk && !m_session.is35;
    bool            isReads      = isShown && m_session.host->GetDriveCount() > 0 && m_session.IsWindowDiskA();
    bool            isDiffs      = isShown && m_session.comparison.IsComparing();
    bool            isFiles      = isShown && m_session.GetFileMap() != nullptr && m_session.GetFileMap()->notMapped == NotMappedReason::None;
    bool            isIssues     = isShown && GetPlatter().HasIssues();
    bool            isRelayout   = isReads != m_readsChip->IsVisible() || isDiffs != m_diffsChip->IsVisible() || isFiles != m_filesChip->IsVisible() ||
                                   isIssues != m_issuesChip->IsVisible();
    bool            isSliderOut  = isShown && IsSliderWanted();
    vector<double>  stops        = GetPlatter().GetZoomStops();



    for (FloatingGroup * group : { m_legendGroup, m_tiltGroup, m_chipsGroup })
    {
        group->SetVisible (isShown);
    }

    m_filesChip->SetVisible (isFiles);
    m_readsChip->SetVisible (isReads);
    m_writesChip->SetVisible (isReads);
    m_scansChip->SetVisible  (isReads);
    m_diffsChip->SetVisible (isDiffs);
    m_issuesChip->SetVisible (isIssues);
    m_issuesChip->SetOn (m_session.context.isIssuesOverlay);
    m_filesChip->SetOn (m_session.context.isFilesOverlay);
    m_readsChip->SetOn (m_session.context.isReadsOverlay);
    m_writesChip->SetOn (m_session.context.isWritesOverlay);
    m_scansChip->SetOn  (m_session.context.isScansOverlay);
    m_alignChip->SetOn (m_isAlignment);
    m_diffsChip->SetOn (m_session.context.isDiffsOverlay);

    //  Each disk opens with its issues shown. After that, the overlay is on
    //  or off as the user sets it until the next disk.
    if (!m_isIssuesDefaulted && m_session.context.hasDisk)
    {
        m_isIssuesDefaulted = true;
        SetOverlay (PlatterOverlay::Issues, true);
    }

    //  Each disk opens zoomed to its issues, once all its tracks are analyzed.
    const auto &  tracks     = m_session.analysis.tracks;
    bool          isAnalyzed = !tracks.empty() && std::all_of (tracks.begin(), tracks.end(), [] (const auto & t) { return t != nullptr; }) &&
                               (m_session.scheduler == nullptr || !m_session.scheduler->HasPending());

    if (!m_isIssuesFitted && m_session.context.hasDisk && isAnalyzed)
    {
        m_isIssuesFitted = true;
        m_platter.FitIssues();
    }

    //  A disk with a recognized file system opens on the Files overlay. After
    //  that, Files is on or off as the user sets it until the next disk.
    if (!m_isFilesDefaulted && m_session.GetFileMap() != nullptr && m_session.GetFileMap()->notMapped == NotMappedReason::None)
    {
        m_isFilesDefaulted = true;
        SetOverlay (PlatterOverlay::Files, true);
    }

    m_zoomControl->SetVisible (isShown);
    m_zoomControl->SetRange   (1.0, stops.empty() ? 1.0 : std::max (stops.back(), 1.0), true);

    isRelayout = m_zoomControl->Follow (m_host.GetOwnerHwnd(), m_session.GetActiveModel().GetZoom(), (int64_t) GetTickCount64()) || isRelayout;

    if (!m_tiltSlider->IsDragging())
    {
        m_tiltSlider->SetValue (static_cast<float> (m_session.GetActiveModel().GetTilt() / s_kRadiansPerDeg));
    }

    //  The tilt last set, for the tilt button and View > "Tilted". A drag passes
    //  through tilts on its way, so only where it ends counts.
    if (m_session.GetActiveModel().IsTilted() && !m_tiltSlider->IsDragging() && !GetPlatter().IsDragging())
    {
        m_lastTilt = m_session.GetActiveModel().GetTilt();
    }

    if (isSliderOut != m_isSliderOut)
    {
        m_isSliderOut = isSliderOut;
        m_tiltSlider->SetVisible (isSliderOut);
        isRelayout = true;
    }

    if (isRelayout && m_scaler.GetDpi() != 0)
    {
        Place();
    }

    if (m_legendPopup != nullptr && m_legendDpi != m_session.scaler.GetDpi())
    {
        ShowLegend (m_isLegendPinned);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::IsSliderWanted
//
//  The slider comes out with the tilt button under the pointer or focused,
//  and stays out while the pointer is over the tilt group or within
//  s_kSliderMarginDip of it, from where the cursor is, not from the last
//  mouse event: a tooltip popping up under the pointer ends the window's
//  hover, which would otherwise hide the slider mid-use.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterCorners::IsSliderWanted() const
{
    RECT   area   = m_tiltGroup->GetBounds();
    POINT  cursor = {};
    bool   isNear = false;
    int    margin = m_scaler.ToPx (s_kSliderMarginDip);



    if (m_isSliderOut && m_host.GetOwnerHwnd() != nullptr && GetCursorPos (&cursor) && ScreenToClient (m_host.GetOwnerHwnd(), &cursor))
    {
        InflateRect (&area, margin, margin);
        isNear = PtInRect (&area, cursor) != FALSE;
    }

    return m_tilt->IsHovered() || m_tilt->IsFocused() || m_tiltSlider->IsFocused() || m_tiltSlider->IsDragging() || isNear;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::Contains
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterCorners::Contains (POINT pointPx) const
{
    bool  isIn = false;



    for (const FloatingGroup * group : { m_legendGroup, m_tiltGroup, m_chipsGroup })
    {
        isIn = isIn || (group != nullptr && group->Contains (pointPx));
    }

    return isIn || (m_zoomControl != nullptr && m_zoomControl->IsVisible() && m_zoomControl->IsOverControls (pointPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::OnMouse
//
//  The groups take the pointer as the window's children; here the legend
//  previews under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterCorners::OnMouse (const DxuiMouseEvent & ev)
{
    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
    {
        TrackLegendHover (ev.kind == DxuiMouseEventKind::Leave ? POINT { SHRT_MIN, SHRT_MIN } : ev.positionDip);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetTip
//
//  Each control's tip, and for one that can be unavailable, why it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PlatterCorners::GetTip (POINT pointPx, RECT & outAnchorPx) const
{
    struct ControlTip
    {
        const IDxuiControl  * control;
        LPCWSTR               text;
        LPCWSTR               whyUnavailable;
    };

    const ControlTip  tips[] =
    {
        { m_legendButton, L"Legend: what the platter's colors and patterns mean",                     nullptr },
        { m_tilt,         s_kpszTiltTip,                                                               nullptr },
        { m_tiltSlider,   L"Tilt angle",                                                               nullptr },
        { m_issuesChip,   L"Highlight issues on the disk",                                              nullptr },
        { m_filesChip,    L"Color each sector's data field by its role in the file map",               nullptr },
        { m_readsChip,    L"Shade each sector by how many times the guest read its data since the disk was inserted",           nullptr },
        { m_writesChip,   L"Shade each sector by how many times the guest wrote it since the disk was inserted",                nullptr },
        { m_scansChip,    L"Shade each sector by how many times the guest read its address field while searching for a sector", nullptr },
        { m_alignChip,    L"Mark where sector 0 and the longest sync start on each track",             nullptr },
        { m_diffsChip,    L"Mark the quarter tracks that differ",                                      nullptr },
    };


    std::wstring  tip;



    for (const ControlTip & entry : tips)
    {
        RECT  bounds = entry.control->GetBounds();

        if (tip.empty() && entry.control->IsVisible() && entry.control->GetParent() != nullptr && entry.control->GetParent()->IsVisible() &&
            PtInRect (&bounds, pointPx))
        {
            tip         = (entry.control->IsEnabled() || entry.whyUnavailable == nullptr) ? entry.text : entry.whyUnavailable;
            outAnchorPx = bounds;
        }
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::IsOverlayOn
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterCorners::IsOverlayOn (PlatterOverlay overlay) const
{
    bool  isOn = false;



    switch (overlay)
    {
        case PlatterOverlay::Issues:      isOn = m_session.context.isIssuesOverlay; break;
        case PlatterOverlay::Files:       isOn = m_session.context.isFilesOverlay; break;
        case PlatterOverlay::Reads:       isOn = m_session.context.isReadsOverlay; break;
        case PlatterOverlay::Writes:      isOn = m_session.context.isWritesOverlay; break;
        case PlatterOverlay::Scans:       isOn = m_session.context.isScansOverlay;  break;
        case PlatterOverlay::Alignment:   isOn = m_isAlignment;                    break;
        case PlatterOverlay::Differences: isOn = m_session.context.isDiffsOverlay; break;
    }

    return isOn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::SetOverlay
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::SetOverlay (PlatterOverlay overlay, bool isOn)
{
    switch (overlay)
    {
        case PlatterOverlay::Issues:      m_session.context.isIssuesOverlay = isOn; m_issuesChip->SetOn (isOn); break;
        case PlatterOverlay::Files:       m_session.context.isFilesOverlay = isOn; m_filesChip->SetOn (isOn); break;
        case PlatterOverlay::Reads:       m_session.context.isReadsOverlay = isOn; m_readsChip->SetOn (isOn); break;
        case PlatterOverlay::Writes:      m_session.context.isWritesOverlay = isOn; m_writesChip->SetOn (isOn); break;
        case PlatterOverlay::Scans:       m_session.context.isScansOverlay  = isOn; m_scansChip->SetOn  (isOn); break;
        case PlatterOverlay::Alignment:   m_isAlignment = isOn; m_platter.SetAlignmentShown (isOn); if (m_session.views.platterB != nullptr) { m_session.views.platterB->SetAlignmentShown (isOn); } m_alignChip->SetOn (isOn); break;
        case PlatterOverlay::Differences: m_session.context.isDiffsOverlay = isOn; m_diffsChip->SetOn (isOn); break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::ToggleTilt
//
//  Flat to the last tilt, and any tilt to flat (FR-151).
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::ToggleTilt()
{
    m_session.GetActiveModel().SetTilt (m_session.GetActiveModel().IsTilted() ? 0.0 : m_lastTilt);
    m_session.GetActiveModel().RefitSelection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::ShowLegend
//
//  The legend in a popup below the "Legend" button (FR-030). A preview on
//  hover lets the pointer through and closes when the pointer moves off the
//  button; a pinned one, after a click, stays until the next click outside
//  it. The legend is drawn at the window's zoom, so its size is scaled to match.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::ShowLegend (bool isPinned)
{
    HRESULT                    hr       = S_OK;
    DxuiHwndSource           * host     = m_host.GetPopupHost();
    DxuiPopupHost::ShowParams  params;
    RECT                       button   = m_legendButton->GetBounds();
    POINT                      topLeft  = { button.left,  button.top };
    POINT                      botRight = { button.right, button.bottom };
    int                        width    = (m_host.GetTextRenderer() != nullptr) ? PlatterLegendView::GetWidthDip (*m_host.GetTextRenderer(), m_session.context) : s_kLegendWidthDip;
    double                     zoom     = static_cast<double> (m_session.scaler.GetDpi()) / std::max (m_session.hostScaler.GetDpi(), 1u);



    HideLegend();
    BAIL_OUT_IF (host == nullptr, S_OK);

    m_legendPopup = host->AcquirePopup();
    BAIL_OUT_IF (m_legendPopup == nullptr, S_OK);

    ClientToScreen (m_host.GetOwnerHwnd(), &topLeft);
    ClientToScreen (m_host.GetOwnerHwnd(), &botRight);

    params.ownerHwnd        = m_host.GetOwnerHwnd();
    params.anchorRectScreen = { topLeft.x, topLeft.y, botRight.x, botRight.y };
    params.placement        = DxuiPopupPlacement::Above;
    params.flipIfOffscreen  = true;
    params.dismiss          = isPinned ? DxuiPopupDismiss::OnClickOutside : DxuiPopupDismiss::Manual;
    params.input            = isPinned ? DxuiPopupInput::Interactive : DxuiPopupInput::PassThrough;
    params.sizeDip          = { static_cast<LONG> (std::ceil (width * zoom)), static_cast<LONG> (std::ceil (m_legend->GetHeightDip() * zoom)) };
    params.backgroundArgb   = m_session.theme->BackgroundElevated();
    params.renderContent    = [this, width] (IDxuiPainter & painter, IDxuiTextRenderer & text)
                              {
                                  m_legend->Layout ({ 0, 0, m_session.scaler.ToPx (width), m_session.scaler.ToPx (m_legend->GetHeightDip()) }, m_session.scaler);
                                  m_legend->Paint  (painter, text, *m_session.theme);
                              };
    params.onClosed         = [this] ()
                              {
                                  m_legendPopup    = nullptr;
                                  m_isLegendPinned = false;
                                  m_legendClosedMs = static_cast<int64_t> (GetTickCount64());
                              };

    hr = m_legendPopup->Show (std::move (params));
    CHRF (hr, host->ReleasePopup (m_legendPopup); m_legendPopup = nullptr);

    m_isLegendPinned = isPinned;
    m_legendDpi      = m_session.scaler.GetDpi();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::HideLegend
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::HideLegend()
{
    DxuiPopupHost  * popup = m_legendPopup;



    m_legendPopup    = nullptr;
    m_isLegendPinned = false;

    if (popup != nullptr && m_host.GetPopupHost() != nullptr)
    {
        m_host.GetPopupHost()->ReleasePopup (popup);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::TrackLegendHover
//
//  The pointer over the "Legend" button previews the legend. Moving off the
//  button closes the preview; a pinned legend stays open.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::TrackLegendHover (POINT pointPx)
{
    RECT  button = m_legendButton->GetBounds();
    bool  isOver = m_legendGroup->IsVisible() && PtInRect (&button, pointPx);



    if (isOver && m_legendPopup == nullptr)
    {
        ShowLegend (false);
    }
    else if (!isOver && m_legendPopup != nullptr && !m_isLegendPinned)
    {
        HideLegend();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::OnDiskStarted
//
//  Each new disk turns Files on again once its file system is recognized.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::OnDiskStarted (const DiskChange & change)
{
    if (change.hasDisk)
    {
        m_isFilesDefaulted  = false;
        m_isIssuesDefaulted = false;
        m_isIssuesFitted    = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::GetPrefs
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::GetPrefs (DiskInspectorPrefs & inOut) const
{
    inOut.isAlignment = m_isAlignment;
    inOut.isFiles     = m_session.context.isFilesOverlay;
    inOut.isReads     = m_session.context.isReadsOverlay;
    inOut.isWrites    = m_session.context.isWritesOverlay;
    inOut.isScans     = m_session.context.isScansOverlay;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterCorners::ApplyPrefs
//
//  A disk with a recognized file system turns Files on regardless of the
//  saved choice.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterCorners::ApplyPrefs (const DiskInspectorPrefs & prefs)
{
    m_isFilesDefaulted = false;

    SetOverlay (PlatterOverlay::Files,     prefs.isFiles);
    SetOverlay (PlatterOverlay::Reads,     prefs.isReads);
    SetOverlay (PlatterOverlay::Writes,    prefs.isWrites);
    SetOverlay (PlatterOverlay::Scans,     prefs.isScans);
    SetOverlay (PlatterOverlay::Alignment, prefs.isAlignment);
}
