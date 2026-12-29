#include "Pch.h"

#include "Ui/Debugger/Panes/LogOverview.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::LogOverview
//
////////////////////////////////////////////////////////////////////////////////

LogOverview::LogOverview()
{
    m_focusable = true;

    SetTipFn ([this] (POINT clientPx, DxuiTip & tip)
    {
        if (!IsOver (clientPx) || m_grip != Grip::None)
        {
            return false;
        }

        tip.text      = L"The whole log. Drag the window to move the graph, or drag one of its ends to zoom.\nDouble-click to show everything.";
        tip.placement = DxuiTip::Placement::FollowPointer;
        tip.isDelayed = true;
        return true;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::SetTimeline
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::SetTimeline (Range extent, Range window, std::vector<size_t> parts)
{
    m_extent = { extent.first, std::max (extent.second, extent.first + 1) };
    m_window = window;
    m_parts  = std::move (parts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::Layout
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_scaler    = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::GetCyclesPerPx
//
////////////////////////////////////////////////////////////////////////////////

double LogOverview::GetCyclesPerPx() const
{
    return (double) (m_extent.second - m_extent.first) / std::max (1.0, (double) m_boundsDip.right - (double) GetLeft());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::GetX
//
////////////////////////////////////////////////////////////////////////////////

float LogOverview::GetX (uint64_t cycle) const
{
    uint64_t  clamped = std::clamp (cycle, m_extent.first, m_extent.second);



    return GetLeft() + (float) ((double) (clamped - m_extent.first) / GetCyclesPerPx());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::GetCycleAtX
//
////////////////////////////////////////////////////////////////////////////////

uint64_t LogOverview::GetCycleAtX (int x) const
{
    double  cycles = std::max (0.0, ((double) x - (double) GetLeft()) * GetCyclesPerPx());



    return std::min (m_extent.first + (uint64_t) cycles, m_extent.second);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::IsOver
//
////////////////////////////////////////////////////////////////////////////////

bool LogOverview::IsOver (POINT point) const
{
    return m_visible && (float) point.x >= GetLeft() && point.x < m_boundsDip.right && point.y >= m_boundsDip.top && point.y < m_boundsDip.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::GetGripAt
//
//  The nearer end, and in a window too narrow for both, the one on the
//  pointer's side of it.
//
////////////////////////////////////////////////////////////////////////////////

LogOverview::Grip LogOverview::GetGripAt (POINT point) const
{
    float  reach   = m_scaler.ToPxf ((float) kEdgeDip);
    float  x       = (float) point.x;
    float  toFirst = std::abs (x - GetX (m_window.first));
    float  toLast  = std::abs (x - GetX (m_window.second));



    if (!IsOver (point))
    {
        return Grip::None;
    }

    if (std::min (toFirst, toLast) <= reach)
    {
        return (toFirst < toLast || (toFirst == toLast && x < GetX (m_window.first))) ? Grip::First : Grip::Last;
    }

    return Grip::Window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR LogOverview::GetCursorForPoint (POINT clientPx) const
{
    Grip  grip = GetGripAt (clientPx);



    return (grip == Grip::First || grip == Grip::Last) ? IDC_SIZEWE : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::IsDoubleClick
//
////////////////////////////////////////////////////////////////////////////////

bool LogOverview::IsDoubleClick (const DxuiMouseEvent & ev)
{
    const DxuiSystemSettings  & settings = DxuiSystemSettings::Instance();
    ULONGLONG                   now      = GetTickCount64();
    bool                        isDouble = m_lastPress != 0 && now - m_lastPress <= (ULONGLONG) settings.GetDoubleClickMs() &&
                                           std::abs (ev.positionDip.x - m_lastAt.x) <= settings.GetDoubleClickSizePx().cx &&
                                           std::abs (ev.positionDip.y - m_lastAt.y) <= settings.GetDoubleClickSizePx().cy;



    m_lastPress = isDouble ? 0 : now;
    m_lastAt    = ev.positionDip;

    return isDouble;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::SendWindow
//
//  The window goes to the graph's new cycles when the graph has them, through
//  SetTimeline.
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::SendWindow (Range window, bool isNewState)
{
    if (m_onWindow != nullptr && window != m_window)
    {
        m_onWindow (window, isNewState);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::MoveWindow
//
//  The window at another first cycle, as wide as it is, within the timeline.
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::MoveWindow (double first, bool isNewState)
{
    uint64_t  length = m_window.second - m_window.first;
    double    last   = (double) m_extent.second - (double) length;
    uint64_t  start  = (uint64_t) std::max ((double) m_extent.first, std::min (first, last));



    if (!IsWhole())
    {
        SendWindow ({ start, start + length }, isNewState);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::Press
//
//  A press off the window puts its middle there first.
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::Press (const DxuiMouseEvent & ev)
{
    uint64_t  cycle  = GetCycleAtX (ev.positionDip.x);
    uint64_t  length = m_window.second - m_window.first;



    m_grip    = GetGripAt (ev.positionDip);
    m_isMoved = false;

    if (m_grip == Grip::Window && (cycle < m_window.first || cycle >= m_window.second))
    {
        MoveWindow ((double) cycle - (double) length / 2.0, true);
        m_isMoved = true;
    }

    m_pressX  = ev.positionDip.x;
    m_pressed = m_window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::Drag
//
//  One drag is one state, however far it goes. An end dragged past the other
//  stops there.
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::Drag (int x)
{
    double    moved = (double) (x - m_pressX) * GetCyclesPerPx();
    bool      isNew = !m_isMoved;
    uint64_t  cycle = 0;



    if (isNew && std::abs (x - m_pressX) < m_scaler.ToPx (kDragDip))
    {
        return;
    }

    m_isMoved = true;

    if (m_grip == Grip::Window)
    {
        MoveWindow ((double) m_pressed.first + moved, isNew);
        return;
    }

    cycle = (uint64_t) std::clamp ((double) ((m_grip == Grip::First) ? m_pressed.first : m_pressed.second) + moved, (double) m_extent.first, (double) m_extent.second);

    if (m_grip == Grip::First && cycle < m_pressed.second)
    {
        SendWindow ({ cycle, m_pressed.second }, isNew);
    }
    else if (m_grip == Grip::Last && cycle > m_pressed.first)
    {
        SendWindow ({ m_pressed.first, cycle }, isNew);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool LogOverview::OnMouse (const DxuiMouseEvent & ev)
{
    if (m_grip != Grip::None)
    {
        if (ev.kind == DxuiMouseEventKind::Move && ev.button == DxuiMouseButton::Left)
        {
            Drag (ev.positionDip.x);
        }
        else if (ev.kind == DxuiMouseEventKind::Up || ev.kind == DxuiMouseEventKind::Move)
        {
            m_grip = Grip::None;
        }

        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || !IsOver (ev.positionDip))
    {
        return false;
    }

    if (IsDoubleClick (ev))
    {
        if (m_onWhole != nullptr)
        {
            m_onWhole();
        }

        return true;
    }

    Press (ev);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool LogOverview::OnKey (const DxuiKeyEvent & ev)
{
    double  first = (double) m_window.first;
    double  step  = (double) (m_window.second - m_window.first) * (ev.ctrl ? 1.0 : kPanStep);



    if (ev.kind != DxuiKeyEventKind::Down || ev.alt || ev.shift)
    {
        return false;
    }

    switch (ev.vk)
    {
    case VK_LEFT:   MoveWindow (first - step, true);              return true;
    case VK_RIGHT:  MoveWindow (first + step, true);              return true;
    case VK_HOME:   MoveWindow ((double) m_extent.first, true);   return true;
    case VK_END:    MoveWindow ((double) m_extent.second, true);  return true;

    case VK_UP:
    case VK_DOWN:
        if (m_onZoom != nullptr)
        {
            m_onZoom (ev.vk == VK_UP);
        }

        return true;

    case VK_RETURN:
        if (m_onWhole != nullptr)
        {
            m_onWhole();
        }

        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::PaintParts
//
//  A bar for each pixel, as tall as the logarithm of the entries there, so a
//  few entries can be seen beside thousands.
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::PaintParts (IDxuiPainter & painter, const IDxuiTheme & theme, float top, float height) const
{
    float     left  = GetLeft();
    float     width = (float) m_boundsDip.right - left;
    float     from  = 0.0f;
    float     to    = 0.0f;
    float     tall  = 0.0f;
    size_t    most  = m_parts.empty() ? 0 : std::ranges::max (m_parts);
    uint32_t  color = theme.ForegroundMuted();



    for (size_t i = 0; most > 0 && i < m_parts.size(); i++)
    {
        if (m_parts[i] == 0)
        {
            continue;
        }

        from = std::floor (left + width * (float) i / (float) m_parts.size());
        to   = std::max (from + 1.0f, std::floor (left + width * (float) (i + 1) / (float) m_parts.size()));
        tall = std::max (1.0f, std::round (height * (float) (std::log1p ((double) m_parts[i]) / std::log1p ((double) most))));

        painter.FillRect (from, top + height - tall, to - from, tall, color);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::PaintWindow
//
//  The region, and the window with a tint over it, a line around it, and the
//  rest of the timeline dimmed.
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::PaintWindow (IDxuiPainter & painter, const IDxuiTheme & theme, float top, float height) const
{
    constexpr float  kWindowTint = 0.20f;
    constexpr float  kRegionTint = 0.45f;
    constexpr float  kDim        = 0.60f;
    constexpr float  kLeastDip   = 3.0f;
    float            line        = std::max (1.0f, (float) std::lround (m_scaler.ToPxf (1.0f)));
    float            least       = m_scaler.ToPxf (kLeastDip);
    float            from        = std::floor (GetX (m_window.first));
    float            width       = std::max (least, std::ceil (GetX (m_window.second)) - from);
    float            regionX     = 0.0f;
    float            left        = GetLeft();
    float            right       = (float) m_boundsDip.right;
    uint32_t         dim         = DxuiColor::ScaleAlpha (theme.ContentBackground(), kDim);



    if (m_region.has_value() && m_region->first < m_extent.second && m_region->second > m_extent.first)
    {
        regionX = GetX (m_region->first);
        painter.FillRect (regionX, top, std::max (line, GetX (m_region->second) - regionX), height, DxuiColor::ScaleAlpha (CommSignalGraph::GetRowMarkArgb (theme), kRegionTint));
    }

    from = std::min (from, right - width);

    painter.FillRect (left,         top, std::max (0.0f, from - left),            height, dim);
    painter.FillRect (from + width, top, std::max (0.0f, right - (from + width)), height, dim);

    painter.FillRect (from, top, width, height, DxuiColor::ScaleAlpha (theme.Accent(), kWindowTint));
    painter.OutlineRect (from, top, width, height, line, theme.Accent());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview::Paint
//
////////////////////////////////////////////////////////////////////////////////

void LogOverview::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float  kGapDip = 2.0f;
    HRESULT          hr      = S_OK;
    DxuiFontHandle   font    = theme.BodyFont();
    float            left    = (float) m_boundsDip.left;
    float            top     = (float) m_boundsDip.top;
    float            width   = (float) (m_boundsDip.right - m_boundsDip.left);
    float            height  = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float            gap     = std::round (m_scaler.ToPxf (kGapDip));
    float            pad     = m_scaler.ToPxf (4.0f);



    if (!m_visible || (float) m_boundsDip.right <= GetLeft() || height <= 2.0f * gap)
    {
        return;
    }

    painter.FillRect (left, top, width, height, theme.ContentBackground());

    hr = text.DrawString (L"Timeline", left + pad, top, m_scaler.ToPxf ((float) m_labelDip) - pad, height, theme.ForegroundMuted(), m_scaler.ToPxf (font.sizeDip), font.face,
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    PaintParts  (painter, theme, top + gap, height - 2.0f * gap);
    PaintWindow (painter, theme, top + gap, height - 2.0f * gap);

    painter.FillRect (left, top + height - 1.0f, width, 1.0f, theme.Divider());

    if (m_isFocused && IsFocusCueVisible())
    {
        painter.OutlineRect (left, top, width, height, std::max (1.0f, (float) std::lround (m_scaler.ToPxf (theme.FocusRingWidthDip()))), theme.FocusRing());
    }
}
