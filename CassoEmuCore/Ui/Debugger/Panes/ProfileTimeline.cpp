#include "Pch.h"

#include "Ui/Debugger/Panes/ProfileTimeline.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/DebuggerStatusText.h"

#include "Ui/Debugger/Panes/FlameGraphView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::SetData
//
//  A snapshot of a running machine has no profile; the last one read stays.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimeline::SetData (const std::optional<ProfileData> & profile)
{
    if (!profile.has_value())
    {
        return;
    }

    m_frames      = profile->frames;
    m_frameCycles = std::max<uint64_t> (profile->frameCycles, 1);
    m_routines    = profile->routines;
    m_isPeriod    = profile->historyRange.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetDataSpan
//
//  From the first frame's start to the last one's end.
//
////////////////////////////////////////////////////////////////////////////////

ProfileTimeline::Range ProfileTimeline::GetDataSpan() const
{
    int64_t  frame = (int64_t) m_frameCycles;



    if (m_frames.empty())
    {
        return { 0, (int64_t) RoutineProfile::kFrameCount * frame };
    }

    return { (int64_t) m_frames.front().index * frame, (int64_t) (m_frames.back().index + m_frames.back().count) * frame };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetDefaultView
//
////////////////////////////////////////////////////////////////////////////////

ProfileTimeline::Range ProfileTimeline::GetDefaultView() const
{
    Range  span = GetDataSpan();



    if (m_isPeriod && !m_frames.empty())
    {
        return span;
    }

    return { std::min (span.first, span.second - (int64_t) RoutineProfile::kFrameCount * (int64_t) m_frameCycles), span.second };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::SetView
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimeline::SetView (int64_t fromCycle, int64_t toCycle)
{
    if (toCycle > fromCycle)
    {
        m_view = Range { fromCycle, toCycle };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetCycleX
//
////////////////////////////////////////////////////////////////////////////////

float ProfileTimeline::GetCycleX (int64_t cycle) const
{
    Range   view  = GetView();
    double  width = (double) (m_boundsDip.right - m_boundsDip.left);



    return (float) ((double) m_boundsDip.left + width * (double) (cycle - view.first) / (double) std::max<int64_t> (view.second - view.first, 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetCycleAt
//
////////////////////////////////////////////////////////////////////////////////

int64_t ProfileTimeline::GetCycleAt (int x) const
{
    Range   view  = GetView();
    double  width = (double) std::max<LONG> (m_boundsDip.right - m_boundsDip.left, 1);



    return view.first + (int64_t) std::llround ((double) (view.second - view.first) * (double) (x - m_boundsDip.left) / width);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetSelectionEdgeAt
//
//  The nearer end, and in a region too narrow for both, the one on the
//  pointer's side of it.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<ProfileTimeline::Edge> ProfileTimeline::GetSelectionEdgeAt (POINT point) const
{
    constexpr float  kReachDip = 5.0f;
    float            reach     = m_scaler.ToPxf (kReachDip);
    float            toFirst   = 0.0f;
    float            toLast    = 0.0f;



    if (!m_selection.has_value() || !DxuiDockSite::Contains (m_boundsDip, point))
    {
        return std::nullopt;
    }

    toFirst = std::abs ((float) point.x - GetCycleX (m_selection->first));
    toLast  = std::abs ((float) point.x - GetCycleX (m_selection->second));

    if (std::min (toFirst, toLast) > reach)
    {
        return std::nullopt;
    }

    return (toFirst < toLast) ? Edge::First : Edge::Last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR ProfileTimeline::GetCursorForPoint (POINT clientPx) const
{
    return GetSelectionEdgeAt (clientPx).has_value() ? IDC_SIZEWE : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetCursorOrDefault
//
////////////////////////////////////////////////////////////////////////////////

int64_t ProfileTimeline::GetCursorOrDefault() const
{
    Range  view = GetView();



    return (m_cursor.has_value() && *m_cursor >= view.first && *m_cursor <= view.second) ? *m_cursor : view.first + (view.second - view.first) / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::FindFrameAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> ProfileTimeline::FindFrameAt (POINT point) const
{
    int64_t            frame  = (int64_t) m_frameCycles;
    int64_t            cycle  = GetCycleAt (point.x);



    if (point.x < m_boundsDip.left || point.x >= m_boundsDip.right || point.y < m_boundsDip.top || point.y >= m_boundsDip.bottom)
    {
        return std::nullopt;
    }

    for (size_t i = 0; i < m_frames.size(); i++)
    {
        if (cycle >= (int64_t) m_frames[i].index * frame && cycle < (int64_t) (m_frames[i].index + m_frames[i].count) * frame)
        {
            return i;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetFrameTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProfileTimeline::GetFrameTip (
    const ProfileFrameEntry                 & frame,
    uint64_t                                  frameCycles,
    const std::vector<ProfileRoutineEntry>  & routines,
    uint32_t                                  otherArgb,
    std::vector<uint32_t>                   & swatches)
{
    std::vector<std::pair<size_t, uint64_t>>  shares = frame.shares;
    uint64_t                                  total  = frame.other;
    uint64_t                                  rest   = frame.other;
    std::wstring                              text;



    for (const auto & [routine, cycles] : shares)
    {
        total += cycles;
    }

    std::stable_sort (shares.begin(), shares.end(), [] (const auto & a, const auto & b) { return a.second > b.second; });

    if (frameCycles != RoutineProfile::kCyclesPerFrame)
    {
        text = std::format (L"Cycles {} to {}: {} cycles", DebuggerStatusText::FormatCount (frame.index * frameCycles),
                            DebuggerStatusText::FormatCount ((frame.index + frame.count) * frameCycles - 1), DebuggerStatusText::FormatCount (total));
    }
    else
    {
        text = (frame.count > 1) ? std::format (L"Frames {} to {}: {} cycles", DebuggerStatusText::FormatCount (frame.index),
                                                DebuggerStatusText::FormatCount (frame.index + frame.count - 1), DebuggerStatusText::FormatCount (total))
                                 : std::format (L"Frame {}: {} cycles", DebuggerStatusText::FormatCount (frame.index), DebuggerStatusText::FormatCount (total));
    }

    swatches.assign (1, 0);

    for (size_t i = 0; i < shares.size(); i++)
    {
        if (i >= kTipRoutines)
        {
            rest += shares[i].second;
            continue;
        }

        text += std::format (L"\n{}: {} cycles ({:.1f}%)", TextEncoding::NarrowToWide (GetTimelineName (routines[shares[i].first])),
                             DebuggerStatusText::FormatCount (shares[i].second), 100.0 * (double) shares[i].second / (double) std::max<uint64_t> (total, 1));
        swatches.push_back (GetShareColor (routines[shares[i].first], shares[i].first, otherArgb));
    }

    if (rest != 0)
    {
        text += std::format (L"\nOther routines: {} cycles", DebuggerStatusText::FormatCount (rest));
        swatches.push_back (otherArgb);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetTimelineName
//
////////////////////////////////////////////////////////////////////////////////

std::string ProfileTimeline::GetTimelineName (const ProfileRoutineEntry & routine)
{
    if (routine.kind == RoutineKind::Top || routine.procedure != nullptr || routine.symbol.empty())
    {
        return routine.GetName();
    }

    if (routine.description.empty())
    {
        return std::format ("{} ({})", routine.GetName(), routine.GetAt().FormatListed());
    }

    return std::format ("{} ({}, {})", routine.GetName(), routine.GetAt().FormatListed(), routine.description);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::SetPointer
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimeline::SetPointer (std::optional<int> x)
{
    bool  isChanged = x != m_pointerX;



    m_pointerX = x;
    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetColorIndex
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> ProfileTimeline::GetColorIndex (const ProfileRoutineEntry & routine, size_t place)
{
    bool  isColored = routine.colorIndex.has_value() ? routine.isColored : place < ProfileColors::kHottest;



    return isColored ? std::optional (routine.colorIndex.value_or (place)) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetShareColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ProfileTimeline::GetShareColor (const ProfileRoutineEntry & routine, size_t place, uint32_t otherArgb)
{
    std::optional<size_t>  color = GetColorIndex (routine, place);



    return color.has_value() ? FlameGraphView::GetRoutineColor (*color) : otherArgb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool ProfileTimeline::TryGetTipAt (
    POINT                    point,
    std::wstring           & text,
    std::vector<uint32_t>  & swatches) const
{
    std::optional<size_t>  frame = FindFrameAt (point);



    if (!m_visible || !frame.has_value())
    {
        return false;
    }

    text = GetFrameTip (m_frames[*frame], m_frameCycles, m_routines, kOtherArgb, swatches);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::Layout
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimeline::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_scaler    = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::GetCapacity
//
//  An instruction's cycles all count in the frame it began in, so a full frame
//  can be short by the rest of one that began in the frame before it.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ProfileTimeline::GetCapacity (const ProfileFrameEntry & frame, uint64_t frameCycles)
{
    constexpr uint64_t  kLongestInstruction = 8;
    uint64_t            cycles              = frameCycles * std::max<uint64_t> (frame.count, 1);
    uint64_t            counted             = frame.other;



    for (const auto & [routine, share] : frame.shares)
    {
        counted += share;
    }

    return (counted > 0 && counted < cycles && counted + kLongestInstruction > cycles) ? counted : cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline::Paint
//
//  A frame's routines are stacked from the bottom in the order of their colors,
//  so a routine is at the same height in frame after frame, and in one view
//  after another.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTimeline::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    int64_t            frame  = (int64_t) m_frameCycles;
    float              height = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float              bottom = (float) m_boundsDip.bottom;
    float              left   = (float) m_boundsDip.left;
    float              right  = (float) m_boundsDip.right;



    (void) text;

    if (!m_visible || height <= 0.0f || m_boundsDip.right <= m_boundsDip.left)
    {
        return;
    }

    painter.FillRect ((float) m_boundsDip.left, bottom - 1.0f, (float) (m_boundsDip.right - m_boundsDip.left), 1.0f, theme.Divider());

    for (size_t i = 0; i < m_frames.size(); i++)
    {
        std::vector<std::pair<size_t, uint64_t>>  shares;
        float                                     x        = std::max (left,  GetCycleX ((int64_t) m_frames[i].index * frame));
        float                                     end      = std::min (right, GetCycleX ((int64_t) (m_frames[i].index + m_frames[i].count) * frame));
        float                                     width    = std::max (1.0f, end - x);
        float                                     y        = bottom;
        uint64_t                                  rest     = m_frames[i].other;
        uint64_t                                  capacity = 0;

        //  Outside the range, the frame is not drawn.
        if (end <= x)
        {
            continue;
        }

        for (const auto & [routine, cycles] : m_frames[i].shares)
        {
            std::optional<size_t>  color = GetColorIndex ((routine < m_routines.size()) ? m_routines[routine] : ProfileRoutineEntry(), routine);

            if (color.has_value())
            {
                shares.push_back ({ *color, cycles });
            }
            else
            {
                rest += cycles;
            }
        }

        std::stable_sort (shares.begin(), shares.end(), [] (const auto & a, const auto & b) { return a.first < b.first; });
        shares.push_back ({ SIZE_MAX, rest });
        capacity = GetCapacity (m_frames[i], m_frameCycles);

        for (const auto & [color, cycles] : shares)
        {
            float  tall = height * (float) cycles / (float) capacity;

            tall = std::min (tall, y - (float) m_boundsDip.top);

            if (tall <= 0.0f)
            {
                continue;
            }

            y -= tall;
            painter.FillRect (x, y, width, tall, (color != SIZE_MAX) ? FlameGraphView::GetRoutineColor (color) : kOtherArgb);
        }
    }

    //  The selection: the bars outside it dimmed under the background, and a
    //  frame around it in the theme's text color, which is far from every
    //  routine color in every theme.
    if (m_selection.has_value())
    {
        constexpr uint32_t  kScrim = 0xB0000000;
        uint32_t            dim    = (theme.Background() & 0x00FFFFFF) | kScrim;
        uint32_t            edge   = theme.Foreground();
        float               line   = std::max (2.0f, (float) std::lround (m_scaler.ToPxf (kSelectionEdgeDip)));
        float               top    = (float) m_boundsDip.top;
        float               from   = std::clamp (GetCycleX (m_selection->first),  left, right);
        float               to     = std::clamp (GetCycleX (m_selection->second), left, right);
        float               wide   = std::max (line, to - from);

        if (from > left)
        {
            painter.FillRect (left, top, from - left, height, dim);
        }

        if (from + wide < right)
        {
            painter.FillRect (from + wide, top, right - from - wide, height, dim);
        }

        painter.FillRect (from,               top,           line, height, edge);
        painter.FillRect (from + wide - line, top,           line, height, edge);
        painter.FillRect (from,               top,           wide, line,   edge);
        painter.FillRect (from,               bottom - line, wide, line,   edge);
    }

    if (m_pointerX.has_value())
    {
        painter.FillRect ((float) *m_pointerX, (float) m_boundsDip.top, std::max (1.0f, (float) std::lround (m_scaler.ToPxf (1.0f))), height,
                          theme.PlayheadHoverLine());
    }

    if (m_isFocused && m_cursor.has_value())
    {
        painter.FillRect (std::clamp (GetCycleX (GetCursorOrDefault()), left, right - 1.0f), (float) m_boundsDip.top, std::max (1.0f, (float) std::lround (m_scaler.ToPxf (1.0f))), height,
                          theme.Foreground());
    }

    if (m_isFocused && IsFocusCueVisible())
    {
        painter.OutlineRect ((float) m_boundsDip.left, (float) m_boundsDip.top, (float) (m_boundsDip.right - m_boundsDip.left), (float) (m_boundsDip.bottom - m_boundsDip.top),
                             std::max (1.0f, (float) std::lround (m_scaler.ToPxf (theme.FocusRingWidthDip()))), theme.FocusRing());
    }
}
