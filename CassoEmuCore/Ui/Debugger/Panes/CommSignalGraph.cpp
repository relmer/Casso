#include "Pch.h"

#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Devices/Network/W5100Registers.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::SetLanes
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::SetLanes (
    std::vector<CommLane>  lanes,
    std::vector<bool>      shown,
    uint64_t               first,
    uint64_t               last,
    bool                   isNetwork)
{
    m_lanes     = std::move (lanes);
    m_shown     = std::move (shown);
    m_first     = first;
    m_last      = std::max (last, first + 1);
    m_isNetwork = isNetwork;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetShownCount
//
////////////////////////////////////////////////////////////////////////////////

int CommSignalGraph::GetShownCount() const
{
    int  count = 0;



    for (size_t i = 0; i < m_lanes.size(); i++)
    {
        count += IsLaneShown (i) ? 1 : 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetLaneHeight
//
//  A shown lane's height in pixels, of the graph's height without the axis.
//
////////////////////////////////////////////////////////////////////////////////

float CommSignalGraph::GetLaneHeight() const
{
    float  height = (float) (m_boundsDip.bottom - m_boundsDip.top) - m_scaler.ToPxf ((float) kAxisDip);



    return std::max (1.0f, height / (float) std::max (1, GetShownCount()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetLaneAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> CommSignalGraph::GetLaneAt (POINT point) const
{
    int  above = m_visible && DxuiDockSite::Contains (m_boundsDip, point) ? (int) ((float) (point.y - m_boundsDip.top) / GetLaneHeight()) : -1;



    for (size_t i = 0; above >= 0 && i < m_lanes.size(); i++)
    {
        if (IsLaneShown (i) && above-- == 0)
        {
            return i;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetHeightDip
//
////////////////////////////////////////////////////////////////////////////////

int CommSignalGraph::GetHeightDip (float laneDip) const
{
    return (int) std::lround ((float) GetShownCount() * laneDip) + kAxisDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::SetHeightDip
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::SetHeightDip (int dip)
{
    int  count = GetShownCount();



    if (count > 0)
    {
        SetLaneDip ((float) (dip - kAxisDip) / (float) count);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetCyclesPerPx
//
////////////////////////////////////////////////////////////////////////////////

double CommSignalGraph::GetCyclesPerPx() const
{
    double  left  = (double) m_boundsDip.left + m_scaler.ToPxf ((float) m_labelDip);
    double  width = std::max (1.0, (double) m_boundsDip.right - left);



    return (double) (m_last - m_first) / width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetX
//
////////////////////////////////////////////////////////////////////////////////

float CommSignalGraph::GetX (uint64_t cycle) const
{
    float     left  = (float) m_boundsDip.left + m_scaler.ToPxf ((float) m_labelDip);
    float     width = std::max (1.0f, (float) m_boundsDip.right - left);
    uint64_t  clamp = std::clamp (cycle, m_first, m_last);



    return left + width * (float) (clamp - m_first) / (float) (m_last - m_first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetCycleAt
//
//  None left of the lanes, in the labels.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> CommSignalGraph::GetCycleAt (POINT point) const
{
    float  left  = (float) m_boundsDip.left + m_scaler.ToPxf ((float) m_labelDip);
    float  width = (float) m_boundsDip.right - left;



    if (!m_visible || width <= 0.0f || (float) point.x < left || point.x >= m_boundsDip.right || point.y < m_boundsDip.top || point.y >= m_boundsDip.bottom)
    {
        return std::nullopt;
    }

    return m_first + (uint64_t) ((double) (m_last - m_first) * ((double) point.x - left) / (double) width);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetCycleAtX
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CommSignalGraph::GetCycleAtX (int x) const
{
    double  left  = (double) m_boundsDip.left + m_scaler.ToPxf ((float) m_labelDip);
    double  width = std::max (1.0, (double) m_boundsDip.right - left);
    double  place = std::clamp (((double) x - left) / width, 0.0, 1.0);



    return m_first + (uint64_t) ((double) (m_last - m_first) * place);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool CommSignalGraph::TryGetTipAt (POINT point, std::wstring & text) const
{
    std::optional<uint64_t>  cycle = GetCycleAt (point);



    if (!cycle.has_value() || m_lanes.empty())
    {
        return false;
    }

    text = CommGraph::GetTip (m_lanes, m_shown, *cycle, m_scale);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetTipColors
//
//  The lines are CommGraph::GetTip's: the cycle, then each shown lane. A
//  graph color with too little contrast on the tip is lightened or darkened
//  until it can be read.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint32_t> CommSignalGraph::GetTipColors (POINT point, const IDxuiTheme & theme) const
{
    static constexpr float   kMinTextContrast = 4.5f;
    std::optional<uint64_t>  cycle            = GetCycleAt (point);
    std::vector<uint32_t>    colors           = { 0 };



    for (size_t i = 0; cycle.has_value() && i < m_lanes.size(); i++)
    {
        const CommSegment  * segment = CommGraph::FindSegment (m_lanes[i], *cycle);
        uint32_t             color   = 0;

        if (!IsLaneShown (i))
        {
            continue;
        }

        if (segment != nullptr)
        {
            color = m_lanes[i].isState ? GetStateColor ((Byte) segment->level) : (segment->argb != 0) ? segment->argb : GetLineColor (i);
        }

        colors.push_back (color == 0 ? GetDimmedTipColor (theme) : DxuiColor::ComputeFillForContrast (color, theme.TooltipBackground(), kMinTextContrast));
    }

    return colors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetDimmedTipColor
//
//  The tip's text color, halfway to its background. The theme's muted text is
//  too close to a tip's text in some themes to look dimmed beside it.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommSignalGraph::GetDimmedTipColor (const IDxuiTheme & theme)
{
    static constexpr float  kDim         = 0.5f;
    static constexpr float  kMinContrast = 3.0f;



    return DxuiColor::ComputeFillForContrast (DxuiColor::Mix (theme.TooltipForeground(), theme.TooltipBackground(), kDim), theme.TooltipBackground(), kMinContrast);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetRowMarkArgb
//
//  Amber, since the selection and the graph's marker are the accent. It is
//  blended with the background, so a region doesn't outshine the signals, and
//  then moved until it can be seen on the list.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommSignalGraph::GetRowMarkArgb (const IDxuiTheme & theme)
{
    constexpr float     kMinContrast = 3.0f;
    constexpr float     kFade        = 0.42f;
    constexpr uint32_t  kAmber       = 0xFFFFB300;



    return DxuiColor::ComputeFillForContrast (DxuiColor::Mix (kAmber, theme.ContentBackground(), kFade), theme.ContentBackground(), kMinContrast);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::SetPointer
//
////////////////////////////////////////////////////////////////////////////////

bool CommSignalGraph::SetPointer (std::optional<int> x)
{
    bool  isChanged = x != m_pointerX;



    m_pointerX = x;
    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_scaler    = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetStateColor
//
//  A socket's state by kind: none closed, amber on the way to a connection,
//  green connected, orange closing, blue for UDP and the raw modes.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommSignalGraph::GetStateColor (Byte status)
{
    using R = W5100Registers;

    switch (status)
    {
    case R::kSockClosed:      return 0;
    case R::kSockInit:
    case R::kSockListen:
    case R::kSockSynSent:
    case R::kSockSynReceived: return 0xFFD9A441;
    case R::kSockEstablished: return 0xFF4CAF50;
    case R::kSockUdp:
    case R::kSockIpRaw:
    case R::kSockMacRaw:      return 0xFF4A90D9;
    default:                  return 0xFFE07B39;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetLaneColor
//
//  The profiler's palette in lane order, with its first two exchanged so
//  that TxD is orange and RxD is blue.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommSignalGraph::GetLaneColor (size_t lane)
{
    size_t  color = (lane == CommGraph::kTxd) ? CommGraph::kRxd
                  : (lane == CommGraph::kRxd) ? CommGraph::kTxd
                                              : lane;



    return FlameGraphView::GetRoutineColor (color);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetLineColor
//
//  The color of a lane's line where a segment has none.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommSignalGraph::GetLineColor (size_t lane) const
{
    return (m_lanes[lane].argb != 0) ? m_lanes[lane].argb : GetLaneColor (lane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::PaintLevels
//
//  The trace at the lane's rest level between segments, and at each
//  segment's level across it, with an edge wherever the level changes. A
//  segment that begins before the span or ends after it has no edge at the
//  plot's end, where the level does not change.
//
//  On a graph of a long time many segments are in one pixel. Their edges there
//  are drawn as one, from the lowest level to the highest, in the color of a
//  segment that has one.
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::PaintLevels (
    IDxuiPainter    & painter,
    const CommLane  & lane,
    float             top,
    float             bottom,
    uint32_t          color) const
{
    float     thick  = m_scaler.ToPxf (1.5f);
    float     inset  = m_scaler.ToPxf (4.0f);
    float     high   = top + inset;
    float     low    = bottom - inset;
    int       level  = lane.restLevel;
    float     x      = GetX (m_first);
    float     from   = x;                   // where the line at this level starts
    float     edgeX  = -1.0f;               // the edges not yet drawn, and their levels
    int       least  = 0;
    int       most   = 0;
    uint64_t  reach  = m_first;
    uint32_t  now    = color;               // the color of the line at this level
    uint32_t  edge   = color;
    auto      levelY = [&] (int value) { return low - (low - high) * (float) std::clamp (value, 0, lane.maxLevel) / (float) lane.maxLevel; };
    auto      flush  = [&]
    {
        if (edgeX >= 0.0f)
        {
            painter.DrawLine (edgeX, levelY (most), edgeX, levelY (least), thick, edge);
        }

        edgeX = -1.0f;
        edge  = color;
    };
    auto      run    = [&] (float to, int value, uint32_t argb)
    {
        if (value != level || argb != now)
        {
            if (x > from + 0.5f)
            {
                painter.DrawLine (from, levelY (level), x, levelY (level), thick, now);
            }

            if (edgeX < 0.0f || std::floor (edgeX) != std::floor (x))
            {
                flush();
                edgeX = x;
                least = level;
                most  = level;
            }

            least = std::min ({ least, level, value });
            most  = std::max ({ most, level, value });
            edge  = (argb != color) ? argb : (now != color) ? now : edge;
            level = value;
            now   = argb;
            from  = x;
        }

        x = std::max (x, to);
    };



    for (const CommSegment & segment : lane.segments)
    {
        if (segment.last <= m_first || segment.first >= m_last)
        {
            continue;
        }

        if (segment.first < m_first)
        {
            level = segment.level;
            now   = (segment.argb != 0) ? segment.argb : color;
        }
        else if (segment.first > reach)
        {
            run (GetX (segment.first), lane.restLevel, color);
        }

        run (GetX (std::min (segment.last, m_last)), segment.level, (segment.argb != 0) ? segment.argb : color);
        reach = std::max (reach, segment.last);
    }

    if (reach < m_last)
    {
        run (GetX (m_last), lane.restLevel, color);
    }

    if (x > from)
    {
        painter.DrawLine (from, levelY (level), x, levelY (level), thick, now);
    }

    flush();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::PaintStates
//
//  A band is a tint of its state's color with a line of the color at its top
//  and bottom, so its text and the ticks over it can be read.
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::PaintStates (
    IDxuiPainter       & painter,
    IDxuiTextRenderer  & text,
    const IDxuiTheme   & theme,
    const CommLane     & lane,
    float                top,
    float                bottom) const
{
    static constexpr float  kTintMix         = 0.30f;
    static constexpr float  kMinTextContrast = 4.5f;
    static constexpr float  kMinTickContrast = 3.0f;
    DxuiFontHandle          font             = theme.BodyFont();
    HRESULT                 hr               = S_OK;
    std::wstring            shown;
    float                   size             = m_scaler.ToPxf (font.sizeDip);
    float                   pad              = m_scaler.ToPxf (4.0f);
    float                   minTextW         = m_scaler.ToPxf (48.0f);
    float                   line             = std::max (1.0f, (float) std::lround (m_scaler.ToPxf (1.0f)));
    float                   inset            = m_scaler.ToPxf (1.0f);
    float                   mid              = (top + bottom) / 2.0f;
    float                   x                = 0.0f;
    float                   width            = 0.0f;
    float                   drawnTo          = -1.0f;
    float                   sentTo           = -1.0f;
    float                   receivedTo       = -1.0f;
    uint32_t                tick             = 0;



    for (const CommSegment & segment : lane.segments)
    {
        uint32_t  color = GetStateColor ((Byte) segment.level);

        if (color == 0 || segment.last <= m_first || segment.first >= m_last)
        {
            continue;
        }

        x     = GetX (segment.first);
        width = std::max (1.0f, GetX (segment.last) - x);

        //  One in the same pixel as the last one drawn.
        if (x + width < drawnTo + 0.5f)
        {
            continue;
        }

        drawnTo = x + width;

        painter.FillRect (x, top + inset, width, bottom - top - 2.0f * inset, DxuiColor::Mix (theme.ContentBackground(), color, kTintMix));
        painter.FillRect (x, top + inset, width, line, color);
        painter.FillRect (x, bottom - inset - line, width, line, color);

        if (width < minTextW)
        {
            continue;
        }

        shown = DxuiTextElide::ToWidth (text, segment.note, size, font.face, width - 2.0f * pad, DxuiElide::Tail);
        hr    = text.DrawString (shown.c_str(), x + pad, top, width - 2.0f * pad, bottom - top,
                                 DxuiColor::ComputeFillForContrast (theme.Foreground(), DxuiColor::Mix (theme.ContentBackground(), color, kTintMix), kMinTextContrast),
                                 size, font.face, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (const CommMark & mark : lane.marks)
    {
        if (mark.cycle < m_first || mark.cycle >= m_last)
        {
            continue;
        }

        x = GetX (mark.cycle);

        if (x < (mark.isReceived ? receivedTo : sentTo))
        {
            continue;
        }

        (mark.isReceived ? receivedTo : sentTo) = std::floor (x) + 1.0f;

        tick = DxuiColor::ComputeFillForContrast (mark.isReceived ? GetReceivedColor() : GetSentColor(), theme.ContentBackground(), kMinTickContrast);
        painter.FillRect (x, mark.isReceived ? mid : top + 1.0f, m_scaler.ToPxf (2.0f), mid - top - 1.0f, tick);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetRegionEdgeAt
//
//  The nearer end, and in a region too narrow for both, the one on the
//  pointer's side of it.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<CommSignalGraph::Edge> CommSignalGraph::GetRegionEdgeAt (POINT point) const
{
    constexpr float  kEdgeDip = 5.0f;
    float            reach    = m_scaler.ToPxf (kEdgeDip);
    float            x        = (float) point.x;
    float            toFirst  = reach + 1.0f;
    float            toLast   = reach + 1.0f;



    if (!m_region.has_value() || !GetCycleAt (point).has_value())
    {
        return std::nullopt;
    }

    if (m_region->first >= m_first && m_region->first < m_last)
    {
        toFirst = std::abs (x - GetX (m_region->first));
    }

    if (m_region->second > m_first && m_region->second <= m_last)
    {
        toLast = std::abs (x - GetX (m_region->second));
    }

    if (std::min (toFirst, toLast) > reach)
    {
        return std::nullopt;
    }

    return (toFirst < toLast) ? Edge::First : Edge::Last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetCursorOrDefault
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CommSignalGraph::GetCursorOrDefault() const
{
    if (IsOnGraph (m_cursor))
    {
        return *m_cursor;
    }

    return IsOnGraph (m_marker) ? *m_marker : m_first + (m_last - m_first) / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::GetRegionSpan
//
//  The x of each end of the part of the region that is on the graph.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<CommSignalGraph::Span> CommSignalGraph::GetRegionSpan() const
{
    if (!m_region.has_value() || m_region->first >= m_last || m_region->second <= m_first)
    {
        return std::nullopt;
    }

    return Span { GetX (std::max (m_region->first, m_first)), GetX (std::min (m_region->second, m_last)) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::PaintRegionTint
//
//  A tint across the lanes. It is under the signals, so they stay in their
//  colors, and over a socket's states, which fill their lanes.
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::PaintRegionTint (
    IDxuiPainter      & painter,
    const IDxuiTheme  & theme,
    float               bottom) const
{
    constexpr float      kBandTint = 0.22f;
    std::optional<Span>  span      = GetRegionSpan();
    float                top       = (float) m_boundsDip.top;



    if (span.has_value())
    {
        painter.FillRect (span->first, top, span->second - span->first, bottom - top, DxuiColor::ScaleAlpha (GetRowMarkArgb (theme), kBandTint));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::PaintRegionEdges
//
//  A line at each end of the region that is on the graph, and a bar under the
//  lanes.
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::PaintRegionEdges (
    IDxuiPainter      & painter,
    const IDxuiTheme  & theme,
    float               bottom) const
{
    constexpr float      kBarDip  = 3.0f;
    constexpr float      kEdgeDip = 1.5f;
    std::optional<Span>  span     = GetRegionSpan();
    uint32_t             argb     = GetRowMarkArgb (theme);
    float                bar      = std::max (1.0f, (float) std::lround (m_scaler.ToPxf (kBarDip)));
    float                edge     = std::max (1.0f, (float) std::lround (m_scaler.ToPxf (kEdgeDip)));
    float                top      = (float) m_boundsDip.top;
    float                from     = 0.0f;
    float                to       = 0.0f;



    if (!span.has_value())
    {
        return;
    }

    from = span->first;
    to   = span->second;

    painter.FillRect (from, bottom, std::max (to - from, bar), bar,          argb);

    if (m_region->first >= m_first)
    {
        painter.FillRect (from, top, edge, bottom - top, argb);
    }

    if (m_region->second <= m_last)
    {
        painter.FillRect (to - edge, top, edge, bottom - top, argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::PaintLines
//
//  The lines across the lanes at each power cycle, the marker, the keyboard's
//  cursor, and the pointer.
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::PaintLines (
    IDxuiPainter      & painter,
    const IDxuiTheme  & theme,
    float               bottom) const
{
    constexpr float          kMarkerDip = 2.0f;
    float                    top        = (float) m_boundsDip.top;
    float                    line       = std::max (1.0f, (float) std::lround (m_scaler.ToPxf (1.0f)));
    float                    thick      = std::max (kMarkerDip, (float) std::lround (m_scaler.ToPxf (kMarkerDip)));
    std::optional<uint64_t>  cursor     = GetCursor();



    for (uint64_t cycle : m_scale.powerCycles)
    {
        if (IsOnGraph (cycle))
        {
            painter.FillRect ((float) std::lround (GetX (cycle)), top, line, bottom - top, theme.ForegroundMuted());
        }
    }

    if (IsOnGraph (m_marker))
    {
        painter.FillRect ((float) std::lround (GetX (*m_marker)), top, thick, bottom - top, theme.Accent());
    }

    if (cursor.has_value())
    {
        painter.FillRect ((float) std::lround (GetX (*cursor)), top, line, bottom - top, theme.Foreground());
    }

    if (m_pointerX.has_value())
    {
        painter.FillRect ((float) *m_pointerX, top, line, bottom - top, theme.PlayheadHoverLine());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph::Paint
//
////////////////////////////////////////////////////////////////////////////////

void CommSignalGraph::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiFontHandle  font   = theme.BodyFont();
    std::wstring    time   = CommGraph::FormatTime (m_first, m_scale);
    std::wstring    span;
    std::wstring    label;
    float           size   = m_scaler.ToPxf (font.sizeDip);
    float           height = (float) (m_boundsDip.bottom - m_boundsDip.top) - m_scaler.ToPxf ((float) kAxisDip);
    float           laneH  = GetLaneHeight();
    float           labelW = m_scaler.ToPxf ((float) m_labelDip);
    float           left   = (float) m_boundsDip.left;
    float           width  = (float) (m_boundsDip.right - m_boundsDip.left);
    float           y      = (float) m_boundsDip.top;
    float           axisH  = m_scaler.ToPxf ((float) kAxisDip);
    HRESULT         hr     = S_OK;



    if (!m_visible || width <= labelW || m_boundsDip.bottom <= m_boundsDip.top)
    {
        return;
    }

    painter.FillRect (left, y, width, (float) (m_boundsDip.bottom - m_boundsDip.top), theme.ContentBackground());

    if (!m_isNetwork)
    {
        PaintRegionTint (painter, theme, y + height);
    }

    for (size_t i = 0; i < m_lanes.size(); i++)
    {
        if (!IsLaneShown (i))
        {
            continue;
        }

        label = m_lanes[i].label.empty() ? m_lanes[i].name : DxuiTextElide::ToWidth (text, m_lanes[i].label, size, font.face, labelW - m_scaler.ToPxf (8.0f), DxuiElide::Tail);

        hr = text.DrawString (label.c_str(), left + m_scaler.ToPxf (4.0f), y, labelW, laneH, theme.ForegroundMuted(), size, font.face,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (m_lanes[i].isState)
        {
            PaintStates (painter, text, theme, m_lanes[i], y, y + laneH);
        }
        else
        {
            PaintLevels (painter, m_lanes[i], y, y + laneH, GetLineColor (i));
        }

        painter.FillRect (left, y + laneH - 1.0f, width, 1.0f, theme.Divider());
        y += laneH;
    }

    if (m_isNetwork)
    {
        PaintRegionTint (painter, theme, y);
    }

    PaintRegionEdges (painter, theme, y);

    PaintLines (painter, theme, y);

    //  A graph of no entries has no time to show.
    if (time.empty() && !m_scale.times.empty())
    {
        time = std::format (L"Cycle {}", DebuggerStatusText::FormatCount (m_first));
    }

    hr = text.DrawString (time.c_str(), left + labelW, y, width - labelW, axisH,
                          theme.ForegroundMuted(), size, font.face, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (!m_scale.times.empty())
    {
        span = CommGraph::FormatSpan (m_last - m_first, m_scale);
    }

    hr = text.DrawString (span.c_str(), left + labelW, y, width - labelW - m_scaler.ToPxf (4.0f), axisH,
                          theme.ForegroundMuted(), size, font.face, DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (m_isFocused && IsFocusCueVisible())
    {
        painter.OutlineRect (left, (float) m_boundsDip.top, width, height,
                             std::max (1.0f, (float) std::lround (m_scaler.ToPxf (theme.FocusRingWidthDip()))), theme.FocusRing());
    }
}
