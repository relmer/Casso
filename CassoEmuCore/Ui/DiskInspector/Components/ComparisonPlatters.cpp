#include "Pch.h"

#include "Ui/DiskInspector/Components/ComparisonPlatters.h"
#include "Ui/DiskInspector/Components/IInspectorComponentHost.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"
#include "Ui/DiskInspector/InspectorMarquee.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SmallPlatterView::SmallPlatterView
//
////////////////////////////////////////////////////////////////////////////////

SmallPlatterView::SmallPlatterView (InspectorViewContext & context) :
    PlatterView (context)
{
    SetSelectionShown (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SmallPlatterView::GetTooltip
//
////////////////////////////////////////////////////////////////////////////////

bool SmallPlatterView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    (void) pointPx;
    (void) outText;
    (void) outAnchorPx;

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::ComparisonPlatters
//
////////////////////////////////////////////////////////////////////////////////

ComparisonPlatters::ComparisonPlatters (InspectorSession & session, IInspectorComponentHost & host) :
    m_session (session),
    m_host    (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::Create
//
//  The second image's main platter selects on the second image's side, and
//  the window acts on the selection as it does on the first image's.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::Create()
{
    DxuiPanel &  parent = m_host.GetControlParent();



    m_session.views.platterB = parent.CreateChild<PlatterView> (m_session.contextB);
    m_session.views.platterB->SetVisible (false);
    m_session.contextB.onSelectionChanged = [this] () { m_host.OnSelection(); };
    m_session.activateDisk                = [this] (int side) { Activate (side); };

    for (int side = 0; side < 2; side++)
    {
        m_smallContext[side].model = &m_smallModel[side];
        m_small[side]              = parent.CreateChild<SmallPlatterView> (m_smallContext[side]);
        m_small[side]->SetVisible (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::Activate
//
//  The image switched to takes the other's tilt, zoom and pan. Both platters
//  turn together, so the same view shows the same place on each disk.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::Activate (int side)
{
    if (!m_session.comparison.IsComparing() || side == m_session.activeDisk || side < 0 || side > 1)
    {
        return;
    }

    InspectorViewModel &        from      = m_session.GetActiveModel();
    InspectorViewModel &        to        = (side == 1) ? m_session.modelB : m_session.model;
    SelectionHistory &          history   = m_session.model.GetHistory();
    const InspectorSelection *  current   = history.GetCurrent();



    //  The platter's view before the switch is saved in the history's current
    //  selection.
    if (!m_session.isSteppingHistory && current != nullptr && current->activeDisk == m_session.activeDisk)
    {
        history.SetCurrentView (from.GetZoom(), from.GetPan().x, from.GetPan().y);
    }

    to.SetTilt (from.GetTilt());
    to.SetView (from.GetView());

    m_session.activeDisk = side;
    m_growFrom           = side;
    m_growStartMs        = static_cast<int64_t> (GetTickCount64());

    PlaceMain();
    m_host.OnSelection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::Update
//
//  The small platters are up only while comparing, each fed from its
//  image's analysis, as is the second image's main platter. When comparing
//  ends, the first image is the active disk again.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::Update()
{
    bool                  isShown = m_session.context.hasDisk && m_session.comparison.IsComparing() && m_session.comparison.GetB().copy != nullptr;
    const DiskAnalysis &  b       = m_session.comparison.GetB();



    if (!isShown && m_session.activeDisk != 0)
    {
        m_session.activeDisk = 0;
        m_growFrom           = -1;
    }

    if (isShown != m_isShown)
    {
        m_isShown = isShown;
        PlaceMain();
    }

    for (int side = 0; side < 2; side++)
    {
        m_small[side]->SetVisible (isShown);

        if (isShown)
        {
            SyncSmall (side);
        }
    }

    if (isShown)
    {
        if (m_mainMediaB != b.mediaId)
        {
            m_mainMediaB = b.mediaId;
            PlatterRingFeed::Reset (m_mainSentB);
        }

        PlatterRingFeed::Feed (b, m_cache[1], m_session.views.platterB->GetRenderer(), m_mainSentB);
    }

    m_session.views.platter->SetVisible  (!isShown || m_session.activeDisk == 0 || (m_growFrom >= 0 && m_growFrom != 0));
    m_session.views.platterB->SetVisible (isShown && (m_session.activeDisk == 1 || (m_growFrom >= 0 && m_growFrom != 1)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::SyncSmall
//
//  A small platter's context follows its image's, without the selection,
//  the overlays or the comparison, so it draws the whole disk plainly.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::SyncSmall (int side)
{
    const DiskAnalysis &   analysis = (side == 0) ? m_session.analysis : m_session.comparison.GetB();
    InspectorViewContext & context  = m_smallContext[side];



    context.analysis     = &analysis;
    context.hasDisk      = analysis.copy != nullptr;
    context.palette      = m_session.context.palette;
    context.isTimingMode = m_session.context.isTimingMode;
    context.timingRange  = m_session.context.timingRange;

    if (m_smallMedia[side] != analysis.mediaId)
    {
        m_smallMedia[side] = analysis.mediaId;
        m_smallModel[side].SetDisk (analysis.mediaId);
        m_smallModel[side].SetAnalysis (&analysis);
        m_smallModel[side].ClearSelection();
        PlatterRingFeed::Reset (m_smallSent[side]);
    }

    PlatterRingFeed::Feed (analysis, m_cache[side], m_small[side]->GetRenderer(), m_smallSent[side]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::Tick
//
//  The main platter grows from the small platter clicked, and the second
//  image's view model flies to a selection as the first image's does.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::Tick (int64_t nowMs)
{
    if (m_growFrom >= 0)
    {
        if (nowMs - m_growStartMs >= kGrowMs)
        {
            m_growFrom = -1;
        }

        PlaceMain();
    }

    if (m_session.modelB.IsFlying())
    {
        m_session.modelB.StepFlight (InspectorMarquee::GetClockMs());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::IsAnimating
//
////////////////////////////////////////////////////////////////////////////////

bool ComparisonPlatters::IsAnimating() const
{
    return m_growFrom >= 0 || m_session.modelB.IsFlying();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::OnMouse
//
//  Ahead of the main platter, whose square takes in the corners: a press on
//  a small platter makes its image the active one, and the pointer over
//  one rings it.
//
////////////////////////////////////////////////////////////////////////////////

bool ComparisonPlatters::OnMouse (const DxuiMouseEvent & ev)
{
    int  side = -1;



    for (int s = 0; m_isShown && s < 2; s++)
    {
        RECT  square = GetSmallRect (s);

        side = (PtInRect (&square, ev.positionDip) != FALSE) ? s : side;
    }

    m_hotSide = (ev.kind == DxuiMouseEventKind::Leave) ? -1 : side;

    if (side >= 0 && ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        Activate (side);
    }

    return side >= 0 && (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Up || ev.kind == DxuiMouseEventKind::Wheel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::Layout
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::Layout (const RECT & platterPx, const RECT & columnPx, const DxuiDpiScaler & scaler)
{
    m_platterPx = platterPx;
    m_columnPx  = columnPx;
    m_scaler    = scaler;

    for (int side = 0; side < 2; side++)
    {
        m_small[side]->Layout (GetSmallRect (side), scaler);
    }

    PlaceMain();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::PlaceMain
//
//  While it grows, the active main platter is between the small platter's
//  square and the main platter's place, eased out so it slows near the end.
//  The platter switched from shrinks into its small platter's square at the
//  same time.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::PlaceMain()
{
    RECT    rect   = m_platterPx;
    RECT    shrink = m_platterPx;
    double  t      = 1.0;
    int     old    = (m_growFrom >= 0) ? 1 - m_growFrom : -1;



    if (m_growFrom >= 0)
    {
        RECT  from = GetSmallRect (m_growFrom);
        RECT  to   = GetSmallRect (old);

        t    = std::clamp (static_cast<double> (static_cast<int64_t> (GetTickCount64()) - m_growStartMs) / kGrowMs, 0.0, 1.0);
        t    = 1.0 - (1.0 - t) * (1.0 - t);
        rect = { static_cast<LONG> (from.left   + (m_platterPx.left   - from.left)   * t),
                 static_cast<LONG> (from.top    + (m_platterPx.top    - from.top)    * t),
                 static_cast<LONG> (from.right  + (m_platterPx.right  - from.right)  * t),
                 static_cast<LONG> (from.bottom + (m_platterPx.bottom - from.bottom) * t) };
        shrink = { static_cast<LONG> (m_platterPx.left   + (to.left   - m_platterPx.left)   * t),
                   static_cast<LONG> (m_platterPx.top    + (to.top    - m_platterPx.top)    * t),
                   static_cast<LONG> (m_platterPx.right  + (to.right  - m_platterPx.right)  * t),
                   static_cast<LONG> (m_platterPx.bottom + (to.bottom - m_platterPx.bottom) * t) };
    }

    m_session.views.platter->Layout  ((m_session.activeDisk == 0) ? rect : (old == 0) ? shrink : m_platterPx, m_scaler);
    m_session.views.platterB->Layout ((m_session.activeDisk == 1) ? rect : (old == 1) ? shrink : m_platterPx, m_scaler);

    if (m_isShown)
    {
        m_session.views.platter->SetVisible  (m_session.activeDisk == 0 || old == 0);
        m_session.views.platterB->SetVisible (m_session.activeDisk == 1 || old == 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::GetSmallRect
//
//  A square in the column's top corner, the first image's at the left and
//  the second's at the right, about an eighth of the column's width within
//  limits.
//
////////////////////////////////////////////////////////////////////////////////

RECT ComparisonPlatters::GetSmallRect (int side) const
{
    int  inset = m_scaler.ToPx (s_kInsetDip);
    int  size  = std::clamp (static_cast<int> ((m_columnPx.right - m_columnPx.left) * s_kSmallShare), m_scaler.ToPx (s_kSmallMinDip), m_scaler.ToPx (s_kSmallMaxDip));
    int  left  = (side == 0) ? m_columnPx.left + inset : m_columnPx.right - inset - size;



    return RECT { left, m_columnPx.top + inset, left + size, m_columnPx.top + inset + size };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::GetLabelRect
//
////////////////////////////////////////////////////////////////////////////////

RECT ComparisonPlatters::GetLabelRect (int side) const
{
    RECT  square = GetSmallRect (side);
    int   wide   = (m_columnPx.right - m_columnPx.left) / 2 - m_scaler.ToPx (s_kInsetDip);



    return (side == 0) ? RECT { square.left, square.bottom, square.left + wide, square.bottom + m_scaler.ToPx (s_kLabelDip) }
                       : RECT { square.right - wide, square.bottom, square.right, square.bottom + m_scaler.ToPx (s_kLabelDip) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::GetCovers
//
////////////////////////////////////////////////////////////////////////////////

vector<RECT> ComparisonPlatters::GetCovers() const
{
    vector<RECT>  covers;



    for (int side = 0; m_isShown && side < 2; side++)
    {
        covers.push_back (GetSmallRect (side));
        covers.push_back (GetLabelRect (side));
    }

    return covers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::Contains
//
////////////////////////////////////////////////////////////////////////////////

bool ComparisonPlatters::Contains (POINT pointPx) const
{
    bool  isIn = false;



    for (int side = 0; m_isShown && side < 2; side++)
    {
        RECT  square = GetSmallRect (side);
        RECT  label  = GetLabelRect (side);

        isIn = isIn || PtInRect (&square, pointPx) || PtInRect (&label, pointPx);
    }

    return isIn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::PaintOver
//
//  Each small platter's file name under it, at the column's edge, the
//  active image's in the accent with a glow around its disk, and a ring
//  around the other's while the pointer is on it.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::PaintOver (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT  hr = S_OK;



    for (int side = 0; m_isShown && side < 2; side++)
    {
        RECT  square   = GetSmallRect (side);
        RECT  label    = GetLabelRect (side);
        bool  isActive = side == m_session.activeDisk;

        if (isActive || side == m_hotSide)
        {
            PaintGlow (text, square, theme.Accent(), isActive);
        }

        hr = text.DrawString (m_session.context.GetSideName (side).c_str(), static_cast<float> (label.left), static_cast<float> (label.top),
                              static_cast<float> (label.right - label.left), static_cast<float> (label.bottom - label.top),
                              isActive ? theme.Accent() : theme.ForegroundMuted(), m_scaler.ToPxf (InspectorView::kSmallDip), DxuiTheme::kBodyFace,
                              (side == 0) ? DxuiTextHAlign::Left : DxuiTextHAlign::Right, DxuiTextVAlign::Center,
                              isActive ? DxuiFontWeight::SemiBold : DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonPlatters::PaintGlow
//
//  Rings that fade outward from the disk's edge; a single thin ring for the
//  hover.
//
////////////////////////////////////////////////////////////////////////////////

void ComparisonPlatters::PaintGlow (IDxuiTextRenderer & text, const RECT & rect, uint32_t argb, bool isStrong) const
{
    float  cx     = (rect.left + rect.right) / 2.0f;
    float  cy     = (rect.top + rect.bottom) / 2.0f;
    float  radius = (rect.right - rect.left) / 2.0f;
    float  glow   = m_scaler.ToPxf (s_kGlowDip);
    int    rings  = isStrong ? 6 : 1;



    for (int k = 0; k < rings; k++)
    {
        float     r     = radius + glow * k / std::max (rings, 1);
        uint32_t  alpha = static_cast<uint32_t> (isStrong ? 0xC0 * (rings - k) / rings : 0x90);

        HRESULT   hr    = text.DrawEllipse (cx, cy, r, r, std::max (1.0f, m_scaler.ToPxf (1.5f)), (argb & 0x00FFFFFFu) | (alpha << 24));

        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}
