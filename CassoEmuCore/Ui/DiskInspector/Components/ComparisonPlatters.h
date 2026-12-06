#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Components/IInspectorComponent.h"
#include "Ui/DiskInspector/InspectorViewModel.h"
#include "Ui/DiskInspector/PlatterRingFeed.h"
#include "Ui/DiskInspector/PlatterView.h"

class IInspectorComponentHost;
class InspectorSession;





////////////////////////////////////////////////////////////////////////////////
//
//  SmallPlatterView
//
//  A compared image's platter in a corner of the platter column: the whole
//  disk at fit, with no selection drawn, and no zoom, pan or tooltip.
//  ComparisonPlatters takes the presses on it.
//
////////////////////////////////////////////////////////////////////////////////

class SmallPlatterView : public PlatterView
{
public:
    explicit SmallPlatterView (InspectorViewContext & context);

    bool  OnMouse    (const DxuiMouseEvent & ev) override { (void) ev; return false; }
    bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const override;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters
//
//  While comparing, a small platter of each image in the platter column's
//  top corners, the first image's at the left, each labeled with its file
//  name, and the main platter showing the active image. The active image's
//  small platter has a glow; a click on the other's grows the main platter
//  from it as the main platter changes to that image. The second image's
//  main platter draws from its view context, so a click on it selects on
//  its side and the first image's views follow it.
//
////////////////////////////////////////////////////////////////////////////////

class ComparisonPlatters : public IInspectorComponent
{
public:
    static constexpr int  kGrowMs = 260;   // the main platter's growth from a small platter

    ComparisonPlatters (InspectorSession & session, IInspectorComponentHost & host);

    void  Create      () override;
    void  Update      () override;
    void  Tick        (int64_t nowMs) override;
    bool  IsAnimating () const override;
    bool  OnMouse     (const DxuiMouseEvent & ev) override;
    void  PaintOver   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    //  The main platter's place and the column the small platters go in.
    void  Layout (const RECT & platterPx, const RECT & columnPx, const DxuiDpiScaler & scaler);

    //  Makes an image the active disk, which the main platter draws, 0 for
    //  the first.
    void  Activate (int side);

    //  Whether a point is on a small platter or its label.
    bool  Contains (POINT pointPx) const;

    //  The small platters' and their labels' rectangles while they are shown.
    vector<RECT>  GetCovers () const;

private:
    static constexpr float  s_kSmallShare  = 0.13f;   // a small platter's side, of the column's width
    static constexpr int    s_kSmallMinDip = 52;
    static constexpr int    s_kSmallMaxDip = 100;
    static constexpr int    s_kInsetDip    = 8;
    static constexpr int    s_kLabelDip    = 18;
    static constexpr float  s_kGlowDip     = 6.0f;

    void  SyncSmall      (int side);
    void  PlaceMain      ();
    RECT  GetSmallRect   (int side) const;
    RECT  GetLabelRect   (int side) const;
    void  PaintGlow      (IDxuiTextRenderer & text, const RECT & rect, uint32_t argb, bool isStrong) const;


    InspectorSession            & m_session;
    IInspectorComponentHost     & m_host;
    SmallPlatterView            * m_small[2]      = {};
    InspectorViewContext          m_smallContext[2];
    InspectorViewModel            m_smallModel[2];
    uint64_t                      m_smallMedia[2] = {};
    PlatterRingFeed::Cache        m_cache[2];
    PlatterRingFeed::Sent         m_smallSent[2];
    PlatterRingFeed::Sent         m_mainSentB;
    uint64_t                      m_mainMediaB    = 0;
    DxuiDpiScaler                 m_scaler;
    RECT                          m_platterPx     = {};
    RECT                          m_columnPx      = {};
    int64_t                       m_growStartMs   = 0;
    int                           m_growFrom      = -1;   // the small platter the main platter grows from
    bool                          m_isShown       = false;
    int                           m_hotSide       = -1;   // the small platter under the pointer
};
