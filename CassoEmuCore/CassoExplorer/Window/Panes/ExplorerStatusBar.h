#pragma once

#include "Pch.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerStatusBar
//
//  The status bar: the item count and selection, the CassoLink line, free
//  space, the preview's detail and its zoom, the fields laid out to the
//  preview's edge, and their tips and clicks.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerStatusBar
{
public:
    explicit ExplorerStatusBar (ExplorerContext & context);

    //  The fields, left to right: Explorer's item count and selection, and
    //  the count of disk images waiting to be booted for a thumbnail, flowing
    //  from the left; the space between; then free space, the preview's
    //  detail and its zoom.
    static constexpr size_t  kStatusCount      = 0;
    static constexpr size_t  kStatusSelected   = 1;
    static constexpr size_t  kStatusThumbnails = 2;
    static constexpr size_t  kStatusFill       = 3;
    static constexpr size_t  kStatusFree       = 4;
    static constexpr size_t  kStatusDetail     = 5;
    static constexpr size_t  kStatusZoom       = 6;

    //  Field widths: free space, and the preview's detail and zoom when the
    //  preview is hidden and they cannot follow its edge.
    static constexpr int     kStatusBandDip    = 26;      // Explorer's status bar, measured at 150%
    static constexpr int     kStatusDetailDip  = 280;
    static constexpr int     kStatusZoomPadDip = 6;
    static constexpr int     kStatusZoomDip    = DxuiZoomControl::kWidthDip + 2 * kStatusZoomPadDip;

    //  While a CassoLink job runs, the detail field is at least this share of
    //  the band, for its progress line.
    static constexpr int     kJobShareDivisor = 2;

    //  The CassoLink line's tip: the latest entries of the activity log.
    static constexpr size_t  kActivityTipLines    = 10;
    static constexpr float   kActivityTipWidthDip = 720.0f;   // a log line, time and link and all, on one line

    void  Create        ();
    void  Configure     ();
    void  Layout        (const RECT & band);
    void  SetHidden     (bool hidden) { m_status->SetVisible (!hidden); m_zoom->SetVisible (!hidden && m_hasZoom); }
    bool  Tick          (int64_t nowMs);
    bool  IsZoomShown   () const { return m_zoom != nullptr && m_zoom->IsVisible() && m_zoom->IsPanelShown(); }
    bool  IsZoomVisible () const { return m_zoom != nullptr && m_zoom->IsVisible(); }
    bool  IsOverZoom    (POINT p) const { return IsZoomVisible() && m_zoom->IsOverControls (p); }
    RECT  GetZoomButton () const { return m_zoom->GetButtonRect(); }
    void  Fill          ();
    void  SetDetail     (const std::wstring & text);
    void  SetShimmer    (bool on);
    void  SetActivity   (const std::wstring & text) { m_status->SetText (kStatusFill, text); }
    void  UpdateTip     (const DxuiMouseEvent & ev, POINT point);

    //  The thumbnails field: Capturing thumbnails, the count waiting, and
    //  the name of the image being booted, or empty with none.
    static std::wstring  DescribeThumbnails (size_t queued, const std::wstring & current);

    //  A picker's count field: the count, then how many files the picker's
    //  scope left out. An empty Casso node's list has a line on where to
    //  browse from instead.
    static std::wstring  DescribePickerCount (const std::wstring & count, size_t listed, size_t scopedOut, bool isForDrive, bool isCassoList);

private:
    bool  HandleSummaryClick  (const DxuiMouseEvent & ev);
    bool  HandleActivityClick (const DxuiMouseEvent & ev);
    bool  WantsZoom           () const;

    ExplorerContext  & m_context;
    DxuiStatusBar    * m_status  = nullptr;
    DxuiZoomControl  * m_zoom    = nullptr;

    //  The text of the CassoLink line's tip, for as long as the tip is up.
    std::wstring           m_activityTip;
    std::wstring           m_detailTip;

    //  The band at the last layout, and whether the detail field was widened
    //  then for a CassoLink job's progress.
    RECT                   m_band    = {};
    bool                   m_widened = false;
    bool                   m_hasZoom = false;   // whether the last layout had room for the zoom
};