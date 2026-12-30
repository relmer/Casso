#include "Pch.h"

#include "Ui/Debugger/Panes/VideoFrameView.h"

#include "Machines/Apple2/Common/VideoTiming.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"




static constexpr uint32_t  s_kCyclesPerLine = VideoTiming::kCyclesPerScanline;
static constexpr uint32_t  s_kLinesPerFrame = VideoTiming::kScanlinesPerFrame;





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::SetFrame
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameView::SetFrame (Spans spans, std::optional<uint32_t> mark, std::wstring time)
{
    m_spans = std::move (spans);
    m_mark  = mark;
    m_time  = std::move (time);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::GetColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t VideoFrameView::GetColor (VideoLogText::Screen screen)
{
    return FlameGraphView::GetRoutineColor ((size_t) screen);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::GetPicture
//
//  The frame, over the caption.
//
////////////////////////////////////////////////////////////////////////////////

RECT VideoFrameView::GetPicture() const
{
    RECT  picture = m_boundsDip;



    picture.bottom = std::max (picture.top, picture.bottom - m_scaler.ToPx (kCaptionDip));

    return picture;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::GetX
//
////////////////////////////////////////////////////////////////////////////////

float VideoFrameView::GetX (uint32_t cycleInLine) const
{
    return (float) m_boundsDip.left + (float) (m_boundsDip.right - m_boundsDip.left) * (float) cycleInLine / (float) s_kCyclesPerLine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::GetY
//
////////////////////////////////////////////////////////////////////////////////

float VideoFrameView::GetY (uint32_t scanline) const
{
    RECT  picture = GetPicture();



    return (float) picture.top + (float) (picture.bottom - picture.top) * (float) scanline / (float) s_kLinesPerFrame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::GetCycleAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint32_t> VideoFrameView::GetCycleAt (POINT point) const
{
    RECT      picture = GetPicture();
    uint32_t  line    = 0;
    uint32_t  cycle   = 0;



    if (!m_visible || m_spans.empty() || picture.bottom <= picture.top || !DxuiDockSite::Contains (picture, point))
    {
        return std::nullopt;
    }

    line  = (uint32_t) (point.y - picture.top)      * s_kLinesPerFrame / (uint32_t) (picture.bottom    - picture.top);
    cycle = (uint32_t) (point.x - m_boundsDip.left) * s_kCyclesPerLine / (uint32_t) (m_boundsDip.right  - m_boundsDip.left);

    return line * s_kCyclesPerLine + cycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool VideoFrameView::TryGetTipAt (POINT point, std::wstring & text) const
{
    std::optional<uint32_t>        cycle = GetCycleAt (point);
    const VideoFrameModes::Span  * span  = cycle.has_value() ? VideoFrameModes::Find (m_spans, *cycle) : nullptr;



    if (span == nullptr)
    {
        return false;
    }

    text = std::format (L"Display modes of one frame{}\n{}\nScanline {}, line cycle {}\n{}", m_time.empty() ? L"" : L", at " + m_time, VideoLogText::GetMode (span->modeBits), *cycle / s_kCyclesPerLine, *cycle % s_kCyclesPerLine,
                        VideoLogText::GetBeam (*cycle / s_kCyclesPerLine, *cycle % s_kCyclesPerLine));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::GetAccessibleName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VideoFrameView::GetAccessibleName() const
{
    std::wstring  name = L"Video frame";



    for (const VideoFrameModes::Span & span : m_spans)
    {
        name += std::format (L"{}{} from scanline {}", (&span == m_spans.data()) ? L": " : L"; ", VideoLogText::GetMode (span.modeBits), span.first / s_kCyclesPerLine);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::PaintSpan
//
//  The rest of the first scanline, the whole scanlines after it, and the start
//  of the last one.
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameView::PaintSpan (IDxuiPainter & painter, const VideoFrameModes::Span & span) const
{
    uint32_t  color = GetColor (VideoLogText::GetScreen (span.modeBits));
    uint32_t  first = span.first / s_kCyclesPerLine;
    uint32_t  last  = span.last  / s_kCyclesPerLine;
    auto      fill  = [&] (uint32_t fromLine, uint32_t toLine, uint32_t fromCycle, uint32_t toCycle)
    {
        if (toLine > fromLine && toCycle > fromCycle)
        {
            painter.FillRect (GetX (fromCycle), GetY (fromLine), GetX (toCycle) - GetX (fromCycle), GetY (toLine) - GetY (fromLine), color);
        }
    };



    if (first == last)
    {
        fill (first, first + 1, span.first % s_kCyclesPerLine, span.last % s_kCyclesPerLine);
        return;
    }

    fill (first,     first + 1, span.first % s_kCyclesPerLine, s_kCyclesPerLine);
    fill (first + 1, last,      0,                             s_kCyclesPerLine);
    fill (last,      last + 1,  0,                             span.last % s_kCyclesPerLine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::PaintLabel
//
//  The mode's name in the middle of its band's part of the picture, when the
//  band is tall enough for it.
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameView::PaintLabel (IDxuiTextRenderer & text, const IDxuiTheme & theme, const VideoFrameModes::Span & span) const
{
    constexpr uint32_t  kInk   = 0xFF101010;
    float               left   = GetX (VideoLogText::kPictureCycle);
    float               top    = GetY (span.first / s_kCyclesPerLine);
    float               bottom = GetY (std::min (span.last / s_kCyclesPerLine, VideoTiming::kVblankStartScanline));



    PaintFit (text, theme, left, top, GetX (s_kCyclesPerLine) - left, bottom - top, VideoLogText::GetMode (span.modeBits), VideoLogText::GetName (VideoLogText::GetScreen (span.modeBits)), kInk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::PaintFit
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameView::PaintFit (
    IDxuiTextRenderer   & text,
    const IDxuiTheme    & theme,
    float                 left,
    float                 top,
    float                 width,
    float                 height,
    const std::wstring  & longer,
    const std::wstring  & shorter,
    uint32_t              color) const
{
    constexpr float  kLeastLines = 1.4f;
    DxuiFontHandle   font        = theme.BodyFont();
    float            size        = m_scaler.ToPxf (font.sizeDip);
    float            measured    = 0.0f;
    float            tall        = 0.0f;
    HRESULT          hr          = S_OK;



    if (height < size * kLeastLines)
    {
        return;
    }

    hr = text.MeasureString (longer.c_str(), size, font.face, measured, tall);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString ((measured <= width) ? longer.c_str() : shorter.c_str(), left, top, width, height, color, size, font.face,
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float     kBlank  = 0.18f;
    uint32_t            gray    = DxuiColor::Mix (theme.ContentBackground(), theme.Foreground(), kBlank);
    float               width   = (float) (m_boundsDip.right  - m_boundsDip.left);
    float               height  = (float) (GetPicture().bottom - GetPicture().top);
    DxuiFontHandle      font    = theme.BodyFont();
    HRESULT             hr      = S_OK;
    float               line    = std::max (1.0f, (float) std::lround (m_scaler.ToPxf (1.0f)));
    float               arm     = m_scaler.ToPxf (4.0f);
    float               picture = GetX (VideoLogText::kPictureCycle);
    float               blank   = GetY (VideoTiming::kVblankStartScanline);
    float               markX   = 0.0f;
    float               markY   = 0.0f;



    if (!m_visible || width <= 0.0f || height <= 0.0f)
    {
        return;
    }

    painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top, width, (float) (m_boundsDip.bottom - m_boundsDip.top), theme.ContentBackground());

    if (!m_time.empty())
    {
        hr = text.DrawString ((L"Frame at " + m_time).c_str(), (float) m_boundsDip.left, (float) m_boundsDip.top + height, width, m_scaler.ToPxf ((float) kCaptionDip), theme.ForegroundMuted(),
                              m_scaler.ToPxf (font.sizeDip), font.face, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (const VideoFrameModes::Span & span : m_spans)
    {
        PaintSpan (painter, span);

        if (span.first > 0)
        {
            painter.FillRect (picture, GetY (span.first / s_kCyclesPerLine), (float) m_boundsDip.right - picture, line, theme.ContentBackground());
        }
    }

    if (!m_spans.empty())
    {
        painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top, picture - (float) m_boundsDip.left, blank - (float) m_boundsDip.top, gray);
        painter.FillRect ((float) m_boundsDip.left, blank, width, (float) m_boundsDip.top + height - blank, gray);

        PaintFit (text, theme, (float) m_boundsDip.left, (float) m_boundsDip.top, picture - (float) m_boundsDip.left, blank - (float) m_boundsDip.top,
                  VideoLogText::GetBeam (0, 0), L"HBL", theme.ForegroundMuted());
        PaintFit (text, theme, (float) m_boundsDip.left, blank, width, (float) m_boundsDip.top + height - blank,
                  VideoLogText::GetBeam (VideoTiming::kVblankStartScanline, 0), L"VBL", theme.ForegroundMuted());
    }

    for (const VideoFrameModes::Span & span : m_spans)
    {
        PaintLabel (text, theme, span);
    }

    if (m_mark.has_value())
    {
        markX = (GetX (*m_mark % s_kCyclesPerLine) + GetX (*m_mark % s_kCyclesPerLine + 1)) / 2.0f;
        markY = (GetY (*m_mark / s_kCyclesPerLine) + GetY (*m_mark / s_kCyclesPerLine + 1)) / 2.0f;

        painter.FillRect ((float) m_boundsDip.left, markY - line / 2.0f, width, line, theme.Foreground());
        painter.FillRect (markX - arm, markY - arm, 2.0f * arm, 2.0f * arm, theme.Foreground());
        painter.FillRect (markX - arm + line, markY - arm + line, 2.0f * (arm - line), 2.0f * (arm - line), theme.Accent());
    }

    painter.OutlineRect ((float) m_boundsDip.left, (float) m_boundsDip.top, width, height, line, theme.Divider());
}
